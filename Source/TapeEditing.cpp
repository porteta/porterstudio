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
    {
        if (engine.track (t).extent.load() + 1 <= r.start - h)
            continue;   // nothing recorded there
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
    finishEdit (true);
    return true;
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
    const auto limits = slideLimits (track, takeIndex);
    if (limits.start < 0)
        return false;
    auto& list = engine.takes[(size_t) track];
    const auto take = list[(size_t) takeIndex];
    newStart = juce::jlimit (limits.start, limits.end, newStart);
    if (newStart == take.start)
        return false;

    beginEdit (copy ? "Copy" : "Slide");
    const auto len = take.length(), newEnd = newStart + len;
    save (track, std::min (take.start, newStart) - h, std::max (take.end, newEnd) + h);
    for (int c = 0; c < channelsOf (track); ++c)
    {
        const auto audio = grab (track, c, take.start, take.end);
        float* d = engine.trackData (track, c);
        if (! copy)
            std::fill (d + take.start, d + take.end, 0.0f);

        // Over blank tape the take moves exactly. Where it lands on other audio, that audio and the
        // take crossfade at each edge (like a drop), so the cut into the old material doesn't click.
        auto hasSound = [d, this] (int64_t from, int64_t to)
        {
            for (auto i = std::max<int64_t> (0, from); i < std::min (engine.getTapeLength(), to); ++i)
                if (d[i] != 0.0f)
                    return true;
            return false;
        };
        const bool joinIn = hasSound (newStart - h, newStart + h);
        const bool joinOut = hasSound (newEnd - h, newEnd + h);
        const auto before = grab (track, c, newStart - h, newStart + h);
        const auto after = grab (track, c, newEnd - h, newEnd + h);
        put (track, c, newStart, audio);
        if (joinIn)
        {
            std::vector<float> in (2 * h, 0.0f);   // silence, then the take's first samples
            std::copy (audio.begin(), audio.begin() + std::min<int64_t> (h, len), in.begin() + h);
            writeJoin (d, newStart, engine.getTapeLength(), before.data(), in.data());
        }
        if (joinOut)
        {
            std::vector<float> out (2 * h, 0.0f);   // the take's last samples, then silence
            const auto n = std::min<int64_t> (h, len);
            std::copy (audio.end() - n, audio.end(), out.begin() + (h - n));
            writeJoin (d, newEnd, engine.getTapeLength(), out.data(), after.data());
        }
    }

    // the take replaces whatever takes it lands on (trimming or splitting them)
    if (! copy)
        list.erase (list.begin() + takeIndex);
    TapeEngine::removeRange (list, newStart, newEnd);
    insertTake (list, { newStart, newEnd });
    markChanged (track, newEnd + h - 1);
    finishEdit (true);
    return true;
}
