#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include "TapeEngine.h"

// A shelf of tapes on disk. Each tape is a folder:
//   tape.json          name, dates, mixer/transport settings
//   track1.wav ...     one file per track that has audio (32-bit float, mono or stereo)
// The folder name never changes; the tape's name lives in tape.json.
class TapeLibrary
{
public:
    struct TapeInfo
    {
        juce::File folder;
        juce::String name;
        juce::Time created, modified;
        double lengthSeconds = 0.0;
        bool flipped = false;   // turned over (see TapeEngine::flipTape)
    };

    // Settings that belong to a tape but live in the UI rather than the engine.
    struct UiState
    {
        std::array<juce::String, TapeEngine::numTracks> trackNames;   // empty = "Track N"
    };

    explicit TapeLibrary (juce::File rootFolder = defaultRoot());

    static juce::File defaultRoot();
    const juce::File& getRoot() const { return root; }

    juce::Array<TapeInfo> listTapes() const;          // newest first
    static TapeInfo readInfo (const juce::File& folder);

    juce::File createTape (const juce::String& name);
    juce::Result renameTape (const juce::File& folder, const juce::String& newName);
    juce::File duplicateTape (const juce::File& folder);
    juce::Result deleteTape (const juce::File& folder);   // moves to the Trash

    // The setup new tapes start from: a tape's tracks (names, mono/stereo, inputs, mixer), click,
    // S-O-S and KEEP, without its audio or anything tied to a recording (pitch, loop, counter
    // zero, position, reverse). Without one, new tapes start from the built-in defaults.
    juce::Result setNewTapeDefault (const juce::File& tapeFolder, TapeEngine&, const UiState&);
    void clearNewTapeDefault()           { newTapeDefaultFile().deleteFile(); }
    bool hasNewTapeDefault() const       { return newTapeDefaultFile().existsAsFile(); }

    // The tape currently in the machine. save() only rewrites what changed since the
    // last load/save: track audio by generation, settings by content.
    juce::Result load (TapeEngine&, const juce::File& folder, UiState&);
    juce::Result save (TapeEngine&, const UiState&);
    bool needsSave (TapeEngine&, const UiState&) const;
    const juce::File& getLoadedTape() const { return loaded; }

private:
    juce::var buildSettings (TapeEngine&, const UiState&) const;
    static juce::var readJson (const juce::File& folder);
    static juce::File trackFile (const juce::File& folder, int track);
    juce::File newTapeDefaultFile() const { return root.getChildFile ("New Tape Default.json"); }

    juce::File root, loaded;
    std::array<uint32_t, TapeEngine::numTracks> savedGenerations {};
    juce::String savedSettingsJson;
    juce::var loadedJson;   // created date etc. carried across saves
    juce::AudioFormatManager formats;
};
