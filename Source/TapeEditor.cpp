#include "TapeEditor.h"
#include "PortaLookAndFeel.h"

namespace
{
    const juce::Colour takeGrey   { 0xff6b7178 };
    const juce::Colour takeOrange { 0xffff9a3c };
    const juce::Colour takeBlue   { 0xff4aa3ff };
    const juce::Colour laneBg     { 0xff17191b };
    const juce::Colour laneBgSel  { 0xff23272b };
    const juce::Colour laneText    { 0xffeef0f2 };   // the lanes are always dark, whatever the panel
    const juce::Colour laneTextDim { 0xffa3a9b0 };
}

//==============================================================================
TakeLanes::TakeLanes (TapeEngine& e, TapeEditing& ed, TapeEditor& o) : engine (e), editing (ed), owner (o)
{
    setTooltip ("The tape moves under the head in the middle. Drag the ruler or scroll to move it, click a spot to bring it "
                "to the head, Cmd-scroll to zoom. Drag on empty tape to select pieces (Shift adds), or click a piece; "
                "Shift-click adds or removes one. Drag selected pieces to move them, Cmd-drag to copy them. They replace "
                "whatever they land on; with SNAP on bars they land on bar lines (Option for anywhere).");
}

float TakeLanes::headX() const
{
    return (float) gutter + (float) (getWidth() - gutter) * 0.5f;
}

double TakeLanes::samplesPerPixel() const
{
    return secondsAcross * TapeEngine::tapeRate / std::max (1, getWidth() - gutter);
}

double TakeLanes::viewStart() const
{
    return xToSample ((float) gutter);
}

juce::Rectangle<float> TakeLanes::laneRect (int t) const
{
    const float laneH = (float) (getHeight() - ruler) / (float) TapeEngine::numTracks;
    return { 0.0f, (float) ruler + laneH * (float) t, (float) getWidth(), laneH };
}

int TakeLanes::laneAt (float y) const
{
    const float laneH = (float) (getHeight() - ruler) / (float) TapeEngine::numTracks;
    return juce::jlimit (0, TapeEngine::numTracks - 1, (int) ((y - (float) ruler) / laneH));
}

void TakeLanes::zoomBy (double factor)
{
    secondsAcross = juce::jlimit (2.0, 600.0, secondsAcross * factor);
    repaint();
}

void TakeLanes::refresh()
{
    position = engine.getPositionSamples();
    repaint();
}

float TakeLanes::peakIn (int track, int64_t from, int64_t to) const
{
    from = std::max<int64_t> (0, from);
    to = std::min (engine.getTapeLength() - 4, to);
    if (to <= from)
        return 0.0f;
    const int numCh = engine.track (track).stereo.load() ? 2 : 1;
    const auto step = std::max<int64_t> (1, (to - from) / 48);   // a sample of the span is plenty to draw
    float peak = 0.0f;
    for (int c = 0; c < numCh; ++c)
    {
        const float* d = engine.trackData (track, c);
        for (auto i = from; i < to; i += step)
            peak = std::max (peak, std::abs (d[i]));
    }
    return peak;
}

