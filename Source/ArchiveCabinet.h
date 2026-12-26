#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "TapeLibrary.h"

// The archive: a full-height steel filing cabinet of four drawers that slides out to the
// right of the tape rack. Each drawer is its own archive with a label on a card. Click a
// drawer to pull it out and see its tapes (the others close up); drag a tape from the rack,
// or from another drawer, onto a drawer to file it there. Hovering a dragged tape over a shut
// drawer pulls it open. Archived tapes go back to the rack by dragging them over, by
// double-click, or from their menu.
//
// The cabinet lays itself out at its full width and anchors to the right, so animating the
// component's width makes it slide out from behind the rack.
class ArchiveCabinet : public juce::Component,
                       public juce::DragAndDropTarget,
                       private juce::Timer
{
public:
    static constexpr int numDrawers = TapeLibrary::numDrawers;
    static constexpr int fullWidth  = 250;

    ArchiveCabinet();

    void setContents (const std::array<juce::Array<TapeLibrary::TapeInfo>, numDrawers>& contents,
                      const juce::StringArray& labels);
    void openDrawer (int drawer, bool animate = true);   // -1 shuts them all
    int getOpenDrawer() const { return openIndex; }

    std::function<void (const juce::File&, int drawer)> onFile;   // from the rack or another drawer
    std::function<void (const juce::File&)> onRestore, onDelete;
    std::function<void (int drawer)> onRenameDrawer, onDrawerOpened;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragEnter (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;

private:
    struct Drawer;
    struct Model : public juce::ListBoxModel
    {
        Model (ArchiveCabinet& c, int i) : cabinet (c), index (i) {}
        int getNumRows() override;
        void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
        void listBoxItemClicked (int row, const juce::MouseEvent&) override;
        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
        juce::var getDragSourceDescription (const juce::SparseSet<int>& rows) override;
        juce::String getTooltipForRow (int) override;
        ArchiveCabinet& cabinet;
        const int index;
    };

    struct Drawer
    {
        Drawer (ArchiveCabinet& c, int i) : model (c, i), list ("drawer", &model) {}
        Model model;
        juce::ListBox list;
        juce::Array<TapeLibrary::TapeInfo> tapes;
        juce::String label;
        juce::Rectangle<int> front, inside;
        float amount = 0.0f;   // 0 shut .. 1 pulled out (animated)
    };

    void timerCallback() override;
    int drawerAt (juce::Point<int>) const;          // by its front or its open inside
    int drawerHolding (const juce::File&) const;    // -1 if none
    void paintFront (juce::Graphics&, const Drawer&, bool hover) const;
    void paintInside (juce::Graphics&, const Drawer&) const;
    juce::String cardText (const Drawer&) const;

    std::array<std::unique_ptr<Drawer>, numDrawers> drawers;
    juce::Rectangle<int> body;
    int openIndex = -1, hoverIndex = -1, dropIndex = -1;
    int springIndex = -1;                 // a shut drawer a drag is resting on
    double springSince = 0.0;
    bool dragging = false;
};
