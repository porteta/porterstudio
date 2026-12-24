#pragma once

#include "TapeEngine.h"

// Tape editing in the spirit of the OP-1's tape: takes are blocks on a track that you can split,
// join, slide or copy somewhere else (over what's there), or delete (leaving blank tape). Splits
// and deletes act on one track or on all eight together. Everything can be undone.
//
// Message thread only, and only while the tape is stopped.
class TapeEditing
{
public:
    static constexpr int fade = 120;   // samples either side of a cut or join: a 5 ms crossfade
    static constexpr int allTracks = -1;

    explicit TapeEditing (TapeEngine& e) : engine (e) {}

    struct Range
    {
        int64_t start = -1, end = -1;   // [start, end)
        bool isValid() const            { return start >= 0 && end > start; }
    };

    // The take under the tape head (or `at`) on a track, -1 if it's in a gap.
    int takeAt (int track, int64_t at) const;
    Range takeRangeAt (int track, int64_t at) const;
    int64_t headPosition() const;

    // Delete: blank the range on one track (or allTracks), with a short fade either side.
    bool remove (Range, int track);
    // Split the take under `at` in two there (on one track or all of them).
    bool split (int track, int64_t at);
    // Join the take under `at` with its nearest neighbour on either side.
    bool join (int track, int64_t at);
    // Slide a take to start at `newStart`, or put a copy there (the original stays). Either way
    // it replaces whatever it lands on.
    bool slide (int track, int takeIndex, int64_t newStart, bool copy = false);
    Range slideLimits (int track, int takeIndex) const;   // where its start can go (on the reel): [start, end]

    bool canUndo() const;
    bool undo();
    juce::String undoName() const       { return undoStack.empty() ? juce::String() : undoStack.back().name; }

private:
    using Channels = std::array<std::vector<float>, 2>;
    struct Chunk
    {
        int track;
        int64_t start;
        Channels samples;
    };
    struct Undo
    {
        juce::String name;
        std::vector<Chunk> chunks;
        std::array<TapeEngine::TakeList, TapeEngine::numTracks> takes;
        std::array<int64_t, TapeEngine::numTracks> extents {};
        double position = 0.0;
    };

    bool ready() const;
    void beginEdit (const juce::String& name);
    void save (int track, int64_t from, int64_t to);   // into the edit being made
    void finishEdit (bool audioChanged);
    std::vector<int> tracksFor (int track) const;
    int channelsOf (int track) const;
    std::vector<float> grab (int track, int c, int64_t from, int64_t to) const;
    void put (int track, int c, int64_t from, const std::vector<float>&);
    void markChanged (int track, int64_t lastWritten);
    uint64_t generationSum() const;

    TapeEngine& engine;
    std::vector<Undo> undoStack;
    Undo pending;
    uint64_t editGeneration = 0;
};
