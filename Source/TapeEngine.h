#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <array>
#include <atomic>

// The "tape": eight tracks (each mono or stereo) at a fixed tape sample rate,
// independent of the audio device's rate. A fractional playhead moves across it
// at `speed`, which is what gives varispeed, audible shuttle, and motor
// spin-up/spin-down.
#include "LatencyCalibrator.h"

class TapeEngine : public juce::AudioIODeviceCallback
{
public:
    static constexpr int numTracks = 8;
    static constexpr double tapeRate = 48000.0;
    static constexpr double tapeSeconds = 15.0 * 60.0;
    static constexpr double shuttleSpeed = 12.0;
    static constexpr double maxVarispeed = 0.125;         // +/-12.5%: just enough for a whole tone up (+12.25%)

    enum class Mode { stopped, playing, fastForward, rewind };

    struct Track
    {
        std::atomic<bool> armed { false }, muted { false }, stereo { false };
        // Index into the device's active inputs. Stereo tracks use this channel and the next one.
        std::atomic<int> inputChannel { 0 };
        std::atomic<float> level { 0.8f }, pan { 0.0f };   // pan acts as balance on stereo tracks
        std::atomic<float> peak[2] { 0.0f, 0.0f };
        std::atomic<int64_t> extent { 0 };                  // last tape sample written, 0 = empty
        std::atomic<uint32_t> audioGeneration { 0 };        // bumps whenever the track's audio changes

        // audio thread only
        float recGain = 0.0f, prevIn[2] { 0.0f, 0.0f };
    };

    TapeEngine();
    ~TapeEngine() override;

    // Transport (message thread)
    void play();
    void stop();
    void fastForward();
    void rewind();
    void toggleRecord();
    void returnToZero();
    void setZeroHere();

    Mode getMode() const                 { return mode.load(); }
    bool isRecordEngaged() const         { return recordEngaged.load(); }
    double getAbsoluteSeconds() const    { return publishedPos.load() / tapeRate; }
    double getCounterSeconds() const     { return (publishedPos.load() - zeroPos.load()) / tapeRate; }
    double getRecordedSeconds() const    { return (double) highWater.load() / tapeRate; }

    void setVarispeed (double fraction)  { varispeed = juce::jlimit (-maxVarispeed, maxVarispeed, fraction); }
    double getVarispeed() const          { return varispeed.load(); }

    Track& track (int i)                 { return tracks[(size_t) i]; }
    bool trackHasAudio (int i) const     { return tracks[(size_t) i].extent.load() > 0; }

    // A track's format can only change while it's empty, so a mono take never
    // turns into a half-silent stereo one.
    bool setTrackStereo (int index, bool shouldBeStereo);

    double getReportedLatencyMs() const  { return 1000.0 * deviceLatencySamples.load() / deviceRate.load(); }
    double getDeviceRate() const         { return deviceRate.load(); }

    // Measures the real round trip through a loopback; owns the audio while it runs.
    LatencyCalibrator calibrator;
    std::atomic<double> userLatencyMs { 0.0 };

    // Pass armed tracks' inputs to the output. Off by default: most interfaces monitor the
    // input directly, and hearing it again through the app doubles it.
    std::atomic<bool> monitorInputs { false };
    std::atomic<float> masterLevel { 0.9f };
    std::atomic<float> outputPeak[2] { 0.0f, 0.0f };   // post-master, read + reset by the UI

    // Loop + sound-on-sound (message thread). Loop points are set at the current tape position.
    static constexpr double minLoopSeconds = 0.05;
    void setLoopInHere();
    void setLoopOutHere();
    void setLoopIn (int64_t sample);    // tape samples; swaps with OUT if it passes it
    void setLoopOut (int64_t sample);
    void setLoopPoints (int64_t newIn, int64_t newOut);   // tape samples; ordered + clamped
    void setLoopEnabled (bool shouldLoop)   { loopEnabled = shouldLoop; }
    void locateTo (double tapeSample);                     // move the playhead (ignored while recording)
    bool isLoopEnabled() const              { return loopEnabled.load(); }
    bool hasValidLoop() const;
    double getLoopInCounterSeconds() const  { return ((double) loopIn.load()  - zeroPos.load()) / tapeRate; }
    double getLoopOutCounterSeconds() const { return ((double) loopOut.load() - zeroPos.load()) / tapeRate; }
    bool hasLoopIn() const                  { return loopIn.load() >= 0; }
    bool hasLoopOut() const                 { return loopOut.load() >= 0; }
    int getLoopPasses() const               { return loopPasses.load(); }

