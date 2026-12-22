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

    Coeffs peak (double hz, double gainDb, double q, double rate)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * pi * hz / rate, c = std::cos (w);
        const double alpha = std::sin (w) / (2.0 * q);
        const double a0 = 1 + alpha / A;
        return { (1 + alpha * A) / a0, -2 * c / a0, (1 - alpha * A) / a0, -2 * c / a0, (1 - alpha / A) / a0 };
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
    first = true;
    reset();
}

void ChannelDsp::reset()
{
    lo.clear();
    mid.clear();
    hi.clear();
    grDb = 0.0;
}

void ChannelDsp::setSettings (const ChannelSettings& s, bool jump)
{
    target = s;

    if (jump || first)
    {
        current = target;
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
        glide (current.loDb, target.loDb, 0.01f);
        glide (current.midDb, target.midDb, 0.01f);
        glide (current.hiDb, target.hiDb, 0.01f);
        glide (current.midHz, target.midHz, 0.5f);
        glide (current.comp, target.comp, 0.001f);
    }

    const bool wasFlat = eqFlat;
    eqFlat = current.eqIsFlat();
    compOff = current.compIsOff();
    if (eqFlat && ! wasFlat)
        reset();   // filters at 0 dB are exact passthroughs; start clean next time
    if (! eqFlat)
        updateFilters();

    // one knob: threshold 0 to -30 dB, ratio 1:1 to 6:1, makeup for half the reduction at threshold
    threshold = -30.0 * current.comp;
    ratio = 1.0 + 5.0 * current.comp;
    makeupDb = -threshold * (1.0 - 1.0 / ratio) * 0.5;
    makeup = std::pow (10.0, makeupDb / 20.0);
    if (compOff)
        grDb = 0.0;
}

void ChannelDsp::updateFilters()
{
    apply (lo, shelf (false, ChannelSettings::loHz, current.loDb, rate));
    apply (hi, shelf (true, std::min ((double) ChannelSettings::hiHz, rate * 0.45), current.hiDb, rate));
    apply (mid, peak (juce::jlimit ((double) ChannelSettings::minMidHz, (double) ChannelSettings::maxMidHz, (double) current.midHz),
                      current.midDb, 0.9, rate));
}

void ChannelDsp::process (float& left, float& right) noexcept
{
    if (! eqFlat)
    {
        left = hi.run (mid.run (lo.run (left, 0), 0), 0);
        right = hi.run (mid.run (lo.run (right, 1), 1), 1);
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

    const auto gain = (float) (std::pow (10.0, grDb / 20.0) * makeup);
    left *= gain;
    right *= gain;
}