void TakeLanes::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour (laneBg);
    g.fillRoundedRectangle (bounds, 4.0f);

    const int selected = owner.getSelectedTrack();
    const bool all = owner.allTracks();
    const auto spp = samplesPerPixel();
    const double v0 = viewStart(), v1 = xToSample ((float) getWidth());
    const auto area = bounds.withTrimmedLeft ((float) gutter);
    const int64_t at = editing.headPosition();
    const auto target = owner.activeRange();

    {
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (area.toNearestInt());

        // lanes
        for (int t = 0; t < TapeEngine::numTracks; ++t)
        {
            g.setColour (t == selected || all ? laneBgSel : laneBg);
            g.fillRect (laneRect (t).withTrimmedLeft ((float) gutter).reduced (0.0f, 1.0f));
        }

        // bar lines (or seconds when bars would crowd), numbered along the ruler
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 10.5f, juce::Font::bold));
        const double barLen = engine.barLengthSamples(), origin = engine.getClickOrigin();
        if (barLen / spp >= 10.0)
        {
            const int every = barLen / spp >= 40.0 ? 1 : (barLen / spp >= 20.0 ? 2 : 4);
            for (auto b = (int64_t) std::floor ((v0 - origin) / barLen); ; ++b)
            {
                const double s = origin + (double) b * barLen;
                if (s > v1)
                    break;
                if (s < 0.0 || b % every != 0)
                    continue;
                const float x = sampleToX (s);
                g.setColour (juce::Colours::white.withAlpha (0.07f));
                g.fillRect (x, (float) ruler, 1.0f, (float) (getHeight() - ruler));
                g.setColour (laneTextDim.withAlpha (0.8f));
                g.drawText (juce::String (b + 1), juce::Rectangle<float> (x + 3.0f, 2.0f, 40.0f, (float) ruler - 4.0f),
                            juce::Justification::centredLeft);
            }
        }
        else
        {
            const double secs = TapeEngine::tapeRate;
            const int every = spp * 60.0 < secs ? 5 : (spp * 15.0 < secs ? 15 : 60);
            for (auto k = (int64_t) std::floor (v0 / (secs * every)); ; ++k)
            {
                const double s = (double) k * every * secs;
                if (s > v1)
                    break;
                if (s < 0.0)
                    continue;
                const float x = sampleToX (s);
                g.setColour (juce::Colours::white.withAlpha (0.07f));
                g.fillRect (x, (float) ruler, 1.0f, (float) (getHeight() - ruler));
                g.setColour (laneTextDim.withAlpha (0.8f));
                const int total = (int) (k * every);
                g.drawText (juce::String (total / 60) + ":" + juce::String (total % 60).paddedLeft ('0', 2),
                            juce::Rectangle<float> (x + 3.0f, 2.0f, 50.0f, (float) ruler - 4.0f), juce::Justification::centredLeft);
            }
        }

        // off the reel at either end
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        const float xEnd = sampleToX ((double) (engine.getTapeLength() - 4)), x0 = sampleToX (0.0);
        if (xEnd < (float) getWidth())
            g.fillRect (xEnd, (float) ruler, (float) getWidth() - xEnd, (float) (getHeight() - ruler));
        if (x0 > (float) gutter)
            g.fillRect ((float) gutter, (float) ruler, x0 - (float) gutter, (float) (getHeight() - ruler));

        // pieces, with their waveform (ones being moved are drawn last, on top of what they're moving over)
        const bool hasSelection = ! owner.getSelection().empty();
        auto drawTake = [&] (int t, const TapeEngine::Take& take, int64_t offset, bool sliding)
        {
            const auto lane = laneRect (t).reduced (0.0f, 4.0f);
            if ((double) (take.end + offset) < v0 || (double) (take.start + offset) > v1)
                return;
            const bool chosen = owner.isSelected ({ t, take.start, take.end });
            // blue marks what DELETE acts on: the selection, or with none, the piece under the head
            const bool active = chosen || (! hasSelection && (t == selected || all) && target.isValid()
                                           && take.start < target.end && take.end > target.start);
            const auto colour = active || sliding ? takeBlue : (t == selected ? takeOrange : takeGrey);
            const float x0t = sampleToX ((double) (take.start + offset)), x1t = sampleToX ((double) (take.end + offset));
            const auto r = juce::Rectangle<float> (x0t, lane.getY(), std::max (2.0f, x1t - x0t), lane.getHeight());
            if (sliding)
            {
                g.setColour (laneBgSel);   // hide what it would replace
                g.fillRect (r);
            }
            g.setColour (colour.withAlpha (chosen || sliding ? 0.34f : 0.22f));
            g.fillRoundedRectangle (r, 3.0f);

            // the piece's own audio (read from where it is now while it's being moved)
            g.setColour (colour.withAlpha (0.9f));
            const float mid = r.getCentreY(), halfH = r.getHeight() * 0.42f;
            const int px0 = std::max ((int) std::floor (r.getX()), gutter), px1 = std::min ((int) std::ceil (r.getRight()), getWidth());
            for (int px = px0; px < px1; px += 2)
            {
                const auto s0 = (int64_t) xToSample ((float) px) - offset, s1 = (int64_t) xToSample ((float) px + 2.0f) - offset;
                const auto from = std::max (s0, take.start), to = std::min (s1, take.end);
                if (to <= from)
                    continue;
                const float hgt = std::max (0.75f, std::sqrt (std::min (1.0f, peakIn (t, from, to))) * halfH);
                g.fillRect ((float) px, mid - hgt, 1.25f, hgt * 2.0f);
            }
            g.setColour (chosen || sliding ? colour.brighter (0.5f) : colour);
            g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, chosen || sliding ? 2.0f : 1.0f);
        };

        const bool movingNow = drag == Drag::move && dragMoved && ! moving.empty();
        const bool copying = movingNow && juce::ModifierKeys::currentModifiers.isCommandDown();
        auto isMoving = [&] (int t, const TapeEngine::Take& take)
        {
            return movingNow && std::find (moving.begin(), moving.end(), TapeEditing::Piece { t, take.start, take.end }) != moving.end();
        };
        for (int t = 0; t < TapeEngine::numTracks; ++t)
            for (const auto& take : engine.takes[(size_t) t])
                if (copying || ! isMoving (t, take))
                    drawTake (t, take, 0, false);
        if (movingNow)
        {
            for (const auto& p : moving)
            {
                if (! copying)
                {
                    const auto lane = laneRect (p.track).reduced (0.0f, 4.0f);
                    g.setColour (takeOrange.withAlpha (0.35f));   // where it was
                    g.drawRect (juce::Rectangle<float> (sampleToX ((double) p.start), lane.getY(),
                                                        sampleToX ((double) p.end) - sampleToX ((double) p.start), lane.getHeight()), 1.0f);
                }
            }
            for (const auto& p : moving)
                drawTake (p.track, { p.start, p.end }, moveDelta, true);
        }

        // the selection box being drawn
        if (drag == Drag::box && dragMoved)
        {
            g.setColour (juce::Colours::white.withAlpha (0.07f));
            g.fillRect (box);
            g.setColour (juce::Colours::white.withAlpha (0.55f));
            g.drawRect (box, 1.0f);
        }

        // with ALL TRACKS, the stretch a DELETE or SPLIT acts on, outlined across every lane
        if (target.isValid() && all && ! hasSelection)
        {
            const float xa = sampleToX ((double) target.start), xb = sampleToX ((double) target.end);
            g.setColour (takeBlue.withAlpha (0.85f));
            for (int t = 0; t < TapeEngine::numTracks; ++t)
                if (all || t == selected)
                    g.drawRect (juce::Rectangle<float> (xa, laneRect (t).getY() + 2.0f, xb - xa, laneRect (t).getHeight() - 4.0f), 1.5f);
        }

        // the tape head
        const float x = headX();
        g.setColour (Porta::ledRed);
        g.fillRect (x - 1.0f, (float) ruler - 2.0f, 2.0f, (float) (getHeight() - ruler + 2));
        juce::Path tri;
        tri.addTriangle (x - 6.0f, 2.0f, x + 6.0f, 2.0f, x, (float) ruler - 2.0f);
        g.fillPath (tri);
    }

    // lane names in the gutter
    for (int t = 0; t < TapeEngine::numTracks; ++t)
    {
        const auto r = laneRect (t).withWidth ((float) gutter).reduced (8.0f, 1.0f);
        if (t == selected)
        {
            g.setColour (takeOrange);
            g.fillRect (2.0f, r.getY() + 4.0f, 3.0f, r.getHeight() - 8.0f);
        }
        g.setColour (t == selected || all ? laneText : laneTextDim);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (juce::String (t + 1), r.withHeight (r.getHeight() * 0.52f), juce::Justification::bottomLeft);
        g.setFont (juce::FontOptions (10.5f));
        g.drawText (owner.trackName (t), r.withTrimmedTop (r.getHeight() * 0.52f), juce::Justification::topLeft, true);
    }
}

