#pragma once

#include <juce_core/juce_core.h>

// A channel's playback processing: gain, an optional low cut, a one-knob tilt EQ and a one-knob
// compressor, in that order. Neutral settings are bypassed, so a channel with nothing dialled in is bit-for-bit
// untouched.
struct ChannelSettings
{
    static constexpr float tiltHz = 700.0f, tiltRangeDb = 6.0f;   // tilt pivot, and the most it lifts or drops each end
    static constexpr float loCutHz = 80.0f;
    static constexpr float gainRangeDb = 20.0f;

    float gainDb = 0.0f;   // -20..+20
    float tone = 0.0f;     // -1 (darker) .. +1 (brighter)
    bool loCut = false;
    float comp = 0.0f;     // 0..1: how hard the compressor works

    bool toneIsFlat() const { return tone == 0.0f; }   // NOLINT: exact on purpose
    bool compIsOff() const  { return comp <= 0.0f; }
    bool gainIsUnity() const { return gainDb == 0.0f; }   // NOLINT: exact on purpose
};

class ChannelDsp
{
public:
    void prepare (double sampleRate);
    void reset();

    // Once per block. Changes glide over ~30 ms so knob moves and the low cut don't click; `jump`
    // sets them at once (for offline rendering).
    void setSettings (const ChannelSettings&, bool jump = false);

    // One sample, in place. Mono channels pass the same value in both.
    void process (float& left, float& right) noexcept;

    float getGainReductionDb() const  { return -grDb; }   // >= 0
    bool isBypassed() const           { return toneFlat && cutMix <= 0.0f && cutTarget <= 0.0f && compOff
                                                   && gain == 1.0f && gainTarget == 1.0f; }   // NOLINT: exact

private:
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        double s1[2] {}, s2[2] {};
        float run (float x, int ch) noexcept
        {
            const double y = b0 * x + s1[ch];
            s1[ch] = b1 * x - a1 * y + s2[ch];
            s2[ch] = b2 * x - a2 * y;
            return (float) y;
        }
        void clear() { s1[0] = s1[1] = s2[0] = s2[1] = 0.0; }
    };

    void updateTilt();

    double rate = 48000.0;
    ChannelSettings current;
    float gain = 1.0f, gainTarget = 1.0f, gainCoef = 0.0f;   // linear; glides per sample
    float cutMix = 0.0f, cutTarget = 0.0f, cutStep = 0.0f;   // 0 = low cut out, 1 = fully in; fades per sample
    bool toneFlat = true, compOff = true, first = true;
    Biquad lowShelf, highShelf, cut;

    // compressor
    double grDb = 0.0;                    // current gain change, <= 0
    double threshold = 0.0, ratio = 1.0, makeup = 1.0;
    double attackCoef = 0.0, releaseCoef = 0.0;
};
