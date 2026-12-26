#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "TapeLibrary.h"

// Side panel showing the tape library as cassette spines. Click to load, double-click
// to rename, right-click or Cmd-click for flip / rename / duplicate / delete. A flipped tape's
// label is drawn upside down. Tapes can be dragged into the archive cabinet (ArchiveCabinet),
// which the cabinet button in the header opens; archived tapes dragged back here come out.
class TapeRack : public juce::Component,
                 public juce::DragAndDropTarget,
                 private juce::ListBoxModel
{
public:
    TapeRack();

    void setTapes (juce::Array<TapeLibrary::TapeInfo> tapes, const juce::File& loadedTape);
    void setLoadedDirty (bool dirty);
    void setLoadedFlipped (bool flipped);
    void setFooterHeight (int h) { footerHeight = h; resized(); }
    juce::Rectangle<int> getFooterArea() const { return getLocalBounds().reduced (10).removeFromBottom (footerHeight); }
    void setCabinetOpen (bool open);   // lights the cabinet button
    void setArchiveCount (int n);

    std::function<void (const juce::File&)> onLoad, onRename, onDuplicate, onDelete, onMakeDefault;
    std::function<void (const juce::File&)> onRestore;
    std::function<void (const juce::File&, int drawer)> onArchive;
    std::function<juce::StringArray()> drawerLabels;
    std::function<void()> onNew, onFlip, onEdit, onResetDefault, onToggleCabinet;
    std::function<bool()> hasDefault;
    std::function<void (const juce::File&, const juce::String&)> onStripe;   // hex ARGB, empty = standard

    // the label stripe colours on offer: { name, hex ARGB }; the first is the standard red
    static const std::vector<std::pair<juce::String, juce::String>>& stripeColours();
    static juce::Colour stripeColour (const juce::String& hex);

    // a cassette spine as the rack draws it; compact is the smaller size used in the cabinet
    static void paintCassette (juce::Graphics&, const TapeLibrary::TapeInfo&, int width, int height,
                               bool isLoaded, bool upsideDown, bool dirty, bool compact);

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragEnter (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;

private:
    // a little filing cabinet drawn on a key
    struct CabinetButton : public juce::Button
    {
        CabinetButton() : juce::Button ("archive") {}
        void paintButton (juce::Graphics&, bool over, bool down) override;
        bool lit = false;
        int count = 0;
    };

    int getNumRows() override { return tapes.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    juce::var getDragSourceDescription (const juce::SparseSet<int>& rows) override;
    juce::String getTooltipForRow (int row) override;

    static juce::Rectangle<float> shellArea (int width, int height);

    juce::Label title { {}, "TAPES" };
    juce::TextButton newButton { "+ New Tape" };
    CabinetButton cabinetButton;
    juce::ListBox list { "tapes", this };

    juce::Array<TapeLibrary::TapeInfo> tapes;
    juce::File loaded;
    bool loadedDirty = false, loadedFlipped = false, restoreHover = false;
    int footerHeight = 0;
};
