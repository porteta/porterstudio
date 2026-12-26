#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "TapeEngine.h"
#include "TapeRack.h"
#include "ArchiveCabinet.h"
#include "MasterRenderer.h"
#include "TapeOverview.h"
#include "TapeEditing.h"
#include <cmath>

// Seven-segment LED digits, like a tape counter's. Draws digits, '-', ':' and '.', centred in
// `area` at the given digit height, with the unlit segments faintly visible behind.
void drawSegmentText (juce::Graphics&, const juce::String& text, juce::Rectangle<float> area, float digitHeight,
                      juce::Colour lit, juce::Colour unlit);

// The tape counter: a label drawn as seven-segment digits on the display.
class SegmentCounter : public juce::Label
{
public:
    void paint (juce::Graphics&) override;
};

class LevelMeter : public juce::Component
{
public:
    void setLevels (float left, float right, bool stereo);
    void setColours (juce::Colour lit, juce::Colour dim);
    void paint (juce::Graphics&) override;

private:
    float levels[2] {};
    bool isStereo = false;
    juce::Colour litColour { 0xffff3b2f }, dimColour { 0xff3d0d0a };   // red display by default
};

// A moving-coil VU meter for the walnut look: needle deflection follows the average (RMS) level
// with VU ballistics (about 300 ms to settle, a touch of overshoot). 0 VU = -18 dBFS RMS.
// A red peak light in the corner flashes at -3 dBFS peak.
class VuMeter : public juce::Component
{
public:
    void setCaption (const juce::String& c) { caption = c; repaint(); }
    void push (float rms, float peak);   // call at the UI rate
    void paint (juce::Graphics&) override;

    static constexpr float referenceDbfs = -18.0f;

private:
    juce::String caption;
    float deflection = 0.0f, velocity = 0.0f;   // 0..1 across the scale (-20..+3 VU), proportional to voltage
    double lastMs = 0.0, peakUntilMs = 0.0;
    bool peakLit = false;
};

// Tick marks under the pitch slider (which is in semitones) at every semitone, labelled at the
// musical landmarks. Click near one to jump to it exactly.
class PitchMarkers : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit PitchMarkers (juce::Slider& s) : slider (s) {}

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;


private:
    juce::Array<int> visibleSteps() const;
    float xForStep (int st) const;

    juce::Slider& slider;
};

// A channel knob whose tooltip is worked out when it's shown (so it can give the current value
// and, for COMP, what it's doing right now), and which can offer a menu on right-click.
class ChannelKnob : public juce::Slider
{
public:
    ChannelKnob() : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox) {}
    std::function<juce::String()> describe;
    std::function<void()> onMenu;

    juce::String getTooltip() override { return describe ? describe() : juce::Slider::getTooltip(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() && onMenu)
            onMenu();
        else
            juce::Slider::mouseDown (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu() || ! onMenu) juce::Slider::mouseDrag (e); }
    void mouseUp (const juce::MouseEvent& e) override   { if (! e.mods.isPopupMenu() || ! onMenu) juce::Slider::mouseUp (e); }
};

// Audio Settings' "Input corrections": a row per enabled input of the interface, each with an
// extra delay and a polarity flip, for gear between a source and the interface (a digital pedal
// on a submixer, say). Any track recording from a corrected input gets the correction.
class InputCorrections : public juce::Component, private juce::ChangeListener
{
public:
    InputCorrections (juce::AudioDeviceManager&, TapeEngine&, std::function<void()> changed);
    ~InputCorrections() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    struct Row : public juce::Component
    {
        juce::Label name;
        juce::Slider delay { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
        juce::ToggleButton flip { "Flip" };
        void resized() override;
    };

    juce::AudioDeviceManager& deviceManager;
    TapeEngine& engine;
    std::function<void()> changed;
    juce::Label heading, help;
    juce::Viewport viewport;
    juce::Component list;
    juce::OwnedArray<Row> rows;

    void rebuild();
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
};

class ChannelStrip : public juce::Component
{
public:
    ChannelStrip (TapeEngine&, TapeLibrary::UiState&, int index);

    void setInputNames (const juce::StringArray& names);
    void refresh();          // timer-driven: meter + button state
    void syncFromEngine();   // after a tape loads
    void restyle();          // after the panel look changes
    void showName();
    void rebuildInputMenu();
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    TapeEngine& engine;
    TapeLibrary::UiState& ui;
    const int index;

