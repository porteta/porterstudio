#include "ArchiveCabinet.h"
#include "TapeRack.h"
#include "PortaLookAndFeel.h"

namespace
{
    // filing-cabinet steel, the same whatever the panel look: it's office furniture
    const juce::Colour steelLight  (0xffc3c8cc);
    const juce::Colour steelMid    (0xffa4aab0);
    const juce::Colour steelDark   (0xff7d848b);
    const juce::Colour steelShadow (0xff4a4f55);
    const juce::Colour chrome      (0xffe4e7ea);
    const juce::Colour cardStock   (0xfff1ead6);

    constexpr int compactFront = 62;   // a drawer front while another drawer is pulled out
    constexpr int gap          = 6;    // carcass showing between drawers
    constexpr int topCap       = 12;
    constexpr int plinth       = 16;
    constexpr int rowHeight    = 48;
    constexpr double springMs  = 550.0;
}

ArchiveCabinet::ArchiveCabinet()
{
    for (int i = 0; i < numDrawers; ++i)
    {
        drawers[(size_t) i] = std::make_unique<Drawer> (*this, i);
        auto& l = drawers[(size_t) i]->list;
        l.setRowHeight (rowHeight);
        l.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        l.setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
        l.setWantsKeyboardFocus (false);
        l.setRowSelectedOnMouseDown (false);
        addChildComponent (l);
    }
}

void ArchiveCabinet::setContents (const std::array<juce::Array<TapeLibrary::TapeInfo>, numDrawers>& contents,
                                  const juce::StringArray& labels)
{
    for (int i = 0; i < numDrawers; ++i)
    {
        auto& d = *drawers[(size_t) i];
        d.tapes = contents[(size_t) i];
        d.label = labels[i];
        d.list.updateContent();
        d.list.repaint();
    }
    repaint();
}

void ArchiveCabinet::openDrawer (int drawer, bool animate)
{
    openIndex = juce::isPositiveAndBelow (drawer, numDrawers) ? drawer : -1;
    if (animate)
        startTimerHz (60);
    else
    {
        for (int i = 0; i < numDrawers; ++i)
            drawers[(size_t) i]->amount = i == openIndex ? 1.0f : 0.0f;
        resized();
        repaint();
    }
    if (onDrawerOpened)
        onDrawerOpened (openIndex);
}

void ArchiveCabinet::timerCallback()
{
    // drawers run on slides: quick, easing in at the end
    bool moving = false;
    for (int i = 0; i < numDrawers; ++i)
    {
        auto& d = *drawers[(size_t) i];
        const float target = i == openIndex ? 1.0f : 0.0f;
        d.amount += (target - d.amount) * 0.3f;
        if (std::abs (target - d.amount) < 0.01f)
            d.amount = target;
        else
            moving = true;
    }

    // a dragged tape resting on a shut drawer pulls it open
    if (dragging && springIndex >= 0 && springIndex != openIndex
        && juce::Time::getMillisecondCounterHiRes() - springSince > springMs)
    {
        openIndex = springIndex;
        moving = true;
        if (onDrawerOpened)
            onDrawerOpened (openIndex);
    }

    resized();
    repaint();
    if (! moving && ! dragging)
        stopTimer();
}

void ArchiveCabinet::resized()
{
    // laid out at full width, anchored right: a narrower component shows the cabinet sliding out
    const int x0 = getWidth() - fullWidth;
    body = juce::Rectangle<int> (x0, 0, fullWidth, getHeight()).reduced (10);

    auto inner = body.withTrimmedTop (topCap).withTrimmedBottom (plinth).reduced (6, 0);
    const float usable = (float) (inner.getHeight() - gap * (numDrawers - 1));
    float t = 0.0f, sum = 0.0f;
    for (auto& d : drawers)
    {
        t = juce::jmax (t, d->amount);
        sum += d->amount;
    }

    // all shut: four tall fronts share the height, like the real thing; one out: the fronts
    // close up and the open drawer's inside takes the room
    const float tall = usable / (float) numDrawers;
    const float frontH = juce::jmap (t, tall, (float) juce::jmin ((int) tall, compactFront));
    const float spare = usable - frontH * (float) numDrawers;

    float y = (float) inner.getY();
    for (auto& dp : drawers)
    {
        auto& d = *dp;
        const float insideH = sum > 0.0f ? spare * d.amount / sum : 0.0f;
        d.inside = juce::Rectangle<float> ((float) inner.getX(), y, (float) inner.getWidth(), insideH).toNearestInt();
        y += insideH;
        d.front = juce::Rectangle<float> ((float) inner.getX(), y, (float) inner.getWidth(), frontH).toNearestInt();
        y += frontH + (float) gap;

        d.list.setBounds (d.inside.reduced (8, 0).withTrimmedTop (10).withTrimmedBottom (4));
        d.list.setVisible (d.inside.getHeight() > 30);
    }
}

