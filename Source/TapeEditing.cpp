#include "TapeEditing.h"

namespace
{
    constexpr int h = TapeEditing::fade;

    // raised-cosine weight for sample i of n, rising 0 -> 1
    inline float fadeWeight (int i, int n)
    {
        return 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * ((float) i + 0.5f) / (float) n);
    }

    // A join at p: the 2h samples [p - h, p + h) become `a` fading out into `b` fading in. Each
    // holds those 2h samples of its own side (nullptr = silence).
    void writeJoin (float* d, int64_t p, int64_t length, const float* a, const float* b)
    {
        for (int i = 0; i < 2 * h; ++i)
        {
            const auto x = p - h + i;
            if (x < 0 || x >= length)
                continue;
            const float w = fadeWeight (i, 2 * h);
            d[x] = (a != nullptr ? a[i] : 0.0f) * (1.0f - w) + (b != nullptr ? b[i] : 0.0f) * w;
        }
    }

    // a take that may touch its neighbours without joining them (they're separate blocks)
    void insertTake (TapeEngine::TakeList& list, TapeEngine::Take take)
    {
        if (take.end <= take.start)
            return;
        auto at = std::lower_bound (list.begin(), list.end(), take,
                                    [] (const TapeEngine::Take& a, const TapeEngine::Take& b) { return a.start < b.start; });
        list.insert (at, take);
    }
}

//==============================================================================
int64_t TapeEditing::headPosition() const
{
    return (int64_t) std::llround (engine.getPositionSamples());
}

int TapeEditing::takeAt (int track, int64_t at) const
{
    const auto& list = engine.takes[(size_t) track];
    for (int i = 0; i < (int) list.size(); ++i)
        if (at >= list[(size_t) i].start && at < list[(size_t) i].end)
            return i;
    return -1;
}

TapeEditing::Range TapeEditing::takeRangeAt (int track, int64_t at) const
{
    const int i = takeAt (track, at);
    if (i < 0)
        return {};
    const auto& take = engine.takes[(size_t) track][(size_t) i];
    return { take.start, take.end };
}

bool TapeEditing::ready() const
{
    return engine.isFullyStopped();
}

std::vector<int> TapeEditing::tracksFor (int track) const
{
    std::vector<int> list;
    for (int t = 0; t < TapeEngine::numTracks; ++t)
        if (track == allTracks || track == t)
            list.push_back (t);
    return list;
}

int TapeEditing::channelsOf (int track) const
{
    return engine.track (track).stereo.load() ? 2 : 1;
}

std::vector<float> TapeEditing::grab (int track, int c, int64_t from, int64_t to) const
{
    std::vector<float> v ((size_t) std::max<int64_t> (0, to - from), 0.0f);
    const float* d = engine.trackData (track, c);
    const auto lo = std::max<int64_t> (0, from), hi = std::min (engine.getTapeLength(), to);
    if (hi > lo)
        std::copy (d + lo, d + hi, v.begin() + (lo - from));
    return v;
}

void TapeEditing::put (int track, int c, int64_t from, const std::vector<float>& samples)
{
    float* d = engine.trackData (track, c);
    const auto to = from + (int64_t) samples.size();
    const auto lo = std::max<int64_t> (0, from), hi = std::min (engine.getTapeLength(), to);
    if (hi > lo)
        std::copy (samples.begin() + (lo - from), samples.begin() + (hi - from), d + lo);
}

uint64_t TapeEditing::generationSum() const
{
    uint64_t sum = 0;
    for (int t = 0; t < TapeEngine::numTracks; ++t)
        sum += engine.track (t).audioGeneration.load();
    return sum;
}

void TapeEditing::markChanged (int track, int64_t lastWritten)
{
    const auto last = engine.getTapeLength() - 5;
    engine.setTrackExtent (track, std::max (engine.track (track).extent.load(), std::min (lastWritten, last)));
    ++engine.track (track).audioGeneration;
}

//==============================================================================
void TapeEditing::beginEdit (const juce::String& name)
{
    if (generationSum() != editGeneration)
        undoStack.clear();   // the tape changed some other way (recording, erasing, loading) since
    pending = {};
    pending.name = name;
    pending.takes = engine.takes;
    for (int t = 0; t < TapeEngine::numTracks; ++t)
        pending.extents[(size_t) t] = engine.track (t).extent.load();
    pending.position = engine.getPositionSamples();
    engine.beginSwap();
}

