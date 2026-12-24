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
    setTooltip ("The tape moves under the head in the middle. Drag the tape or scroll to move it, click a spot to bring it "
                "to the head, Cmd-scroll to zoom. Click a lane to select its track. Drag a piece on the selected track "
                "to slide it, or Cmd-drag to copy it there. It replaces whatever it lands on; with SNAP on bars it lands on bar lines "
                "(Option for anywhere).");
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

        // takes, with their waveform (one being slid is drawn last, on top of what it's moving over)
        auto drawTake = [&] (int t, const TapeEngine::Take& take, int64_t offset, bool sliding)
        {
            const auto lane = laneRect (t).reduced (0.0f, 4.0f);
            if ((double) (take.end + offset) < v0 || (double) (take.start + offset) > v1)
                return;
            const bool active = (t == selected || all) && target.isValid()
                                && take.start < target.end && take.end > target.start;
            const auto colour = active || sliding ? takeBlue : (t == selected ? takeOrange : takeGrey);
            const float x0t = sampleToX ((double) (take.start + offset)), x1t = sampleToX ((double) (take.end + offset));
            const auto r = juce::Rectangle<float> (x0t, lane.getY(), std::max (2.0f, x1t - x0t), lane.getHeight());
            if (sliding)
            {
                g.setColour (laneBgSel);   // hide what it would replace
                g.fillRect (r);
            }
            g.setColour (colour.withAlpha (0.22f));
            g.fillRoundedRectangle (r, 3.0f);

            // the take's own audio (read from where it is now while it's being slid)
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
            g.setColour (colour);
            g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
        };

        const bool sliding = drag == Drag::slide && dragMoved && slideTake >= 0
                             && slideTake < (int) engine.takes[(size_t) selected].size();
        const bool copying = sliding && juce::ModifierKeys::currentModifiers.isCommandDown();
        for (int t = 0; t < TapeEngine::numTracks; ++t)
        {
            const auto& list = engine.takes[(size_t) t];
            for (int i = 0; i < (int) list.size(); ++i)
                if (! (sliding && ! copying && t == selected && i == slideTake))
                    drawTake (t, list[(size_t) i], 0, false);
        }
        if (sliding)
        {
            const auto take = engine.takes[(size_t) selected][(size_t) slideTake];
            if (! copying)
            {
                const auto lane = laneRect (selected).reduced (0.0f, 4.0f);
                g.setColour (takeOrange.withAlpha (0.35f));   // where it was
                g.drawRect (juce::Rectangle<float> (sampleToX ((double) take.start), lane.getY(),
                                                    sampleToX ((double) take.end) - sampleToX ((double) take.start), lane.getHeight()), 1.0f);
            }
            drawTake (selected, take, slidePreview - take.start, true);
        }

        // with ALL TRACKS, the stretch a DELETE or SPLIT acts on, outlined across every lane
        if (target.isValid() && all)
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

void TakeLanes::mouseDown (const juce::MouseEvent& e)
{
    drag = Drag::none;
    dragMoved = false;
    dragStartX = (float) e.x;
    dragStartPosition = engine.getPositionSamples();
    if (e.y >= ruler)
        owner.selectTrack (laneAt ((float) e.y));
    if (e.x < gutter)
        return;

    const int t = owner.getSelectedTrack();
    if (e.y >= ruler && engine.isFullyStopped())
    {
        const int i = editing.takeAt (t, (int64_t) xToSample ((float) e.x));
        if (i >= 0)
        {
            drag = Drag::slide;
            slideTake = i;
            slideStart = slidePreview = engine.takes[(size_t) t][(size_t) i].start;
            return;
        }
    }
    drag = Drag::scrub;
}

void TakeLanes::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == Drag::none)
        return;
    if (! dragMoved && std::abs (e.getDistanceFromDragStartX()) < 3)
        return;
    dragMoved = true;
    const double delta = (double) ((float) e.x - dragStartX) * samplesPerPixel();

    if (drag == Drag::scrub)
    {
        engine.locateTo (dragStartPosition - delta);   // the tape follows the hand
        return;
    }

    setMouseCursor (e.mods.isCommandDown() ? juce::MouseCursor::CopyingCursor : juce::MouseCursor::DraggingHandCursor);
    const int t = owner.getSelectedTrack();
    const auto limits = editing.slideLimits (t, slideTake);
    auto start = (double) slideStart + delta;
    if (owner.snapMode() == SnapMode::bars && ! e.mods.isAltDown())
        start = engine.nearestBarLine (start);
    slidePreview = juce::jlimit (limits.start, limits.end, (int64_t) std::llround (start));
    repaint();
}

void TakeLanes::mouseUp (const juce::MouseEvent& e)
{
    if (! dragMoved && e.x >= gutter)
        engine.locateTo (xToSample ((float) e.x));   // a click brings that spot to the head
    else if (drag == Drag::slide && dragMoved)
        editing.slide (owner.getSelectedTrack(), slideTake, slidePreview, e.mods.isCommandDown());   // Cmd: copy
    setMouseCursor (juce::MouseCursor::NormalCursor);
    drag = Drag::none;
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

    deleteButton.setTooltip ("Delete (Delete key): blank the piece under the head. With ALL TRACKS, that stretch on every track.");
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
    editing.remove (activeRange(), allTracks() ? TapeEditing::allTracks : selected);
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
    lanes.refresh();

    const bool stopped = engine.isFullyStopped();
    const auto at = head();
    const auto range = activeRange();
    const bool all = allTracks();

    allButton.setToggleState (all, juce::dontSendNotification);   // lit while Shift is held, too
    deleteButton.setEnabled (stopped && range.isValid());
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
    info.setText (text, juce::dontSendNotification);
    hint.setText (! stopped ? "Stop the tape to edit" : juce::String(), juce::dontSendNotification);
}

bool TapeEditor::keyPressed (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    const auto code = key.getKeyCode();
    if (key == juce::KeyPress::escapeKey)
    {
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
