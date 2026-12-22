#include "TapeOverview.h"
#include <algorithm>
#include <cmath>

namespace
{
    // Mixes `n` samples starting at tape sample `start` into `out`: stereo tracks count as (L+R)/2.
    void mixInto (const std::vector<TapeOverview::Source>& sources, int64_t start, int n, float* out)
    {
        juce::FloatVectorOperations::clear (out, n);
        for (const auto& s : sources)
        {
            if (start >= s.length)
                continue;
            const int m = (int) std::min<int64_t> (n, s.length - start);
            if (s.right != nullptr)
            {
                juce::FloatVectorOperations::addWithMultiply (out, s.left + start, 0.5f, m);
                juce::FloatVectorOperations::addWithMultiply (out, s.right + start, 0.5f, m);
            }
            else
            {
                juce::FloatVectorOperations::add (out, s.left + start, m);
            }
        }
    }

    double toDb (double meanSquare) { return 10.0 * std::log10 (meanSquare + 1.0e-12); }

    // Linear prediction coefficients (autocorrelation method, Levinson-Durbin): x[n] is guessed
    // as sum (a[k] * x[n-1-k]). All zeros if there's nothing to learn from.
    std::vector<double> predictor (const float* x, size_t n, int order)
    {
        std::vector<double> a ((size_t) order, 0.0);
        if (n <= (size_t) order * 2)
            return a;

        std::vector<double> r ((size_t) order + 1, 0.0);
        for (int lag = 0; lag <= order; ++lag)
            for (size_t i = (size_t) lag; i < n; ++i)
                r[(size_t) lag] += (double) x[i] * x[i - (size_t) lag];
        if (r[0] < 1.0e-12)
            return a;
        r[0] *= 1.0 + 1.0e-9;   // a touch of regularisation for pure tones

        std::vector<double> prev ((size_t) order, 0.0);
        double e = r[0];
        for (int m = 0; m < order; ++m)
        {
            double acc = r[(size_t) m + 1];
            for (int k = 0; k < m; ++k)
                acc -= a[(size_t) k] * r[(size_t) (m - k)];
            const double kRefl = acc / e;
            prev = a;
            a[(size_t) m] = kRefl;
            for (int k = 0; k < m; ++k)
                a[(size_t) k] = prev[(size_t) k] - kRefl * prev[(size_t) (m - 1 - k)];
            e *= 1.0 - kRefl * kRefl;
            if (e <= 0.0)
                break;
        }
        return a;
    }
}

float TapeOverview::peakBetween (double from, double to) const
{
    if (peaks.empty())
        return 0.0f;
    const auto last = (int64_t) peaks.size() - 1;
    const auto a = juce::jlimit<int64_t> (0, last, (int64_t) std::floor (from / hop));
    const auto b = juce::jlimit<int64_t> (0, last, (int64_t) std::floor (to / hop));
    if (to < 0.0 || from > (double) (last + 1) * hop)
        return 0.0f;
    float p = 0.0f;
    for (auto i = a; i <= b; ++i)
        p = std::max (p, peaks[(size_t) i]);
    return p;
}

const TapeOverview::Hit* TapeOverview::nearestHit (double target, double from, double to) const
{
    auto it = std::lower_bound (hits.begin(), hits.end(), from, [] (const Hit& h, double v) { return (double) h.sample < v; });
    const Hit* best = nullptr;
    for (; it != hits.end() && (double) it->sample <= to; ++it)
        if (best == nullptr || std::abs ((double) it->sample - target) < std::abs ((double) best->sample - target))
            best = &*it;
    return best;
}

