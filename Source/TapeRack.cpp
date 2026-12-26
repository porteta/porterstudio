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
    title.setFont (Porta::legend (Porta::sectionSize + 1.0f));
    addAndMakeVisible (title);

    newButton.onClick = [this] { if (onNew) onNew(); };
    newButton.setWantsKeyboardFocus (false);
    addAndMakeVisible (newButton);

    cabinetButton.onClick = [this] { if (onToggleCabinet) onToggleCabinet(); };
    cabinetButton.setWantsKeyboardFocus (false);
    cabinetButton.setTooltip ("The archive: a filing cabinet of four drawers. Click to open it, "
                              "or just drag a tape over and it opens by itself.");
    addAndMakeVisible (cabinetButton);

    list.setRowHeight (62);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    list.setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
    list.setWantsKeyboardFocus (false);
    list.setRowSelectedOnMouseDown (false);   // a press that turns into a drag mustn't load the tape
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

void TapeRack::setCabinetOpen (bool open)
{
    cabinetButton.lit = open;
    cabinetButton.repaint();
}

void TapeRack::setArchiveCount (int n)
{
    cabinetButton.count = n;
    cabinetButton.repaint();
}

void TapeRack::CabinetButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    // the key itself, as the look and feel draws buttons
    getLookAndFeel().drawButtonBackground (g, *this, Porta::ui.key, over, down || lit);

    // a tiny steel four-drawer cabinet
    auto b = getLocalBounds().toFloat().reduced (8.0f, 5.0f);
    b = b.withSizeKeepingCentre (juce::jmin (b.getWidth(), b.getHeight() * 0.72f), b.getHeight());
    g.setColour (juce::Colour (0xff4a4f55));
    g.fillRoundedRectangle (b, 1.5f);
    const float dh = (b.getHeight() - 2.0f) / 4.0f;
    for (int i = 0; i < 4; ++i)
    {
        auto d = juce::Rectangle<float> (b.getX() + 1.5f, b.getY() + 1.0f + dh * (float) i, b.getWidth() - 3.0f, dh - 1.0f);
        g.setColour (lit ? Porta::ui.accent.interpolatedWith (juce::Colour (0xffc3c8cc), 0.35f) : juce::Colour (0xffc3c8cc));
        g.fillRect (d);
        g.setColour (juce::Colour (0xff4a4f55));
        g.fillRect (juce::Rectangle<float> (d.getWidth() * 0.36f, 1.2f).withCentre (d.getCentre()));
    }
}

const std::vector<std::pair<juce::String, juce::String>>& TapeRack::stripeColours()
{
    static const std::vector<std::pair<juce::String, juce::String>> colours {
        { "Red",    "ffd23f30" }, { "Orange", "ffe8812a" }, { "Yellow", "ffe9c23a" },
        { "Green",  "ff4f9a4a" }, { "Teal",   "ff2f9a9a" }, { "Blue",   "ff3a6fc4" },
        { "Purple", "ff7d55b8" }, { "Pink",   "ffd9619a" }, { "Brown",  "ff8a5a34" },
        { "Grey",   "ff7c8186" }, { "Black",  "ff26282a" },
    };
    return colours;
}

juce::Colour TapeRack::stripeColour (const juce::String& hex)
{
    return juce::Colour::fromString (hex.isEmpty() ? stripeColours().front().second : hex);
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

void TapeRack::paintOverChildren (juce::Graphics& g)
{
    // an archived tape dragged over the rack comes back out
    if (restoreHover)
    {
        auto a = list.getBounds().toFloat().expanded (2.0f);
        g.setColour (Porta::ui.accent.withAlpha (0.10f));
        g.fillRoundedRectangle (a, 5.0f);
        g.setColour (Porta::ui.accent);
        g.drawRoundedRectangle (a, 5.0f, 2.0f);
    }
}

void TapeRack::resized()
{
    auto r = getLocalBounds().reduced (10);
    auto header = r.removeFromTop (30);
    newButton.setBounds (header.removeFromRight (110));
    header.removeFromRight (6);
    cabinetButton.setBounds (header.removeFromRight (36));
    title.setBounds (header);
    r.removeFromTop (8);
    r.removeFromBottom (footerHeight > 0 ? footerHeight + 16 : 0);
    list.setBounds (r);
}

juce::Rectangle<float> TapeRack::shellArea (int width, int height)
{
    return { 2.0f, 3.0f, (float) width - 4.0f, (float) height - 6.0f };
}

void TapeRack::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool)
{
    if (! juce::isPositiveAndBelow (row, tapes.size()))
        return;
    const auto& tape = tapes.getReference (row);
    const bool isLoaded = tape.folder == loaded;
    paintCassette (g, tape, width, height, isLoaded,
                   isLoaded ? loadedFlipped : tape.flipped,   // the loaded one follows the machine
                   loadedDirty, false);
}

