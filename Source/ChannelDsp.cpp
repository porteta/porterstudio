#include "ChannelDsp.h"
#include <cmath>
#include <algorithm>
#include <vector>

namespace
{
    constexpr double pi = juce::MathConstants<double>::pi;

    // Filter coefficients, normalised so a0 = 1.
    struct Coeffs { double b0, b1, b2, a1, a2; };

    template <typename Filter>
    void apply (Filter& f, const Coeffs& k)
    {
        f.b0 = k.b0; f.b1 = k.b1; f.b2 = k.b2; f.a1 = k.a1; f.a2 = k.a2;
    }
}

namespace
{
    double coefFor (double seconds, double rate) { return std::exp (-1.0 / (seconds * rate)); }
    double dbToGain (double db)                  { return std::pow (10.0, db / 20.0); }
}

float CompProfile::makeupFor (float comp) const
{
    const float x = juce::jlimit (0.0f, 1.0f, comp) * (float) (steps - 1);
    const int i = juce::jmin (steps - 2, (int) x);
    return makeupDb[(size_t) i] + (makeupDb[(size_t) i + 1] - makeupDb[(size_t) i]) * (x - (float) i);
}

// One knob, from barely there to firmly levelled: the threshold comes down from 6 dB above the
// track's typical loudness to 24 dB below it, the ratio goes from 1:1 to 4:1 through a wide soft
// knee, and the attack tightens from 25 ms to 8 ms.
ChannelDsp::CompLaw ChannelDsp::CompLaw::at (double comp)
{
    const double c = juce::jlimit (0.0, 1.0, comp);
    return { 6.0 - 30.0 * c, 1.0 + 3.0 * c, 10.0, 0.025 - 0.017 * c };
}

double ChannelDsp::gainComputerDb (double levelDb, double thresholdDb, const CompLaw& l)
{
    const double over = levelDb - thresholdDb, slope = 1.0 / l.ratio - 1.0;
    if (2.0 * over >= l.kneeDb)
        return slope * over;
    if (2.0 * over > -l.kneeDb)
        return slope * (over + l.kneeDb / 2.0) * (over + l.kneeDb / 2.0) / (2.0 * l.kneeDb);
    return 0.0;
}

void ChannelDsp::prepare (double sampleRate)
{
    rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    detectorCoef = coefFor (detectorSeconds, rate);
    fastReleaseCoef = coefFor (fastReleaseSeconds, rate);
    chargeCoef = coefFor (slowChargeSeconds, rate);
    slowReleaseCoef = coefFor (slowReleaseSeconds, rate);
    cutStep = (float) (1.0 / (0.03 * rate));                       // low cut fades in or out over 30 ms
    gainCoef = (float) (1.0 - std::exp (-1.0 / (0.01 * rate)));    // gain glides with a 10 ms time constant

    // low cut: 2nd-order Butterworth high-pass
    const double w = 2.0 * pi * ChannelSettings::loCutHz / rate, c = std::cos (w);
    const double alpha = std::sin (w) / (2.0 * std::sqrt (0.5));
    const double a0 = 1 + alpha;
    apply (cut, { (1 + c) / 2 / a0, -(1 + c) / a0, (1 + c) / 2 / a0, -2 * c / a0, (1 - alpha) / a0 });

    first = true;
    reset();
}

void ChannelDsp::reset()
{
    tilt.clear();
    cut.clear();
    envelope = 0.0;
    grDb = 0.0;
    smoother = {};
}

