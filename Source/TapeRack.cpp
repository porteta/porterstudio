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

void TapeRack::setLoadedFlipped (bool flipped)
{
    if (flipped != loadedFlipped)
    {
        loadedFlipped = flipped;
        list.repaint();
    }
}

juce::Rectangle<float> TapeRack::shellArea (int width, int height)
{
    return { 2.0f, 3.0f, (float) width - 4.0f, (float) height - 6.0f };
}

void TapeRack::paint (juce::Graphics& g)
{
    // a recessed shelf
    g.fillAll (Porta::ui.bodyDark);
    g.setColour (Porta::ui.bodyLight.withAlpha (0.6f));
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
    auto shell = shellArea (width, height);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (shell.translated (0.0f, 2.0f), 4.0f);
    g.setColour (isLoaded ? juce::Colour (0xff1e2124) : juce::Colour (0xff2b2f33));
    g.fillRoundedRectangle (shell, 4.0f);

    auto label = shell.reduced (7.0f, 6.0f);
    label.removeFromLeft (isLoaded ? 6.0f : 0.0f);
    if (isLoaded)   // stays put: it marks the machine, not the tape
    {
        // in-the-machine marker: amber bar and LED
        g.setColour (Porta::ui.accent);
        g.fillRoundedRectangle (shell.withWidth (5.0f).reduced (0.0f, 4.0f).translated (3.0f, 0.0f), 2.0f);
    }

    // a flipped tape is the other way up: turn the whole label over
    const bool upsideDown = isLoaded ? loadedFlipped : tape.flipped;   // the loaded one follows the machine
    {
    juce::Graphics::ScopedSaveState saved (g);
    if (upsideDown)
        g.addTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::pi, label.getCentreX(), label.getCentreY()));

    g.setColour (Porta::ui.labelPaper);
    g.fillRoundedRectangle (label, 2.0f);
    // the red stripe along the bottom of a cassette label
    g.setColour (juce::Colour (0xffd23f30).withAlpha (0.8f));
    g.fillRect (label.removeFromBottom (7.0f).removeFromTop (3.0f));

    auto text = label.reduced (7.0f, 1.0f);
    g.setColour (Porta::ui.labelInk);
    g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    auto nameText = tape.name + (isLoaded && loadedDirty ? "  *" : "");
    g.drawFittedText (nameText, text.removeFromTop (20.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);

    g.setColour (Porta::ui.labelInk.withAlpha (0.65f));
    g.setFont (juce::FontOptions (11.5f));
    const auto details = formatLength (tape.lengthSeconds) + "   "
                       + tape.modified.formatted ("%b %d, %Y");
    g.drawFittedText (details, text.removeFromTop (14.0f).toNearestInt(), juce::Justification::centredLeft, 1);
    }
}

void TapeRack::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (! juce::isPositiveAndBelow (row, tapes.size()))
        return;

    const auto folder = tapes.getReference (row).folder;


    if (e.mods.isPopupMenu() || e.mods.isCommandDown())
    {
        juce::PopupMenu menu;
        // only the tape in the machine can be turned over
        menu.addItem (juce::PopupMenu::Item (folder == loaded && loadedFlipped ? "Flip Back (V)" : "Flip Over (V)")
                          .setEnabled (folder == loaded)
                          .setTicked (folder == loaded && loadedFlipped)
                          .setAction ([this] { if (onFlip) onFlip(); }));
        menu.addItem (juce::PopupMenu::Item ("Edit Tape... (E)")
                          .setEnabled (folder == loaded)
                          .setAction ([this] { if (onEdit) onEdit(); }));
        menu.addSeparator();
        menu.addItem ("Rename...",  [this, folder] { if (onRename) onRename (folder); });
        menu.addItem ("Duplicate",  [this, folder] { if (onDuplicate) onDuplicate (folder); });
        menu.addSeparator();
        menu.addItem ("Use as Default for New Tapes", [this, folder] { if (onMakeDefault) onMakeDefault (folder); });
        menu.addItem ("Reset New Tape Default", hasDefault != nullptr && hasDefault(),
                      false, [this] { if (onResetDefault) onResetDefault(); });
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
        ? juce::String (loadedFlipped ? "In the machine, flipped over: every track plays backwards. " : "In the machine. ")
              + "Double-click to rename. Right-click or Cmd-click to flip it over (V), edit it (E) and more."
        : "Click to load this tape. Double-click to rename; right-click for more.";
}