void TapeRack::paintCassette (juce::Graphics& g, const TapeLibrary::TapeInfo& tape, int width, int height,
                              bool isLoaded, bool upsideDown, bool dirty, bool compact)
{
    // cassette spine: dark shell, cream label
    auto shell = shellArea (width, height);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (shell.translated (0.0f, 2.0f), 4.0f);
    g.setColour (isLoaded ? juce::Colour (0xff1e2124) : juce::Colour (0xff2b2f33));
    g.fillRoundedRectangle (shell, 4.0f);

    auto label = shell.reduced (compact ? 6.0f : 7.0f, compact ? 5.0f : 6.0f);
    label.removeFromLeft (isLoaded ? 6.0f : 0.0f);
    if (isLoaded)   // stays put: it marks the machine, not the tape
    {
        // in-the-machine marker: amber bar and LED
        g.setColour (Porta::ui.accent);
        g.fillRoundedRectangle (shell.withWidth (5.0f).reduced (0.0f, 4.0f).translated (3.0f, 0.0f), 2.0f);
    }

    // a flipped tape is the other way up: turn the whole label over
    juce::Graphics::ScopedSaveState saved (g);
    if (upsideDown)
        g.addTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::pi, label.getCentreX(), label.getCentreY()));

    g.setColour (Porta::ui.labelPaper);
    g.fillRoundedRectangle (label, 2.0f);
    // the coloured stripe along the bottom of a cassette label (red unless chosen)
    g.setColour (stripeColour (tape.stripe).withAlpha (0.85f));
    g.fillRect (label.removeFromBottom (compact ? 5.0f : 7.0f).removeFromTop (compact ? 2.5f : 3.0f));

    auto text = label.reduced (compact ? 6.0f : 7.0f, compact ? 0.0f : 1.0f);
    g.setColour (Porta::ui.labelInk);
    g.setFont (juce::FontOptions (compact ? 13.0f : 15.0f, juce::Font::bold));
    auto nameText = tape.name + (isLoaded && dirty ? "  *" : "");
    g.drawFittedText (nameText, text.removeFromTop (compact ? 16.0f : 20.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);

    g.setColour (Porta::ui.labelInk.withAlpha (0.65f));
    g.setFont (juce::FontOptions (compact ? 10.5f : 11.5f));
    const auto details = formatLength (tape.lengthSeconds) + "   "
                       + tape.modified.formatted ("%b %d, %Y");
    g.drawFittedText (details, text.removeFromTop (compact ? 12.0f : 14.0f).toNearestInt(), juce::Justification::centredLeft, 1);
}

//==============================================================================
// Drags carry "tape:<path>" from the rack and "archived:<path>" from the cabinet.
juce::var TapeRack::getDragSourceDescription (const juce::SparseSet<int>& rows)
{
    if (rows.size() == 1 && juce::isPositiveAndBelow (rows[0], tapes.size()))
        return "tape:" + tapes.getReference (rows[0]).folder.getFullPathName();
    return {};
}

bool TapeRack::isInterestedInDragSource (const SourceDetails& d)
{
    return d.description.toString().startsWith ("archived:");
}

void TapeRack::itemDragEnter (const SourceDetails&) { restoreHover = true;  repaint(); }
void TapeRack::itemDragExit (const SourceDetails&)  { restoreHover = false; repaint(); }

void TapeRack::itemDropped (const SourceDetails& d)
{
    restoreHover = false;
    repaint();
    if (onRestore)
        onRestore (juce::File (d.description.toString().fromFirstOccurrenceOf (":", false, false)));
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
        {
            const auto master = TapeLibrary::masterFile (folder);
            menu.addItem ("Show Master in Finder", master.existsAsFile(), false, [master] { master.revealToUser(); });
        }
        {
            juce::PopupMenu drawers;
            const auto labels = drawerLabels != nullptr ? drawerLabels() : juce::StringArray();
            for (int d = 0; d < labels.size(); ++d)
                drawers.addItem (labels[d], [this, folder, d] { if (onArchive) onArchive (folder, d); });
            menu.addSubMenu ("Archive In", drawers);
        }
        {
            const auto current = tapes.getReference (row).stripe;
            juce::PopupMenu colours;
            for (const auto& [name, hex] : stripeColours())
            {
                const bool isCurrent = current.isEmpty() ? hex == stripeColours().front().second
                                                         : current.equalsIgnoreCase (hex);
                const auto chosen = hex == stripeColours().front().second ? juce::String() : hex;
                // (a menu item with an image draws no tick, so the swatch carries it)
                auto swatch = std::make_unique<juce::DrawableComposite>();
                auto box = std::make_unique<juce::DrawableRectangle>();
                box->setRectangle (juce::Parallelogram<float> (juce::Rectangle<float> (0.0f, 0.0f, 22.0f, 12.0f)));
                box->setCornerSize ({ 2.0f, 2.0f });
                box->setFill (stripeColour (hex));
                box->setStrokeFill (juce::Colours::white.withAlpha (0.35f));
                box->setStrokeThickness (1.0f);
                swatch->addChild (std::move (box));
                if (isCurrent)
                {
                    juce::Path tick;
                    tick.startNewSubPath (7.0f, 6.0f);
                    tick.lineTo (10.0f, 9.0f);
                    tick.lineTo (15.5f, 3.0f);
                    auto mark = std::make_unique<juce::DrawablePath>();
                    mark->setPath (tick);
                    mark->setFill (juce::FillType());
                    mark->setStrokeFill (stripeColour (hex).getPerceivedBrightness() > 0.6f ? juce::Colours::black : juce::Colours::white);
                    mark->setStrokeThickness (1.8f);
                    swatch->addChild (std::move (mark));
                }
                swatch->setContentArea ({ 0.0f, 0.0f, 22.0f, 12.0f });
                swatch->setBoundingBox (juce::Rectangle<float> (0.0f, 0.0f, 22.0f, 12.0f));
                colours.addItem (juce::PopupMenu::Item (isCurrent ? name + "  (current)" : name)
                                     .setImage (std::move (swatch))
                                     .setAction ([this, folder, chosen] { if (onStripe) onStripe (folder, chosen); }));
            }
            menu.addSubMenu ("Stripe Colour", colours);
        }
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
        : "Click to load this tape. Double-click to rename; right-click for more. Drag it into the archive cabinet to file it away.";
}
