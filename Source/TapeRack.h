#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "TapeLibrary.h"

// Side panel showing the tape library as cassette spines. Click to load, double-click
// to rename, right-click for rename / duplicate / delete.
class TapeRack : public juce::Component,
                 private juce::ListBoxModel
{
public:
    TapeRack();

    void setTapes (juce::Array<TapeLibrary::TapeInfo> tapes, const juce::File& loadedTape);
    void setLoadedDirty (bool dirty);
    void setFooterHeight (int h) { footerHeight = h; resized(); }
    juce::Rectangle<int> getFooterArea() const { return getLocalBounds().reduced (10).removeFromBottom (footerHeight); }

    std::function<void (const juce::File&)> onLoad, onRename, onDuplicate, onDelete;
    std::function<void()> onNew;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    int getNumRows() override { return tapes.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    juce::String getTooltipForRow (int row) override;

    juce::Label title { {}, "TAPES" };
    juce::TextButton newButton { "+ New Tape" };
    juce::ListBox list { "tapes", this };

    juce::Array<TapeLibrary::TapeInfo> tapes;
    juce::File loaded;
    bool loadedDirty = false;
    int footerHeight = 0;
};