    // Sound-on-sound: recording adds to what's on tape instead of replacing it. `overdubKeep`
    // is how much of the existing tape survives each pass (1 = everything, like stacking layers).
    std::atomic<bool> soundOnSound { false };
    std::atomic<float> overdubKeep { 1.0f };

    bool eraseTrack (int index);   // only while stopped

    // ---- Tape swapping / persistence (message thread) ----
    // beginSwap() silences the engine and waits for the audio thread to let go of the tape;
    // everything between beginSwap() and endSwap() may touch the buffers and transport directly.
    void beginSwap();
    void endSwap()                                  { swapping = false; }
    void clearAllAudio();                           // swap only
    float* trackData (int t, int channel)           { return tape[(size_t) t][(size_t) channel]; }
    int64_t getTapeLength() const                   { return tapeLength; }
    void setTrackExtent (int t, int64_t lastSample);
    void setStereoDirect (int t, bool stereo)       { tracks[(size_t) t].stereo = stereo; }
    void setTransportDirect (double position, double zero, int64_t in, int64_t out); // swap only
    void resetMixer();
    double getPositionSamples() const               { return publishedPos.load(); }
    double getZeroSamples() const                   { return zeroPos.load(); }
    int64_t getLoopInSample() const                 { return loopIn.load(); }
    int64_t getLoopOutSample() const                { return loopOut.load(); }
    bool isFullyStopped() const { return mode == Mode::stopped && publishedSpeed.load() == 0.0; }
    // trackNames (optional) go into the file names, e.g. "... - 2 Vocals.wav"
    juce::Result exportStems (const juce::File& folder, bool applyVarispeed, const juce::StringArray& trackNames = {});

    // AudioIODeviceCallback
    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                           float* const* outputChannelData, int numOutputChannels,
                                           int numSamples, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override { audioRunning = false; }

private:
    float readHermite (const float* data, double position) const noexcept;
    void locateToLoopInIfOutside();
    std::array<Track, numTracks> tracks;
    std::array<std::array<float*, 2>, numTracks> tape {};   // [track][channel]
    int64_t tapeLength = 0;

    std::atomic<Mode> mode { Mode::stopped };
    std::atomic<bool> recordEngaged { false }, rtzActive { false };
    std::atomic<double> varispeed { 0.0 }, zeroPos { 0.0 }, publishedPos { 0.0 }, publishedSpeed { 0.0 };
    std::atomic<int64_t> highWater { 0 };
    std::atomic<double> deviceLatencySamples { 0.0 }, deviceRate { 48000.0 };

    std::atomic<int64_t> loopIn { -1 }, loopOut { -1 };
    std::atomic<bool> loopEnabled { false };
    std::atomic<int> loopPasses { 0 };
    std::atomic<double> locateRequest { -1.0 };
    std::atomic<bool> loopEdited { false };
    std::atomic<bool> swapping { false }, audioRunning { false };
    std::atomic<uint32_t> callbackCount { 0 };

    // audio thread only
    double pos = 0.0, curSpeed = 0.0;

    // Where the tape was, and how far it moved, for each recent device sample. Input arriving now
    // was played by the musician one round trip ago, so it's written at the position from then.
    static constexpr int historySize = 1 << 18;   // > 1.3 s even at 192 kHz
    std::vector<double> posHistory, incHistory;
    int historyIndex = 0;
    float tapeOut = 0.0f;   // playback gain following the motor: 0 when the tape isn't moving
    double xfadePos = 0.0;            // old read position, faded out after a loop jump
    int xfadeLeft = 0, xfadeLen = 1;
    bool writeHeadSynced = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TapeEngine)
};
