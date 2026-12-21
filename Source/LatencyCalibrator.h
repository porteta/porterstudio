#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <atomic>
#include <vector>

// Measures the real round trip from PorterStudio's output back into one of its inputs, through
// whatever loopback the user has set up (a cable, or a mic in front of a speaker).
//
// It plays short bursts of noise, each with a different noise pattern, records the chosen
// input, and finds each burst in the recording by cross-correlation. Noise correlates to a
// single sharp peak, survives the filtering of a speaker/mic, and doesn't care about polarity.
//
// Threading: the message thread starts a run (only while idle) and reads the capture only
// once the audio thread has marked it finished. The audio thread alone moves a run back to
// idle/finished, so the buffers are never touched by both at once.
class LatencyCalibrator
{
public:
    enum class State { idle, levelCheck, measuring, finished };

    struct Result
    {
        bool ok = false;
        double roundTripSamples = 0.0;
        double roundTripMs = 0.0;
        int clicksFound = 0, clicksPlayed = 0;
        double spreadMs = 0.0;          // largest disagreement between the clicks found
        bool inverted = false;          // the loopback flips polarity (harmless)
        float inputPeak = 0.0f;
        juce::String problem;           // why it failed, in words for the user
    };

    static constexpr int numClicks = 8;
    static constexpr double clickSeconds = 0.005, spacingSeconds = 0.3, leadInSeconds = 0.3;
    static constexpr double maxRoundTripSeconds = 0.6;
    static constexpr float clickLevel = 0.35f;   // peak of the noise bursts (about -9 dBFS)

    LatencyCalibrator();

    // Message thread.
    bool startLevelCheck (int inputChannel, double sampleRate);   // repeating clicks, reports input level
    bool startMeasurement (int inputChannel, double sampleRate);  // one run of numClicks
    void stop();                                                  // ends a level check or measurement
    State getState() const        { return state.load(); }
    float takeInputPeak()         { return inputPeak.exchange (0.0f); }
    Result analyse() const;       // after getState() == finished
    double getProgress() const;   // 0..1 through a measurement

    // Audio thread: call at the top of the device callback with cleared outputs. Returns true
    // while it owns the audio (the caller should do nothing else this block).
    bool process (const float* const* in, int numIn, float* const* out, int numOut, int numSamples) noexcept;

    // The burst pattern, shared by playback and analysis.
    static float clickSample (int click, int index, int length) noexcept;
    static Result analyseCapture (const std::vector<float>& capture, int captureLength, double sampleRate);

private:
    bool begin (State mode, int inputChannel, double sampleRate);
    static int clickLength (double rate)  { return juce::jmax (32, (int) (clickSeconds * rate)); }

    std::atomic<State> state { State::idle };
    std::atomic<bool> stopRequested { false };
    std::atomic<float> inputPeak { 0.0f };
    std::atomic<int> captured { 0 };

    // set by the message thread before a run starts, read by the audio thread during it
    int channel = 0, captureLength = 0, clickLen = 0, spacing = 0, leadIn = 0;
    double rate = 48000.0;
    int64_t sampleCounter = 0;

    std::vector<float> capture;   // preallocated for the highest sample rate we support
};
