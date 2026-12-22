#pragma once

#include <juce_core/juce_core.h>

// A channel's playback processing: a three-band EQ (LO shelf at 100 Hz, sweepable MID peak,
// HI shelf at 10 kHz, voiced like a classic cassette 4-track) into a one-knob compressor.
// Neutral settings are bypassed, so a channel with nothing dialled in is bit-for-bit untouched.
struct ChannelSettings
{
    static constexpr float shelfRangeDb = 10.0f, midRangeDb = 12.0f;
    static constexpr float minMidHz = 250.0f, maxMidHz = 5000.0f;
    static constexpr float loHz = 100.0f, hiHz = 10000.0f;

    float loDb = 0.0f, midDb = 0.0f, midHz = 1000.0f, hiDb = 0.0f;
    float comp = 0.0f;   // 0..1: how hard the compressor works

    bool eqIsFlat() const   { return loDb == 0.0f && midDb == 0.0f && hiDb == 0.0f; }   // NOLINT: exact on purpose
    bool compIsOff() const  { return comp <= 0.0f; }
};

class ChannelDsp
{
public:
    void prepare (double sampleRate);
    void reset();

    // Once per block. Changes glide over ~30 ms so knob moves don't click; `jump` sets them at
    // once (for offline rendering).
    void setSettings (const ChannelSettings&, bool jump = false);

    // One sample, in place. Mono channels pass the same value in both.
    void process (float& left, float& right) noexcept;

    float getGainReductionDb() const  { return -grDb; }   // >= 0
    bool isBypassed() const           { return eqFlat && compOff; }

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

    void updateFilters();

    double rate = 48000.0;
    ChannelSettings target, current;
    bool eqFlat = true, compOff = true, first = true;
    Biquad lo, mid, hi;

    // compressor
    double grDb = 0.0;                    // current gain change, <= 0
    double threshold = 0.0, ratio = 1.0, makeupDb = 0.0, makeup = 1.0;
    double attackCoef = 0.0, releaseCoef = 0.0;
};