std::vector<TapeEditing::Piece> TakeLanes::piecesIn (juce::Rectangle<float> r) const
{
    std::vector<TapeEditing::Piece> found;
    const auto t0 = (int64_t) xToSample (r.getX()), t1 = (int64_t) xToSample (r.getRight());
    for (int t = laneAt (r.getY()); t <= laneAt (r.getBottom()); ++t)
        for (const auto& take : engine.takes[(size_t) t])
            if (take.start < t1 && take.end > t0)
                found.push_back ({ t, take.start, take.end });
    return found;
}

void TakeLanes::mouseDown (const juce::MouseEvent& e)
{
    drag = Drag::none;
    dragMoved = false;
    dragStart = e.position;
    dragStartPosition = engine.getPositionSamples();
    moving.clear();
    moveDelta = 0;

    if (e.y < ruler)   // the ruler moves the tape
    {
        drag = Drag::scrub;
        return;
    }
    const int t = laneAt ((float) e.y);
    owner.selectTrack (t);
    if (e.x < gutter)
        return;

    const int i = editing.takeAt (t, (int64_t) xToSample ((float) e.x));
    if (i < 0)
    {
        // empty tape: a box selects what it touches (Shift adds to what's selected)
        drag = Drag::box;
        boxBase = e.mods.isShiftDown() ? owner.getSelection() : std::vector<TapeEditing::Piece> {};
        return;
    }

    const auto& take = engine.takes[(size_t) t][(size_t) i];
    const TapeEditing::Piece piece { t, take.start, take.end };
    if (e.mods.isShiftDown())
    {
        owner.toggleSelected (piece);
        return;
    }
    if (! owner.isSelected (piece))
        owner.setSelection ({ piece });
    if (engine.isFullyStopped())
    {
        drag = Drag::move;
        moving = owner.getSelection();
    }
}

