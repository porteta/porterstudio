#pragma once

#include <cmath>

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <array>
#include <atomic>

// The "tape": eight tracks (each mono or stereo) at a fixed tape sample rate,
// independent of the audio device's rate. A fractional playhead moves across it
// at `speed`, which is what gives varispeed, audible shuttle, and motor
// spin-up/spin-down.
#include "LatencyCalibrator.h"
#include "Metronome.h"
#include "ChannelDsp.h"

class TapeEngine : public juce::AudioIODeviceCallback
{
public:
    static constexpr int numTracks = 8;
    static constexpr double tapeRate = 48000.0;
    static constexpr double tapeSeconds = 15.0 * 60.0;
    static constexpr double shuttleSpeed = 12.0;
    // Varispeed range: an octave either way, so tape speed from half (-50%) to double (+100%).
    static constexpr double minVarispeed = -0.5, maxVarispeed = 1.0;
    static double varispeedForSemitones (double st)  { return std::pow (2.0, st / 12.0) - 1.0; }
    static double semitonesForVarispeed (double vs)  { return 12.0 * std::log2 (1.0 + vs); }

    enum class Mode { stopped, playing, fastForward, rewind };

    struct Track
    {
        std::atomic<bool> armed { false }, muted { false }, soloed { false }, stereo { false };
        // Index into the device's active inputs. Stereo tracks use this channel and the next one.
        std::atomic<int> inputChannel { 0 };
        std::atomic<float> level { 0.8f }, pan { 0.0f };   // pan acts as balance on stereo tracks
        // playback gain, tone, low cut and compressor (see ChannelDsp): dB, -1..1, 0..1, on/off
        std::atomic<float> gainDb { 0.0f }, tone { 0.0f }, comp { 0.0f };
        std::atomic<int> tonePivot { 1 };                   // EQ pivot: 0 low, 1 mid, 2 high
        std::atomic<bool> loCut { false };
        // the compressor's measurement of this track (see CompProfile), from the tape analyser
        std::atomic<float> compRefDb { -18.0f };
        std::array<std::atomic<float>, CompProfile::steps> compMakeupDb {};
        void setCompProfile (const CompProfile& p)
        {
            for (size_t i = 0; i < compMakeupDb.size(); ++i)
                compMakeupDb[i] = p.makeupDb[i];
            compRefDb = p.refDb;
        }
        std::atomic<float> gainReduction { 0.0f };          // dB, published by the audio thread
        ChannelSettings settings() const
        {
            ChannelSettings s;
            s.gainDb = gainDb.load();
            s.tone = tone.load();
            s.tonePivot = tonePivot.load();
            s.loCut = loCut.load();
            s.comp = comp.load();
            s.compRefDb = compRefDb.load();
            const float x = juce::jlimit (0.0f, 1.0f, s.comp) * (float) (CompProfile::steps - 1);
            const int i = juce::jmin (CompProfile::steps - 2, (int) x);
            const float m0 = compMakeupDb[(size_t) i].load(), m1 = compMakeupDb[(size_t) i + 1].load();
            s.compMakeupDb = m0 + (m1 - m0) * (x - (float) i);
            return s;
        }
        std::atomic<float> peak[2] { 0.0f, 0.0f };
        std::atomic<float> sumSquares[2] { 0.0f, 0.0f };    // same signal as peak, for average (VU) level:
        std::atomic<int> sumCount { 0 };                    // the UI reads and resets both
        std::atomic<int64_t> extent { 0 };                  // last tape sample written, 0 = empty
        std::atomic<uint32_t> audioGeneration { 0 };        // bumps whenever the track's audio changes
        // the stretch recorded since collectRecordedTakes() last took it: first and last sample, -1 = none
        std::atomic<int64_t> recFrom { -1 }, recTo { -1 };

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

    void setVarispeed (double fraction)  { varispeed = juce::jlimit (minVarispeed, maxVarispeed, fraction); }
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

    // Click / drum groove locked to the tape. Plays to the outputs only: never recorded or exported.
    Metronome metronome;
    std::atomic<double> userLatencyMs { 0.0 };

    // Per-input corrections for gear between a source and the interface (a digital pedal on a
    // submixer, say): an extra delay added to the round trip for any track recording from that
    // input, so it lands on time, and a polarity flip. Indexed like Track::inputChannel. A stereo
    // track takes each side's flip from its own input, and the delay that is further from zero.
    static constexpr int maxInputs = 64;
    static constexpr float minInputDelayMs = -50.0f, maxInputDelayMs = 200.0f;
    std::array<std::atomic<float>, maxInputs> inputDelayMs {};
    std::array<std::atomic<bool>, maxInputs> inputFlip {};

    // Pass armed tracks' inputs to the output. Off by default: most interfaces monitor the
    // input directly, and hearing it again through the app doubles it.
    std::atomic<bool> monitorInputs { false };
    std::atomic<float> masterLevel { 0.9f };
    std::atomic<float> outputPeak[2] { 0.0f, 0.0f };   // post-master, read + reset by the UI
    std::atomic<float> outputSumSquares[2] { 0.0f, 0.0f };
    std::atomic<int> outputSumCount { 0 };