//==============================================================================
void ArchiveCabinet::paint (juce::Graphics& g)
{
    // the panel the cabinet stands in, like the rack's shelf
    g.fillAll (Porta::ui.bodyDark.darker (0.15f));
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRect (getWidth() - 3, 0, 3, getHeight());

    // the carcass: steel box, a top with a lock, a plinth
    auto b = body.toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.fillRoundedRectangle (b.translated (2.0f, 3.0f), 4.0f);
    g.setGradientFill (juce::ColourGradient::horizontal (steelDark, b.getX(), steelShadow, b.getRight()));
    g.fillRoundedRectangle (b, 4.0f);

    auto top = b.withHeight ((float) topCap);
    g.setGradientFill (juce::ColourGradient::vertical (steelLight, top.getY(), steelMid, top.getBottom()));
    g.fillRoundedRectangle (top, 3.0f);
    g.setColour (juce::Colours::white.withAlpha (0.5f));
    g.drawHorizontalLine ((int) top.getY() + 1, top.getX() + 3.0f, top.getRight() - 3.0f);
    // the lock barrel, top right
    const juce::Point<float> lock (top.getRight() - 18.0f, top.getCentreY() + 0.5f);
    g.setColour (steelShadow);
    g.fillEllipse (juce::Rectangle<float> (9.0f, 9.0f).withCentre (lock));
    g.setGradientFill (juce::ColourGradient::vertical (chrome, lock.y - 3.5f, steelDark, lock.y + 3.5f));
    g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (lock));
    g.setColour (steelShadow);
    g.fillRect (juce::Rectangle<float> (1.2f, 4.0f).withCentre (lock));

    auto base = b.withTrimmedTop (b.getHeight() - (float) plinth);
    g.setColour (juce::Colour (0xff33373c));
    g.fillRoundedRectangle (base.reduced (3.0f, 0.0f), 2.0f);

    for (int i = 0; i < numDrawers; ++i)
    {
        const auto& d = *drawers[(size_t) i];
        if (d.inside.getHeight() > 2)
            paintInside (g, d);
        paintFront (g, d, i == hoverIndex && ! dragging);
    }
}

void ArchiveCabinet::paintInside (juce::Graphics& g, const Drawer& d) const
{
    // looking down into a pulled-out drawer: steel sides, a back wall, a dark floor
    auto in = d.inside.toFloat();
    g.setColour (juce::Colour (0xff2a2d31));
    g.fillRect (in);

    g.setGradientFill (juce::ColourGradient::horizontal (steelMid, in.getX(), steelDark, in.getX() + 6.0f));
    g.fillRect (in.withWidth (6.0f));
    g.setGradientFill (juce::ColourGradient::horizontal (steelDark, in.getRight() - 6.0f, steelMid, in.getRight()));
    g.fillRect (in.withLeft (in.getRight() - 6.0f));
    g.setGradientFill (juce::ColourGradient::vertical (steelLight, in.getY(), steelDark, in.getY() + 7.0f));
    g.fillRect (in.withHeight (juce::jmin (7.0f, in.getHeight())));
    g.setColour (steelShadow);
    g.drawHorizontalLine ((int) in.getY() + 7, in.getX() + 6.0f, in.getRight() - 6.0f);

    if (d.tapes.isEmpty() && in.getHeight() > 50)
    {
        g.setColour (juce::Colours::white.withAlpha (0.45f));
        g.setFont (juce::FontOptions (Porta::rowSize));
        g.drawFittedText ("Empty. Drag tapes here to file them in " + d.label + ".",
                          in.reduced (16.0f, 12.0f).toNearestInt(), juce::Justification::centred, 3);
    }
}

juce::String ArchiveCabinet::cardText (const Drawer& d) const
{
    return d.label.toUpperCase() + (d.tapes.isEmpty() ? juce::String() : "  " + juce::String (d.tapes.size()));
}

