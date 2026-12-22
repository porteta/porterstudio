#pragma once

#include "TapeEngine.h"
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

// What's on the tape, for placing loop points: a peak envelope of all tracks mixed together and
// the hits (drum hits, picked or strummed notes) found in it.
struct TapeOverview
{
    static constexpr int hop = 128;   // envelope resolution: 2.7 ms at 48 kHz

    struct Hit
    {
        int64_t sample;    // a loop point 4 ms ahead of the attack (tape samples)
        float strength;    // how sharply the level rose, in dB
    };

    std::vector<float> peaks;   // peak |mix| per hop
    float loudest = 0.0f;       // the largest of them
    std::vector<Hit> hits;      // in tape order

    // Peak |mix| between two tape samples.
    float peakBetween (double from, double to) const;

    // The hit closest to `target` that lies within [from, to], or nullptr.
    const Hit* nearestHit (double target, double from, double to) const;

    // One track's audio: mono tracks have no right channel.
    struct Source
    {
        const float* left = nullptr;
        const float* right = nullptr;
        int64_t length = 0;
    };

    // Analyses the sources. Returns nullptr if `cancelled` says to stop part way.
    static std::shared_ptr<TapeOverview> build (const std::vector<Source>& sources, double rate,
                                                const std::function<bool()>& cancelled = {});
};

// Keeps a TapeOverview of the engine's tape up to date, analysing on a background thread
// whenever a track's audio changes (but not while recording: the old overview stays until the
// take is done).
class TapeAnalyser : private juce::Thread
{
public:
    explicit TapeAnalyser (TapeEngine&);
    ~TapeAnalyser() override;

    void update();        // message thread, from the UI timer
    void analyseNow();    // message thread, blocking: for snapshots
    std::shared_ptr<const TapeOverview> get() const;
    uint32_t getVersion() const { return version.load(); }   // bumps with each new overview

private:
    void run() override;
    std::vector<TapeOverview::Source> sources() const;
    void publish (std::shared_ptr<const TapeOverview>);
    // Measures tracks whose audio changed for their compressors (see ChannelDsp::analyse).
    // Returns false if cancelled part way.
    bool measureForCompressors (const std::function<bool()>& cancelled = {});
    std::array<uint32_t, TapeEngine::numTracks> measuredGeneration {};
    std::array<int64_t, TapeEngine::numTracks> measuredExtent {};

    TapeEngine& engine;
    struct Signature
    {
        std::array<uint32_t, TapeEngine::numTracks> generation {};
        std::array<int64_t, TapeEngine::numTracks> extent {};
        std::array<bool, TapeEngine::numTracks> stereo {};
        bool operator== (const Signature&) const = default;
    };
    Signature signature() const;
    Signature requested;
    bool requestedOnce = false;

    std::atomic<bool> pending { false };
    std::atomic<uint32_t> version { 0 };
    mutable std::mutex lock;
    std::shared_ptr<const TapeOverview> current;
};