    // Loop + sound-on-sound (message thread). Loop points are set at the current tape position.
    static constexpr double minLoopSeconds = 0.05;
    void setLoopInHere();
    void setLoopOutHere();
    void setLoopIn (int64_t sample);    // tape samples; swaps with OUT if it passes it
    void setLoopOut (int64_t sample);
    void setLoopPoints (int64_t newIn, int64_t newOut);   // tape samples; ordered + clamped
    void clearLoop();                                      // no IN or OUT, and LOOP off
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

    // Flip the tape over, like turning a cassette: every track now plays backwards. Record on the
    // flipped tape, flip it back, and what you recorded plays backwards over the rest. The flip
    // mirrors the recorded part of the tape, so the tracks stay in step, and the playhead, loop
    // points, counter zero and click grid are mirrored with it. Only while stopped.
    bool flipTape();

    // ---- Takes (message thread) ----
    // Each track's recorded material as separate takes, like blocks on the OP-1's tape: every
    // recording pass makes one (joined with any take it overlaps or touches). A track whose takes
    // aren't known (a tape from before takes, or a WAV dropped into the folder) gets them found
    // from its silences. They're saved with the tape and mirrored by flipTape.
    struct Take
    {
        int64_t start = 0, end = 0;   // [start, end) in tape samples
        int64_t length() const        { return end - start; }
        bool operator== (const Take&) const = default;
    };
    using TakeList = std::vector<Take>;   // sorted, never overlapping
    std::array<TakeList, numTracks> takes;
    std::array<bool, numTracks> takesKnown {};
    void refreshTakes();   // from the UI timer: turns finished recording into takes, finds unknown ones
    static void addTake (TakeList&, Take);              // joins anything it overlaps or touches
    static void removeRange (TakeList&, int64_t from, int64_t to);   // trims / splits takes
    TakeList findTakes (int t) const;                   // from the track's silences
    int64_t getHighWater() const                        { return highWater.load(); }
    bool isFlipped() const                  { return flipped.load(); }
    double getClickOrigin() const           { return clickOrigin.load(); }
    void setFlipStateDirect (bool isFlipped, double origin) { flipped = isFlipped; clickOrigin = origin; }   // swap only

    // The click's bar grid on the tape (bar 1 at the click origin), in tape samples.
    double barLengthSamples() const;
    double nearestBarLine (double tapeSample) const;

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
    // Where each stem is taken from:
    //  - raw: the track as recorded (no strip, fader or pan)
    //  - preFader: after the strip (GAIN, LO CUT, EQ, COMP), without fader or pan
    //  - postFader: as it sounds in the mix (strip, fader and pan), so the stems add up to the mix
    // Post-fader stems are always stereo; otherwise mono tracks come out as mono files.
    enum class StemTap { raw, preFader, postFader };

    // trackNames (optional) go into the file names, e.g. "... - 2 Vocals.wav".
    juce::Result exportStems (const juce::File& folder, bool applyVarispeed, const juce::StringArray& trackNames = {},
                              StemTap tap = StemTap::postFader);

    // The mix as it sounds right now, frozen: what a master is rendered from. Every audible track
    // with audio (mute and solo as set) through its strip at its fader level and pan, times MASTER,
    // without the click. Take it on the message thread; render it anywhere. The fingerprint
    // changes whenever the mixer, pitch or length would change the master; it doesn't cover the
    // audio itself (see TapeLibrary::audioToken).
    struct MixSnapshot
    {
        struct Track
        {
            int index = 0;
            bool stereo = false;
            float level = 1.0f, gainL = 1.0f, gainR = 1.0f;
            ChannelSettings settings;
        };
        std::vector<Track> tracks;
        float master = 1.0f;
        double speed = 1.0;
        int64_t length = 0;          // output samples
        juce::String fingerprint;
    };
    MixSnapshot snapshotMix (bool applyVarispeed) const;

    // Writes the snapshot as stereo through the writer. Reads the tape without locking (its
    // buffers never move), so a render made while the audio changes is wrong but harmless: the
    // fingerprint tells. Set abort to stop early (the result then fails).
    juce::Result renderMix (const MixSnapshot&, juce::AudioFormatWriter&, const std::atomic<bool>* abort = nullptr) const;

    // AudioIODeviceCallback
    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                           float* const* outputChannelData, int numOutputChannels,
                                           int numSamples, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override { audioRunning = false; }

private:
    float readHermite (const float* data, double position) const noexcept;
    // Mixer gains: constant-power pan for mono tracks, balance for stereo ones.
    static void panGains (float pan, bool stereo, float& gainL, float& gainR) noexcept;
    std::array<ChannelDsp, numTracks> channelDsp;   // audio thread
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
    std::atomic<bool> flipped { false };
    std::atomic<double> clickOrigin { 0.0 };   // tape position of the click's bar 1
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