//==============================================================================
// Hits are found from how fast the level rises: the energy of the next ~11 ms against the ~21 ms
// before it, both for the plain mix and for its first difference (which favours the bright,
// broadband start of a hit over sustained low notes). Windows that long keep the low end of a
// bass or kick from looking like a series of attacks. Each hit is then placed to the sample by
// finding where the waveform starts to climb.
std::shared_ptr<TapeOverview> TapeOverview::build (const std::vector<Source>& sources, double rate,
                                                   const std::function<bool()>& cancelled)
{
    auto ov = std::make_shared<TapeOverview>();

    int64_t length = 0;
    for (const auto& s : sources)
        length = std::max (length, s.length);
    const auto numHops = (size_t) ((length + hop - 1) / hop);
    if (numHops == 0)
        return ov;

    ov->peaks.assign (numHops, 0.0f);
    std::vector<double> cumFull (numHops + 1, 0.0), cumBright (numHops + 1, 0.0);   // running energy sums
    std::vector<float> mix ((size_t) hop);
    float prev = 0.0f;
    for (size_t h = 0; h < numHops; ++h)
    {
        if ((h & 2047) == 0 && cancelled && cancelled())
            return nullptr;

        const auto start = (int64_t) h * hop;
        const int n = (int) std::min<int64_t> (hop, length - start);
        mixInto (sources, start, n, mix.data());

        float peak = 0.0f;
        double full = 0.0, bright = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const float v = mix[(size_t) i], d = v - prev;
            prev = v;
            peak = std::max (peak, std::abs (v));
            full += (double) v * v;
            bright += (double) d * d;
        }
        ov->peaks[h] = peak;
        ov->loudest = std::max (ov->loudest, peak);
        cumFull[h + 1] = cumFull[h] + full;
        cumBright[h + 1] = cumBright[h] + bright;
    }

    constexpr int past = 8, future = 4;                         // hops: ~21 ms behind, ~11 ms ahead
    auto meanDb = [&] (const std::vector<double>& cum, size_t a, size_t b)
    {
        return toDb ((cum[b] - cum[a]) / (double) ((b - a) * hop));
    };

    // rise in level (dB) at each hop, and which signal it came from
    std::vector<float> rise (numHops, 0.0f);
    std::vector<uint8_t> fromBright (numHops, 0);
    double loudestFull = -120.0, loudestBright = -120.0;
    for (size_t h = 0; h + future <= numHops; h += future)
    {
        loudestFull = std::max (loudestFull, meanDb (cumFull, h, h + future));
        loudestBright = std::max (loudestBright, meanDb (cumBright, h, h + future));
    }
    // quieter than this is noise, not a hit: -60 dB absolute, or 45 dB under the loudest part
    const double gateFull = std::max (-60.0, loudestFull - 45.0);
    const double gateBright = std::max (-75.0, loudestBright - 45.0);

    for (size_t h = past; h + future <= numHops; ++h)
    {
        const double aheadF = meanDb (cumFull, h, h + future), behindF = meanDb (cumFull, h - past, h);
        const double aheadB = meanDb (cumBright, h, h + future), behindB = meanDb (cumBright, h - past, h);
        const double rf = aheadF > gateFull ? aheadF - behindF : 0.0;
        const double rb = aheadB > gateBright ? aheadB - behindB : 0.0;
        rise[h] = (float) std::max (rf, rb);
        fromBright[h] = rb > rf ? 1 : 0;
    }

    // A hit gets close to the loudness of what follows it within a few hundred ms; a swell
    // (a fade-in, a volume pedal) starts far below it.
    const auto swellHops = (size_t) std::ceil (0.3 * rate / hop);
    auto reachesFullLevel = [&] (size_t h)
    {
        const bool bright = fromBright[h] != 0;
        const auto& cum = bright ? cumBright : cumFull;
        double loudestAfter = -200.0;
        for (size_t j = h; j + future <= std::min (numHops, h + swellHops); j += 2)
            loudestAfter = std::max (loudestAfter, meanDb (cum, j, j + future));
        return meanDb (cum, h, h + future) >= loudestAfter - 15.0;
    };

    // peaks of the rise curve: at least 6 dB, the biggest within +/-16 ms, 50 ms apart
    constexpr float minRise = 6.0f;
    constexpr int neighbourhood = 6;
    const auto minGapHops = (size_t) std::ceil (0.05 * rate / hop);
    std::vector<size_t> found;
    for (size_t h = past; h + future <= numHops; ++h)
    {
        if (rise[h] < minRise)
            continue;
        bool isPeak = true;
        for (size_t j = h > (size_t) neighbourhood ? h - neighbourhood : 0; j <= std::min (numHops - 1, h + neighbourhood); ++j)
            if (rise[j] > rise[h] || (j < h && ! (rise[j] < rise[h])))
                isPeak = false;
        if (! isPeak || ! reachesFullLevel (h))
            continue;
        if (! found.empty() && h - found.back() < minGapHops)
        {
            if (rise[h] > rise[found.back()])
                found.back() = h;
            continue;
        }
        found.push_back (h);
    }

    // Place each hit to the sample. A linear predictor learns the sound just before the hit (a
    // ringing chord, a pad, a bass note: anything steady is predictable) and the hit starts at
    // the first sample it can't predict: where the prediction error jumps 10 dB over its level
    // on the background, then refined to where the error changes level. Soft attacks (a slow
    // pick, a bowed note) can still come out a little late, which the lead-in below absorbs.
    constexpr int order = 24, errWindow = 32;
    // Loop points sit 4 ms ahead of the attack: a loop wrap fades the tape in over 5 ms, and
    // starting that fade before the hit keeps its front intact. It also covers soft
    // attacks that are found a little late.
    const auto leadIn = (int64_t) std::lround (0.004 * rate);
    const auto trainLen = (int64_t) std::lround (0.02 * rate);
    std::vector<float> w;
    std::vector<double> err, cumErr;
    for (size_t idx = 0; idx < found.size(); ++idx)
    {
        if ((idx & 255) == 0 && cancelled && cancelled())
            return nullptr;

        const auto h = (int64_t) found[idx];
        const auto searchFrom = std::max<int64_t> (0, (h - 10) * hop);   // the rise peaks up to ~20 ms into a soft attack
        const auto searchTo = std::min<int64_t> (length, (h + 4) * hop);
        const auto winStart = std::max<int64_t> (0, searchFrom - trainLen - order);
        const auto winEnd = std::min<int64_t> (length, searchTo + errWindow);
        w.resize ((size_t) (winEnd - winStart));
        mixInto (sources, winStart, (int) w.size(), w.data());

        const auto trainFrom = (size_t) std::min<int64_t> (order, (int64_t) w.size());
        const auto trainTo = (size_t) (searchFrom - winStart);
        const auto coeffs = predictor (w.data() + trainFrom, trainTo > trainFrom ? trainTo - trainFrom : 0, order);

        err.assign (w.size(), 0.0);
        for (size_t i = (size_t) order; i < w.size(); ++i)
        {
            double guess = 0.0;
            for (int k = 0; k < order; ++k)
                guess += coeffs[(size_t) k] * w[i - 1 - (size_t) k];
            err[i] = (double) w[i] - guess;
        }
        cumErr.assign (w.size() + 1, 0.0);
        for (size_t i = 0; i < w.size(); ++i)
            cumErr[i + 1] = cumErr[i] + err[i] * err[i];

        const double background = trainTo > trainFrom ? (cumErr[trainTo] - cumErr[trainFrom]) / (double) (trainTo - trainFrom) : 0.0;
        const double trigger = std::max (background * 10.0, 1.0e-10);

        auto attack = h * hop;
        for (auto sample = searchFrom; sample + errWindow <= winEnd; ++sample)
        {
            const auto i = (size_t) (sample - winStart);
            if ((cumErr[i + errWindow] - cumErr[i]) / errWindow > trigger)
            {
                attack = sample;
                break;
            }
        }

        // A soft attack takes a moment to reach the trigger, and the background's error ripples,
        // so the start is found as the change point: the split of the stretch from the search
        // start to 2 ms past the trigger into a quieter part and a louder part that fits best
        // (least log-likelihood cost for two levels of error).
        {
            const auto from = (size_t) (searchFrom - winStart);
            const auto to = std::min (w.size(), (size_t) (attack - winStart) + (size_t) std::lround (0.002 * rate));
            double bestCost = 1.0e300;
            for (size_t t = from + 16; t + 16 <= to; ++t)
            {
                const double n1 = (double) (t - from), n2 = (double) (to - t);
                const double v1 = std::max ((cumErr[t] - cumErr[from]) / n1, 1.0e-14);
                const double v2 = std::max ((cumErr[to] - cumErr[t]) / n2, 1.0e-14);
                if (v2 <= v1)
                    continue;
                if (const double cost = n1 * std::log (v1) + n2 * std::log (v2); cost < bestCost)
                {
                    bestCost = cost;
                    attack = winStart + (int64_t) t;
                }
            }
        }

        const auto point = std::max<int64_t> (0, attack - leadIn);
        if (ov->hits.empty() || point > ov->hits.back().sample)
            ov->hits.push_back ({ point, rise[(size_t) h] });
    }

    return ov;
}