void TakeLanes::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == Drag::none)
        return;
    if (! dragMoved && e.position.getDistanceFrom (dragStart) < 3.0f)
        return;
    dragMoved = true;
    const double delta = (double) (e.position.x - dragStart.x) * samplesPerPixel();

    if (drag == Drag::scrub)
    {
        engine.locateTo (dragStartPosition - delta);   // the tape follows the hand
        return;
    }

    if (drag == Drag::box)
    {
        box = juce::Rectangle<float> (dragStart, e.position).getIntersection (getLocalBounds().toFloat().withTrimmedLeft ((float) gutter)
                                                                                                  .withTrimmedTop ((float) ruler));
        auto chosen = boxBase;
        for (auto& p : piecesIn (box))
            if (std::find (chosen.begin(), chosen.end(), p) == chosen.end())
                chosen.push_back (p);
        owner.setSelection (std::move (chosen));
        repaint();
        return;
    }

    // moving the selection: its first piece snaps to bar lines with SNAP on bars (Option: anywhere)
    setMouseCursor (e.mods.isCommandDown() ? juce::MouseCursor::CopyingCursor : juce::MouseCursor::DraggingHandCursor);
    int64_t first = INT64_MAX;
    for (auto& p : moving)
        first = std::min (first, p.start);
    auto target = (double) first + delta;
    if (owner.snapMode() == SnapMode::bars && ! e.mods.isAltDown())
        target = engine.nearestBarLine (target);
    const auto limits = editing.moveLimits (moving);
    moveDelta = juce::jlimit (limits.start, limits.end, (int64_t) std::llround (target) - first);
    repaint();
}

void TakeLanes::mouseUp (const juce::MouseEvent& e)
{
    if (! dragMoved)
    {
        if (e.x >= gutter)
            engine.locateTo (xToSample ((float) e.x));   // a click brings that spot to the head
        if (drag == Drag::box && ! e.mods.isShiftDown())
            owner.setSelection ({});                      // and a click on empty tape lets go of the selection
    }
    else if (drag == Drag::move && moveDelta != 0)
    {
        const bool copy = e.mods.isCommandDown();
        if (editing.move (moving, moveDelta, copy))
        {
            auto moved = moving;   // the selection follows the pieces (or picks up the copies)
            for (auto& p : moved)
            {
                p.start += moveDelta;
                p.end += moveDelta;
            }
            owner.setSelection (std::move (moved));
        }
    }
    setMouseCursor (juce::MouseCursor::NormalCursor);
    drag = Drag::none;
    moving.clear();
    box = {};
    owner.refresh();
}

