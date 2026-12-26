#pragma once

#include <juce_core/juce_core.h>
#include "TapeEngine.h"

// Renders the loaded tape's master mix (master.wav in the tape's folder) on a low-priority
// background thread, so the tape always carries a mix of itself as it sounds. MainComponent
// decides when (the tape stopped, the mix left alone for a few seconds, the mix changed since
// the last master); this just renders one snapshot, and can be told to stop at any point.
// The file is written through a temporary, so master.wav is always a whole render.
class MasterRenderer : private juce::Thread
{
public:
    explicit MasterRenderer (const TapeEngine& e) : juce::Thread ("PorterStudio master"), engine (e) {}
    ~MasterRenderer() override { cancelAndWait(); }

    // message thread only
    void start (const juce::File& tapeFolder, TapeEngine::MixSnapshot mix, const juce::String& fingerprint);
    void cancel()                     { abort = true; signalThreadShouldExit(); }
    void cancelAndWait()              { cancel(); stopThread (10000); }
    bool isRendering() const          { return isThreadRunning(); }
    const juce::String& renderingFingerprint() const { return fingerprint; }
    const juce::File& renderingFolder() const        { return folder; }

private:
    void run() override;

    const TapeEngine& engine;
    juce::File folder;
    TapeEngine::MixSnapshot mix;
    juce::String fingerprint;
    std::atomic<bool> abort { false };
};