//==============================================================================
TapeAnalyser::TapeAnalyser (TapeEngine& e) : juce::Thread ("Tape analysis"), engine (e) {}

TapeAnalyser::~TapeAnalyser()
{
    stopThread (2000);
}

TapeAnalyser::Signature TapeAnalyser::signature() const
{
    Signature s;
    for (int t = 0; t < TapeEngine::numTracks; ++t)
    {
        auto& tr = engine.track (t);
        s.generation[(size_t) t] = tr.audioGeneration.load();
        s.extent[(size_t) t] = tr.extent.load();
        s.stereo[(size_t) t] = tr.stereo.load();
    }
    return s;
}

std::vector<TapeOverview::Source> TapeAnalyser::sources() const
{
    std::vector<TapeOverview::Source> list;
    for (int t = 0; t < TapeEngine::numTracks; ++t)
    {
        auto& tr = engine.track (t);
        const auto extent = tr.extent.load();
        if (extent <= 0)
            continue;
        const auto len = std::min (extent + 1, engine.getTapeLength());
        list.push_back ({ engine.trackData (t, 0), tr.stereo.load() ? engine.trackData (t, 1) : nullptr, len });
    }
    return list;
}

void TapeAnalyser::update()
{
    if (engine.isRecordEngaged() && engine.getMode() == TapeEngine::Mode::playing)
        return;   // the take is still going: analyse it once it's done

    const auto now = signature();
    if (requestedOnce && now == requested)
        return;

    requested = now;
    requestedOnce = true;
    pending = true;
    if (! isThreadRunning())
        startThread (juce::Thread::Priority::low);
    notify();
}