void TakeLanes::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.mods.isCommandDown())
    {
        zoomBy (w.deltaY > 0 ? 1.0 / 1.25 : 1.25);
        return;
    }
    const double amount = (double) (std::abs (w.deltaX) > std::abs (w.deltaY) ? -w.deltaX : -w.deltaY);
    engine.locateTo (engine.getPositionSamples() + amount * 300.0 * samplesPerPixel());
}

//==============================================================================
//==============================================================================
TapeEditor::TapeEditor (TapeEngine& e, TapeEditing& ed, Hooks h)
    : engine (e), editing (ed), hooks (std::move (h)), lanes (e, ed, *this)
{
    setWantsKeyboardFocus (true);
    addAndMakeVisible (lanes);

    info.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::bold));
    hint.setFont (juce::FontOptions (12.5f));
    hint.setJustificationType (juce::Justification::centredRight);
    for (auto* l : { &info, &hint })
        addAndMakeVisible (l);

    deleteButton.setTooltip ("Delete (Delete key): blank the selected pieces, or with none selected, the piece under the head "
                             "(with ALL TRACKS, that stretch on every track)");
    splitButton.setTooltip ("Split (S): cut the piece under the head in two there. With ALL TRACKS, every track's piece there.");
    joinButton.setTooltip ("Join (J): join the piece under the head to its nearest neighbour on either side");
    allButton.setTooltip ("Edit all eight tracks together (or hold Shift)");
    undoButton.setTooltip ("Undo the last edit (Cmd-Z)");

    deleteButton.onClick = [this] { doDelete(); };
    splitButton.onClick = [this] { doSplit(); };
    joinButton.onClick = [this] { doJoin(); };
    undoButton.onClick = [this] { doUndo(); };
    allButton.onClick = [this] { allLatched = ! allLatched; refresh(); };
    Porta::setLed (allButton, Porta::ledAmber);

    for (auto* b : { &splitButton, &joinButton, &deleteButton, &allButton, &undoButton })
    {
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }

    restyle();
    setSize (1000, 600);
    refresh();
    startTimerHz (30);
}

void TapeEditor::restyle()
{
    const auto& p = Porta::ui;
    info.setColour (juce::Label::textColourId, p.text);
    hint.setColour (juce::Label::textColourId, p.text.withAlpha (0.7f));
    repaint();
}

void TapeEditor::visibilityChanged()
{
    if (isShowing())
        refresh();
}

void TapeEditor::timerCallback()
{
    // runs all the time (the window's visibility doesn't reach this component), idle while hidden
    if (isShowing())
        refresh();
}

void TapeEditor::selectTrack (int t)
{
    selected = juce::jlimit (0, TapeEngine::numTracks - 1, t);
    refresh();
}

void TapeEditor::setSelection (std::vector<TapeEditing::Piece> pieces)
{
    selection = std::move (pieces);
    refresh();
}

bool TapeEditor::isSelected (const TapeEditing::Piece& p) const
{
    return std::find (selection.begin(), selection.end(), p) != selection.end();
}

void TapeEditor::toggleSelected (const TapeEditing::Piece& p)
{
    if (auto it = std::find (selection.begin(), selection.end(), p); it != selection.end())
        selection.erase (it);
    else
        selection.push_back (p);
    refresh();
}

void TapeEditor::selectAll()
{
    std::vector<TapeEditing::Piece> all;
    for (int t = 0; t < TapeEngine::numTracks; ++t)
        for (const auto& take : engine.takes[(size_t) t])
            all.push_back ({ t, take.start, take.end });
    setSelection (std::move (all));
}

bool TapeEditor::allTracks() const
{
    return allLatched || juce::ModifierKeys::currentModifiers.isShiftDown();
}

