#include "TapeRack.h"
#include "PortaLookAndFeel.h"

namespace
{
    juce::String formatLength (double seconds)
    {
        const int s = (int) std::round (seconds);
        return juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2);
    }
}

TapeRack::TapeRack()
{
    title.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    title.setColour (juce::Label::textColourId, Porta::text);
    addAndMakeVisible (title);

    newButton.onClick = [this] { if (onNew) onNew(); };
    newButton.setWantsKeyboardFocus (false);
    addAndMakeVisible (newButton);

    list.setRowHeight (62);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    list.setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
    list.setWantsKeyboardFocus (false);
    addAndMakeVisible (list);
}

void TapeRack::setTapes (juce::Array<TapeLibrary::TapeInfo> newTapes, const juce::File& loadedTape)
{
    tapes = std::move (newTapes);
    loaded = loadedTape;
    list.updateContent();
    list.repaint();
}

void TapeRack::setLoadedDirty (bool dirty)
{
    if (dirty != loadedDirty)
    {
        loadedDirty = dirty;
        list.repaint();
    }
}

void TapeRack::paint (juce::Graphics& g)
{
    // a recessed shelf
    g.fillAll (Porta::bodyDark);
    g.setColour (Porta::bodyLight.withAlpha (0.6f));
    g.fillRect (getWidth() - 1, 0, 1, getHeight());
    if (footerHeight > 0)
        g.fillRect (10, getFooterArea().getY() - 8, getWidth() - 20, 1);
}

void TapeRack::resized()
{
    auto r = getLocalBounds().reduced (10);
    auto header = r.removeFromTop (30);
    newButton.setBounds (header.removeFromRight (110));
    title.setBounds (header);
    r.removeFromTop (8);
    r.removeFromBottom (footerHeight > 0 ? footerHeight + 16 : 0);
    list.setBounds (r);
}

void TapeRack::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool)
{
    if (! juce::isPositiveAndBelow (row, tapes.size()))
        return;

    const auto& tape = tapes.getReference (row);
    const bool isLoaded = tape.folder == loaded;

    // cassette spine: dark shell, cream label
    auto shell = juce::Rectangle<float> (2.0f, 3.0f, (float) width - 4.0f, (float) height - 6.0f);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (shell.translated (0.0f, 2.0f), 4.0f);
    g.setColour (isLoaded ? juce::Colour (0xff1e2124) : juce::Colour (0xff2b2f33));
    g.fillRoundedRectangle (shell, 4.0f);

    auto label = shell.reduced (7.0f, 6.0f);
    label.removeFromLeft (isLoaded ? 6.0f : 0.0f);
    g.setColour (Porta::capCream);
    g.fillRoundedRectangle (label, 2.0f);
    // the red stripe along the bottom of a cassette label
    g.setColour (Porta::capLine.withAlpha (0.8f));
    g.fillRect (label.removeFromBottom (7.0f).removeFromTop (3.0f));

    if (isLoaded)
    {
        // in-the-machine marker: amber bar and LED
        g.setColour (Porta::knobOrange);
        g.fillRoundedRectangle (shell.withWidth (5.0f).reduced (0.0f, 4.0f).translated (3.0f, 0.0f), 2.0f);
    }

    auto text = label.reduced (7.0f, 1.0f);
    g.setColour (Porta::keyText);
    g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    auto nameText = tape.name + (isLoaded && loadedDirty ? "  *" : "");
    g.drawFittedText (nameText, text.removeFromTop (20.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);

    g.setColour (Porta::keyText.withAlpha (0.65f));
    g.setFont (juce::FontOptions (11.5f));
    const auto details = formatLength (tape.lengthSeconds) + "   "
                       + tape.modified.formatted ("%b %d, %Y");
    g.drawFittedText (details, text.removeFromTop (14.0f).toNearestInt(), juce::Justification::centredLeft, 1);
}

void TapeRack::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (! juce::isPositiveAndBelow (row, tapes.size()))
        return;

    const auto folder = tapes.getReference (row).folder;

    if (e.mods.isPopupMenu())
    {
        juce::PopupMenu menu;
        menu.addItem ("Rename...",  [this, folder] { if (onRename) onRename (folder); });
        menu.addItem ("Duplicate",  [this, folder] { if (onDuplicate) onDuplicate (folder); });
        menu.addSeparator();
        menu.addItem ("Move to Trash...", [this, folder] { if (onDelete) onDelete (folder); });
        menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
        return;
    }

    if (folder != loaded && onLoad)
        onLoad (folder);
}

void TapeRack::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    if (juce::isPositiveAndBelow (row, tapes.size()) && onRename)
        onRename (tapes.getReference (row).folder);
}

juce::String TapeRack::getTooltipForRow (int row)
{
    if (! juce::isPositiveAndBelow (row, tapes.size()))
        return {};
    return tapes.getReference (row).folder == loaded
        ? "In the machine. Double-click to rename; right-click for more."
        : "Click to load this tape. Double-click to rename; right-click for more.";
}