void TapeEditing::save (int track, int64_t from, int64_t to)
{
    Chunk chunk { track, from, {} };
    for (int c = 0; c < 2; ++c)
        chunk.samples[(size_t) c] = grab (track, c, from, to);
    pending.chunks.push_back (std::move (chunk));
}

void TapeEditing::finishEdit (bool audioChanged)
{
    juce::ignoreUnused (audioChanged);
    undoStack.push_back (std::move (pending));
    pending = {};

    auto bytes = [] (const Undo& u)
    {
        size_t n = 0;
        for (auto& c : u.chunks)
            n += (c.samples[0].size() + c.samples[1].size()) * sizeof (float);
        return n;
    };
    size_t total = 0;
    for (auto& u : undoStack)
        total += bytes (u);
    constexpr size_t maxBytes = (size_t) 1 << 30;
    while (undoStack.size() > 1 && (undoStack.size() > 32 || total > maxBytes))
    {
        total -= bytes (undoStack.front());
        undoStack.erase (undoStack.begin());
    }

    editGeneration = generationSum();
    engine.endSwap();
}

bool TapeEditing::canUndo() const
{
    return ! undoStack.empty() && generationSum() == editGeneration;
}

bool TapeEditing::undo()
{
    if (! ready() || ! canUndo())
        return false;
    auto u = std::move (undoStack.back());
    undoStack.pop_back();

    engine.beginSwap();
    std::array<bool, TapeEngine::numTracks> touched {};
    for (auto it = u.chunks.rbegin(); it != u.chunks.rend(); ++it)
    {
        for (int c = 0; c < 2; ++c)
            put (it->track, c, it->start, it->samples[(size_t) c]);
        touched[(size_t) it->track] = true;
    }
    for (int t = 0; t < TapeEngine::numTracks; ++t)
    {
        if (touched[(size_t) t])
        {
            engine.setTrackExtent (t, u.extents[(size_t) t]);
            ++engine.track (t).audioGeneration;
        }
    }
    engine.takes = u.takes;
    engine.setTransportDirect (u.position, engine.getZeroSamples(), engine.getLoopInSample(), engine.getLoopOutSample());
    editGeneration = generationSum();
    engine.endSwap();
    return true;
}

//==============================================================================
bool TapeEditing::remove (Range r, int track)
{
    if (! ready() || ! r.isValid())
        return false;
    const auto last = engine.getTapeLength() - 4;
    r.start = juce::jlimit<int64_t> (0, last, r.start);
    r.end = juce::jlimit<int64_t> (0, last, r.end);
    if (r.end - r.start < 2 * h)
        return false;

    const auto targets = tracksFor (track);
    bool anything = false;
    for (int t : targets)
        anything = anything || engine.track (t).extent.load() + 1 > r.start - h;
    if (! anything)
        return false;   // blank tape there already

    beginEdit ("Delete");
    for (int t : targets)
        if (engine.track (t).extent.load() + 1 > r.start - h)   // (nothing recorded there otherwise)
            blank (t, r);
    finishEdit (true);
    return true;
}

void TapeEditing::blank (int t, Range r)
{
    save (t, r.start - h, r.end + h);
    for (int c = 0; c < channelsOf (t); ++c)
    {
        const auto orig = grab (t, c, r.start - h, r.end + h);
        float* d = engine.trackData (t, c);
        std::fill (d + r.start, d + r.end, 0.0f);
        // the tape either side fades into and out of the blank, like a diagonal cut
        writeJoin (d, r.start, engine.getTapeLength(), orig.data(), nullptr);
        writeJoin (d, r.end, engine.getTapeLength(), nullptr, orig.data() + (r.end - r.start));
    }
    TapeEngine::removeRange (engine.takes[(size_t) t], r.start, r.end);
    ++engine.track (t).audioGeneration;
}