    juce::Label number, name;
    juce::ComboBox input;
    juce::TextButton format { "MONO" }, arm { "REC" }, mute { "M" }, solo { "S" }, erase { "ERASE" };
    juce::StringArray inputNames;
    ChannelKnob pan;
    juce::Slider fader { juce::Slider::LinearVertical, juce::Slider::NoTextBox };
    LevelMeter meter;
    VuMeter vu;   // walnut look, in place of the meter and the big number

    // playback tone, compressor and low cut above the fader: GAIN EQ / COMP PAN, then LO CUT
    ChannelKnob gain, eq, comp;
    juce::TextButton loCut { "LO CUT" };
    std::vector<std::pair<juce::Slider*, juce::String>> knobLabels;
    juce::Rectangle<float> compMeter;   // the gain-reduction LEDs beside COMP
    float shownReductionDb = 0.0f;      // with meter-like ballistics
    void showPivotMenu();
};

// The click's tempo on a small red display like the counter. Drag up or down or scroll to change
// it (Shift for tenths), double-click to type it.
class TempoDisplay : public juce::Component, public juce::SettableTooltipClient
{
public:
    TempoDisplay();
    std::function<void (double)> onChange;
    void setBpm (double newBpm);
    void setLit (bool shouldBeLit);
    bool isBeingEdited() const { return dragging || editor != nullptr; }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    void change (double newBpm);
    void finishEditing (bool apply);

    double bpm = 120.0, dragStartBpm = 120.0;
    bool lit = false, dragging = false;
    std::unique_ptr<juce::TextEditor> editor;
};

// Output section: master fader, stereo meter with a scale and a clip light.
class MasterStrip : public juce::Component
{
public:
    explicit MasterStrip (TapeEngine&);
    void refresh();
    void restyle();
    void syncFromEngine();
    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;   // click the clip light to reset it

private:
    TapeEngine& engine;
    juce::Label title { {}, "MASTER" };
    juce::Slider fader { juce::Slider::LinearVertical, juce::Slider::NoTextBox };
    LevelMeter meter;
    VuMeter vuLeft, vuRight;   // walnut look
    juce::Rectangle<int> clipArea;
    double clipUntilMs = 0.0;
    bool clipLit = false;
};

// Where loop marks land when placed: on the click's bar lines, on hits found in what's recorded,
// or anywhere. Option places freely whatever the setting.
enum class SnapMode { bars = 1, hits, off };

// A length of tape as text: "2 BARS  5.22 s" when it's a whole number of the click's bars, else "5.22 s".
juce::String tapeLengthText (const TapeEngine&, int64_t samples);

// The LOOP panel's bar: the tape's waveform around the loop, with ticks on the hits (drum hits,
// picked notes) found in it. Drag the IN/OUT handles to resize, drag inside the loop to move it,
// drag outside to draw a new one, click to locate. Handles snap (to bars or hits) unless snapping
// is off or Option is held; Shift = fine adjustment (no snapping). The SNAP label in the top right
// shows where they snap; clicking it steps through hits, bars and off.
class LoopIndicator : public juce::Component, public juce::SettableTooltipClient
{
public:
    LoopIndicator (TapeEngine&, TapeAnalyser&);
    void refresh();
    void setSnapMode (SnapMode m)          { snapMode = m; repaint(); }
    std::function<void (SnapMode)> onSnapChange;   // the SNAP label (top right) was clicked to the next mode
    juce::String getTooltip() override;
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;   // inside the loop: clear it

private:
    enum class Drag { none, in, out, move, create };

    juce::Rectangle<float> barArea() const;
    double xToSample (float x) const;
    float sampleToX (double sample) const;
    Drag hitTest (float x) const;
    juce::Rectangle<float> snapArea() const;   // the SNAP label, top right
    bool clickedSnap = false;
    void updateView();
    void pullFromEngine();
    const std::vector<float>& columnPeaks (int count);   // waveform peak per drawn column

    TapeEngine& engine;
    TapeAnalyser& analyser;
    std::shared_ptr<const TapeOverview> overview;
    uint32_t overviewVersion = 0;
    SnapMode snapMode = SnapMode::bars;
    bool snapped = false;