TapeEditing::Range TapeEditor::activeRange() const
{
    auto r = editing.takeRangeAt (selected, head());
    if (! r.isValid() && allTracks())
        for (int t = 0; t < TapeEngine::numTracks && ! r.isValid(); ++t)
            r = editing.takeRangeAt (t, head());
    return r;
}

void TapeEditor::doDelete()
{
    if (! selection.empty())
    {
        if (editing.remove (selection))
            selection.clear();
    }
    else
    {
        editing.remove (activeRange(), allTracks() ? TapeEditing::allTracks : selected);
    }
    refresh();
}

void TapeEditor::doSplit()
{
    editing.split (allTracks() ? TapeEditing::allTracks : selected, head());
    refresh();
}

void TapeEditor::doJoin()
{
    editing.join (selected, head());
    refresh();
}

void TapeEditor::doUndo()
{
    editing.undo();
    refresh();
}

void TapeEditor::jumpTake (int direction)
{
    const auto at = head();
    int64_t best = -1;
    for (int t = 0; t < TapeEngine::numTracks; ++t)
    {
        if (! allTracks() && t != selected)
            continue;
        for (const auto& take : engine.takes[(size_t) t])
        {
            if (direction < 0 && take.start < at && (best < 0 || take.start > best))
                best = take.start;
            if (direction > 0 && take.start > at && (best < 0 || take.start < best))
                best = take.start;
        }
    }
    if (best >= 0)
        engine.locateTo ((double) best);
}

void TapeEditor::jumpBar (int direction)
{
    const double len = engine.barLengthSamples(), origin = engine.getClickOrigin();
    const double bars = (engine.getPositionSamples() - origin) / len;
    const double target = direction < 0 ? std::ceil (bars - 1.0 - 1e-6) : std::floor (bars + 1.0 + 1e-6);
    engine.locateTo (std::max (0.0, origin + target * len));
}

void TapeEditor::refresh()
{
    // let go of pieces that aren't on the tape any more (undone, split, recorded over...)
    selection.erase (std::remove_if (selection.begin(), selection.end(), [this] (const TapeEditing::Piece& p) { return ! editing.exists (p); }),
                     selection.end());
    lanes.refresh();

    const bool stopped = engine.isFullyStopped();
    const auto at = head();
    const auto range = activeRange();
    const bool all = allTracks();

    allButton.setToggleState (all, juce::dontSendNotification);   // lit while Shift is held, too
    deleteButton.setEnabled (stopped && (range.isValid() || ! selection.empty()));
    bool canSplit = false;
    for (int t = 0; t < TapeEngine::numTracks; ++t)
        if (all || t == selected)
            if (const auto r = editing.takeRangeAt (t, at); r.isValid() && at > r.start)
                canSplit = true;
    splitButton.setEnabled (stopped && canSplit);
    joinButton.setEnabled (stopped && editing.takeAt (selected, at) >= 0 && engine.takes[(size_t) selected].size() >= 2);
    undoButton.setEnabled (stopped && editing.canUndo());
    undoButton.setButtonText (editing.canUndo() ? "UNDO " + editing.undoName().toUpperCase() : juce::String ("UNDO"));

    // what's under the head
    const auto& list = engine.takes[(size_t) selected];
    juce::String text = all ? juce::String ("ALL TRACKS") : "TRACK " + juce::String (selected + 1);
    if (const int i = editing.takeAt (selected, at); i >= 0)
        text << "   PIECE " << (i + 1) << " OF " << (int) list.size() << "   " << tapeLengthText (engine, list[(size_t) i].length());
    else
        text << "   " << (int) list.size() << (list.size() == 1 ? " PIECE" : " PIECES") << ", NONE UNDER THE HEAD";
    if (! selection.empty())
    {
        int tracks = 0;
        for (int t = 0; t < TapeEngine::numTracks; ++t)
            tracks += std::any_of (selection.begin(), selection.end(), [t] (const TapeEditing::Piece& p) { return p.track == t; }) ? 1 : 0;
        text = juce::String ((int) selection.size()) + (selection.size() == 1 ? " PIECE" : " PIECES") + " SELECTED"
             + (tracks > 1 ? " ON " + juce::String (tracks) + " TRACKS" : juce::String());
    }
    info.setText (text, juce::dontSendNotification);
    hint.setText (! stopped ? "Stop the tape to edit" : juce::String(), juce::dontSendNotification);
}