bool TapeEditing::split (int track, int64_t at)
{
    if (! ready())
        return false;
    std::vector<std::pair<int, int>> hits;   // (track, take)
    for (int t : tracksFor (track))
    {
        const int i = takeAt (t, at);
        if (i >= 0 && at > engine.takes[(size_t) t][(size_t) i].start)
            hits.push_back ({ t, i });
    }
    if (hits.empty())
        return false;

    beginEdit ("Split");
    for (auto [t, i] : hits)
    {
        auto& list = engine.takes[(size_t) t];
        const auto take = list[(size_t) i];
        list[(size_t) i].end = at;
        list.insert (list.begin() + i + 1, TapeEngine::Take { at, take.end });
    }
    finishEdit (false);
    return true;
}

bool TapeEditing::join (int track, int64_t at)
{
    if (! ready() || track < 0)
        return false;
    auto& list = engine.takes[(size_t) track];
    const int i = takeAt (track, at);
    if (i < 0 || list.size() < 2)
        return false;

    // the closer neighbour, either side
    const int64_t gapBefore = i > 0 ? list[(size_t) i].start - list[(size_t) i - 1].end : INT64_MAX;
    const int64_t gapAfter = i + 1 < (int) list.size() ? list[(size_t) i + 1].start - list[(size_t) i].end : INT64_MAX;
    const int other = gapBefore <= gapAfter ? i - 1 : i + 1;
    const int first = std::min (i, other);

    beginEdit ("Join");
    list[(size_t) first].end = list[(size_t) first + 1].end;
    list.erase (list.begin() + first + 1);
    finishEdit (false);
    return true;
}

TapeEditing::Range TapeEditing::slideLimits (int track, int takeIndex) const
{
    const auto& list = engine.takes[(size_t) track];
    if (takeIndex < 0 || takeIndex >= (int) list.size())
        return {};
    return { 0, std::max<int64_t> (0, engine.getTapeLength() - 4 - list[(size_t) takeIndex].length()) };
}

bool TapeEditing::slide (int track, int takeIndex, int64_t newStart, bool copy)
{
    if (! ready() || track < 0)
        return false;
    const auto& list = engine.takes[(size_t) track];
    if (takeIndex < 0 || takeIndex >= (int) list.size())
        return false;
    const auto take = list[(size_t) takeIndex];
    return move ({ Piece { track, take.start, take.end } }, newStart - take.start, copy);
}

bool TapeEditing::exists (const Piece& p) const
{
    if (p.track < 0 || p.track >= TapeEngine::numTracks)
        return false;
    for (auto& take : engine.takes[(size_t) p.track])
        if (take.start == p.start && take.end == p.end)
            return true;
    return false;
}

TapeEditing::Range TapeEditing::moveLimits (const std::vector<Piece>& pieces) const
{
    if (pieces.empty())
        return {};
    int64_t first = INT64_MAX, last = 0;
    for (auto& p : pieces)
    {
        first = std::min (first, p.start);
        last = std::max (last, p.end);
    }
    return { -first, std::max<int64_t> (-first, engine.getTapeLength() - 4 - last) };   // (start may be negative here)
}

