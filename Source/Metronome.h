#pragma once

#include <juce_core/juce_core.h>
#include <atomic>
#include <cstdint>

// A click or a simple drum groove locked to the tape: bar 1 starts at the head of the tape and
// every beat falls at the same tape position on every pass, like a click track recorded on tape.
// It follows varispeed the same way the tape does. Sounds are synthesised, so there are no
// samples to ship.
class Metronome
{
public:
    enum Groove { click44, click34, rock, fourOnTheFloor, hipHop, shuffle, halfTime, numGrooves };
    static juce::String grooveName (int groove);

    static constexpr double minBpm = 40.0, maxBpm = 240.0;

    // Settings (any thread)
    std::atomic<bool> enabled { false };
    std::atomic<double> bpm { 120.0 };
    std::atomic<int> groove { click44 };
    std::atomic<float> level { 0.5f };

    // Audio thread
    void prepare (double deviceRate);
    // One output sample. `tapePos` is the tape position being heard (tape samples at tapeRate);
    // `rolling` is true while the tape plays forward at about normal speed.
    float next (double tapePos, double tapeRate, bool rolling);

    // Tape samples per grid step for a tempo and groove: 16ths, or triplet 8ths for the shuffle.
    static double stepLength (double bpm, int groove, double tapeRate);
    static int stepsPerBeat (int groove)  { return groove == shuffle ? 3 : 4; }
    static int stepsPerBar (int groove)   { return groove == click34 ? 12 : stepsPerBeat (groove) * 4; }

    enum Voice { kick, snare, closedHat, openHat, accentClick, click, numVoices };
    // Which voices play on a step of a bar, as a bitmask of (1 << Voice).
    static int voicesAt (int groove, int step);

private:
    void trigger (int voices);
    float noise() noexcept;

    double rate = 48000.0;
    int64_t lastStep = INT64_MIN;
    int lastGroove = -1;

    struct VoiceState
    {
        bool active = false;
        double t = 0.0;      // seconds since the hit
        double phase = 0.0;
    };
    VoiceState voices[numVoices];
    float hatPrev = 0.0f, snarePrev = 0.0f;
    uint32_t seed = 22222;
};