void ChannelDsp::setSettings (const ChannelSettings& target, bool jump)
{
    const bool wasFlat = toneFlat;
    const int oldPivot = current.tonePivot;
    cutTarget = target.loCut ? 1.0f : 0.0f;
    gainTarget = target.gainIsUnity() ? 1.0f : (float) dbToGain (target.gainDb);
    if (jump || first)
        gain = gainTarget;

    if (jump || first)
    {
        current = target;
        cutMix = cutTarget;
        first = false;
    }
    else
    {
        // glide: about 30 ms whatever the block size (assumes blocks of a few ms)
        constexpr float k = 0.35f;
        auto glide = [] (float& v, float to, float snap)
        {
            v += (to - v) * k;
            if (std::abs (to - v) < snap)
                v = to;
        };
        glide (current.tone, target.tone, 0.002f);
        glide (current.comp, target.comp, 0.001f);
        glide (current.compMakeupDb, target.compMakeupDb, 0.01f);
        current.compRefDb = target.compRefDb;
        current.gainDb = target.gainDb;
        current.tonePivot = target.tonePivot;
        current.loCut = target.loCut;
    }

    toneFlat = current.toneIsFlat();
    compOff = current.compIsOff();
    if (toneFlat && ! wasFlat)
        tilt.clear();   // flat is an exact passthrough; start clean next time
    if (! toneFlat)
    {
        if (current.tonePivot != oldPivot)
            tilt.clear();
        updateTilt();
    }
    if (cutMix <= 0.0f && cutTarget <= 0.0f)
        cut.clear();

    updateComp();
    if (compOff)
    {
        grDb = 0.0;
        smoother = {};
    }
}

void ChannelDsp::updateComp()
{
    law = CompLaw::at (current.comp);
    // relative to the track's loudness after GAIN, so GAIN doesn't change how hard it works
    thresholdDb = current.compRefDb + current.gainDb + law.thresholdOffsetDb;
    attackCoef = coefFor (law.attackSeconds, rate);
    makeup = dbToGain (current.compMakeupDb);
}

// Tilt: one gentle first-order shelf (6 dB/octave) around the pivot. Turning right lifts the
// top and drops the bottom by the same amount (brighter); left does the reverse (darker). The
// pivot itself is unchanged.
void ChannelDsp::updateTilt()
{
    const double g = dbToGain ((double) ChannelSettings::tiltRangeDb * current.tone);
    const double f0 = ChannelSettings::tiltPivots[(size_t) juce::jlimit (0, 2, current.tonePivot)];
    const double w0 = 2.0 * pi * f0;
    const double K = w0 / std::tan (pi * f0 / rate);   // bilinear, prewarped at the pivot

    // H(s) = g (s + w0/g) / (s + w0 g): 1/g at DC, g at the top, exactly 1 at the pivot
    const double b1s = g, b0s = w0, a1s = 1.0, a0s = w0 * g;
    const double A0 = a1s * K + a0s;
    apply (tilt, { (b1s * K + b0s) / A0, (b0s - b1s * K) / A0, 0.0, (a0s - a1s * K) / A0, 0.0 });
}

void ChannelDsp::process (float& left, float& right) noexcept
{
    if (gain != gainTarget)   // NOLINT: exact
    {
        gain += (gainTarget - gain) * gainCoef;
        if (std::abs (gainTarget - gain) < 1.0e-5f)
            gain = gainTarget;
    }
    if (gain != 1.0f)   // NOLINT: exact
    {
        left *= gain;
        right *= gain;
    }

    if (cutMix != cutTarget)   // NOLINT: exact
        cutMix = cutTarget > cutMix ? std::min (cutTarget, cutMix + cutStep) : std::max (cutTarget, cutMix - cutStep);
    if (cutMix > 0.0f)
    {
        const float l = cut.run (left, 0), r = cut.run (right, 1);
        left += (l - left) * cutMix;
        right += (r - right) * cutMix;
    }

    if (! toneFlat)
    {
        left = tilt.run (left, 0);
        right = tilt.run (right, 1);
    }

    if (compOff)
        return;

    // feed-forward and stereo-linked, on a smoothed level (mean square) rather than peaks
    const double sq = std::max ((double) left * left, (double) right * right);
    envelope = sq + (envelope - sq) * detectorCoef;
    const double want = gainComputerDb (10.0 * std::log10 (envelope + 1.0e-12), thresholdDb, law);

    // quick to let go after a short burst, slow once it has been holding the level down a while
    grDb = smoother.step (want, attackCoef, fastReleaseCoef, chargeCoef, slowReleaseCoef);

    const auto compGain = (float) (dbToGain (grDb) * makeup);
    left *= compGain;
    right *= compGain;
}