    std::vector<float> columns;
    double columnsStart = -1.0, columnsEnd = -1.0;
    const TapeOverview* columnsFrom = nullptr;

    double position = 0.0;
    int64_t in = -1, out = -1;
    bool enabled = false, valid = false, recording = false, sos = false;
    int passes = 0;

    double viewStart = 0.0, viewEnd = 1.0;   // tape samples shown across the bar
    Drag drag = Drag::none, hover = Drag::none;
    bool dragMoved = false;
    float dragStartX = 0.0f;
    double dragStartSample = 0.0;
    int64_t dragStartIn = 0, dragStartOut = 0;
};

// Whole-tape overview under the pitch slider: recorded stretch, loop, zero mark and the
// playhead. Click or drag anywhere to move the tape there.
class TapeTimeline : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit TapeTimeline (TapeEngine&);
    void setSnapMode (SnapMode m)          { snapMode = m; }
    void refresh();
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;   // inside the loop: clear it

private:
    juce::Rectangle<float> barArea() const;
    double xToSample (float x) const;
    float sampleToX (double sample) const;

    // a drag on empty tape draws a loop; on a loop edge it moves that edge; on the playhead it scrubs
    enum class Drag { none, in, out, scrub, create };
    Drag hitTest (float x) const;
    Drag drag = Drag::none;
    bool dragMoved = false;
    float dragStartX = 0.0f;
    double dragStartSample = 0.0;
    int64_t dragStartIn = 0, dragStartOut = 0;
    SnapMode snapMode = SnapMode::bars;

    TapeEngine& engine;
    void rescanTrack (int t);
    void markRecording (double from, double to);

    double position = 0.0, recorded = 0.0, zero = 0.0, viewEnd = 1.0;
    int64_t in = -1, out = -1;
    bool loopValid = false, loopOn = false, recording = false;

    // Which half-second stretches of each track hold audio. Rescanned from the tape whenever a
    // track's audio changes outside of recording; while recording, filled in as the tape passes.
    static constexpr int bucketSamples = TapeEngine::tapeRate / 2;
    std::array<std::vector<uint8_t>, TapeEngine::numTracks> hasAudio;
    std::array<uint32_t, TapeEngine::numTracks> scannedGeneration {};
    std::array<int64_t, TapeEngine::numTracks> scannedExtent {};
    bool scannedOnce = false;
};

class TapeEditorWindow;


