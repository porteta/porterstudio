#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "TapeEngine.h"
#include <cmath>

class LevelMeter : public juce::Component
{
public:
    void setLevels (float left, float right, bool stereo);
    void paint (juce::Graphics&) override;

private:
    float levels[2] {};
    bool isStereo = false;
};

// Tick marks under the pitch slider at semitone steps. Click one to jump to it exactly.
// With a tape key set, the ticks are labelled with the resulting key instead of "+1 st".
class PitchMarkers : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit PitchMarkers (juce::Slider& s) : slider (s) {}

    void setTapeKey (int keyIndex)   { tapeKey = keyIndex; repaint(); }   // -1 = none
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

    static double percentForSemitones (double st)  { return (std::pow (2.0, st / 12.0) - 1.0) * 100.0; }
    static double semitonesForPercent (double pct) { return 12.0 * std::log2 (1.0 + pct / 100.0); }

private:
    juce::Array<int> visibleSteps() const;
    float xForStep (int st) const;

    juce::Slider& slider;
    int tapeKey = -1;
};

class ChannelStrip : public juce::Component
{
public:
    ChannelStrip (TapeEngine&, int index);

    void setInputNames (const juce::StringArray& names);
    void refresh();   // timer-driven: meter + button state
    void rebuildInputMenu();
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    TapeEngine& engine;
    const int index;

    juce::Label number;
    juce::ComboBox input;
    juce::TextButton format { "MONO" }, arm { "REC" }, mute { "M" }, erase { "Erase" };
    juce::StringArray inputNames;
    juce::Slider pan { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::Slider fader { juce::Slider::LinearVertical, juce::Slider::NoTextBox };
    LevelMeter meter;
};

class MainComponent : public juce::Component,
                      private juce::Timer,
                      private juce::ChangeListener
{
public:
    explicit MainComponent (bool startAudio = true);
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void updateInputNames();
    void showAudioSettings();
    void exportStems();

    juce::AudioDeviceManager deviceManager;
    TapeEngine engine;

    juce::OwnedArray<ChannelStrip> strips;

    juce::Label counter, status, pitchLabel { {}, "PITCH" }, latencyLabel, keyLabel { {}, "Tape key" };
    juce::Slider pitch { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    PitchMarkers pitchMarkers { pitch };
    juce::ComboBox tapeKey;
    juce::Slider latencyTrim { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };

    juce::TextButton rew { "<< REW" }, ff { "FF >>" }, stopButton { "STOP" }, playButton { "PLAY" },
                     recButton { "REC" }, rtz { "RTZ" }, zero { "ZERO" },
                     settings { "Audio Settings" }, exportButton { "Export Stems" },
                     loopInButton { "LOOP IN" }, loopOutButton { "LOOP OUT" }, loopButton { "LOOP" }, sosButton { "S-O-S" };
    juce::Slider keepKnob { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::Label keepLabel { {}, "KEEP" }, loopInfo;
    juce::ToggleButton exportVarispeed { "Export at current pitch" };

    std::unique_ptr<juce::FileChooser> chooser;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