void ArchiveCabinet::paintFront (juce::Graphics& g, const Drawer& d, bool hover) const
{
    // pressed steel with a rolled edge, a card holder and a pull handle
    auto f = d.front.toFloat();
    g.setGradientFill (juce::ColourGradient::vertical (steelLight, f.getY(), steelMid, f.getBottom()));
    g.fillRoundedRectangle (f, 3.0f);
    g.setColour (juce::Colours::white.withAlpha (0.55f));
    g.drawHorizontalLine ((int) f.getY() + 1, f.getX() + 3.0f, f.getRight() - 3.0f);
    g.setColour (steelShadow.withAlpha (0.8f));
    g.drawRoundedRectangle (f.reduced (0.5f), 3.0f, 1.0f);
    g.setColour (steelDark.withAlpha (0.55f));
    g.drawRoundedRectangle (f.reduced (5.0f), 2.0f, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.35f));
    g.drawRoundedRectangle (f.reduced (5.0f).translated (0.0f, 1.0f), 2.0f, 1.0f);

    // tall fronts carry the card and pull near the top, as real ones do
    const bool tall = f.getHeight() > 90.0f;
    const float cardY = f.getY() + (tall ? 26.0f : 19.0f);
    const float pullY = tall ? cardY + 34.0f : f.getBottom() - 17.0f;

    auto holder = juce::Rectangle<float> (0.0f, 0.0f, juce::jmin (150.0f, f.getWidth() - 44.0f), 22.0f)
                      .withCentre ({ f.getCentreX(), cardY });
    g.setColour (steelShadow);
    g.fillRoundedRectangle (holder.expanded (1.0f), 2.5f);
    g.setGradientFill (juce::ColourGradient::vertical (chrome, holder.getY(), steelMid, holder.getBottom()));
    g.fillRoundedRectangle (holder, 2.0f);
    auto card = holder.reduced (4.0f, 3.5f);
    g.setColour (cardStock);
    g.fillRect (card);
    g.setColour (juce::Colour (0xff2b2a28));
    g.setFont (Porta::legend (10.5f));
    g.drawFittedText (cardText (d), card.toNearestInt(), juce::Justification::centred, 1, 0.7f);
    g.setColour (steelShadow);
    for (float x : { holder.getX() - 5.0f, holder.getRight() + 5.0f })
        g.fillEllipse (x - 1.5f, holder.getCentreY() - 1.5f, 3.0f, 3.0f);

    auto pull = juce::Rectangle<float> (0.0f, 0.0f, 80.0f, 14.0f).withCentre ({ f.getCentreX(), pullY });
    g.setColour (juce::Colour (0xff3a3e43));
    g.fillRoundedRectangle (pull, 6.0f);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (pull.withHeight (4.0f), 2.0f);
    auto bar = pull.reduced (3.0f, 3.5f).translated (0.0f, 1.0f);
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::white, bar.getY(), steelDark, bar.getBottom()));
    g.fillRoundedRectangle (bar, bar.getHeight() * 0.5f);

    if (hover)
    {
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.fillRoundedRectangle (f, 3.0f);
    }
}

void ArchiveCabinet::paintOverChildren (juce::Graphics& g)
{
    // where a dragged tape would be filed
    if (juce::isPositiveAndBelow (dropIndex, numDrawers))
    {
        const auto& d = *drawers[(size_t) dropIndex];
        auto a = d.front.getUnion (d.inside.isEmpty() ? d.front : d.inside).toFloat().expanded (2.0f);
        g.setColour (Porta::ui.accent.withAlpha (0.18f));
        g.fillRoundedRectangle (a, 5.0f);
        g.setColour (Porta::ui.accent);
        g.drawRoundedRectangle (a, 5.0f, 2.0f);
    }
}

//==============================================================================
int ArchiveCabinet::drawerAt (juce::Point<int> p) const
{
    for (int i = 0; i < numDrawers; ++i)
    {
        const auto& d = *drawers[(size_t) i];
        auto slot = d.front.getUnion (d.inside.isEmpty() ? d.front : d.inside).expanded (0, gap / 2 + 1);
        if (slot.contains (p))
            return i;
    }
    return -1;
}

int ArchiveCabinet::drawerHolding (const juce::File& folder) const
{
    for (int i = 0; i < numDrawers; ++i)
        for (const auto& t : drawers[(size_t) i]->tapes)
            if (t.folder == folder)
                return i;
    return -1;
}

