#pragma once

#include "MainComponent.h"
#include "TapeEditing.h"

class TapeEditor;

// The tracks as lanes of takes, OP-1 style: the tape head stays in the middle and the tape moves
// under it. Drag the tape (or scroll) to move it; click a spot to bring it to the head; click a
// lane to select its track; drag a take on the selected track to slide it, Cmd-drag to copy it
// (tape stopped).
class TakeLanes : public juce::Component, public juce::SettableTooltipClient
{
public:
    TakeLanes (TapeEngine&, TapeEditing&, TapeEditor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void zoomBy (double factor);
    void refresh();

    static constexpr int gutter = 78, ruler = 20;

private:
    juce::Rectangle<float> laneRect (int t) const;
    int laneAt (float y) const;
    float headX() const;
    double samplesPerPixel() const;
    double viewStart() const;
    float sampleToX (double s) const    { return headX() + (float) ((s - position) / samplesPerPixel()); }
    double xToSample (float x) const    { return position + (double) (x - headX()) * samplesPerPixel(); }
    float peakIn (int track, int64_t from, int64_t to) const;

    TapeEngine& engine;
    TapeEditing& editing;
    TapeEditor& owner;
    double position = 0.0;
    double secondsAcross = 24.0;

    enum class Drag { none, scrub, slide } drag = Drag::none;
    bool dragMoved = false;
    float dragStartX = 0.0f;
    double dragStartPosition = 0.0;
    int slideTake = -1;
    int64_t slideStart = 0, slidePreview = 0;
};

// The tape editor window's content: the lanes, and the keys that edit them.
class TapeEditor : public juce::Component, private juce::Timer
{
public:
    struct Hooks
    {
        std::function<SnapMode()> getSnap;
        std::function<juce::String (int)> trackName;   // "Track 3" when unnamed
    };
    TapeEditor (TapeEngine&, TapeEditing&, Hooks);

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void visibilityChanged() override;
    void restyle();
    void refresh();   // from the timer while shown; by hand for snapshots

    // for the lanes
    int getSelectedTrack() const         { return selected; }
    void selectTrack (int t);
    bool allTracks() const;              // ALL TRACKS lit, or Shift held
    SnapMode snapMode() const            { return hooks.getSnap != nullptr ? hooks.getSnap() : SnapMode::off; }
    TapeEditing::Range activeRange() const;   // the take under the head (the same stretch on every track with ALL)
    juce::String trackName (int t) const { return hooks.trackName != nullptr ? hooks.trackName (t) : "Track " + juce::String (t + 1); }

private:
    void timerCallback() override;
    void doDelete();
    void doSplit();
    void doJoin();
    void doUndo();
    void jumpTake (int direction);
    void jumpBar (int direction);
    int64_t head() const            { return editing.headPosition(); }

    TapeEngine& engine;
    TapeEditing& editing;
    Hooks hooks;
    int selected = 0;
    bool allLatched = false;   // ALL TRACKS, as clicked (Shift lights it too)

    TakeLanes lanes;
    juce::Label info, hint;
    juce::TextButton splitButton { "SPLIT" }, joinButton { "JOIN" }, deleteButton { "DELETE" },
                     allButton { "ALL TRACKS" }, undoButton { "UNDO" };
    juce::Rectangle<int> keysPanel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TapeEditor)
};

// Its own window, from Edit Tape... in the loaded tape's menu. Not modal: the transport and the
// rest of the machine keep working. Closing only hides it.
class TapeEditorWindow : public juce::DocumentWindow
{
public:
    TapeEditorWindow (TapeEngine&, TapeEditing&, TapeEditor::Hooks);
    void closeButtonPressed() override   { setVisible (false); }
    void show();
    void restyle();
    TapeEditor& getEditor()              { return *editor; }

private:
    TapeEditor* editor;
};