// The same detector and gain law as process(), run on 0.25 ms blocks of mean square, for every COMP
// step. The makeup at each step is whatever brings the compressed track back to the loudness it
// had going in (over its non-silent parts), so turning COMP changes the dynamics, not the level.
CompProfile ChannelDsp::analyse (const float* left, const float* right, int64_t length, double rate,
                                 const std::function<bool()>& cancelled)
{
    CompProfile p;
    if (left == nullptr || length <= 0)
        return p;

    const int block = juce::jmax (1, (int) std::round (rate / 4000.0));   // finer than this changes the makeup < 0.1 dB
    const auto numBlocks = (size_t) (length / block);
    std::vector<float> ms (numBlocks);
    for (size_t b = 0; b < numBlocks; ++b)
    {
        double l = 0.0, r = 0.0;
        const auto start = (int64_t) b * block;
        for (int i = 0; i < block; ++i)
        {
            l += (double) left[start + i] * left[start + i];
            if (right != nullptr)
                r += (double) right[start + i] * right[start + i];
        }
        ms[b] = (float) (std::max (l, r) / block);
        if ((b & 0xffff) == 0 && cancelled && cancelled())
            return p;
    }

    // typical loudness: the 80th percentile of 50 ms RMS over the parts that aren't silent
    constexpr double silenceDb = -60.0;
    std::vector<float> shortTerm;
    {
        double sum = 0.0;
        const auto win = (size_t) juce::jmax (1, (int) std::round (0.05 * rate / block));    // 50 ms
        const auto every = (size_t) juce::jmax (1, (int) std::round (0.01 * rate / block));  // sampled every 10 ms
        for (size_t b = 0; b < numBlocks; ++b)
        {
            sum += ms[b];
            if (b >= win)
                sum -= ms[b - win];
            if (b + 1 >= win && b % every == 0)
                if (const double db = 10.0 * std::log10 (sum / (double) win + 1.0e-12); db > silenceDb)
                    shortTerm.push_back ((float) db);
        }
    }
    if (shortTerm.empty())
        return p;
    const auto nth = shortTerm.begin() + (std::ptrdiff_t) (shortTerm.size() * 8 / 10);
    std::nth_element (shortTerm.begin(), nth, shortTerm.end());
    p.refDb = *nth;

    const double blockRate = rate / block;
    const double det = coefFor (detectorSeconds, blockRate), fastRel = coefFor (fastReleaseSeconds, blockRate),
                 charge = coefFor (slowChargeSeconds, blockRate), slowRel = coefFor (slowReleaseSeconds, blockRate);

    for (int step = 1; step < CompProfile::steps; ++step)
    {
        const auto l = CompLaw::at ((double) step / (CompProfile::steps - 1));
        const double threshold = p.refDb + l.thresholdOffsetDb, att = coefFor (l.attackSeconds, blockRate);
        double env = 0.0, in = 0.0, out = 0.0;
        Smoother sm;
        const double silentPower = std::pow (10.0, silenceDb / 10.0), dbToPowerExp = std::log (10.0) / 10.0;
        for (size_t b = 0; b < numBlocks; ++b)
        {
            const double x = ms[b];
            env = x + (env - x) * det;
            const double want = gainComputerDb (10.0 * std::log10 (env + 1.0e-12), threshold, l);
            const double gr = sm.step (want, att, fastRel, charge, slowRel);

            if (x > silentPower)
            {
                in += x;
                out += x * std::exp (gr * dbToPowerExp);
            }
        }
        p.makeupDb[(size_t) step] = out > 0.0 ? (float) juce::jlimit (0.0, 24.0, 10.0 * std::log10 (in / out)) : 0.0f;
        if (cancelled && cancelled())
            return p;
    }
    return p;
}