void ArchiveCabinet::mouseMove (const juce::MouseEvent& e)
{
    int over = -1;
    for (int i = 0; i < numDrawers; ++i)
        if (drawers[(size_t) i]->front.contains (e.getPosition()))
            over = i;
    setMouseCursor (over >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    if (over != hoverIndex)
    {
        hoverIndex = over;
        repaint();
    }
}

void ArchiveCabinet::mouseExit (const juce::MouseEvent&)
{
    if (hoverIndex >= 0)
    {
        hoverIndex = -1;
        repaint();
    }
}

void ArchiveCabinet::mouseUp (const juce::MouseEvent& e)
{
    if (e.mouseWasDraggedSinceMouseDown())
        return;
    for (int i = 0; i < numDrawers; ++i)
    {
        if (! drawers[(size_t) i]->front.contains (e.getPosition()))
            continue;

        if (e.mods.isPopupMenu() || e.mods.isCommandDown())
        {
            juce::PopupMenu menu;
            menu.addItem ("Rename Drawer...", [this, i] { if (onRenameDrawer) onRenameDrawer (i); });
            menu.addItem (openIndex == i ? "Shut Drawer" : "Open Drawer", [this, i] { openDrawer (openIndex == i ? -1 : i); });
            menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
        }
        else if (e.getNumberOfClicks() < 2)
        {
            openDrawer (openIndex == i ? -1 : i);
        }
        return;
    }
}

void ArchiveCabinet::mouseDoubleClick (const juce::MouseEvent& e)
{
    // double-click the card to relabel the drawer
    for (int i = 0; i < numDrawers; ++i)
        if (drawers[(size_t) i]->front.contains (e.getPosition()))
        {
            if (onRenameDrawer)
                onRenameDrawer (i);
            return;
        }
}

//==============================================================================
bool ArchiveCabinet::isInterestedInDragSource (const SourceDetails& d)
{
    const auto desc = d.description.toString();
    return desc.startsWith ("tape:") || desc.startsWith ("archived:");
}

void ArchiveCabinet::itemDragEnter (const SourceDetails& d)
{
    dragging = true;
    startTimerHz (60);
    itemDragMove (d);
}

void ArchiveCabinet::itemDragMove (const SourceDetails& d)
{
    int target = drawerAt (d.localPosition.toInt());
    const juce::File folder (d.description.toString().fromFirstOccurrenceOf (":", false, false));
    const int from = drawerHolding (folder);

    if (target != springIndex)
    {
        springIndex = target;
        springSince = juce::Time::getMillisecondCounterHiRes();
    }
    if (target == from)
        target = -1;   // already in there
    if (target != dropIndex)
    {
        dropIndex = target;
        repaint();
    }
}

void ArchiveCabinet::itemDragExit (const SourceDetails&)
{
    dragging = false;
    dropIndex = springIndex = -1;
    repaint();
}

void ArchiveCabinet::itemDropped (const SourceDetails& d)
{
    const int target = dropIndex;
    dragging = false;
    dropIndex = springIndex = -1;
    repaint();

    if (target >= 0 && onFile)
    {
        onFile (juce::File (d.description.toString().fromFirstOccurrenceOf (":", false, false)), target);
        if (openIndex != target)
            openDrawer (target);   // show where it went
    }
}

//==============================================================================
int ArchiveCabinet::Model::getNumRows() { return cabinet.drawers[(size_t) index]->tapes.size(); }

void ArchiveCabinet::Model::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool)
{
    const auto& tapes = cabinet.drawers[(size_t) index]->tapes;
    if (juce::isPositiveAndBelow (row, tapes.size()))
        TapeRack::paintCassette (g, tapes.getReference (row), width, height, false,
                                 tapes.getReference (row).flipped, false, true);
}

void ArchiveCabinet::Model::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    const auto& tapes = cabinet.drawers[(size_t) index]->tapes;
    if (! juce::isPositiveAndBelow (row, tapes.size()) || ! (e.mods.isPopupMenu() || e.mods.isCommandDown()))
        return;

    const auto folder = tapes.getReference (row).folder;
    auto& c = cabinet;
    juce::PopupMenu menu;
    menu.addItem ("Take Out of Archive", [&c, folder] { if (c.onRestore) c.onRestore (folder); });
    juce::PopupMenu move;
    for (int i = 0; i < numDrawers; ++i)
        if (i != index)
            move.addItem (c.drawers[(size_t) i]->label, [&c, folder, i] { if (c.onFile) c.onFile (folder, i); });
    menu.addSubMenu ("Move to Drawer", move);
    menu.addItem ("Show in Finder", [folder] { folder.revealToUser(); });
    menu.addSeparator();
    menu.addItem ("Move to Trash...", [&c, folder] { if (c.onDelete) c.onDelete (folder); });
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
}

void ArchiveCabinet::Model::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    const auto& tapes = cabinet.drawers[(size_t) index]->tapes;
    if (juce::isPositiveAndBelow (row, tapes.size()) && cabinet.onRestore)
        cabinet.onRestore (tapes.getReference (row).folder);
}

juce::var ArchiveCabinet::Model::getDragSourceDescription (const juce::SparseSet<int>& rows)
{
    const auto& tapes = cabinet.drawers[(size_t) index]->tapes;
    if (rows.size() == 1 && juce::isPositiveAndBelow (rows[0], tapes.size()))
        return "archived:" + tapes.getReference (rows[0]).folder.getFullPathName();
    return {};
}

juce::String ArchiveCabinet::Model::getTooltipForRow (int)
{
    return "Archived. Drag it to the rack (or double-click) to take it out, or to another drawer to move it. Right-click for more.";
}