class MainComponent : public juce::Component,
                      public juce::DragAndDropContainer,
                      private juce::Timer,
                      private juce::ChangeListener
{
public:
    explicit MainComponent (bool startAudio = true);
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void parentHierarchyChanged() override;
    bool keyPressed (const juce::KeyPress&) override;
    void refreshDisplays() { engine.refreshTakes(); analyser.analyseNow(); timerCallback(); }   // for snapshots, where the timer never runs

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void updateInputNames();

    // Interfaces you've chosen, newest first ("output|input"), each with its own setup saved. When
    // one that ranks above the device in use is plugged in, the app switches back to it.
    void watchDevices();
    void switchToPreferredDevice();
    bool deviceAvailable (const juce::String& key) const;
    juce::StringArray deviceHistory() const;
    void putDeviceFirst (const juce::String& key);
    static juce::String deviceKey (const juce::AudioDeviceManager::AudioDeviceSetup&);
    juce::String currentDeviceKey, lastSwitchAttempt;
    bool deviceWatchArmed = false, autoSwitching = false, switchPending = false;
    int wantedInputs = 0;
    void loadInputOverrides();   // for the current interface
    void saveInputOverrides();
    void showSettings();       // panel look, monitoring, the interface and its per-input corrections
    void showShortcuts();      // every keyboard shortcut, from the key at the foot of the rack
    void chooseStemFolder (bool atPitch, TapeEngine::StemTap);
    void showCalibration();
    juce::String latencyKeyPrefix() const;   // "latency <device> @ "
    juce::String latencyKey() const;         // ... plus rate and buffer size
    void loadTrimForDevice();
    void saveTrim (double trimMs, bool measured);
    bool loadingTrim = false;
    void exportStems();
    void setLoopPointHere (bool isIn, bool freely);   // LOOP IN / OUT, snapped to a hit while playing

    // tapes
    void openInitialTape();
    void switchToTape (const juce::File& folder, int attempts = 0);
    void loadTape (const juce::File& folder);
    void saveTape();
    void newTape();
    void renameTape (const juce::File& folder);
    void duplicateTape (const juce::File& folder);
    void deleteTape (const juce::File& folder);
    void archiveTape (const juce::File& folder, int drawer);
    void showCabinet (bool open);
    juce::Rectangle<int> cabinetBounds (bool open) const;
    void dragOperationStarted (const juce::DragAndDropTarget::SourceDetails&) override;
    void dragOperationEnded (const juce::DragAndDropTarget::SourceDetails&) override;
    void refreshRack();
    void syncUiFromEngine();
    void askForName (const juce::String& title, const juce::String& initial,
                     std::function<void (const juce::String&)> onOk, const juce::String& prompt = "Tape name:");

    const bool isMainUi;
    juce::AudioDeviceManager deviceManager;
    TapeEngine engine;
    std::unique_ptr<juce::PropertiesFile> settingsFile;
    TapeLibrary library;
    TapeLibrary::UiState uiState;
    TapeRack rack;
    ArchiveCabinet cabinet;
    bool cabinetOpen = false, cabinetAutoOpened = false;
    int autosaveTicks = 0;

    // master.wav: re-rendered in the background once the mix has been left alone
    MasterRenderer masterRenderer { engine };
    juce::String masterSeenFp, masterDoneFp, masterStartedFp;
    double masterChangedAt = 0.0, masterStartedAt = 0.0;
    int masterTicks = 0;
    void updateMaster();

    juce::OwnedArray<ChannelStrip> strips;
    MasterStrip master { engine };
    TapeAnalyser analyser { engine };
    LoopIndicator loopIndicator { engine, analyser };
    TapeTimeline timeline { engine };
    TapeEditing editing { engine };                  // lives here so memory survives closing the editor
    std::unique_ptr<TapeEditorWindow> editorWindow;
    void showTapeEditor();
    juce::Rectangle<int> transportPanel, loopPanel, topBand, bottomBand;
    juce::Image panelSurface;   // the panel's finish (brushed, matte, wood cheek...), drawn once per size and look
    void drawPanelSurface();

    SegmentCounter counter;
    juce::Label status, pitchLabel { {}, "PITCH" }, tapeLabel { {}, "TAPE" }, latencyLabel, calibrationState;
    juce::TextButton calibrateButton { "Calibrate..." };   // top bar: shown only while this interface isn't calibrated
    juce::Label calibrateNote;
    // latencyLabel, latencyTrim and calibrationState live in the Settings dialog while it's open
    juce::Slider pitch { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    PitchMarkers pitchMarkers { pitch };
    juce::Slider latencyTrim { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };

    juce::TextButton rew { "<< REW" }, ff { "FF >>" }, stopButton { "STOP" }, playButton { "PLAY" },
                     recButton { "REC" }, rtz { "RTZ" }, zero { "ZERO" },
                     settings { "Settings..." }, exportButton { "Export Stems..." }, keysButton,
                     loopInButton { "LOOP IN" }, loopOutButton { "LOOP OUT" }, loopButton { "LOOP" }, sosButton { "S-O-S" };
    bool flipPending = false;   // REVERSE pressed while the tape was moving: flip once it stops
    void requestFlip();
    juce::Slider keepKnob { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::Label keepLabel { {}, "KEEP" };
    void applyLook();
    void stepLook (int delta);        // Cmd-[ / Cmd-]
    void setLookByOrder (int index);  // Cmd-1..9
    SnapMode snap = SnapMode::hits;   // shown and changed in the LOOP window; saved as "loopSnap"
    SnapMode snapMode() const   { return snap; }
    void setSnap (SnapMode);

    // click / metronome (top right)
    TempoDisplay tempo;
    juce::TextButton clickButton { "CLICK" }, tapButton { "TAP" };
    juce::ComboBox grooveBox;
    juce::Slider clickLevel { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::Label clickLevelLabel { {}, "LEVEL" };
    juce::Array<double> taps;   // ms timestamps of recent TAP presses
    void tapTempo();
    void setTempo (double bpm);

    std::unique_ptr<juce::FileChooser> chooser;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
