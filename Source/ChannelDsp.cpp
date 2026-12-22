#include "ChannelDsp.h"
#include <cmath>

namespace
{
    constexpr double pi = juce::MathConstants<double>::pi;

    // RBJ cookbook filters, normalised so a0 = 1.
    struct Coeffs { double b0, b1, b2, a1, a2; };

    Coeffs shelf (bool high, double hz, double gainDb, double rate)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * pi * hz / rate, c = std::cos (w);
        const double alpha = std::sin (w) / 2.0 * std::sqrt (2.0);   // slope 1
        const double k = 2.0 * std::sqrt (A) * alpha;
        const double sign = high ? -1.0 : 1.0;

        const double b0 = A * ((A + 1) - sign * (A - 1) * c + k);
        const double b1 = sign * 2 * A * ((A - 1) - sign * (A + 1) * c);
        const double b2 = A * ((A + 1) - sign * (A - 1) * c - k);
        const double a0 = (A + 1) + sign * (A - 1) * c + k;
        const double a1 = -sign * 2 * ((A - 1) + sign * (A + 1) * c);
        const double a2 = (A + 1) + sign * (A - 1) * c - k;
        return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
    }

    template <typename Filter>
    void apply (Filter& f, const Coeffs& k)
    {
        f.b0 = k.b0; f.b1 = k.b1; f.b2 = k.b2; f.a1 = k.a1; f.a2 = k.a2;
    }
}

void ChannelDsp::prepare (double sampleRate)
{
    rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    attackCoef = std::exp (-1.0 / (0.008 * rate));    // 8 ms attack
    releaseCoef = std::exp (-1.0 / (0.15 * rate));    // 150 ms release
    cutStep = (float) (1.0 / (0.03 * rate));           // low cut fades in or out over 30 ms
    gainCoef = (float) (1.0 - std::exp (-1.0 / (0.01 * rate)));   // gain glides with a 10 ms time constant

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
    lowShelf.clear();
    highShelf.clear();
    cut.clear();
    grDb = 0.0;
}

void ChannelDsp::setSettings (const ChannelSettings& target, bool jump)
{
    const bool wasFlat = toneFlat;
    cutTarget = target.loCut ? 1.0f : 0.0f;
    gainTarget = target.gainIsUnity() ? 1.0f : (float) std::pow (10.0, target.gainDb / 20.0);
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
        current.loCut = target.loCut;
    }

    toneFlat = current.toneIsFlat();
    compOff = current.compIsOff();
    if (toneFlat && ! wasFlat)
        reset();   // shelves at 0 dB are exact passthroughs; start clean next time
    if (! toneFlat)
        updateTilt();
    if (cutMix <= 0.0f && cutTarget <= 0.0f)
        cut.clear();

    // one knob: threshold 0 to -30 dB, ratio 1:1 to 6:1, makeup for half the reduction at threshold
    threshold = -30.0 * current.comp;
    ratio = 1.0 + 5.0 * current.comp;
    makeup = std::pow (10.0, (-threshold * (1.0 - 1.0 / ratio) * 0.5) / 20.0);
    if (compOff)
        grDb = 0.0;
}

// Tilt: a low shelf and a high shelf at the same pivot with opposite gains, so turning right
// lifts the top and drops the bottom (brighter), and left does the reverse (darker).
void ChannelDsp::updateTilt()
{
    const double db = (double) ChannelSettings::tiltRangeDb * current.tone;
    apply (lowShelf, shelf (false, ChannelSettings::tiltHz, -db, rate));
    apply (highShelf, shelf (true, ChannelSettings::tiltHz, db, rate));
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

    if (cutMix != cutTarget)
        cutMix = cutTarget > cutMix ? std::min (cutTarget, cutMix + cutStep) : std::max (cutTarget, cutMix - cutStep);
    if (cutMix > 0.0f)
    {
        const float l = cut.run (left, 0), r = cut.run (right, 1);
        left += (l - left) * cutMix;
        right += (r - right) * cutMix;
    }

    if (! toneFlat)
    {
        left = highShelf.run (lowShelf.run (left, 0), 0);
        right = highShelf.run (lowShelf.run (right, 1), 1);
    }

    if (compOff)
        return;

    // feed-forward, stereo-linked peak detector with a 6 dB soft knee
    constexpr double knee = 6.0;
    const double level = std::max (std::abs ((double) left), std::abs ((double) right));
    const double inDb = 20.0 * std::log10 (level + 1.0e-9);
    const double over = inDb - threshold;
    double want = 0.0;
    if (2.0 * over > knee)
        want = (1.0 / ratio - 1.0) * over;
    else if (2.0 * over > -knee)
        want = (1.0 / ratio - 1.0) * (over + knee / 2.0) * (over + knee / 2.0) / (2.0 * knee);

    const double coef = want < grDb ? attackCoef : releaseCoef;
    grDb = want + (grDb - want) * coef;

    const auto compGain = (float) (std::pow (10.0, grDb / 20.0) * makeup);
    left *= compGain;
    right *= compGain;
}