bool TapeEditing::move (const std::vector<Piece>& input, int64_t delta, bool copy)
{
    if (! ready() || input.empty())
        return false;
    for (auto& p : input)
        if (! exists (p))
            return false;
    const auto limits = moveLimits (input);
    delta = juce::jlimit (limits.start, limits.end, delta);
    if (delta == 0)
        return false;

    const bool single = input.size() == 1;
    beginEdit (copy ? (single ? "Copy" : "Copy Pieces") : (single ? "Slide" : "Move Pieces"));

    for (int t = 0; t < TapeEngine::numTracks; ++t)
    {
        std::vector<Piece> pieces;
        for (auto& p : input)
            if (p.track == t)
                pieces.push_back (p);
        if (pieces.empty())
            continue;
        std::sort (pieces.begin(), pieces.end(), [] (const Piece& a, const Piece& b) { return a.start < b.start; });

        // keep everything this touches for undo, before changing anything
        for (auto& p : pieces)
        {
            save (t, p.start - h, p.end + h);
            save (t, p.start + delta - h, p.end + delta + h);
        }

        const int numCh = channelsOf (t);
        std::array<std::vector<std::vector<float>>, 2> audio;   // [channel][piece]
        for (int c = 0; c < numCh; ++c)
            for (auto& p : pieces)
                audio[(size_t) c].push_back (grab (t, c, p.start, p.end));

        for (int c = 0; c < numCh; ++c)
        {
            float* d = engine.trackData (t, c);
            if (! copy)
                for (auto& p : pieces)
                    std::fill (d + p.start, d + p.end, 0.0f);

            // what's under each landing edge, before anything is laid down. An edge where two of the
            // pieces touch stays an exact butt join; elsewhere, over other audio, the piece and that
            // audio crossfade so the cut doesn't click.
            auto hasSound = [d, this] (int64_t from, int64_t to)
            {
                for (auto i = std::max<int64_t> (0, from); i < std::min (engine.getTapeLength(), to); ++i)
                    if (d[i] != 0.0f)
                        return true;
                return false;
            };
            struct Edge { bool join; std::vector<float> under; };
            std::vector<Edge> ins, outs;
            for (size_t i = 0; i < pieces.size(); ++i)
            {
                const auto s0 = pieces[i].start + delta, s1 = pieces[i].end + delta;
                const bool touchBefore = i > 0 && pieces[i - 1].end == pieces[i].start;
                const bool touchAfter = i + 1 < pieces.size() && pieces[i + 1].start == pieces[i].end;
                ins.push_back ({ ! touchBefore && hasSound (s0 - h, s0 + h), grab (t, c, s0 - h, s0 + h) });
                outs.push_back ({ ! touchAfter && hasSound (s1 - h, s1 + h), grab (t, c, s1 - h, s1 + h) });
            }

            for (size_t i = 0; i < pieces.size(); ++i)
                put (t, c, pieces[i].start + delta, audio[(size_t) c][i]);

            for (size_t i = 0; i < pieces.size(); ++i)
            {
                const auto& a = audio[(size_t) c][i];
                const auto len = (int64_t) a.size();
                const auto n = std::min<int64_t> (h, len);
                if (ins[i].join)
                {
                    std::vector<float> in (2 * h, 0.0f);   // silence, then the piece's first samples
                    std::copy (a.begin(), a.begin() + n, in.begin() + h);
                    writeJoin (d, pieces[i].start + delta, engine.getTapeLength(), ins[i].under.data(), in.data());
                }
                if (outs[i].join)
                {
                    std::vector<float> out (2 * h, 0.0f);   // the piece's last samples, then silence
                    std::copy (a.end() - n, a.end(), out.begin() + (h - n));
                    writeJoin (d, pieces[i].end + delta, engine.getTapeLength(), out.data(), outs[i].under.data());
                }
            }
        }

        // the pieces replace whatever pieces they land on (trimming or splitting them)
        auto& list = engine.takes[(size_t) t];
        if (! copy)
            for (auto& p : pieces)
                list.erase (std::remove (list.begin(), list.end(), TapeEngine::Take { p.start, p.end }), list.end());
        for (auto& p : pieces)
            TapeEngine::removeRange (list, p.start + delta, p.end + delta);
        for (auto& p : pieces)
            insertTake (list, { p.start + delta, p.end + delta });
        markChanged (t, pieces.back().end + delta + h - 1);
    }
    finishEdit (true);
    return true;
}

bool TapeEditing::remove (const std::vector<Piece>& pieces)
{
    if (! ready() || pieces.empty())
        return false;
    for (auto& p : pieces)
        if (! exists (p))
            return false;
    beginEdit (pieces.size() == 1 ? "Delete" : "Delete Pieces");
    // touching pieces go as one stretch, so no crossfade is left between them
    auto sorted = pieces;
    std::sort (sorted.begin(), sorted.end(), [] (const Piece& a, const Piece& b)
               { return a.track != b.track ? a.track < b.track : a.start < b.start; });
    for (size_t i = 0; i < sorted.size();)
    {
        auto r = Range { sorted[i].start, sorted[i].end };
        size_t j = i + 1;
        while (j < sorted.size() && sorted[j].track == sorted[i].track && sorted[j].start == r.end)
            r.end = sorted[j++].end;
        blank (sorted[i].track, r);
        i = j;
    }
    finishEdit (true);
    return true;
}
