#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <functional>

// What the compressor needs to know about a track's material, measured from the tape in the
// background (see ChannelDsp::analyse): how loud it typically is, and how much makeup gain keeps
// it sounding equally loud at each COMP setting.
struct CompProfile
{
    static constexpr int steps = 21;                 // COMP 0%, 5%, ... 100%
    float refDb = -18.0f;                            // typical loudness of the raw track (dB, short-term RMS)
    std::array<float, steps> makeupDb {};            // makeup at each step

    float makeupFor (float comp) const;              // interpolated
};

// A channel's playback processing: gain, an optional low cut, a one-knob tilt EQ and a one-knob
// compressor, in that order. Neutral settings are bypassed, so a channel with nothing dialled in
// is bit-for-bit untouched.
struct ChannelSettings
{
    static constexpr float tiltRangeDb = 6.0f;       // the most it lifts or drops each end
    static constexpr std::array<float, 3> tiltPivots { 300.0f, 700.0f, 1500.0f };   // low, mid, high
    static constexpr float loCutHz = 80.0f;
    static constexpr float gainRangeDb = 20.0f;

    float gainDb = 0.0f;   // -20..+20
    float tone = 0.0f;     // -1 (darker) .. +1 (brighter)
    int tonePivot = 1;     // index into tiltPivots
    bool loCut = false;
    float comp = 0.0f;     // 0..1: how much the compressor evens things out
    float compRefDb = -18.0f;     // the track's typical loudness (CompProfile::refDb)
    float compMakeupDb = 0.0f;    // keeps the level steady at this COMP setting

    bool toneIsFlat() const  { return tone == 0.0f; }     // NOLINT: exact on purpose
    bool compIsOff() const   { return comp <= 0.0f; }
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

    float getGainReductionDb() const  { return (float) -grDb; }   // >= 0
    bool isBypassed() const           { return toneFlat && cutMix <= 0.0f && cutTarget <= 0.0f && compOff
                                                   && gain == 1.0f && gainTarget == 1.0f; }   // NOLINT: exact

    // Measures a track for the compressor (background thread). Mono tracks pass right = nullptr.
    static CompProfile analyse (const float* left, const float* right, int64_t length, double rate,
                                const std::function<bool()>& cancelled = {});

    // The compressor's settings for a COMP position, relative to the track's loudness. Shared by
    // the real-time compressor and analyse(), so the makeup it measures is the makeup it needs.
    struct CompLaw
    {
        double thresholdOffsetDb, ratio, kneeDb, attackSeconds;
        static CompLaw at (double comp);
    };
    static constexpr double detectorSeconds = 0.005;   // level detector smoothing
    // Two-stage release, like an optical leveller: a slow part that only builds up while the
    // compression is sustained (charge) and lets go slowly, plus a fast part for everything else.
    static constexpr double fastReleaseSeconds = 0.08, slowChargeSeconds = 1.0, slowReleaseSeconds = 1.5;

    // One step of the gain-reduction smoother (shared by process() and analyse()).
    struct Smoother
    {
        double slow = 0.0, fast = 0.0;   // dB, <= 0; total = slow + fast
        double step (double want, double attack, double fastRelease, double charge, double slowRelease) noexcept
        {
            slow = want + (slow - want) * (want < slow ? charge : slowRelease);
            const double rest = std::min (0.0, want - slow);
            fast = rest + (fast - rest) * (rest < fast ? attack : fastRelease);
            return slow + fast;
        }
    };
    static double gainComputerDb (double levelDb, double thresholdDb, const CompLaw&);   // <= 0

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
    void updateComp();

    double rate = 48000.0;
    ChannelSettings current;
    float gain = 1.0f, gainTarget = 1.0f, gainCoef = 0.0f;   // linear; glides per sample
    float cutMix = 0.0f, cutTarget = 0.0f, cutStep = 0.0f;   // 0 = low cut out, 1 = fully in; fades per sample
    bool toneFlat = true, compOff = true, first = true;
    Biquad tilt, cut;

    // compressor
    double envelope = 0.0;      // smoothed mean square of the input
    double grDb = 0.0;          // current gain change, <= 0
    Smoother smoother;
    double thresholdDb = 0.0, makeup = 1.0;
    CompLaw law {};
    double detectorCoef = 0.0, attackCoef = 0.0, fastReleaseCoef = 0.0, chargeCoef = 0.0, slowReleaseCoef = 0.0;
};