bool TapeEditor::keyPressed (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    const auto code = key.getKeyCode();
    if (key == juce::KeyPress::escapeKey)
    {
        if (! selection.empty())
        {
            setSelection ({});
            return true;
        }
        if (auto* w = findParentComponentOfClass<juce::DocumentWindow>())
            w->setVisible (false);
        return true;
    }
    if (key == juce::KeyPress::spaceKey)
    {
        if (engine.getMode() == TapeEngine::Mode::playing) engine.stop(); else engine.play();
        return true;
    }
    if (mods.isCommandDown())
    {
        if (code == 'Z' && ! mods.isShiftDown()) { doUndo(); return true; }
        if (code == 'A') { selectAll(); return true; }
        return false;
    }
    if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey) { doDelete(); return true; }
    if (code == juce::KeyPress::leftKey)  { if (mods.isAltDown()) jumpTake (-1); else jumpBar (-1); return true; }
    if (code == juce::KeyPress::rightKey) { if (mods.isAltDown()) jumpTake (1); else jumpBar (1); return true; }
    const auto c = juce::CharacterFunctions::toLowerCase (key.getTextCharacter());
    if (c == 's') { doSplit(); return true; }
    if (c == 'j') { doJoin(); return true; }
    if (c >= '1' && c <= '8') { selectTrack ((int) (c - '1')); return true; }
    if (c == '=' || c == '+') { lanes.zoomBy (1.0 / 1.5); return true; }
    if (c == '-') { lanes.zoomBy (1.5); return true; }
    return false;
}

void TapeEditor::paint (juce::Graphics& g)
{
    g.fillAll (Porta::ui.body);
    const auto p = keysPanel.toFloat();
    g.setColour (Porta::ui.bodyDark.darker (0.25f).withAlpha (0.7f));
    g.fillRoundedRectangle (p, 6.0f);
    g.setColour (Porta::ui.bodyLight.withAlpha (0.5f));
    g.drawRoundedRectangle (p.reduced (0.5f), 6.0f, 1.0f);
}

void TapeEditor::resized()
{
    auto r = getLocalBounds().reduced (12);
    auto top = r.removeFromTop (22);
    hint.setBounds (top.removeFromRight (240));
    info.setBounds (top);
    r.removeFromTop (6);

    keysPanel = r.removeFromBottom (60);
    r.removeFromBottom (10);
    lanes.setBounds (r);

    const int keyW = 92;
    auto row = keysPanel.reduced (10, 0).withSizeKeepingCentre (keysPanel.getWidth() - 20, 40);
    for (auto* b : { &splitButton, &joinButton, &deleteButton })
        b->setBounds (row.removeFromLeft (keyW).reduced (2));
    row.removeFromLeft (18);
    allButton.setBounds (row.removeFromLeft (116).reduced (2));
    undoButton.setBounds (row.removeFromRight (150).reduced (2));
}

//==============================================================================
TapeEditorWindow::TapeEditorWindow (TapeEngine& e, TapeEditing& ed, TapeEditor::Hooks h)
    : juce::DocumentWindow ("Edit Tape", Porta::ui.body, juce::DocumentWindow::closeButton)
{
    setUsingNativeTitleBar (true);
    editor = new TapeEditor (e, ed, std::move (h));
    setContentOwned (editor, true);
    setResizable (true, false);
    setResizeLimits (900, 480, 2400, 1400);
    centreWithSize (getWidth(), getHeight());
}

void TapeEditorWindow::show()
{
    setVisible (true);
    toFront (true);
    editor->grabKeyboardFocus();
}

void TapeEditorWindow::restyle()
{
    setBackgroundColour (Porta::ui.body);
    editor->restyle();
}