void TapeAnalyser::analyseNow()
{
    requested = signature();
    requestedOnce = true;
    if (auto ov = TapeOverview::build (sources(), TapeEngine::tapeRate))
        publish (std::move (ov));
    measureForCompressors();
}

bool TapeAnalyser::measureForCompressors (const std::function<bool()>& cancelled)
{
    for (int t = 0; t < TapeEngine::numTracks; ++t)
    {
        auto& tr = engine.track (t);
        const auto generation = tr.audioGeneration.load();
        const auto extent = tr.extent.load();
        if (generation == measuredGeneration[(size_t) t] && extent == measuredExtent[(size_t) t])
            continue;

        CompProfile profile;   // an empty track gets the defaults
        if (extent > 0)
        {
            const auto len = std::min (extent + 1, engine.getTapeLength());
            profile = ChannelDsp::analyse (engine.trackData (t, 0), tr.stereo.load() ? engine.trackData (t, 1) : nullptr,
                                           len, TapeEngine::tapeRate, cancelled);
            if (cancelled && cancelled())
                return false;
        }
        tr.setCompProfile (profile);
        measuredGeneration[(size_t) t] = generation;
        measuredExtent[(size_t) t] = extent;
    }
    return true;
}

std::shared_ptr<const TapeOverview> TapeAnalyser::get() const
{
    std::lock_guard<std::mutex> l (lock);
    return current;
}

void TapeAnalyser::publish (std::shared_ptr<const TapeOverview> ov)
{
    {
        std::lock_guard<std::mutex> l (lock);
        current = std::move (ov);
    }
    ++version;
}

void TapeAnalyser::run()
{
    while (! threadShouldExit())
    {
        while (pending.exchange (false))
        {
            // a newer request (or quitting) abandons this pass; the loop then starts over
            auto ov = TapeOverview::build (sources(), TapeEngine::tapeRate,
                                           [this] { return threadShouldExit() || pending.load(); });
            if (ov != nullptr)
                publish (std::move (ov));
            if (threadShouldExit())
                return;
            if (! pending.load())
                measureForCompressors ([this] { return threadShouldExit() || pending.load(); });
        }
        wait (-1);
    }
}
