#include "MainComponent.h"
#include "PortaLookAndFeel.h"
#include "CalibrationDialog.h"
#include "TapeEditor.h"

//==============================================================================
void LevelMeter::setLevels (float left, float right, bool stereo)
{
    levels[0] = std::max (left,  levels[0] * 0.85f);
    levels[1] = std::max (right, levels[1] * 0.85f);
    isStereo = stereo;
    repaint();
}

void LevelMeter::setColours (juce::Colour lit, juce::Colour dim)
{
    if (lit != litColour || dim != dimColour)
    {
        litColour = lit;
        dimColour = dim;
        repaint();
    }
}

void LevelMeter::paint (juce::Graphics& g)
{
    // A fluorescent bar-graph, always on a dark window (even when the counter is a lit LCD)
    auto r = getLocalBounds().toFloat();
    g.setColour (Porta::ui.displayBg.getPerceivedBrightness() > 0.5f ? juce::Colour (0xff0d0e0f) : Porta::ui.displayBg);
    g.fillRoundedRectangle (r, 2.0f);

    auto inner = r.reduced (2.0f);
    const int bars = isStereo ? 2 : 1;
    const float barWidth = (inner.getWidth() - (float) (bars - 1)) / (float) bars;
    constexpr int segments = 24;
    const float segH = inner.getHeight() / (float) segments;

    for (int b = 0; b < bars; ++b)
    {
        const float db = juce::Decibels::gainToDecibels (levels[b], -60.0f);
        const float norm = juce::jmap (db, -60.0f, 0.0f, 0.0f, 1.0f);
        const int lit = juce::roundToInt (norm * (float) segments);
        const float colX = inner.getX() + (float) b * (barWidth + 1.0f);

        for (int s = 0; s < segments; ++s)
        {
            auto seg = juce::Rectangle<float> (colX, inner.getBottom() - (float) (s + 1) * segH, barWidth, segH - 1.0f);
            // the top two segments (above about -5 dB) always light red as an overload warning
            const bool hot = s >= segments - 2;
            g.setColour (s < lit ? (hot ? Porta::vfdRed.brighter (0.4f) : litColour) : (hot ? Porta::vfdDim : dimColour));
            g.fillRect (seg);
        }
    }
}

//==============================================================================
namespace
{
    constexpr float vuFullScale = 1.4125375f;   // +3 VU, as a voltage ratio to 0 VU

    float vuDeflection (float vu)  { return std::pow (10.0f, vu / 20.0f) / vuFullScale; }

    // read and reset a sum of squares the audio thread accumulates
    float takeRms (std::atomic<float>& sum, int count)
    {
        const float s = sum.exchange (0.0f);
        return count > 0 ? std::sqrt (std::max (0.0f, s) / (float) count) : 0.0f;
    }
}

void VuMeter::push (float rms, float peak)
{
    const auto now = juce::Time::getMillisecondCounterHiRes();
    const double dt = lastMs > 0.0 ? juce::jlimit (0.0, 0.1, (now - lastMs) / 1000.0) : 0.0;
    lastMs = now;

    // the needle: a damped spring driven by the voltage (natural ~2.1 Hz, damping 0.8: ~300 ms, ~1.5% overshoot)
    const float target = juce::jmin (1.2f, rms / juce::Decibels::decibelsToGain (referenceDbfs) / vuFullScale);
    constexpr float w = juce::MathConstants<float>::twoPi * 2.1f, zeta = 0.8f;
    const float before = deflection;
    for (double t = 0.0; t < dt; t += 0.001)
    {
        velocity += (w * w * (target - deflection) - 2.0f * zeta * w * velocity) * 0.001f;
        deflection += velocity * 0.001f;
        if (deflection > 1.08f) { deflection = 1.08f; velocity = 0.0f; }   // the end stop
        if (deflection < 0.0f)  { deflection = 0.0f;  velocity = 0.0f; }
    }

    if (peak >= juce::Decibels::decibelsToGain (-3.0f))
        peakUntilMs = now + 600.0;
    const bool lit = now < peakUntilMs;

    if (std::abs (deflection - before) > 0.0005f || lit != peakLit)
    {
        peakLit = lit;
        repaint();
    }
}

void VuMeter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();

    // housing and a cream, backlit face
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (r.translated (0.0f, 1.5f), 4.0f);
    g.setColour (juce::Colour (0xff1c1917));
    g.fillRoundedRectangle (r, 4.0f);
    const auto face = r.reduced (3.0f);
    g.setGradientFill (juce::ColourGradient (Porta::ui.vuFace, face.getCentreX(), face.getBottom(),
                                             Porta::ui.vuFaceEdge, face.getCentreX(), face.getY() - face.getHeight() * 0.3f, true));
    g.fillRoundedRectangle (face, 2.5f);

    juce::Graphics::ScopedSaveState clip (g);
    g.reduceClipRegion (face.toNearestInt());

    // the scale is an arc around a pivot below the face
    const float sweep = 0.74f;   // radians either side of straight up
    const auto pivot = juce::Point<float> (face.getCentreX(), face.getBottom() + face.getHeight() * 0.32f);
    const float radius = std::min ((pivot.y - face.getY()) * 0.78f,                          // room for labels above
                                   (face.getWidth() * 0.5f - 14.0f) / std::sin (sweep));     // and at the ends
    auto angleFor = [sweep] (float d) { return -sweep + 2.0f * sweep * d; };
    auto at = [&] (float d, float rad) { return pivot.getPointOnCircumference (rad, angleFor (d)); };

    const auto ink = juce::Colour (0xff2a2420), red = juce::Colour (0xffc8321e);
    const float zero = vuDeflection (0.0f);
    juce::Path arc, redArc;
    arc.addCentredArc (pivot.x, pivot.y, radius, radius, 0.0f, angleFor (vuDeflection (-20.0f)), angleFor (zero), true);
    redArc.addCentredArc (pivot.x, pivot.y, radius + 1.5f, radius + 1.5f, 0.0f, angleFor (zero), angleFor (1.0f), true);
    g.setColour (ink);
    g.strokePath (arc, juce::PathStrokeType (1.0f));
    g.setColour (red);
    g.strokePath (redArc, juce::PathStrokeType (3.5f));

    const float small = juce::jlimit (6.5f, 9.0f, face.getHeight() * 0.13f);
    g.setFont (juce::FontOptions (small, juce::Font::bold));
    for (float vu : { -20.0f, -10.0f, -7.0f, -5.0f, -3.0f, -2.0f, -1.0f, 0.0f, 1.0f, 2.0f, 3.0f })
    {
        const float d = vuDeflection (vu);
        const bool major = vu == -20.0f || vu == -10.0f || vu == -5.0f || vu == 0.0f || vu == 3.0f;   // NOLINT: exact
        g.setColour (vu > 0.0f ? red : ink);
        g.drawLine (juce::Line<float> (at (d, radius), at (d, radius + (major ? 5.0f : 3.0f))), major ? 1.2f : 0.8f);
        if (major && face.getWidth() > 70.0f)
        {
            const auto c = at (d, radius + 10.5f);
            g.drawText (vu > 0.0f ? "+" + juce::String ((int) vu) : juce::String ((int) std::abs (vu)),
                        juce::Rectangle<float> (20.0f, small + 2.0f).withCentre (c), juce::Justification::centred);
        }
    }

    g.setColour (ink);
    g.setFont (juce::FontOptions (small * 1.35f, juce::Font::bold));
    g.drawText ("VU", juce::Rectangle<float> (40.0f, small * 1.5f).withCentre ({ face.getCentreX(), face.getBottom() - face.getHeight() * 0.30f }),
                juce::Justification::centred);
    if (caption.isNotEmpty())
    {
        g.setFont (juce::FontOptions (small * 1.15f, juce::Font::bold));
        g.drawText (caption, face.reduced (5.0f, 3.0f).removeFromTop (small * 1.5f), juce::Justification::topLeft);
    }

    // peak light, top right
    {
        auto dot = juce::Rectangle<float> (5.0f, 5.0f).withPosition (face.getRight() - 9.0f, face.getY() + 4.0f);
        if (peakLit)
        {
            g.setColour (Porta::ledRed.withAlpha (0.4f));
            g.fillEllipse (dot.expanded (2.0f));
        }
        g.setColour (peakLit ? Porta::ledRed : juce::Colour (0xff7a3a30));
        g.fillEllipse (dot);
    }

    // the needle, then the cover over its pivot
    g.setColour (juce::Colour (0xff1a1614));
    g.drawLine (juce::Line<float> (pivot, at (deflection, radius + 6.0f)), 1.3f);
    const auto cover = face.withTop (face.getBottom() - face.getHeight() * 0.16f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a332e), cover.getX(), cover.getY(),
                                             juce::Colour (0xff1c1917), cover.getX(), cover.getBottom(), false));
    g.fillRect (cover);

    // glass
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.18f), face.getX(), face.getY(),
                                             juce::Colours::transparentWhite, face.getX(), face.getCentreY(), false));
    g.fillRect (face.withHeight (face.getHeight() * 0.5f));
}

//==============================================================================
void drawSegmentText (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, float h,
                      juce::Colour lit, juce::Colour unlit)
{
    // segment bits: a top, b top right, c bottom right, d bottom, e bottom left, f top left, g middle
    auto bitsFor = [] (juce::juce_wchar c) -> int
    {
        switch (c)
        {
            case '0': return 0b0111111;  case '1': return 0b0000110;  case '2': return 0b1011011;
            case '3': return 0b1001111;  case '4': return 0b1100110;  case '5': return 0b1101101;
            case '6': return 0b1111101;  case '7': return 0b0000111;  case '8': return 0b1111111;
            case '9': return 0b1101111;  case '-': return 0b1000000;  default:  return 0;
        }
    };

    const float w = h * 0.52f, t = h * 0.13f, gap = h * 0.012f, slant = h * 0.09f, spacing = h * 0.16f;
    const float colonW = h * 0.26f, pointW = h * 0.20f;
    auto widthOf = [&] (juce::juce_wchar c) { return c == ':' ? colonW : c == '.' ? pointW : w; };

    float total = 0.0f;
    for (int i = 0; i < text.length(); ++i)
        total += widthOf (text[i]) + (i + 1 < text.length() ? spacing : 0.0f);
    float x = area.getCentreX() - (total + slant) * 0.5f;
    const float top = area.getCentreY() - h * 0.5f;

    // a point at height fraction y (0 top .. 1 bottom), leaning right towards the top
    auto at = [&] (float px, float yFrac) { return juce::Point<float> (px + slant * (1.0f - yFrac), top + yFrac * h); };

    auto horizontal = [&] (float x0, float yFrac)
    {
        juce::Path p;
        const float yo = t / h * 0.5f;
        auto l = at (x0 + gap, yFrac), r = at (x0 + w - gap, yFrac);
        p.startNewSubPath (l);
        p.lineTo (at (x0 + gap + t * 0.5f, yFrac - yo));
        p.lineTo (at (x0 + w - gap - t * 0.5f, yFrac - yo));
        p.lineTo (r);
        p.lineTo (at (x0 + w - gap - t * 0.5f, yFrac + yo));
        p.lineTo (at (x0 + gap + t * 0.5f, yFrac + yo));
        p.closeSubPath();
        return p;
    };
    auto vertical = [&] (float xc, float y0Frac, float y1Frac)
    {
        juce::Path p;
        const float g0 = y0Frac + gap / h, g1 = y1Frac - gap / h, tf = t / h * 0.5f;
        p.startNewSubPath (at (xc, g0));
        p.lineTo (at (xc + t * 0.5f, g0 + tf));
        p.lineTo (at (xc + t * 0.5f, g1 - tf));
        p.lineTo (at (xc, g1));
        p.lineTo (at (xc - t * 0.5f, g1 - tf));
        p.lineTo (at (xc - t * 0.5f, g0 + tf));
        p.closeSubPath();
        return p;
    };

    for (int i = 0; i < text.length(); ++i)
    {
        const auto c = text[i];
        if (c == ':' || c == '.')
        {
            const float d = t * 1.05f;
            g.setColour (lit);
            if (c == ':')
            {
                for (float yFrac : { 0.3f, 0.72f })
                    g.fillEllipse (juce::Rectangle<float> (d, d).withCentre (at (x + colonW * 0.5f, yFrac)));
            }
            else
            {
                g.fillEllipse (juce::Rectangle<float> (d, d).withCentre (at (x + pointW * 0.5f, 1.0f - t / h * 0.5f)));
            }
        }
        else
        {
            const int bits = bitsFor (c);
            const float half = 0.5f, edge = t / h * 0.5f;
            const juce::Path segs[7] = {
                horizontal (x, edge),                                    // a
                vertical (x + w - t * 0.5f, edge, half),                 // b
                vertical (x + w - t * 0.5f, half, 1.0f - edge),          // c
                horizontal (x, 1.0f - edge),                             // d
                vertical (x + t * 0.5f, half, 1.0f - edge),              // e
                vertical (x + t * 0.5f, edge, half),                     // f
                horizontal (x, half),                                    // g
            };
            for (int sgi = 0; sgi < 7; ++sgi)
            {
                g.setColour ((bits >> sgi) & 1 ? lit : unlit);
                g.fillPath (segs[sgi]);
            }
        }
        x += widthOf (c) + spacing;
    }
}

void SegmentCounter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (findColour (juce::Label::backgroundColourId));
    g.fillRect (r);
    g.setColour (findColour (juce::Label::outlineColourId));
    g.drawRect (r, 1.0f);
    const auto lit = findColour (juce::Label::textColourId);
    // a blank in front of the minutes shows as an unlit digit, '-' when counting before zero
    drawSegmentText (g, getText().replaceCharacter (' ', '!'), r, juce::jmin (r.getHeight() * 0.56f, r.getWidth() * 0.16f),
                     lit, lit.withAlpha (0.07f));
}

//==============================================================================
namespace
{
    juce::String formatCounter (double t)
    {
        const auto absT = std::abs (t);
        const int mins = (int) (absT / 60.0);
        const double secs = absT - mins * 60.0;
        return juce::String (t < 0.0 ? "-" : "") + juce::String (mins).paddedLeft ('0', 2) + ":"
             + juce::String (secs, 1).paddedLeft ('0', 4);
    }

}

juce::Array<int> PitchMarkers::visibleSteps() const
{
    juce::Array<int> steps;
    for (int st = (int) std::ceil (slider.getMinimum() - 1.0e-6); st <= (int) std::floor (slider.getMaximum() + 1.0e-6); ++st)
        steps.add (st);
    return steps;
}

float PitchMarkers::xForStep (int st) const
{
    // Slider and markers share the same x origin and width (see MainComponent::resized).
    return slider.getPositionOfValue ((double) st);
}

void PitchMarkers::paint (juce::Graphics& g)
{
    const double currentSt = slider.getValue();
    g.setFont (juce::FontOptions (12.0f));

    for (auto st : visibleSteps())
    {
        const float x = xForStep (st);
        const bool active = std::abs (currentSt - st) < 0.02;
        // labelled: unison, whole tone, fourth, fifth, octave
        const int a = std::abs (st);
        const bool landmark = a == 0 || a == 2 || a == 5 || a == 7 || a == 12;

        g.setColour (active ? Porta::ui.accent : Porta::ui.text.withAlpha (landmark ? 0.8f : 0.45f));
        g.drawLine (x, 0.0f, x, landmark ? 7.0f : 4.0f, active ? 2.0f : 1.0f);

        if (landmark || active)
        {
            const juce::String text = st == 0  ? juce::String ("0")
                                    : a == 12 ? juce::String (st > 0 ? "+1 oct" : "-1 oct")
                                              : (st > 0 ? "+" : "-") + juce::String (a) + " st";
            // keep the end labels inside the strip
            auto box = juce::Rectangle<float> (x - 26.0f, 7.0f, 52.0f, (float) getHeight() - 7.0f);
            auto just = juce::Justification::centredTop;
            if (box.getX() < 0.0f)                     { box.setX (0.0f); just = juce::Justification::topLeft; }
            if (box.getRight() > (float) getWidth())   { box.setX ((float) getWidth() - box.getWidth()); just = juce::Justification::topRight; }
            g.drawText (text, box, just);
        }
    }
}

void PitchMarkers::mouseDown (const juce::MouseEvent& e)
{
    int best = 0;
    float bestDist = 1.0e9f;
    for (auto st : visibleSteps())
    {
        const float d = std::abs (xForStep (st) - (float) e.x);
        if (d < bestDist) { bestDist = d; best = st; }
    }
    if (bestDist < 12.0f)
        slider.setValue ((double) best, juce::sendNotificationSync);
}

//==============================================================================
MasterStrip::MasterStrip (TapeEngine& e) : engine (e)
{
    title.setJustificationType (juce::Justification::centred);
    title.setFont (Porta::legend (14.0f));
    addAndMakeVisible (title);

    fader.setRange (0.0, 1.0);
    fader.setSkewFactor (0.5);
    fader.setValue (engine.masterLevel.load(), juce::dontSendNotification);
    fader.setDoubleClickReturnValue (true, 0.9);
    fader.onValueChange = [this] { engine.masterLevel = (float) fader.getValue(); };
    addAndMakeVisible (fader);
    addAndMakeVisible (meter);
    vuLeft.setCaption ("L");
    vuRight.setCaption ("R");
    addChildComponent (vuLeft);
    addChildComponent (vuRight);
}

void MasterStrip::restyle()
{
    fader.setColour (juce::Slider::thumbColourId, Porta::ui.capMaster);
    const bool needles = Porta::ui.needles;
    vuLeft.setVisible (needles);
    vuRight.setVisible (needles);
    meter.setVisible (! needles);
    resized();
    repaint();
}

void MasterStrip::syncFromEngine()
{
    fader.setValue (engine.masterLevel.load(), juce::dontSendNotification);
}

void MasterStrip::refresh()
{
    const float l = engine.outputPeak[0].exchange (0.0f), r = engine.outputPeak[1].exchange (0.0f);
    meter.setLevels (l, r, true);
    {
        const int n = engine.outputSumCount.exchange (0);
        const float rmsL = takeRms (engine.outputSumSquares[0], n), rmsR = takeRms (engine.outputSumSquares[1], n);
        if (vuLeft.isVisible())
        {
            vuLeft.push (rmsL, l);
            vuRight.push (rmsR, r);
        }
    }

    // same scheme as the channels: green while playing, red while anything is recording
    bool recording = false;
    if (engine.isRecordEngaged() && engine.getMode() == TapeEngine::Mode::playing)
        for (int t = 0; t < TapeEngine::numTracks; ++t)
            recording = recording || engine.track (t).armed.load();
    if (recording)
        meter.setColours (Porta::vfdRed, Porta::vfdDim);
    else
        meter.setColours (Porta::meterGreen, Porta::meterGreenDim);

    const auto now = juce::Time::getMillisecondCounterHiRes();
    if (std::max (l, r) >= 0.999f)
        clipUntilMs = now + 2000.0;   // hold the clip light for 2 s

    const bool lit = now < clipUntilMs;
    if (lit != clipLit)
    {
        clipLit = lit;
        repaint (clipArea);
    }
}

void MasterStrip::mouseDown (const juce::MouseEvent& e)
{
    if (clipArea.contains (e.getPosition()))
    {
        clipUntilMs = 0.0;
        clipLit = false;
        repaint (clipArea);
    }
}

void MasterStrip::resized()
{
    // Line the fader and meter up with the channel strips' faders.
    auto r = getLocalBounds().reduced (10);
    title.setBounds (r.removeFromTop (34));
    clipArea = r.removeFromTop (24);
    if (vuLeft.isVisible())
    {
        // L and R needles stacked in the space above the fader, which lines up with the channels' faders
        auto vus = r.removeFromTop (148 + 34);
        vuLeft.setBounds (vus.removeFromTop (62).withSizeKeepingCentre (std::min (vus.getWidth(), 116), 62));
        vus.removeFromTop (6);
        vuRight.setBounds (vus.removeFromTop (62).withSizeKeepingCentre (std::min (vus.getWidth(), 116), 62));
        r.removeFromBottom (62);
        fader.setBounds (r);
        return;
    }
    r.removeFromTop (148);   // keeps the fader level with the channel faders
    r.removeFromBottom (62);
    meter.setBounds (r.removeFromRight (30));
    r.removeFromRight (30);   // dB scale
    fader.setBounds (r);
}

void MasterStrip::paint (juce::Graphics& g)
{
    // a slightly darker section with a groove on its left, like the 424's master area
    g.setColour (Porta::ui.bodyDark.withAlpha (0.35f));
    g.fillRect (getLocalBounds().reduced (0, 4));
    g.setColour (Porta::ui.bodyDark);
    g.fillRect (0, 6, 1, getHeight() - 12);

    // clip light
    auto led = clipArea.withSizeKeepingCentre (64, 16).toFloat();
    auto dot = led.removeFromLeft (14.0f).withSizeKeepingCentre (9.0f, 9.0f);
    if (clipLit)
    {
        g.setColour (Porta::ledRed.withAlpha (0.35f));
        g.fillEllipse (dot.expanded (3.0f));
    }
    g.setColour (clipLit ? Porta::ledRed : Porta::ledRed.darker (0.8f).withSaturation (0.4f));
    g.fillEllipse (dot);
    g.setColour (Porta::ui.textDim);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawText ("CLIP", led.withTrimmedLeft (6.0f), juce::Justification::centredLeft);

    // dB scale beside the meter, using the meter's -60..0 dB mapping
    if (! meter.isVisible())
        return;
    const auto m = meter.getBounds().toFloat().reduced (0.0f, 2.0f);
    g.setFont (juce::FontOptions (10.5f));
    for (int db : { 0, -6, -12, -24, -36, -48 })
    {
        const float y = m.getBottom() - (float) (db + 60) / 60.0f * m.getHeight();
        g.setColour (Porta::ui.textDim);
        g.drawText (juce::String (db), juce::Rectangle<float> (m.getX() - 30.0f, y - 6.0f, 26.0f, 12.0f),
                    juce::Justification::centredRight);
        g.fillRect (m.getX() - 4.0f, y, 3.0f, 1.0f);
    }
}

//==============================================================================
TempoDisplay::TempoDisplay()
{
    setTooltip ("Click tempo. Drag up or down or scroll to change it (Shift for tenths), double-click to type it.");
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

void TempoDisplay::setBpm (double newBpm)
{
    if (! juce::approximatelyEqual (newBpm, bpm))
    {
        bpm = newBpm;
        repaint();
    }
}

void TempoDisplay::setLit (bool shouldBeLit)
{
    if (shouldBeLit != lit)
    {
        lit = shouldBeLit;
        repaint();
    }
}

void TempoDisplay::change (double newBpm)
{
    newBpm = juce::jlimit (Metronome::minBpm, Metronome::maxBpm, std::round (newBpm * 10.0) / 10.0);
    if (! juce::approximatelyEqual (newBpm, bpm))
    {
        bpm = newBpm;
        repaint();
        if (onChange)
            onChange (bpm);
    }
}

void TempoDisplay::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Porta::ui.displayBg);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (Porta::ui.bodyDark);
    g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);

    const auto colour = Porta::ui.display.withAlpha (lit ? 1.0f : 0.45f);
    auto label = r.removeFromBottom (16.0f);
    g.setColour (colour.withMultipliedAlpha (0.8f));
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 10.5f, juce::Font::bold));
    g.drawText ("BPM", label.translated (0.0f, -3.0f), juce::Justification::centred);

    if (editor == nullptr)
    {
        const bool whole = juce::approximatelyEqual (bpm, std::round (bpm));
        // three digit places, the unused ones showing unlit
        auto text = juce::String (bpm, whole ? 0 : 1);
        const int intDigits = text.upToFirstOccurrenceOf (".", false, false).length();
        text = juce::String::repeatedString ("!", juce::jmax (0, 3 - intDigits)) + text;
        drawSegmentText (g, text, r.withTrimmedTop (5.0f), whole ? 26.0f : 21.0f, colour, Porta::ui.display.withAlpha (0.07f));
    }
}

void TempoDisplay::mouseDown (const juce::MouseEvent&)
{
    dragStartBpm = bpm;
    dragging = true;
}

void TempoDisplay::mouseDrag (const juce::MouseEvent& e)
{
    const double perPixel = e.mods.isShiftDown() ? 0.1 / 3.0 : 1.0 / 3.0;
    double next = dragStartBpm - e.getDistanceFromDragStartY() * perPixel;
    if (! e.mods.isShiftDown())
        next = std::round (next);
    change (next);
}

void TempoDisplay::mouseUp (const juce::MouseEvent&)
{
    dragging = false;
}

void TempoDisplay::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const double step = e.mods.isShiftDown() ? 0.1 : 1.0;
    const double dir = (w.deltaY != 0.0f ? w.deltaY : w.deltaX) > 0.0f ? 1.0 : -1.0;
    change (e.mods.isShiftDown() ? bpm + dir * step : std::round (bpm) + dir * step);
}

void TempoDisplay::mouseDoubleClick (const juce::MouseEvent&)
{
    editor = std::make_unique<juce::TextEditor>();
    editor->setBounds (getLocalBounds().reduced (4).withTrimmedBottom (10));
    editor->setJustification (juce::Justification::centred);
    editor->setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 22.0f, juce::Font::bold));
    editor->setColour (juce::TextEditor::backgroundColourId, Porta::ui.displayBg);
    editor->setColour (juce::TextEditor::textColourId, Porta::ui.display);
    editor->setColour (juce::TextEditor::outlineColourId, Porta::ui.displayDim);
    editor->setColour (juce::TextEditor::focusedOutlineColourId, Porta::ui.display);
    editor->setInputRestrictions (5, "0123456789.");
    editor->setText (juce::String (bpm, juce::approximatelyEqual (bpm, std::round (bpm)) ? 0 : 1), false);
    editor->selectAll();
    editor->onReturnKey = [this] { finishEditing (true); };
    editor->onEscapeKey = [this] { finishEditing (false); };
    editor->onFocusLost = [this] { finishEditing (true); };
    addAndMakeVisible (*editor);
    editor->grabKeyboardFocus();
    repaint();
}

void TempoDisplay::finishEditing (bool apply)
{
    if (editor == nullptr)
        return;
    const auto text = editor->getText();
    // deleting the editor from inside its own callback isn't safe: do it after this returns
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<TempoDisplay> (this)]
    {
        if (safe != nullptr)
        {
            safe->editor.reset();
            safe->repaint();
        }
    });
    editor->onFocusLost = nullptr;
    if (apply && text.getDoubleValue() > 0.0)
        change (text.getDoubleValue());
}

//==============================================================================
LoopIndicator::LoopIndicator (TapeEngine& e, TapeAnalyser& a) : engine (e), analyser (a)
{
    setTooltip ("Drag the IN / OUT handles to resize the loop, drag inside it to move it, "
                "drag elsewhere to draw a new loop, click to move the tape there. Ticks mark the hits. "
                "The SNAP menu says where handles land: on bar lines (from the click's tempo), on hits, or anywhere. "
                "Hold Option to place freely, Shift for fine moves. "
                "Double-click inside the loop to clear it.");
    updateView();
}

const std::vector<float>& LoopIndicator::columnPeaks (int count)
{
    if (overview.get() != columnsFrom || (int) columns.size() != count
        || columnsStart != viewStart || columnsEnd != viewEnd)   // NOLINT: exact compare is the point
    {
        columnsFrom = overview.get();
        columnsStart = viewStart;
        columnsEnd = viewEnd;
        columns.assign ((size_t) count, 0.0f);
        if (overview != nullptr)
        {
            const double perColumn = (viewEnd - viewStart) / count;
            for (int i = 0; i < count; ++i)
                columns[(size_t) i] = overview->peakBetween (viewStart + i * perColumn, viewStart + (i + 1) * perColumn);
        }
    }
    return columns;
}

void LoopIndicator::pullFromEngine()
{
    position = engine.getPositionSamples();
    in = engine.getLoopInSample();
    out = engine.getLoopOutSample();
    enabled = engine.isLoopEnabled();
    valid = engine.hasValidLoop();
    recording = engine.isRecordEngaged();
    sos = engine.soundOnSound.load();
    passes = engine.getLoopPasses();
}

void LoopIndicator::refresh()
{
    if (const auto v = analyser.getVersion(); v != overviewVersion)
    {
        overviewVersion = v;
        overview = analyser.get();
        repaint();
    }

    const auto oldIn = in, oldOut = out;
    const bool oldValid = valid;
    const auto oldPos = position;
    const bool oldEnabled = enabled, oldRec = recording, oldSos = sos;
    const int oldPasses = passes;

    pullFromEngine();

    if (in != oldIn || out != oldOut || valid != oldValid)
        updateView();

    if (std::abs (position - oldPos) > 1.0 || in != oldIn || out != oldOut || valid != oldValid
        || enabled != oldEnabled || recording != oldRec || sos != oldSos || passes != oldPasses)
        repaint();
}

// The visible stretch of tape. Kept still during a drag so the handles don't run away.
void LoopIndicator::updateView()
{
    if (drag != Drag::none)
        return;

    const double rate = TapeEngine::tapeRate;
    if (valid)
    {
        const double len = (double) (out - in);
        const double pad = std::max (len * 0.5, 0.5 * rate);   // the loop fills about half the bar
        viewStart = (double) in - pad;
        viewEnd = (double) out + pad;
        if (viewStart < 0.0)
        {
            viewEnd -= viewStart;
            viewStart = 0.0;
        }
    }
    else
    {
        viewStart = 0.0;
        viewEnd = std::max ({ 10.0 * rate, engine.getRecordedSeconds() * rate * 1.05, position + rate });
    }
}

juce::Rectangle<float> LoopIndicator::barArea() const
{
    return getLocalBounds().toFloat().reduced (10.0f, 7.0f).withTrimmedBottom (17.0f);
}

double LoopIndicator::xToSample (float x) const
{
    const auto bar = barArea();
    return viewStart + (double) ((x - bar.getX()) / bar.getWidth()) * (viewEnd - viewStart);
}

float LoopIndicator::sampleToX (double sample) const
{
    const auto bar = barArea();
    return bar.getX() + (float) ((sample - viewStart) / (viewEnd - viewStart)) * bar.getWidth();
}

LoopIndicator::Drag LoopIndicator::hitTest (float x) const
{
    if (! valid)
        return Drag::create;

    const float xi = sampleToX ((double) in), xo = sampleToX ((double) out);
    const float di = std::abs (x - xi), dout = std::abs (x - xo);
    if (std::min (di, dout) <= 7.0f)
        return di <= dout ? Drag::in : Drag::out;
    if (x > xi && x < xo)
        return Drag::move;
    return Drag::create;
}

juce::Rectangle<float> LoopIndicator::snapArea() const
{
    const auto bar = barArea();
    return { bar.getRight() - 96.0f, bar.getY() + 1.0f, 96.0f, 15.0f };
}

juce::String LoopIndicator::getTooltip()
{
    if (snapArea().contains (getMouseXYRelative().toFloat()))
        return "Where loop marks land, from the keys or by dragging. Click to step through: "
               "HITS (drum hits or picked notes in what's recorded), BARS (the click's bar lines, from its tempo "
               "and time signature, even with the click off) and OFF. Hold Option to place a mark freely.";
    return SettableTooltipClient::getTooltip();
}

void LoopIndicator::mouseMove (const juce::MouseEvent& e)
{
    if (snapArea().contains (e.position))
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        if (hover != Drag::none)
        {
            hover = Drag::none;
            repaint();
        }
        return;
    }
    const auto h = hitTest ((float) e.x);
    setMouseCursor (h == Drag::in || h == Drag::out ? juce::MouseCursor::LeftRightResizeCursor
                  : h == Drag::move                 ? juce::MouseCursor::DraggingHandCursor
                                                    : juce::MouseCursor::CrosshairCursor);
    if (h != hover)
    {
        hover = h;
        repaint();
    }
}

void LoopIndicator::mouseExit (const juce::MouseEvent&)
{
    hover = Drag::none;
    repaint();
}

void LoopIndicator::mouseDown (const juce::MouseEvent& e)
{
    clickedSnap = snapArea().contains (e.position);
    if (clickedSnap)
    {
        // hits -> bars -> off -> hits
        const auto next = snapMode == SnapMode::hits ? SnapMode::bars : snapMode == SnapMode::bars ? SnapMode::off : SnapMode::hits;
        if (onSnapChange != nullptr)
            onSnapChange (next);
        else
            setSnapMode (next);
        return;
    }
    pullFromEngine();
    drag = hitTest ((float) e.x);
    dragMoved = false;
    dragStartX = (float) e.x;
    dragStartSample = xToSample ((float) e.x);
    dragStartIn = in;
    dragStartOut = out;
}

void LoopIndicator::mouseDrag (const juce::MouseEvent& e)
{
    if (clickedSnap)
        return;
    if (! dragMoved && std::abs (e.getDistanceFromDragStartX()) < 3)
        return;
    dragMoved = true;

    const auto bar = barArea();
    const double samplesPerPixel = (viewEnd - viewStart) / bar.getWidth();
    const double fine = e.mods.isShiftDown() ? 0.1 : 1.0;
    const auto delta = (int64_t) std::llround (((double) e.x - dragStartX) * samplesPerPixel * fine);
    const auto minLen = (int64_t) (TapeEngine::minLoopSeconds * TapeEngine::tapeRate);
    const auto lastSample = engine.getTapeLength() - 4;

    // pull a point onto the nearest bar line, or onto a hit within 8 pixels of it
    const bool free = e.mods.isAltDown() || e.mods.isShiftDown();
    const bool toBars = snapMode == SnapMode::bars && ! free;
    const bool snapping = snapMode == SnapMode::hits && overview != nullptr && ! free;
    const double radius = 8.0 * samplesPerPixel;
    snapped = false;
    auto snap = [&] (int64_t sample) -> int64_t
    {
        if (toBars)
        {
            snapped = true;
            return (int64_t) std::llround (engine.nearestBarLine ((double) sample));
        }
        if (snapping)
            if (auto* hit = overview->nearestHit ((double) sample, (double) sample - radius, (double) sample + radius))
            {
                snapped = true;
                return hit->sample;
            }
        return sample;
    };

    switch (drag)
    {
        case Drag::in:
            engine.setLoopPoints (std::min (snap (dragStartIn + delta), dragStartOut - minLen), dragStartOut);
            break;
        case Drag::out:
            engine.setLoopPoints (dragStartIn, std::max (snap (dragStartOut + delta), dragStartIn + minLen));
            break;
        case Drag::move:
        {
            // keep the length; whichever end is near a hit pulls the loop onto it
            const auto len = dragStartOut - dragStartIn;
            auto newIn = dragStartIn + delta;
            if (const auto s = snap (newIn); snapped)
                newIn = s;
            else if (const auto o = snap (newIn + len); snapped)
                newIn = o - len;
            newIn = juce::jlimit<int64_t> (0, lastSample - len, newIn);
            engine.setLoopPoints (newIn, newIn + len);
            break;
        }
        case Drag::create:
        {
            const auto a = snap ((int64_t) std::llround (dragStartSample));
            const bool startSnapped = snapped;
            const auto b = snap ((int64_t) std::llround (dragStartSample) + delta);
            snapped = snapped || startSnapped;
            engine.setLoopPoints (a, b);
            engine.setLoopEnabled (true);   // drawing a loop means you want to loop it
            break;
        }
        case Drag::none:
            break;
    }

    pullFromEngine();
    repaint();
}

void LoopIndicator::mouseUp (const juce::MouseEvent& e)
{
    if (clickedSnap)
    {
        clickedSnap = false;
        return;
    }
    if (! dragMoved)
        engine.locateTo (xToSample ((float) e.x));   // a click moves the tape there

    drag = Drag::none;
    snapped = false;
    pullFromEngine();
    updateView();
    repaint();
}

void LoopIndicator::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (snapArea().contains (e.position))
        return;
    pullFromEngine();
    const double s = xToSample ((float) e.x);
    if (valid && s > (double) in && s < (double) out)
    {
        engine.clearLoop();
        pullFromEngine();
        updateView();
        repaint();
    }
}

void LoopIndicator::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Porta::ui.displayBg);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (Porta::ui.bodyDark.darker (0.3f));
    g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);

    const auto bar = barArea();
    const float glow = enabled ? 1.0f : 0.45f;
    const double loopLen = (double) (out - in);
    const bool playheadInLoop = valid && position >= (double) in && position < (double) out;

    // The tape as a segmented waveform (peak level, scaled to the loudest point on the tape): lit inside the loop up to
    // the playhead, dimmer ahead of it, faint outside the loop. Blank tape shows as a thin line.
    const int segments = std::max (20, (int) (bar.getWidth() / 3.0f));
    const float segW = bar.getWidth() / (float) segments;
    const auto& peaks = columnPeaks (segments);
    for (int s = 0; s < segments; ++s)
    {
        const double centre = xToSample (bar.getX() + ((float) s + 0.5f) * segW);
        const bool inLoop = valid && centre >= (double) in && centre < (double) out;
        const float x = bar.getX() + (float) s * segW;

        g.setColour (Porta::ui.displayDim.withAlpha (inLoop ? 0.8f : 0.35f));
        g.fillRect (x, bar.getY(), segW - 1.0f, bar.getHeight());

        const float peak = peaks[(size_t) s];
        const float level = overview != nullptr && overview->loudest > 0.0f ? juce::jmin (1.0f, peak / overview->loudest) : 0.0f;
        const float h = std::max (2.0f, level * bar.getHeight());
        juce::Colour c = inLoop ? Porta::ui.display.withAlpha (0.5f * glow) : Porta::ui.display.withAlpha (0.28f);
        if (inLoop && playheadInLoop && centre <= position)
            c = Porta::ui.display.withAlpha (glow);
        g.setColour (c);
        g.fillRect (x, bar.getCentreY() - h * 0.5f, segW - 1.0f, h);
    }

    // hits: cream ticks along the bottom edge, when there's room to tell them apart
    if (overview != nullptr)
    {
        auto first = std::lower_bound (overview->hits.begin(), overview->hits.end(), viewStart,
                                       [] (const TapeOverview::Hit& h, double v) { return (double) h.sample < v; });
        auto last = std::lower_bound (first, overview->hits.end(), viewEnd,
                                      [] (const TapeOverview::Hit& h, double v) { return (double) h.sample < v; });
        if (std::distance (first, last) <= (long) (bar.getWidth() / 5.0f))
        {
            g.setColour (Porta::ui.text.withAlpha (0.6f));
            for (auto it = first; it != last; ++it)
                g.fillRect (sampleToX ((double) it->sample) - 0.5f, bar.getBottom() - 6.0f, 1.0f, 9.0f);
        }
    }

    // IN / OUT handles: amber brackets, brighter when hovered or dragged
    if (valid)
    {
        for (auto [sample, which] : { std::pair { (double) in, Drag::in }, std::pair { (double) out, Drag::out } })
        {
            const float x = sampleToX (sample);
            const bool hot = hover == which || drag == which || drag == Drag::move || drag == Drag::create;
            g.setColour (hot && snapped ? Porta::ui.text
                         : hot ? Porta::ui.accent.brighter (0.3f) : Porta::ui.accent.withAlpha (0.85f));
            g.fillRect (x - 1.5f, bar.getY() - 3.0f, 3.0f, bar.getHeight() + 6.0f);
            const float dir = which == Drag::in ? 1.0f : -1.0f;   // flags point into the loop
            juce::Path flag;
            flag.addTriangle (x, bar.getY() - 3.0f, x + dir * 7.0f, bar.getY() - 3.0f, x, bar.getY() + 4.0f);
            g.fillPath (flag);
        }
    }

    // playhead, or an arrow at the edge when it's out of view
    g.setColour (Porta::ui.text.withAlpha (0.9f));
    if (position >= viewStart && position <= viewEnd)
    {
        const float x = sampleToX (position);
        g.fillRect (x - 1.0f, bar.getY() - 2.0f, 2.0f, bar.getHeight() + 4.0f);
    }
    else
    {
        juce::Path arrow;
        const float y = bar.getCentreY();
        if (position < viewStart)
            arrow.addTriangle (bar.getX() - 7.0f, y, bar.getX() - 2.0f, y - 4.0f, bar.getX() - 2.0f, y + 4.0f);
        else
            arrow.addTriangle (bar.getRight() + 7.0f, y, bar.getRight() + 2.0f, y - 4.0f, bar.getRight() + 2.0f, y + 4.0f);
        g.fillPath (arrow);
    }

    // SNAP label, top right, in the display's red on a patch of the display so the waveform doesn't show through
    {
        const auto area = snapArea();
        g.setColour (Porta::ui.displayBg.withAlpha (0.85f));
        g.fillRect (area);
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::bold));
        g.setColour (Porta::ui.display);
        g.drawText (snapMode == SnapMode::hits ? "SNAP: HITS" : snapMode == SnapMode::bars ? "SNAP: BARS" : "SNAP: OFF",
                    area.withTrimmedRight (3.0f), juce::Justification::centredRight);
    }

    // text row: in / status / out
    auto text = getLocalBounds().toFloat().reduced (10.0f, 3.0f).removeFromBottom (15.0f);
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::bold));
    g.setColour (Porta::ui.display.withAlpha (enabled ? 0.95f : 0.6f));

    if (! valid)
    {
        g.drawText (in >= 0 && out >= 0 ? "LOOP TOO SHORT - DRAG TO DRAW A NEW ONE" : "DRAG HERE TO DRAW A LOOP",
                    text, juce::Justification::centred);
        return;
    }

    g.drawText ("IN " + formatCounter (engine.getLoopInCounterSeconds()), text, juce::Justification::centredLeft);
    g.drawText (formatCounter (engine.getLoopOutCounterSeconds()) + " OUT", text, juce::Justification::centredRight);

    const auto lenText = tapeLengthText (engine, (int64_t) loopLen);
    juce::String state = drag != Drag::none && dragMoved ? "LENGTH " + lenText + (snapped ? "  SNAP" : "")
                       : ! enabled ? "LOOP OFF  " + lenText
                       : recording ? (sos ? "LAYER " + juce::String (passes + 1) : "REPLACING")
                       : (position < (double) in ? "BEFORE LOOP" : (position >= (double) out ? "AFTER LOOP" : "LOOPING  " + lenText));
    g.drawText (state, text, juce::Justification::centred);
}

//==============================================================================
TapeTimeline::TapeTimeline (TapeEngine& e) : engine (e)
{
    setTooltip ("The whole tape. Click to move the tape there, drag the playhead to scrub. "
                "Drag across the tape to draw a loop, or drag a loop edge to move it (Shift for finer steps). "
                "Double-click inside the loop to clear it.");
}

void TapeTimeline::refresh()
{
    const double rate = TapeEngine::tapeRate;
    const auto newPos = engine.getPositionSamples();
    const auto newRec = (double) engine.getRecordedSeconds() * rate;
    const auto newIn = engine.getLoopInSample(), newOut = engine.getLoopOutSample();
    const bool newValid = engine.hasValidLoop(), newOn = engine.isLoopEnabled();
    const bool newRecording = engine.isRecordEngaged() && engine.getMode() == TapeEngine::Mode::playing;
    const double newZero = engine.getZeroSamples();

    juce::ignoreUnused (rate);
    const double newViewEnd = (double) engine.getTapeLength();   // always the whole tape

    // recorded sections
    bool audioChanged = false;
    if (newRecording)
    {
        // the tape is being written: mark what the heads have passed over (forward moves only,
        // so a loop wrap doesn't paint the whole stretch in between)
        if (newPos > position && newPos - position < 2.0 * rate)
            audioChanged = (markRecording (position, newPos), true);
    }
    else
    {
        for (int t = 0; t < TapeEngine::numTracks; ++t)
        {
            const auto& tr = engine.track (t);
            if (! scannedOnce || tr.audioGeneration.load() != scannedGeneration[(size_t) t]
                || tr.extent.load() != scannedExtent[(size_t) t])
            {
                rescanTrack (t);
                audioChanged = true;
            }
        }
        scannedOnce = true;
    }

    if (audioChanged || std::abs (newPos - position) > 1.0 || newRec != recorded || newIn != in || newOut != out
        || newValid != loopValid || newOn != loopOn || newRecording != recording || newZero != zero
        || newViewEnd != viewEnd)
    {
        position = newPos; recorded = newRec; in = newIn; out = newOut;
        loopValid = newValid; loopOn = newOn; recording = newRecording; zero = newZero; viewEnd = newViewEnd;
        repaint();
    }
}

void TapeTimeline::rescanTrack (int t)
{
    auto& tr = engine.track (t);
    scannedGeneration[(size_t) t] = tr.audioGeneration.load();
    scannedExtent[(size_t) t] = tr.extent.load();

    const auto numBuckets = (size_t) (engine.getTapeLength() / bucketSamples + 1);
    auto& marks = hasAudio[(size_t) t];
    marks.assign (numBuckets, 0);

    const auto end = std::min (scannedExtent[(size_t) t] + 1, engine.getTapeLength());
    const int channels = tr.stereo.load() ? 2 : 1;
    for (int c = 0; c < channels; ++c)
    {
        const float* data = engine.trackData (t, c);
        for (int64_t start = 0; start < end; start += bucketSamples)
        {
            auto& mark = marks[(size_t) (start / bucketSamples)];
            if (mark != 0)
                continue;
            const auto n = (int) std::min<int64_t> (bucketSamples, end - start);
            const auto range = juce::FloatVectorOperations::findMinAndMax (data + start, n);
            if (std::max (-range.getStart(), range.getEnd()) > 1.0e-4f)   // about -80 dB
                mark = 1;
        }
    }
}

void TapeTimeline::markRecording (double from, double to)
{
    const auto numBuckets = (size_t) (engine.getTapeLength() / bucketSamples + 1);
    for (int t = 0; t < TapeEngine::numTracks; ++t)
    {
        if (! engine.track (t).armed.load())
            continue;
        auto& marks = hasAudio[(size_t) t];
        if (marks.size() != numBuckets)
            marks.assign (numBuckets, 0);
        for (auto b = (size_t) (from / bucketSamples); b <= (size_t) (to / bucketSamples) && b < numBuckets; ++b)
            marks[b] = 1;
    }
}

juce::Rectangle<float> TapeTimeline::barArea() const
{
    return getLocalBounds().toFloat().reduced (8.0f, 0.0f).withTrimmedTop (5.0f).withHeight (24.0f);
}

double TapeTimeline::xToSample (float x) const
{
    const auto bar = barArea();
    return juce::jlimit (0.0, viewEnd, (double) ((x - bar.getX()) / bar.getWidth()) * viewEnd);
}

float TapeTimeline::sampleToX (double sample) const
{
    const auto bar = barArea();
    return bar.getX() + (float) (sample / viewEnd) * bar.getWidth();
}

TapeTimeline::Drag TapeTimeline::hitTest (float x) const
{
    constexpr float grab = 6.0f;
    if (loopValid)
    {
        const float di = std::abs (x - sampleToX ((double) in)), dout = std::abs (x - sampleToX ((double) out));
        if (std::min (di, dout) <= grab)
            return di <= dout ? Drag::in : Drag::out;
    }
    if (std::abs (x - sampleToX (std::min (position, viewEnd))) <= grab)
        return Drag::scrub;
    return Drag::create;
}

void TapeTimeline::mouseMove (const juce::MouseEvent& e)
{
    const auto h = hitTest ((float) e.x);
    setMouseCursor (h == Drag::in || h == Drag::out ? juce::MouseCursor::LeftRightResizeCursor
                  : h == Drag::scrub                ? juce::MouseCursor::DraggingHandCursor
                                                    : juce::MouseCursor::CrosshairCursor);
}

void TapeTimeline::mouseDown (const juce::MouseEvent& e)
{
    refresh();
    drag = hitTest ((float) e.x);
    dragMoved = false;
    dragStartX = (float) e.x;
    dragStartSample = xToSample ((float) e.x);
    dragStartIn = in;
    dragStartOut = out;
    if (drag == Drag::scrub)
        engine.locateTo (dragStartSample);   // ignored while recording
}

void TapeTimeline::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == Drag::scrub)
    {
        engine.locateTo (xToSample ((float) e.x));
        return;
    }
    if (! dragMoved && std::abs (e.getDistanceFromDragStartX()) < 3)
        return;
    dragMoved = true;

    const double samplesPerPixel = viewEnd / barArea().getWidth();
    const double fine = e.mods.isShiftDown() ? 0.1 : 1.0;
    const auto delta = (int64_t) std::llround (((double) e.x - dragStartX) * samplesPerPixel * fine);
    const auto minLen = (int64_t) (TapeEngine::minLoopSeconds * TapeEngine::tapeRate);
    const bool toBars = snapMode == SnapMode::bars && ! e.mods.isAltDown();
    auto snap = [&] (double sample) { return (int64_t) std::llround (toBars ? engine.nearestBarLine (sample) : sample); };

    switch (drag)
    {
        case Drag::in:
            engine.setLoopPoints (std::min (snap ((double) (dragStartIn + delta)), dragStartOut - minLen), dragStartOut);
            break;
        case Drag::out:
            engine.setLoopPoints (dragStartIn, std::max (snap ((double) (dragStartOut + delta)), dragStartIn + minLen));
            break;
        case Drag::create:
            engine.setLoopPoints (snap (dragStartSample), snap (xToSample ((float) e.x)));
            engine.setLoopEnabled (true);   // drawing a loop means you want to loop it
            break;
        case Drag::scrub:
        case Drag::none:
            break;
    }
    refresh();
}

void TapeTimeline::mouseUp (const juce::MouseEvent& e)
{
    if (! dragMoved && drag != Drag::scrub)
        engine.locateTo (xToSample ((float) e.x));   // a click moves the tape there
    drag = Drag::none;
}

void TapeTimeline::mouseDoubleClick (const juce::MouseEvent& e)
{
    refresh();
    const double s = xToSample ((float) e.x);
    if (loopValid && s > (double) in && s < (double) out)
    {
        engine.clearLoop();
        refresh();
    }
}

void TapeTimeline::paint (juce::Graphics& g)
{
    const auto bar = barArea();
    const double rate = TapeEngine::tapeRate;

    // tape: dark track
    g.setColour (Porta::ui.displayBg);
    g.fillRoundedRectangle (bar.expanded (1.0f), 2.0f);

    // one lane per track, top to bottom, green where that track has audio
    {
        const auto numBuckets = (size_t) (engine.getTapeLength() / bucketSamples + 1);
        const float laneH = bar.getHeight() / (float) TapeEngine::numTracks;
        for (int t = 0; t < TapeEngine::numTracks; ++t)
        {
            const auto lane = juce::Rectangle<float> (bar.getX(), bar.getY() + laneH * (float) t, bar.getWidth(), laneH).reduced (0.0f, 0.4f);
            g.setColour (Porta::ui.display.withAlpha (0.0f).interpolatedWith (juce::Colours::white, 0.035f));
            g.fillRect (lane);
            const auto& marks = hasAudio[(size_t) t];
            size_t b = 0;
            while (b < numBuckets && b < marks.size())
            {
                if (! marks[b]) { ++b; continue; }
                size_t e = b + 1;
                while (e < marks.size() && marks[e])
                    ++e;
                const float x0 = sampleToX ((double) b * bucketSamples);
                const float x1 = std::max (x0 + 1.0f, sampleToX ((double) e * bucketSamples));
                g.setColour (Porta::meterGreen.withAlpha (0.9f));
                g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x0, lane.getY(), std::min (x1, bar.getRight()), lane.getBottom()));
                b = e;
            }
        }
    }

    // loop section: red brackets over the tape so the recorded colour still shows through
    if (loopValid)
    {
        auto loopArea = juce::Rectangle<float>::leftTopRightBottom (sampleToX ((double) in), bar.getY(),
                                                                   std::max (sampleToX ((double) in) + 2.0f, sampleToX ((double) out)), bar.getBottom());
        g.setColour (Porta::vfdRed.withAlpha (loopOn ? 0.3f : 0.15f));
        g.fillRect (loopArea);
        g.setColour (Porta::vfdRed.withAlpha (loopOn ? 1.0f : 0.5f));
        g.fillRect (loopArea.removeFromTop (2.0f));
        g.fillRect (loopArea.removeFromBottom (2.0f));
    }

    // time ticks and labels, counted from the zero mark like the counter
    const double viewSeconds = viewEnd / rate;
    const double tickSeconds = viewSeconds <= 120.0 ? 10.0 : viewSeconds <= 300.0 ? 30.0 : 60.0;
    g.setFont (juce::FontOptions (10.0f));
    for (double t = 0.0; t <= viewSeconds + 0.001; t += tickSeconds)
    {
        const float x = sampleToX (t * rate);
        const bool major = std::fmod (t, tickSeconds * 3.0) < 0.001;
        g.setColour (Porta::ui.text.withAlpha (major ? 0.6f : 0.3f));
        g.fillRect (x - 0.5f, bar.getBottom() + 1.0f, 1.0f, major ? 4.0f : 2.0f);
        if (major)
        {
            const double counterT = t - zero / rate;
            const auto label = formatCounter (counterT).upToLastOccurrenceOf (".", false, false);
            // keep the end labels inside the component
            auto box = juce::Rectangle<float> (x - 30.0f, bar.getBottom() + 4.0f, 60.0f, 12.0f);
            auto just = juce::Justification::centred;
            if (box.getX() < 0.0f)                      { box.setX (0.0f); just = juce::Justification::centredLeft; }
            if (box.getRight() > (float) getWidth())    { box.setX ((float) getWidth() - 60.0f); just = juce::Justification::centredRight; }
            g.drawText (label, box, just);
        }
    }

    // zero mark (only if set somewhere other than the start)
    if (zero > 0.0 && zero <= viewEnd)
    {
        const float x = sampleToX (zero);
        g.setColour (Porta::ledAmber.withAlpha (0.8f));
        g.fillRect (x - 0.5f, bar.getY(), 1.0f, bar.getHeight());
    }

    // playhead: line with a triangle on top, red while recording
    const float x = sampleToX (std::min (position, viewEnd));
    g.setColour (recording ? Porta::ledRed : Porta::ui.playhead);
    g.fillRect (x - 1.0f, bar.getY() - 1.0f, 2.0f, bar.getHeight() + 2.0f);
    juce::Path head;
    head.addTriangle (x - 4.5f, bar.getY() - 4.0f, x + 4.5f, bar.getY() - 4.0f, x, bar.getY() + 1.0f);
    g.fillPath (head);
}

//==============================================================================
//==============================================================================
ChannelStrip::ChannelStrip (TapeEngine& e, TapeLibrary::UiState& u, int i) : engine (e), ui (u), index (i)
{
    auto& tr = engine.track (index);

    number.setText (juce::String (index + 1), juce::dontSendNotification);
    number.setJustificationType (juce::Justification::centred);
    number.setFont (juce::FontOptions (28.0f, juce::Font::bold));
    addAndMakeVisible (number);
    vu.setCaption (juce::String (index + 1));
    addChildComponent (vu);

    // Track name: double-click to edit. Empty shows a dimmed "Track N".
    name.setJustificationType (juce::Justification::centred);
    name.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    name.setEditable (false, true, false);
    name.setTooltip ("Double-click to name this track");
    name.onEditorShow = [this]
    {
        if (auto* ed = name.getCurrentTextEditor())
        {
            ed->setText (ui.trackNames[(size_t) index], false);
            ed->setJustification (juce::Justification::centred);
            ed->selectAll();
        }
    };
    name.onTextChange = [this]
    {
        ui.trackNames[(size_t) index] = name.getText().trim();
        showName();
    };
    addAndMakeVisible (name);
    showName();

    // Item IDs are (first input channel + 1), so stereo pairs and mono inputs share one scheme.
    input.onChange = [this]
    {
        if (input.getSelectedId() > 0)
            engine.track (index).inputChannel = input.getSelectedId() - 1;
    };
    addAndMakeVisible (input);

    format.setClickingTogglesState (true);
    format.onClick = [this]
    {
        const bool wantStereo = format.getToggleState();
        if (! engine.setTrackStereo (index, wantStereo))
        {
            format.setToggleState (! wantStereo, juce::dontSendNotification);
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon,
                "Track " + juce::String (index + 1) + " can't change format",
                "Disarm the track, and erase it if it has audio on it, before switching mono/stereo.");
            return;
        }
        format.setButtonText (wantStereo ? "STEREO" : "MONO");
        rebuildInputMenu();
    };
    addAndMakeVisible (format);

    arm.setClickingTogglesState (true);
    Porta::setLed (arm, Porta::ledRed);
    arm.onClick = [this] { engine.track (index).armed = arm.getToggleState(); };
    addAndMakeVisible (arm);

    mute.setClickingTogglesState (true);
    Porta::setLed (mute, Porta::ledAmber);
    mute.onClick = [this] { engine.track (index).muted = mute.getToggleState(); };
    mute.setTooltip ("Mute this track");
    addAndMakeVisible (mute);

    solo.setClickingTogglesState (true);
    Porta::setLed (solo, Porta::ledYellow);
    solo.onClick = [this] { engine.track (index).soloed = solo.getToggleState(); };
    solo.setTooltip ("Solo: while any track is soloed, only soloed tracks play. "
                     "Live input on armed tracks is still heard.");
    addAndMakeVisible (solo);

    erase.onClick = [this]
    {
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::WarningIcon,
            "Erase track " + juce::String (index + 1) + "?",
            "This wipes the whole track. It can't be undone.", "Erase", "Cancel", this,
            juce::ModalCallbackFunction::create ([this] (int result)
            {
                if (result != 0 && ! engine.eraseTrack (index))
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon,
                                                            "Stop the tape first", "Tracks can only be erased while stopped.");
            }));
    };
    addAndMakeVisible (erase);

    pan.setRange (-1.0, 1.0);
    pan.setValue (tr.pan.load(), juce::dontSendNotification);
    pan.setDoubleClickReturnValue (true, 0.0);
    pan.onValueChange = [this] { engine.track (index).pan = (float) pan.getValue(); };

    // GAIN / EQ / COMP knobs: double-click returns each to its neutral spot; hover for the value
    auto setUpKnob = [this] (ChannelKnob& k, const juce::String& label, double lowest, double highest,
                             double neutral, std::function<juce::String (double)> text, std::function<juce::String()> tip)
    {
        k.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        k.setRange (lowest, highest);
        k.setDoubleClickReturnValue (true, neutral);
        k.textFromValueFunction = std::move (text);
        k.setPopupDisplayEnabled (true, true, getParentComponent() != nullptr ? getParentComponent() : this);
        k.describe = std::move (tip);
        addAndMakeVisible (k);
        knobLabels.push_back ({ &k, label });
    };
    setUpKnob (gain, "GAIN", -ChannelSettings::gainRangeDb, ChannelSettings::gainRangeDb, 0.0,
               [] (double v) { return std::abs (v) < 0.05 ? juce::String ("0 dB") : (v > 0.0 ? "+" : "") + juce::String (v, 1) + " dB"; },
               [this]
               {
                   return "GAIN  " + gain.getTextFromValue (gain.getValue())
                        + "\nTurns the track up or down (up to 20 dB either way) before LO CUT, EQ and COMP. Playback only.";
               });
    setUpKnob (eq, "EQ", -100.0, 100.0, 0.0,
               [] (double v)
               {
                   if (std::abs (v) < 0.5) return juce::String ("Flat");
                   return juce::String (v < 0.0 ? "Darker " : "Brighter ") + juce::String ((int) std::round (std::abs (v))) + "%";
               },
               [this]
               {
                   const double db = ChannelSettings::tiltRangeDb * eq.getValue() / 100.0;
                   const auto pivot = ChannelSettings::tiltPivots[(size_t) juce::jlimit (0, 2, engine.track (index).tonePivot.load())];
                   const auto hz = pivot >= 1000.0f ? juce::String (pivot / 1000.0f, 1) + " kHz" : juce::String ((int) pivot) + " Hz";
                   juce::String now = "EQ  " + eq.getTextFromValue (eq.getValue());
                   if (std::abs (db) >= 0.05)
                       now << "  (" << (db > 0 ? "+" : "-") << juce::String (std::abs (db), 1) << " dB at the top, "
                           << (db > 0 ? "-" : "+") << juce::String (std::abs (db), 1) << " dB at the bottom)";
                   return now + "\nTilts the sound around " + hz + ": left darker, right brighter. "
                                "Right-click to move the pivot (low, mid, high). Playback only.";
               });
    eq.onMenu = [this] { showPivotMenu(); };
    setUpKnob (comp, "COMP", 0.0, 100.0, 0.0, [] (double v) { return juce::String ((int) v) + "%"; },
               [this]
               {
                   auto& t = engine.track (index);
                   juce::String now = "COMP  " + juce::String ((int) comp.getValue()) + "%";
                   if (comp.getValue() > 0.0)
                       now << "  (turning down " << juce::String (t.gainReduction.load(), 1) << " dB now, makeup +"
                           << juce::String (t.settings().compMakeupDb, 1) << " dB)";
                   return now + "\nEvens out the level: further right holds loud and quiet parts closer together. "
                                "It keeps the track about as loud as with COMP off, so you can judge it by ear. "
                                "The amber lights beside it show how much it's turning down (1, 2, 4, 6, 10 dB). Playback only.";
               });
    knobLabels.push_back ({ &pan, "PAN" });
    pan.describe = [this]
    {
        const double v = pan.getValue();
        const auto where = std::abs (v) < 0.005 ? juce::String ("centre")
                                               : juce::String ((int) std::round (std::abs (v) * 100.0)) + "% " + (v < 0 ? "left" : "right");
        return juce::String (engine.track (index).stereo.load() ? "BALANCE  " : "PAN  ") + where;
    };

    gain.onValueChange = [this] { engine.track (index).gainDb = (float) gain.getValue(); };
    eq.onValueChange   = [this] { engine.track (index).tone = (float) (eq.getValue() / 100.0); };
    comp.onValueChange = [this] { engine.track (index).comp = (float) (comp.getValue() / 100.0); };

    loCut.setClickingTogglesState (true);
    Porta::setLed (loCut, Porta::ledGreen);
    loCut.setToggleState (tr.loCut.load(), juce::dontSendNotification);
    loCut.setTooltip ("Low cut: removes rumble and boom below 80 Hz (playback only)");
    loCut.onClick = [this] { engine.track (index).loCut = loCut.getToggleState(); };
    addAndMakeVisible (loCut);
    addAndMakeVisible (pan);

    fader.setRange (0.0, 1.0);
    fader.setSkewFactor (0.5);
    fader.setValue (tr.level.load(), juce::dontSendNotification);
    fader.setDoubleClickReturnValue (true, 0.8);
    fader.onValueChange = [this] { engine.track (index).level = (float) fader.getValue(); };
    addAndMakeVisible (fader);

    addAndMakeVisible (meter);
}

void ChannelStrip::setInputNames (const juce::StringArray& names)
{
    const bool firstTime = inputNames.isEmpty();
    inputNames = names;

    // default track N -> input N
    if (firstTime && index > 0)
        engine.track (index).inputChannel = index;

    rebuildInputMenu();
}

void ChannelStrip::rebuildInputMenu()
{
    auto& tr = engine.track (index);
    const bool stereo = tr.stereo.load();
    const int n = inputNames.size();

    input.clear (juce::dontSendNotification);

    if (n == 0)
    {
        input.setTextWhenNothingSelected ("No inputs");
        return;
    }

    // an input with a correction (set in Audio Settings) says so: "+6.94 ms" and/or "flipped"
    const auto overrideText = [this] (int ch)
    {
        if (ch < 0 || ch >= TapeEngine::maxInputs)
            return juce::String();
        const float ms = engine.inputDelayMs[(size_t) ch].load();
        juce::StringArray parts;
        if (std::abs (ms) >= 0.005f)
            parts.add ((ms > 0 ? "+" : "") + juce::String (ms, 2) + " ms");
        if (engine.inputFlip[(size_t) ch].load())
            parts.add ("flipped");
        return parts.joinIntoString (", ");
    };
    const auto withOverride = [] (const juce::String& label, const juce::String& extra)
    {
        return extra.isEmpty() ? label : label + "  [" + extra + "]";
    };

    if (stereo)
    {
        // pairs 1+2, 3+4, ...; a lone last input (or a single-input device) becomes dual-mono
        for (int ch = 0; ch < n; ch += 2)
        {
            const auto label = ch + 1 < n ? "In " + juce::String (ch + 1) + "+" + juce::String (ch + 2)
                                          : "In " + juce::String (ch + 1) + " (dual mono)";
            auto extra = overrideText (ch);
            if (ch + 1 < n && overrideText (ch + 1) != extra)
                extra = juce::StringArray { overrideText (ch), overrideText (ch + 1) }.joinIntoString (" / ");
            input.addItem (withOverride (label, extra.trimCharactersAtEnd (" /").trimCharactersAtStart (" /")), ch + 1);
        }
    }
    else
    {
        for (int ch = 0; ch < n; ++ch)
            input.addItem (withOverride ("In " + juce::String (ch + 1) + ": " + inputNames[ch], overrideText (ch)), ch + 1);
    }

    auto wanted = std::min (tr.inputChannel.load(), n - 1);
    if (stereo)
        wanted -= wanted % 2;
    input.setSelectedId (wanted + 1, juce::sendNotificationSync);

    const auto extra = juce::StringArray { overrideText (wanted), stereo ? overrideText (wanted + 1) : juce::String() };
    input.setTooltip (extra.joinIntoString (" ").trim().isEmpty()
                          ? "The input this track records from"
                          : "The input this track records from. It has a delay or polarity setting: "
                                + withOverride ("", extra.joinIntoString (" / ").trimCharactersAtEnd (" /")).trim()
                                + ". Change it under Input corrections in Audio Settings.");
}

//==============================================================================
InputCorrections::InputCorrections (juce::AudioDeviceManager& dm, TapeEngine& e, std::function<void()> onChange)
    : deviceManager (dm), engine (e), changed (std::move (onChange))
{
    heading.setText ("Input corrections", juce::dontSendNotification);
    heading.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    addAndMakeVisible (heading);
    help.setText ("For gear between a source and the interface that delays or flips the signal, like a digital "
                  "pedal on a submixer. New recordings from a corrected input are moved earlier by its delay (on top "
                  "of the latency trim) and flipped if set, on any track. Saved for this interface.",
                  juce::dontSendNotification);
    help.setFont (juce::FontOptions (12.5f));
    help.setJustificationType (juce::Justification::topLeft);
    help.setMinimumHorizontalScale (1.0f);
    addAndMakeVisible (help);

    viewport.setViewedComponent (&list, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);

    deviceManager.addChangeListener (this);
    rebuild();
}

InputCorrections::~InputCorrections()
{
    deviceManager.removeChangeListener (this);
}

void InputCorrections::changeListenerCallback (juce::ChangeBroadcaster*)
{
    // after MainComponent has loaded the new interface's corrections
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<InputCorrections> (this)]
                                     { if (safe != nullptr) safe->rebuild(); });
}

void InputCorrections::rebuild()
{
    rows.clear();
    juce::StringArray names;
    if (auto* device = deviceManager.getCurrentAudioDevice())
    {
        const auto all = device->getInputChannelNames();
        const auto active = device->getActiveInputChannels();
        for (int i = 0; i < all.size(); ++i)
            if (active[i])
                names.add (all[i]);
    }

    for (int ch = 0; ch < std::min (names.size(), TapeEngine::maxInputs); ++ch)
    {
        auto* row = rows.add (new Row());
        row->name.setText ("In " + juce::String (ch + 1) + ": " + names[ch], juce::dontSendNotification);
        row->name.setMinimumHorizontalScale (0.8f);
        row->delay.setRange (TapeEngine::minInputDelayMs, TapeEngine::maxInputDelayMs, 0.01);
        row->delay.setTextValueSuffix (" ms");
        row->delay.setTextBoxStyle (juce::Slider::TextBoxRight, false, 80, 22);
        row->delay.setDoubleClickReturnValue (true, 0.0);
        row->delay.setValue (engine.inputDelayMs[(size_t) ch].load(), juce::dontSendNotification);
        row->delay.setTooltip ("Extra delay on this input: new recordings from it are moved this much earlier. "
                               "Type a value, or double-click for 0.");
        row->flip.setToggleState (engine.inputFlip[(size_t) ch].load(), juce::dontSendNotification);
        row->flip.setTooltip ("Flip this input's polarity");
        row->delay.onValueChange = [this, ch, row]
        {
            engine.inputDelayMs[(size_t) ch] = (float) row->delay.getValue();
            if (changed) changed();
        };
        row->flip.onClick = [this, ch, row]
        {
            engine.inputFlip[(size_t) ch] = row->flip.getToggleState();
            if (changed) changed();
        };
        for (auto* c : std::initializer_list<juce::Component*> { &row->name, &row->delay, &row->flip })
            row->addAndMakeVisible (c);
        list.addAndMakeVisible (row);
    }
    if (rows.isEmpty())
    {
        auto* row = rows.add (new Row());
        row->name.setText ("No inputs enabled", juce::dontSendNotification);
        row->addAndMakeVisible (row->name);
        list.addAndMakeVisible (row);
    }
    resized();
}

void InputCorrections::Row::resized()
{
    auto r = getLocalBounds();
    flip.setBounds (r.removeFromRight (60));
    if (delay.isVisible() && delay.getParentComponent() != nullptr)
    {
        name.setBounds (r.removeFromLeft (r.getWidth() * 2 / 5));
        delay.setBounds (r.withTrimmedRight (8));
    }
    else
        name.setBounds (getLocalBounds());
}

void InputCorrections::resized()
{
    auto r = getLocalBounds();
    r.removeFromTop (8);
    heading.setBounds (r.removeFromTop (22));
    help.setBounds (r.removeFromTop (50));
    r.removeFromTop (4);
    viewport.setBounds (r);

    constexpr int rowH = 28;
    const int w = r.getWidth() - viewport.getScrollBarThickness();
    list.setSize (w, rows.size() * rowH);
    for (int i = 0; i < rows.size(); ++i)
        rows[i]->setBounds (0, i * rowH, w, rowH - 2);
}

void InputCorrections::paint (juce::Graphics& g)
{
    g.setColour (Porta::ui.bodyDark);
    g.fillRect (0, 0, getWidth(), 1);
}

void ChannelStrip::restyle()
{
    name.setColour (juce::Label::textWhenEditingColourId, Porta::ui.labelInk);
    name.setColour (juce::Label::backgroundWhenEditingColourId, Porta::ui.labelPaper);
    name.setColour (juce::Label::outlineWhenEditingColourId, Porta::ui.accent);
    format.setColour (juce::TextButton::buttonOnColourId, Porta::ui.keyOn);
    gain.setColour (juce::Slider::rotarySliderFillColourId, Porta::ui.knobGain);
    eq.setColour (juce::Slider::rotarySliderFillColourId, Porta::ui.knobEq);
    comp.setColour (juce::Slider::rotarySliderFillColourId, Porta::ui.knobComp);
    pan.setColour (juce::Slider::rotarySliderFillColourId, Porta::ui.knobPan);
    const bool needles = Porta::ui.needles;
    vu.setVisible (needles);
    meter.setVisible (! needles);
    number.setVisible (! needles);
    showName();
    resized();
    repaint();
}

void ChannelStrip::showName()
{
    const auto& n = ui.trackNames[(size_t) index];
    name.setText (n.isNotEmpty() ? n : "Track " + juce::String (index + 1), juce::dontSendNotification);
    name.setColour (juce::Label::textColourId, n.isNotEmpty() ? Porta::ui.text : Porta::ui.textDim.withAlpha (0.6f));
}

void ChannelStrip::syncFromEngine()
{
    showName();
    auto& tr = engine.track (index);
    fader.setValue (tr.level.load(), juce::dontSendNotification);
    pan.setValue (tr.pan.load(), juce::dontSendNotification);
    gain.setValue (tr.gainDb.load(), juce::dontSendNotification);
    eq.setValue (tr.tone.load() * 100.0, juce::dontSendNotification);
    loCut.setToggleState (tr.loCut.load(), juce::dontSendNotification);
    comp.setValue (tr.comp.load() * 100.0, juce::dontSendNotification);
    mute.setToggleState (tr.muted.load(), juce::dontSendNotification);
    solo.setToggleState (tr.soloed.load(), juce::dontSendNotification);
    format.setToggleState (tr.stereo.load(), juce::dontSendNotification);
    format.setButtonText (tr.stereo.load() ? "STEREO" : "MONO");
    rebuildInputMenu();
}

void ChannelStrip::refresh()
{
    auto& tr = engine.track (index);
    const bool stereo = tr.stereo.load();
    const float peakL = tr.peak[0].exchange (0.0f), peakR = tr.peak[1].exchange (0.0f);
    meter.setLevels (peakL, peakR, stereo);
    {
        const int n = tr.sumCount.exchange (0);
        const float rmsL = takeRms (tr.sumSquares[0], n), rmsR = takeRms (tr.sumSquares[1], n);
        if (vu.isVisible())
            vu.push (stereo ? std::max (rmsL, rmsR) : rmsL, stereo ? std::max (peakL, peakR) : peakL);
    }

    // green = playing back tape, amber = armed (showing the input), red = recording onto tape
    const bool armed = tr.armed.load();
    const bool recording = armed && engine.isRecordEngaged() && engine.getMode() == TapeEngine::Mode::playing;
    if (recording)
        meter.setColours (Porta::vfdRed, Porta::vfdDim);
    else if (armed)
        meter.setColours (Porta::meterAmber, Porta::meterAmberDim);
    else
        meter.setColours (Porta::meterGreen, Porta::meterGreenDim);

    arm.setToggleState (tr.armed.load(), juce::dontSendNotification);

    const bool hasAudio = engine.trackHasAudio (index);
    if (erase.isEnabled() != hasAudio)   // nothing on the track: nothing to erase
        erase.setEnabled (hasAudio);

    const bool locked = hasAudio || tr.armed.load();
    format.setAlpha (locked ? 0.5f : 1.0f);
    format.setTooltip (locked ? "Locked: erase (and disarm) the track to change mono/stereo"
                              : "Switch between a mono and a stereo track");
    // the lights beside COMP: how much it's turning down, rising at once and falling like a meter
    const float reduction = tr.comp.load() > 0.0f ? tr.gainReduction.load() : 0.0f;
    const float shown = reduction > shownReductionDb ? reduction : std::max (reduction, shownReductionDb - 0.6f);
    if (std::abs (shown - shownReductionDb) > 0.05f || (shown == 0.0f && shownReductionDb != 0.0f))   // NOLINT: exact
    {
        shownReductionDb = shown;
        repaint (compMeter.expanded (3.0f).getSmallestIntegerContainer());
    }
}

void ChannelStrip::paint (juce::Graphics& g)
{
    // Channel dividers pressed into the panel: a dark groove with a light edge.
    auto r = getLocalBounds();
    g.setColour (Porta::ui.bodyDark);
    g.fillRect (r.getRight() - 2, r.getY() + 6, 1, r.getHeight() - 12);
    g.setColour (Porta::ui.bodyLight);
    g.fillRect (r.getRight() - 1, r.getY() + 6, 1, r.getHeight() - 12);

    // knob captions under each knob
    g.setFont (Porta::legend (Porta::captionSize));
    for (auto& [knob, label] : knobLabels)
    {
        g.setColour (Porta::ui.textDim);
        g.drawText (label, knob->getBounds().withY (knob->getBottom() - 1).withHeight (12), juce::Justification::centred);
    }

    // gain reduction: a column of five amber lights beside COMP, lit from the bottom at 1, 2, 4, 6
    // and 10 dB, like the meter on a hardware compressor. Dark while COMP is off.
    if (! compMeter.isEmpty())
    {
        constexpr float steps[] = { 1.0f, 2.0f, 4.0f, 6.0f, 10.0f };
        constexpr int n = 5;
        const float gap = 1.5f, segH = (compMeter.getHeight() - gap * (n - 1)) / n;
        const bool active = comp.getValue() > 0.0;
        for (int i = 0; i < n; ++i)
        {
            auto seg = compMeter.withHeight (segH).withY (compMeter.getBottom() - (float) (i + 1) * segH - (float) i * gap);
            const bool lit = active && shownReductionDb >= steps[i] - 0.25f;
            if (lit)
            {
                g.setColour (Porta::ledAmber.withAlpha (0.25f));
                g.fillRoundedRectangle (seg.expanded (1.5f), 2.0f);
            }
            g.setColour (lit ? Porta::ledAmber : Porta::meterAmberDim.withAlpha (active ? 1.0f : 0.6f));
            g.fillRoundedRectangle (seg, 1.0f);
        }
    }
}

void ChannelStrip::showPivotMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("EQ pivot");
    const char* names[] = { "Low (300 Hz): for bass and kick", "Mid (700 Hz)", "High (1.5 kHz): for vocals and cymbals" };
    const int current = engine.track (index).tonePivot.load();
    for (int i = 0; i < 3; ++i)
        menu.addItem (names[i], true, i == current, [this, i] { engine.track (index).tonePivot = i; });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&eq));
}

void ChannelStrip::resized()
{
    auto r = getLocalBounds().reduced (10);
    const bool needles = vu.isVisible();
    if (needles)
    {
        vu.setBounds (r.removeFromTop (62));
        r.removeFromTop (2);
    }
    else
    {
        number.setBounds (r.removeFromTop (30));
    }
    name.setBounds (r.removeFromTop (22).reduced (2, 0));
    format.setBounds (r.removeFromTop (24));
    r.removeFromTop (6);
    input.setBounds (r.removeFromTop (26));
    r.removeFromTop (8);
    arm.setBounds (r.removeFromTop (30));
    r.removeFromTop (6);
    // GAIN EQ / COMP PAN in two rows, each knob with a caption underneath, then LO CUT across the strip
    for (auto [left, right] : { std::pair { &gain, &eq }, std::pair { &comp, &pan } })
    {
        auto row = r.removeFromTop (48);
        auto knobs = row.withTrimmedBottom (12);
        left->setBounds (knobs.removeFromLeft (row.getWidth() / 2).withSizeKeepingCentre (36, 36));
        right->setBounds (knobs.withSizeKeepingCentre (36, 36));
    }
    r.removeFromTop (4);
    loCut.setBounds (r.removeFromTop (26));
    r.removeFromTop (8);
    // the gain-reduction lights: a slim column in the gap left of the COMP knob
    compMeter = juce::Rectangle<float> (4.0f, 26.0f).withCentre ({ (float) comp.getX() - 4.0f, (float) comp.getBounds().getCentreY() });
    erase.setBounds (r.removeFromBottom (24));
    r.removeFromBottom (6);
    {
        auto row = r.removeFromBottom (26);
        mute.setBounds (row.removeFromLeft (row.getWidth() / 2).withTrimmedRight (3));
        solo.setBounds (row.withTrimmedLeft (3));
    }
    r.removeFromBottom (6);
    if (! needles)
        meter.setBounds (r.removeFromRight (16));
    fader.setBounds (r);
}

//==============================================================================
MainComponent::MainComponent (bool startAudio) : isMainUi (startAudio)
{
    juce::PropertiesFile::Options opts;
    opts.applicationName = "PorterStudio";
    opts.filenameSuffix = ".settings";
    opts.osxLibrarySubFolder = "Application Support";
    opts.folderName = "PorterStudio";
    settingsFile = std::make_unique<juce::PropertiesFile> (opts);

    rack.onEdit      = [this] { showTapeEditor(); };
    rack.onFlip      = [this] { requestFlip(); };
    rack.hasDefault  = [this] { return library.hasNewTapeDefault(); };
    rack.onResetDefault = [this] { library.clearNewTapeDefault(); };
    rack.onMakeDefault  = [this] (const juce::File& folder)
    {
        const auto result = library.setNewTapeDefault (folder, engine, uiState);
        if (result.failed())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't set the default",
                                                    result.getErrorMessage());
    };
    rack.onLoad      = [this] (const juce::File& f) { switchToTape (f); };
    rack.onNew       = [this] { newTape(); };
    rack.onRename    = [this] (const juce::File& f) { renameTape (f); };
    rack.onStripe    = [this] (const juce::File& f, const juce::String& hex)
    {
        const auto result = library.setStripe (f, hex);
        if (result.failed())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't change the stripe", result.getErrorMessage());
        refreshRack();
    };
    rack.onDuplicate = [this] (const juce::File& f) { duplicateTape (f); };
    rack.onDelete    = [this] (const juce::File& f) { deleteTape (f); };
    rack.onArchive   = [this] (const juce::File& f, int drawer) { archiveTape (f, drawer); };
    rack.drawerLabels = [this] { return library.drawerLabels(); };
    auto restore = [this] (const juce::File& f)
    {
        const auto result = library.restoreTape (f);
        if (result.failed())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't take it out", result.getErrorMessage());
        refreshRack();
    };
    rack.onRestore   = restore;
    rack.onToggleCabinet = [this] { showCabinet (! cabinetOpen); };
    addAndMakeVisible (rack);

    // the archive cabinet slides out to the right of the rack, over the panel
    cabinet.onFile    = [this] (const juce::File& f, int drawer) { archiveTape (f, drawer); };
    cabinet.onRestore = restore;
    cabinet.onDelete  = [this] (const juce::File& f) { deleteTape (f); };
    cabinet.onRenameDrawer = [this] (int drawer)
    {
        askForName ("Rename drawer", library.drawerLabels()[drawer], [this, drawer] (const juce::String& name)
        {
            library.setDrawerLabel (drawer, name);
            refreshRack();
        }, "Drawer label:");
    };
    if (isMainUi)
    {
        cabinetOpen = settingsFile->getBoolValue ("archiveOpen", false);
        cabinet.openDrawer (settingsFile->getIntValue ("archiveDrawer", -1), false);
        cabinet.onDrawerOpened = [this] (int drawer) { settingsFile->setValue ("archiveDrawer", drawer); };
    }
    addAndMakeVisible (cabinet);
    rack.setCabinetOpen (cabinetOpen);

    for (int i = 0; i < TapeEngine::numTracks; ++i)
        addAndMakeVisible (strips.add (new ChannelStrip (engine, uiState, i)));

    counter.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 40.0f, juce::Font::bold));
    counter.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (counter);

    addAndMakeVisible (status);

    addAndMakeVisible (pitchLabel);
    // in semitones: an octave either way (tape speed half to double)
    pitch.setRange (TapeEngine::semitonesForVarispeed (TapeEngine::minVarispeed),
                    TapeEngine::semitonesForVarispeed (TapeEngine::maxVarispeed), 0.01);
    pitch.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    pitch.textFromValueFunction = [] (double st)
    {
        const auto pct = TapeEngine::varispeedForSemitones (st) * 100.0;
        return (st >= 0 ? "+" : "") + juce::String (st, 2) + " st  ("
             + (pct >= 0 ? "+" : "") + juce::String (pct, 1) + " %)";
    };
    pitch.valueFromTextFunction = [] (const juce::String& text) { return text.getDoubleValue(); };
    pitch.updateText();
    pitch.setDoubleClickReturnValue (true, 0.0);
    pitch.onValueChange = [this]
    {
        engine.setVarispeed (TapeEngine::varispeedForSemitones (pitch.getValue()));
        pitchMarkers.repaint();
    };
    addAndMakeVisible (pitch);

    pitchMarkers.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    pitchMarkers.setTooltip ("Click a marker to jump to that pitch");
    addAndMakeVisible (pitchMarkers);


    latencyTrim.setRange (-100.0, 300.0, 0.1);
    latencyTrim.setTextValueSuffix (" ms");
    latencyTrim.setDoubleClickReturnValue (true, 0.0);
    latencyTrim.setTooltip ("Extra overdub alignment. Positive moves new recordings earlier.");
    latencyLabel.setTooltip ("Overdub latency: what the audio interface reports, plus the trim");
    latencyTrim.onValueChange = [this]
    {
        engine.userLatencyMs = latencyTrim.getValue();
        if (! loadingTrim)
            saveTrim (latencyTrim.getValue(), false);   // a hand-set trim is remembered too
    };

    calibrateButton.setTooltip ("Measure the overdub latency with a loopback cable or mic, so overdubs line up. "
                                "The latency settings are in Settings.");
    calibrateButton.onClick = [this] { showCalibration(); };
    addChildComponent (calibrateButton);
    calibrateNote.setText ("This interface isn't calibrated for overdubs yet", juce::dontSendNotification);
    calibrateNote.setFont (juce::FontOptions (13.0f));
    addChildComponent (calibrateNote);
    calibrationState.setFont (juce::FontOptions (13.0f));

    rew.onClick        = [this] { engine.rewind(); };
    ff.onClick         = [this] { engine.fastForward(); };
    stopButton.onClick = [this] { engine.stop(); };
    playButton.onClick = [this] { engine.play(); };
    recButton.onClick  = [this] { engine.toggleRecord(); };
    rtz.onClick        = [this] { engine.returnToZero(); };
    zero.onClick       = [this] { engine.setZeroHere(); };

    settings.onClick   = [this] { showSettings(); };
    keysButton.setButtonText (juce::String::charToString (0x2318));   // the command key sign
    keysButton.setTooltip ("Keyboard shortcuts (Cmd-/)");
    keysButton.onClick = [this] { showShortcuts(); };
    exportButton.onClick = [this] { exportStems(); };

    loopInButton.onClick  = [this] { setLoopPointHere (true,  juce::ModifierKeys::getCurrentModifiers().isAltDown()); };
    loopOutButton.onClick = [this] { setLoopPointHere (false, juce::ModifierKeys::getCurrentModifiers().isAltDown()); };
    loopButton.onClick    = [this] { engine.setLoopEnabled (! engine.isLoopEnabled()); };
    sosButton.onClick     = [this] { engine.soundOnSound = ! engine.soundOnSound.load(); };
    Porta::setLed (loopButton, Porta::ledAmber);
    Porta::setLed (sosButton, Porta::ledRed);
    loopInButton.setTooltip ("Set the loop start at the current tape position (I). With SNAP TO HITS on, "
                             "a press while playing lands on the hit you meant. Option-click to skip that.");
    loopOutButton.setTooltip ("Set the loop end at the current tape position (O). With SNAP TO HITS on, "
                              "a press while playing lands on the hit you meant. Option-click to skip that.");

    loopIndicator.onSnapChange = [this] (SnapMode m) { setSnap (m); };
    setSnap ((SnapMode) juce::jlimit (1, 3, settingsFile->getIntValue ("loopSnap", (int) SnapMode::hits)));


    // click
    tempo.onChange = [this] (double bpm) { engine.metronome.bpm = bpm; };
    addAndMakeVisible (tempo);
    Porta::setLed (clickButton, Porta::ledGreen);
    clickButton.onClick = [this] { engine.metronome.enabled = ! engine.metronome.enabled.load(); };
    clickButton.setTooltip ("Click / drum groove on or off (C). It plays while the tape rolls, locked to the tape, "
                            "and is never recorded. Saved with the tape.");
    tapButton.onClick = [this] { tapTempo(); };
    tapButton.setTooltip ("Tap the tempo: tap a few times on the beat (T)");
    for (int i = 0; i < Metronome::numGrooves; ++i)
        grooveBox.addItem (Metronome::grooveName (i), i + 1);
    grooveBox.setSelectedId (1, juce::dontSendNotification);
    grooveBox.onChange = [this] { engine.metronome.groove = grooveBox.getSelectedId() - 1; };
    grooveBox.setTooltip ("What the click plays: a plain click or a basic drum groove");
    grooveBox.setWantsKeyboardFocus (false);
    addAndMakeVisible (grooveBox);
    clickLevel.setRange (0.0, 100.0, 1.0);
    clickLevel.setDoubleClickReturnValue (true, 50.0);
    clickLevel.textFromValueFunction = [] (double v) { return juce::String ((int) v) + "%"; };
    clickLevel.setPopupDisplayEnabled (true, true, this);
    clickLevel.setTooltip ("Click level");
    clickLevel.onValueChange = [this] { engine.metronome.level = (float) (clickLevel.getValue() / 100.0); };
    addAndMakeVisible (clickLevel);
    clickLevelLabel.setJustificationType (juce::Justification::centred);
    clickLevelLabel.setFont (Porta::legend (Porta::captionSize));
    addAndMakeVisible (clickLevelLabel);
    loopButton.setTooltip ("Loop between IN and OUT while playing (L)");
    sosButton.setTooltip ("Sound-on-sound: recording adds to the tape instead of replacing it (S)");

    keepKnob.setRange (0.0, 100.0, 1.0);
    keepKnob.setValue (100.0, juce::dontSendNotification);
    keepKnob.setDoubleClickReturnValue (true, 100.0);
    keepKnob.setTooltip ("Sound-on-sound: how much of the existing tape survives each pass. "
                         "100% stacks layers; lower fades older layers out.");
    keepKnob.textFromValueFunction = [] (double v) { return juce::String ((int) v) + "%"; };
    keepKnob.setPopupDisplayEnabled (true, true, this);
    keepKnob.onValueChange = [this] { engine.overdubKeep = (float) (keepKnob.getValue() / 100.0); };
    addAndMakeVisible (keepKnob);

    keepLabel.setJustificationType (juce::Justification::centred);
    keepLabel.setFont (Porta::legend (Porta::captionSize));
    addAndMakeVisible (keepLabel);
    addAndMakeVisible (master);
    addAndMakeVisible (loopIndicator);
    addAndMakeVisible (timeline);
    pitchLabel.setFont (Porta::legend (Porta::rowSize));
    tapeLabel.setFont (Porta::legend (Porta::rowSize));
    addAndMakeVisible (tapeLabel);

    Porta::setLed (recButton, Porta::ledRed);
    Porta::setLed (playButton, Porta::ledGreen);
    for (auto* b : { &rew, &ff, &stopButton, &playButton, &recButton, &rtz, &zero, &settings, &exportButton, &keysButton,
                     &loopInButton, &loopOutButton, &loopButton, &sosButton, &clickButton, &tapButton })
    {
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }

    // Off by default (interfaces usually monitor inputs directly); remembered between launches.
    engine.monitorInputs = settingsFile->getBoolValue ("monitorInputs", false);
    applyLook();

    setWantsKeyboardFocus (true);
    setSize (1440, 800);

    if (isMainUi)
        openInitialTape();
    else if (const auto tapes = library.listTapes(); ! tapes.isEmpty())
        loadTape (tapes.getFirst().folder);   // snapshot: read-only view of the newest tape
    else
        refreshRack();

    if (startAudio)
    juce::RuntimePermissions::request (juce::RuntimePermissions::recordAudio, [this] (bool granted)
    {
        const int inputs = granted ? 16 : 0;   // enough for 8 stereo tracks
        auto savedDevice = settingsFile->getXmlValue ("audioDevice");
        auto error = deviceManager.initialise (inputs, 2, savedDevice.get(), true);
        if (error.isNotEmpty())
            status.setText ("Audio error: " + error, juce::dontSendNotification);

        deviceManager.addChangeListener (this);
        deviceManager.addAudioCallback (&engine);
        updateInputNames();

        // start watching for interfaces: seed the history with what was asked for at launch (even
        // if it isn't plugged in, so it's switched to when it is)
        wantedInputs = inputs;
        currentDeviceKey = deviceKey (deviceManager.getAudioDeviceSetup());
        if (deviceHistory().isEmpty())
        {
            if (savedDevice != nullptr)
                putDeviceFirst (savedDevice->getStringAttribute ("audioOutputDeviceName") + "|"
                                + savedDevice->getStringAttribute ("audioInputDeviceName"));
            else
                putDeviceFirst (currentDeviceKey);
        }
        deviceWatchArmed = true;
        switchToPreferredDevice();
    });

    startTimerHz (30);
}

MainComponent::~MainComponent()
{
    masterRenderer.cancelAndWait();   // a half-made master is thrown away; the last whole one stays
    if (isMainUi)
    {
        engine.stop();
        saveTape();
        if (auto xml = deviceManager.createStateXml())
            settingsFile->setValue ("audioDevice", xml.get());
        settingsFile->saveIfNeeded();
    }

    deviceManager.removeAudioCallback (&engine);
    deviceManager.removeChangeListener (this);
}

void MainComponent::changeListenerCallback (juce::ChangeBroadcaster*)
{
    updateInputNames();
    watchDevices();
}

//==============================================================================
juce::String MainComponent::deviceKey (const juce::AudioDeviceManager::AudioDeviceSetup& setup)
{
    return setup.outputDeviceName + "|" + setup.inputDeviceName;
}

juce::StringArray MainComponent::deviceHistory() const
{
    if (settingsFile == nullptr)
        return {};
    auto list = juce::StringArray::fromLines (settingsFile->getValue ("interfaceHistory"));
    list.removeEmptyStrings();
    return list;
}

void MainComponent::putDeviceFirst (const juce::String& key)
{
    if (settingsFile == nullptr || key == "|")
        return;
    auto list = deviceHistory();
    list.removeString (key);
    list.insert (0, key);
    while (list.size() > 8)
        list.remove (list.size() - 1);
    settingsFile->setValue ("interfaceHistory", list.joinIntoString ("\n"));
    settingsFile->saveIfNeeded();
}

bool MainComponent::deviceAvailable (const juce::String& key) const
{
    auto* type = deviceManager.getCurrentDeviceTypeObject();
    if (type == nullptr)
        return false;
    const auto out = key.upToFirstOccurrenceOf ("|", false, false), in = key.fromFirstOccurrenceOf ("|", false, false);
    if (out.isEmpty() && in.isEmpty())
        return false;
    return (out.isEmpty() || type->getDeviceNames (false).contains (out))
        && (in.isEmpty() || type->getDeviceNames (true).contains (in));
}

void MainComponent::watchDevices()
{
    if (! deviceWatchArmed)
        return;

    const auto key = deviceKey (deviceManager.getAudioDeviceSetup());
    if (key != currentDeviceKey)
    {
        // A change you made (in Settings), or our own switch back, goes to the top of the list.
        // Falling back because the interface in use was unplugged doesn't.
        const bool fellBack = currentDeviceKey.isNotEmpty() && ! deviceAvailable (currentDeviceKey) && ! autoSwitching;
        if (! fellBack)
            putDeviceFirst (key);
        currentDeviceKey = key;
    }
    autoSwitching = false;

    // keep each interface's own setup (rate, buffer, channels) to bring back with it
    if (key == deviceHistory()[0])
        if (auto xml = deviceManager.createStateXml())
            settingsFile->setValue ("audioSetup " + key, xml.get());

    switchToPreferredDevice();
}

void MainComponent::switchToPreferredDevice()
{
    for (const auto& key : deviceHistory())
    {
        if (! deviceAvailable (key))
            continue;
        if (key == currentDeviceKey)
            return;   // already on the best one plugged in
        if (key == lastSwitchAttempt)
            return;   // tried it and it didn't open; wait until something else changes

        if (engine.isRecordEngaged())
        {
            switchPending = true;   // never in the middle of a take: try again once the tape stops
            return;
        }
        switchPending = false;
        lastSwitchAttempt = key;
        autoSwitching = true;
        if (auto xml = settingsFile->getXmlValue ("audioSetup " + key))
        {
            deviceManager.initialise (wantedInputs, 2, xml.get(), true);
        }
        else
        {
            auto setup = deviceManager.getAudioDeviceSetup();
            setup.outputDeviceName = key.upToFirstOccurrenceOf ("|", false, false);
            setup.inputDeviceName = key.fromFirstOccurrenceOf ("|", false, false);
            setup.useDefaultInputChannels = setup.useDefaultOutputChannels = true;
            deviceManager.setAudioDeviceSetup (setup, true);
        }
        if (deviceKey (deviceManager.getAudioDeviceSetup()) == key)
            lastSwitchAttempt = {};
        return;
    }
}

void MainComponent::updateInputNames()
{
    juce::StringArray names;

    if (auto* device = deviceManager.getCurrentAudioDevice())
    {
        auto all = device->getInputChannelNames();
        auto active = device->getActiveInputChannels();
        for (int i = 0; i < all.size(); ++i)
            if (active[i])
                names.add (all[i]);

        status.setText (device->getName() + "  |  " + juce::String (device->getCurrentSampleRate() / 1000.0, 1)
                            + " kHz  |  " + juce::String (device->getCurrentBufferSizeSamples()) + " samples",
                        juce::dontSendNotification);
    }

    loadInputOverrides();
    for (auto* s : strips)
        s->setInputNames (names);

    loadTrimForDevice();
}

// Per-input delay and polarity, saved per interface as "input:delayMs:flip;..." (inputs counted
// among the enabled ones, the way the channels' input menus count them).
void MainComponent::loadInputOverrides()
{
    for (int ch = 0; ch < TapeEngine::maxInputs; ++ch)
    {
        engine.inputDelayMs[(size_t) ch] = 0.0f;
        engine.inputFlip[(size_t) ch] = false;
    }
    auto* device = deviceManager.getCurrentAudioDevice();
    if (device == nullptr || settingsFile == nullptr)
        return;

    for (auto& item : juce::StringArray::fromTokens (settingsFile->getValue ("inputOverrides " + device->getName()), ";", {}))
    {
        auto parts = juce::StringArray::fromTokens (item, ":", {});
        if (parts.size() != 3)
            continue;
        const int ch = parts[0].getIntValue();
        if (ch < 0 || ch >= TapeEngine::maxInputs)
            continue;
        engine.inputDelayMs[(size_t) ch] = juce::jlimit (TapeEngine::minInputDelayMs, TapeEngine::maxInputDelayMs,
                                                         parts[1].getFloatValue());
        engine.inputFlip[(size_t) ch] = parts[2].getIntValue() != 0;
    }
}

void MainComponent::saveInputOverrides()
{
    auto* device = deviceManager.getCurrentAudioDevice();
    if (device == nullptr || settingsFile == nullptr)
        return;

    juce::StringArray items;
    for (int ch = 0; ch < TapeEngine::maxInputs; ++ch)
    {
        const float ms = engine.inputDelayMs[(size_t) ch].load();
        const bool flipped = engine.inputFlip[(size_t) ch].load();
        if (std::abs (ms) >= 0.005f || flipped)
            items.add (juce::String (ch) + ":" + juce::String (ms, 2) + ":" + (flipped ? "1" : "0"));
    }
    const auto key = "inputOverrides " + device->getName();
    if (items.isEmpty())
        settingsFile->removeValue (key);
    else
        settingsFile->setValue (key, items.joinIntoString (";"));
    settingsFile->saveIfNeeded();
}

// The trim is saved per interface, sample rate and buffer size, since the driver's own
// latency figure (and how wrong it is) changes with each.
juce::String MainComponent::latencyKeyPrefix() const
{
    auto* device = deviceManager.getCurrentAudioDevice();
    return device != nullptr ? "latency " + device->getName() + " @ " : juce::String();
}

juce::String MainComponent::latencyKey() const
{
    auto* device = deviceManager.getCurrentAudioDevice();
    if (device == nullptr)
        return {};
    return latencyKeyPrefix() + juce::String ((int) device->getCurrentSampleRate()) + " Hz / "
         + juce::String (device->getCurrentBufferSizeSamples()) + " samples";
}

void MainComponent::saveTrim (double trimMs, bool measured)
{
    const auto key = latencyKey();
    if (key.isEmpty() || settingsFile == nullptr)
        return;
    // value: trim;how;date   (how = measured | manual)
    settingsFile->setValue (key, juce::String (trimMs, 2) + ";" + (measured ? "measured" : "manual") + ";"
                                 + juce::Time::getCurrentTime().formatted ("%b %d"));
    settingsFile->saveIfNeeded();
    loadTrimForDevice();   // refresh the status text
}

void MainComponent::loadTrimForDevice()
{
    if (settingsFile == nullptr || ! isMainUi)
        return;

    const auto key = latencyKey();
    auto value = key.isNotEmpty() ? settingsFile->getValue (key) : juce::String();
    juce::String note;

    if (value.isEmpty() && key.isNotEmpty())
    {
        // nothing for this exact setup: borrow a measurement made on the same interface
        const auto& props = settingsFile->getAllProperties();
        for (auto& k : props.getAllKeys())
            if (k.startsWith (latencyKeyPrefix()) && props[k].fromFirstOccurrenceOf (";", false, false).startsWith ("measured"))
            {
                value = props[k];
                note = "Recalibrate this setup";
                calibrationState.setTooltip ("Using the trim measured at " + k.fromFirstOccurrenceOf (" @ ", false, false)
                                             + ". Calibrate again for the current sample rate and buffer size.");
                break;
            }
    }

    const auto parts = juce::StringArray::fromTokens (value, ";", {});
    const double trim = parts.isEmpty() ? 0.0 : parts[0].getDoubleValue();
    if (note.isEmpty())
        note = parts.isEmpty()                ? "Not calibrated"
             : parts[1] == "measured"         ? "Calibrated " + parts[2]
                                              : "Set by hand";

    if (! note.startsWith ("Recalibrate"))
        calibrationState.setTooltip ({});

    const juce::ScopedValueSetter<bool> svs (loadingTrim, true);
    latencyTrim.setValue (trim, juce::sendNotificationSync);
    engine.userLatencyMs = trim;
    calibrationState.setText (note, juce::dontSendNotification);

    // the top bar only asks for a calibration while there's none for this interface at all
    const bool uncalibrated = note == "Not calibrated";
    calibrateButton.setVisible (uncalibrated);
    calibrateNote.setVisible (uncalibrated);
}

void MainComponent::showCalibration()
{
    const auto inputKey = "calibrationInput " + latencyKeyPrefix();
    const int preferred = settingsFile != nullptr ? settingsFile->getIntValue (inputKey, 0) : 0;

    CalibrationDialog::launch (engine, deviceManager, preferred,
                               [this, inputKey] (double trimMs, int inputUsed)
    {
        if (settingsFile != nullptr)
            settingsFile->setValue (inputKey, inputUsed);
        saveTrim (trimMs, true);
    });
}

void MainComponent::showSettings()
{
    // the panel and monitoring, then the interface's own settings, then the per-input corrections
    struct Content : public juce::Component
    {
        juce::Label lookLabel { {}, "Panel" };
        juce::ComboBox look;
        juce::ToggleButton monitor { "Monitor inputs through PorterStudio" };
        juce::TextButton calibrate { "Calibrate..." };
        juce::Component* latencyLabel = nullptr;   // the main window's: lent while the dialog is open
        juce::Component* latencyTrim = nullptr;
        juce::Component* calibrationState = nullptr;
        std::unique_ptr<juce::AudioDeviceSelectorComponent> selector;
        std::unique_ptr<InputCorrections> corrections;
        enum { topH = 96 };
        void resized() override
        {
            auto r = getLocalBounds();
            auto top = r.removeFromTop (topH).reduced (16, 10);
            auto row = top.removeFromTop (32);
            lookLabel.setBounds (row.removeFromLeft (50));
            look.setBounds (row.removeFromLeft (230).reduced (0, 2));
            row.removeFromLeft (24);
            monitor.setBounds (row);
            top.removeFromTop (8);
            row = top.removeFromTop (30);
            latencyLabel->setBounds (row.removeFromLeft (150));
            latencyTrim->setBounds (row.removeFromLeft (170));
            row.removeFromLeft (8);
            calibrate.setBounds (row.removeFromLeft (96).reduced (0, 1));
            row.removeFromLeft (8);
            calibrationState->setBounds (row);
            selector->setBounds (r.removeFromTop (420));
            corrections->setBounds (r.reduced (12, 0).withTrimmedBottom (12));
        }
        void paint (juce::Graphics& g) override
        {
            g.setColour (Porta::ui.bodyDark);
            g.fillRect (12, topH - 1, getWidth() - 24, 1);
        }
    };
    auto* content = new Content();

    content->lookLabel.setFont (juce::FontOptions (14.0f));
    content->look.addSectionHeading ("Cassette 4-tracks");
    content->look.addItem ("Original (silver, 1979)", 1 + (int) Porta::Look::original);
    content->look.addItem ("Slate (teal, mid-90s)", 1 + (int) Porta::Look::slate);
    content->look.addItem ("Stone (grey, early 90s)", 1 + (int) Porta::Look::stone);
    content->look.addItem ("Graphite (grey and blue, late 80s)", 1 + (int) Porta::Look::graphite);
    content->look.addItem ("Ember (black and orange, early 80s)", 1 + (int) Porta::Look::ember);
    content->look.addSectionHeading ("Mixers and consoles");
    content->look.addItem ("Charcoal (black 6-channel)", 1 + (int) Porta::Look::charcoal);
    content->look.addItem ("Walnut (brown 8-track)", 1 + (int) Porta::Look::walnut);
    content->look.addItem ("Desk (70s British console)", 1 + (int) Porta::Look::desk);
    content->look.addItem ("Studio (80s large console)", 1 + (int) Porta::Look::studio);
    content->look.addSectionHeading ("Other gear");
    content->look.addItem ("Reel (70s silver tape deck)", 1 + (int) Porta::Look::reel);
    content->look.addItem ("Parlour (80s cream studio)", 1 + (int) Porta::Look::parlour);
    content->look.addItem ("Gunmetal (90s digital multitrack)", 1 + (int) Porta::Look::gunmetal);
    content->look.setSelectedId (juce::jlimit (1, 12, settingsFile->getIntValue ("look", 1)), juce::dontSendNotification);
    content->look.setTooltip ("The panel's colours");
    content->look.setComponentID ("look");
    content->look.onChange = [this, content]
    {
        settingsFile->setValue ("look", content->look.getSelectedId());
        applyLook();
        if (auto* dw = content->findParentComponentOfClass<juce::DialogWindow>())
        {
            dw->setBackgroundColour (Porta::ui.body);
            dw->sendLookAndFeelChange();
        }
    };
    content->monitor.setToggleState (engine.monitorInputs.load(), juce::dontSendNotification);
    content->monitor.setTooltip ("Hear armed tracks' inputs through PorterStudio. Leave off if your interface "
                                 "monitors inputs directly, or you'll hear them twice.");
    content->monitor.onClick = [this, content]
    {
        engine.monitorInputs = content->monitor.getToggleState();
        settingsFile->setValue ("monitorInputs", content->monitor.getToggleState());
    };

    content->selector = std::make_unique<juce::AudioDeviceSelectorComponent> (deviceManager, 0, 16, 2, 2, false, false, true, false);
    content->corrections = std::make_unique<InputCorrections> (deviceManager, engine, [this]
    {
        saveInputOverrides();
        for (auto* s : strips)
            s->rebuildInputMenu();
    });
    content->latencyLabel = &latencyLabel;
    content->latencyTrim = &latencyTrim;
    content->calibrationState = &calibrationState;
    content->calibrate.setTooltip ("Measure the overdub latency with a loopback cable or mic");
    content->calibrate.onClick = [this] { showCalibration(); };
    for (juce::Component* c : { (juce::Component*) &content->lookLabel, (juce::Component*) &content->look, (juce::Component*) &content->monitor,
                                (juce::Component*) &latencyLabel, (juce::Component*) &latencyTrim, (juce::Component*) &content->calibrate,
                                (juce::Component*) &calibrationState,
                                (juce::Component*) content->selector.get(), (juce::Component*) content->corrections.get() })
        content->addAndMakeVisible (c);
    content->setSize (640, Content::topH + 420 + 300);

    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (content);
    o.dialogTitle = "Settings";
    o.dialogBackgroundColour = Porta::ui.body;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.launchAsync();
}

void MainComponent::showShortcuts()
{
    // two columns of key / action, under section titles
    struct Content : public juce::Component
    {
        struct Line { juce::String key, action; };
        struct Section { juce::String title; std::vector<Line> lines; };
        std::vector<Section> sections;
        enum { rowH = 22, titleH = 30, colW = 330 };

        static int heightOf (const Section& s) { return titleH + rowH * (int) s.lines.size(); }

        void paint (juce::Graphics& g) override
        {
            int x = 20;
            for (const auto& section : sections)
            {
                int y = 14;
                g.setColour (Porta::ui.textDim);
                g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
                g.drawText (section.title, x, y, colW, titleH - 8, juce::Justification::bottomLeft);
                y += titleH;
                for (const auto& line : section.lines)
                {
                    const auto keyArea = juce::Rectangle<int> (x, y + 2, 108, rowH - 4);
                    g.setColour (Porta::ui.bodyDark);
                    g.fillRoundedRectangle (keyArea.toFloat(), 3.0f);
                    g.setColour (Porta::ui.text);
                    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::bold));
                    g.drawText (line.key, keyArea, juce::Justification::centred);
                    g.setFont (juce::FontOptions (13.0f));
                    g.drawText (line.action, x + 118, y, colW - 118, rowH, juce::Justification::centredLeft, true);
                    y += rowH;
                }
                x += colW + 24;
            }
        }
    };
    auto* content = new Content();
    content->sections = {
        { "MAIN WINDOW", {
            { "Space", "play / stop" },
            { "R", "record (punch in / out)" },
            { "1 - 8", "arm a track" },
            { "[  ]", "rewind / fast-forward" },
            { "Z, Home", "return to zero" },
            { "Cmd-R", "rename the current tape" },
            { "0", "jump to zero instantly" },
            { "I  O", "loop in / out here (snapped)" },
            { "Opt-I  Opt-O", "loop in / out, not snapped" },
            { "L", "loop on / off" },
            { "S", "sound-on-sound on / off" },
            { "C", "click on / off" },
            { "T", "tap tempo" },
            { "V", "flip the tape over" },
            { "E", "open the tape editor" },
            { "Cmd-S", "save the tape now" },
            { "Cmd-[  Cmd-]", "previous / next panel look" },
            { "Cmd-1 to 9", "pick a look (in the Settings menu's order)" },
            { "Cmd-/", "these shortcuts" } } },
        { "TAPE EDITOR", {
            { "Space", "play / stop" },
            { "Drag empty tape", "select the pieces in a box" },
            { "Click / Shift-click", "select a piece / add or remove one" },
            { "Cmd-A", "select every piece" },
            { "Drag a piece", "move the selected pieces" },
            { "Cmd-drag", "copy them there" },
            { "Drag the ruler", "move the tape" },
            { "Delete", "delete the selection (or the piece at the head)" },
            { "S", "split" },
            { "J", "join" },
            { "Left  Right", "previous / next bar" },
            { "Opt-Left/Right", "previous / next piece" },
            { "1 - 8", "select a track" },
            { "Shift (hold)", "all tracks" },
            { "-  +", "zoom out / in" },
            { "Cmd-Z", "undo" },
            { "Esc", "clear the selection, then close" } } } };
    int h = 0;
    for (const auto& section : content->sections)
        h = std::max (h, Content::heightOf (section));
    content->setSize (20 + (Content::colW + 24) * (int) content->sections.size() - 4, h + 34);

    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (content);
    o.dialogTitle = "Keyboard Shortcuts";
    o.dialogBackgroundColour = Porta::ui.body;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.launchAsync();
}

void MainComponent::exportStems()
{
    // what to export, then where
    struct Content : public juce::Component
    {
        juce::Label intro, tapLabel { {}, "Stems" };
        juce::ComboBox tap;
        juce::ToggleButton atPitch { "Export at current pitch" };
        juce::TextButton exportButton { "Export..." }, cancel { "Cancel" };
        void resized() override
        {
            auto r = getLocalBounds().reduced (18, 16);
            intro.setBounds (r.removeFromTop (58));
            r.removeFromTop (8);
            auto row = r.removeFromTop (28);
            tapLabel.setBounds (row.removeFromLeft (56));
            tap.setBounds (row);
            r.removeFromTop (10);
            atPitch.setBounds (r.removeFromTop (26));
            auto buttons = r.removeFromBottom (32);
            exportButton.setBounds (buttons.removeFromRight (110));
            buttons.removeFromRight (8);
            cancel.setBounds (buttons.removeFromRight (90));
        }
    };
    auto* content = new Content();
    content->intro.setText ("Every recorded track is exported as its own WAV file, ready to drop into a DAW, "
                            "along with a Master file: the whole mix as you hear it now.",
                            juce::dontSendNotification);
    content->intro.setFont (juce::FontOptions (14.0f));
    content->intro.setJustificationType (juce::Justification::topLeft);
    content->tapLabel.setFont (juce::FontOptions (14.0f));
    content->tap.addItem ("Raw (as recorded)", 1 + (int) TapeEngine::StemTap::raw);
    content->tap.addItem ("Pre-fader (strip, no fader/pan)", 1 + (int) TapeEngine::StemTap::preFader);
    content->tap.addItem ("Post-fader (as in the mix)", 1 + (int) TapeEngine::StemTap::postFader);
    content->tap.setSelectedId (juce::jlimit (1, 3, settingsFile->getIntValue ("exportTap", 1 + (int) TapeEngine::StemTap::postFader)),
                                juce::dontSendNotification);
    content->tap.setTooltip ("What each stem is taken from. Raw: the track as recorded. "
                             "Pre-fader: through GAIN, LO CUT, EQ and COMP, without the fader or pan. "
                             "Post-fader: as it sounds in the mix, with fader and pan, so the stems add up to the mix. "
                             "Post-fader stems are all stereo; otherwise mono tracks export as mono files.");
    content->atPitch.setToggleState (settingsFile->getBoolValue ("exportAtPitch", true), juce::dontSendNotification);
    content->atPitch.setTooltip ("On: the stems sound as you hear them, at the PITCH setting. Off: at the speed they were recorded.");
    content->cancel.onClick = [content]
    {
        if (auto* dw = content->findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState (0);
    };
    content->exportButton.onClick = [this, content]
    {
        const bool pitch = content->atPitch.getToggleState();
        const auto tap = (TapeEngine::StemTap) (content->tap.getSelectedId() - 1);
        settingsFile->setValue ("exportTap", content->tap.getSelectedId());
        settingsFile->setValue ("exportAtPitch", pitch);
        if (auto* dw = content->findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState (1);
        juce::Component::SafePointer<MainComponent> safe (this);
        juce::MessageManager::callAsync ([safe, pitch, tap] { if (safe != nullptr) safe->chooseStemFolder (pitch, tap); });
    };
    for (juce::Component* c : { (juce::Component*) &content->intro, (juce::Component*) &content->tapLabel, (juce::Component*) &content->tap,
                                (juce::Component*) &content->atPitch, (juce::Component*) &content->exportButton, (juce::Component*) &content->cancel })
        content->addAndMakeVisible (c);
    content->setSize (420, 218);

    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (content);
    o.dialogTitle = "Export Stems";
    o.dialogBackgroundColour = Porta::ui.body;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.launchAsync();
}

void MainComponent::chooseStemFolder (bool atPitch, TapeEngine::StemTap tap)
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a folder for the stems",
                                                   juce::File::getSpecialLocation (juce::File::userMusicDirectory));

    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this, atPitch, tap] (const juce::FileChooser& fc)
    {
        auto folder = fc.getResult();
        if (folder == juce::File())
            return;

        juce::StringArray names;
        for (auto& n : uiState.trackNames)
            names.add (n);
        auto result = engine.exportStems (folder, atPitch, names, tap);
        if (result.failed())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Export failed", result.getErrorMessage());
        else
            folder.revealToUser();
    });
}

// Keeps the loaded tape's master.wav in step with the mix. Every half second: if the mix
// (audio, mixer, pitch) differs from the one the master was made from, and nothing has changed
// for 5 s, and the tape is stopped with its audio saved, render a new one in the background.
// Any change, or starting the tape, stops a render under way; it starts again later.
void MainComponent::updateMaster()
{
    const auto folder = library.getLoadedTape();
    if (folder == juce::File() || ! folder.isDirectory())
        return;

    auto mix = engine.snapshotMix (true);   // as heard, at the PITCH setting
    juce::String fp = mix.fingerprint;
    bool audioSaved = true;
    for (const auto& t : mix.tracks)
    {
        const auto token = library.audioToken (engine, t.index);
        audioSaved = audioSaved && token != "unsaved";
        fp << " | audio " << t.index << " " << token;
    }

    const bool quiet = engine.isFullyStopped() && ! flipPending;
    if (masterRenderer.isRendering()
        && (! quiet || fp != masterRenderer.renderingFingerprint() || folder != masterRenderer.renderingFolder()))
        masterRenderer.cancel();

    const double now = juce::Time::getMillisecondCounterHiRes();
    if (fp != masterSeenFp)
    {
        masterSeenFp = fp;
        masterChangedAt = now;
    }

    if (! quiet || ! audioSaved || masterRenderer.isRendering() || now - masterChangedAt < 5000.0 || fp == masterDoneFp)
        return;
    if (TapeLibrary::masterFingerprint (folder) == fp)
    {
        masterDoneFp = fp;   // already made
        return;
    }
    if (fp == masterStartedFp && now - masterStartedAt < 60000.0)
        return;              // that one failed just now: don't churn

    masterStartedFp = fp;
    masterStartedAt = now;
    masterRenderer.start (folder, std::move (mix), fp);
}

void MainComponent::timerCallback()
{
    if (switchPending && ! engine.isRecordEngaged())
        switchToPreferredDevice();

    if (isMainUi && ++masterTicks >= 15)
    {
        masterTicks = 0;
        updateMaster();
    }

    // Autosave every couple of seconds while the tape is stopped. Cheap when nothing changed.
    if (isMainUi && ++autosaveTicks >= 60)
    {
        autosaveTicks = 0;
        const bool dirty = library.needsSave (engine, uiState);
        if (dirty && engine.isFullyStopped())
            saveTape();
        else
            rack.setLoadedDirty (dirty);
    }

    const double t = engine.getCounterSeconds();
    counter.setText ((t < 0.0 ? "" : " ") + formatCounter (t), juce::dontSendNotification);

    loopButton.setToggleState (engine.isLoopEnabled(), juce::dontSendNotification);
    clickButton.setToggleState (engine.metronome.enabled.load(), juce::dontSendNotification);
    tempo.setLit (engine.metronome.enabled.load());
    if (! tempo.isBeingEdited())
        tempo.setBpm (engine.metronome.bpm.load());
    sosButton.setToggleState (engine.soundOnSound.load(), juce::dontSendNotification);
    if (flipPending && engine.isFullyStopped())
    {
        flipPending = false;
        engine.flipTape();
    }
    rack.setLoadedFlipped (engine.isFlipped() != flipPending);
    keepKnob.setAlpha (engine.soundOnSound.load() ? 1.0f : 0.5f);
    engine.refreshTakes();
    analyser.update();
    loopIndicator.refresh();
    timeline.refresh();
    master.refresh();

    const auto mode = engine.getMode();
    playButton.setToggleState (mode == TapeEngine::Mode::playing, juce::dontSendNotification);
    recButton.setToggleState (engine.isRecordEngaged(), juce::dontSendNotification);

    latencyLabel.setText ("Latency " + juce::String (engine.getReportedLatencyMs(), 1) + " ms + trim",
                          juce::dontSendNotification);

    for (auto* s : strips)
        s->refresh();
}

void MainComponent::requestFlip()
{
    if (engine.isFullyStopped() && ! flipPending)
    {
        engine.flipTape();
        timerCallback();
        return;
    }
    flipPending = ! flipPending;   // pressing again before it stops cancels
    if (flipPending)
        engine.stop();
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    const auto c = key.getTextCharacter();

    if (key == juce::KeyPress::spaceKey)
    {
        if (engine.getMode() == TapeEngine::Mode::playing) engine.stop(); else engine.play();
        return true;
    }
    if (key.getModifiers().isCommandDown() && (key.getKeyCode() == 'R' || c == 'r' || c == 'R'))
    {
        if (library.getLoadedTape().exists())
            renameTape (library.getLoadedTape());
        return true;
    }
    if (c == 'r' || c == 'R')                    { engine.toggleRecord(); return true; }
    if (key == juce::KeyPress::homeKey || c == 'z') { engine.returnToZero(); return true; }
    // panel looks: Cmd-[ / Cmd-] step through them, Cmd-1..4 pick one (in the Settings menu's order)
    if (key.getModifiers().isCommandDown())
    {
        const int code = key.getKeyCode();
        if (code == ']' || code == '[' || c == ']' || c == '[')
        {
            stepLook (code == ']' || c == ']' ? 1 : -1);
            return true;
        }
        if (code >= '1' && code <= '9')
        {
            setLookByOrder (code - '1');
            return true;
        }
    }
    if (c == '[')                                { engine.rewind(); return true; }
    if (c == ']')                                { engine.fastForward(); return true; }
    if (key == juce::KeyPress ('s', juce::ModifierKeys::commandModifier, 0))
    {
        saveTape();
        return true;
    }
    if (key.getModifiers().isCommandDown() && (key.getKeyCode() == '/' || c == '/' || c == '?'))
    {
        showShortcuts();
        return true;
    }
    if (key.getModifiers().isCommandDown())
        return false;

    // (Option changes the typed character on a Mac, so go by the key)
    const bool option = key.getModifiers().isAltDown();
    if (c == 'i' || c == 'I' || (option && key.getKeyCode() == 'I')) { setLoopPointHere (true, option); return true; }
    if (c == 'o' || c == 'O' || (option && key.getKeyCode() == 'O')) { setLoopPointHere (false, option); return true; }
    if (c == 'l' || c == 'L')                    { engine.setLoopEnabled (! engine.isLoopEnabled()); return true; }
    if (c == 'c' || c == 'C')                    { engine.metronome.enabled = ! engine.metronome.enabled.load(); return true; }
    if (c == 't' || c == 'T')                    { tapTempo(); return true; }
    if (c == 's' || c == 'S')                    { engine.soundOnSound = ! engine.soundOnSound.load(); return true; }
    if (c == 'v' || c == 'V')                    { requestFlip(); return true; }
    if (c == 'e' || c == 'E')                    { showTapeEditor(); return true; }
    if (c == '0')                                // jump straight to the zero point, no winding
    {
        if (engine.getMode() == TapeEngine::Mode::rewind || engine.getMode() == TapeEngine::Mode::fastForward)
            engine.stop();
        engine.locateTo (engine.getZeroSamples());
        return true;
    }
    if (c >= '1' && c < '1' + TapeEngine::numTracks)
    {
        auto& tr = engine.track (c - '1');
        tr.armed = ! tr.armed.load();
        return true;
    }
    return false;
}

//==============================================================================
// Tempo from the gaps between recent taps; a pause of over 2 s starts a new count.
void MainComponent::tapTempo()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (! taps.isEmpty() && now - taps.getLast() > 2000.0)
        taps.clear();
    taps.add (now);
    while (taps.size() > 6)
        taps.remove (0);

    if (taps.size() >= 2)
    {
        const double beatMs = (taps.getLast() - taps.getFirst()) / (taps.size() - 1);
        setTempo (std::round (60000.0 / beatMs));
    }
}

void MainComponent::setTempo (double bpm)
{
    bpm = juce::jlimit (Metronome::minBpm, Metronome::maxBpm, bpm);
    engine.metronome.bpm = bpm;
    tempo.setBpm (bpm);
}

//==============================================================================
// A LOOP IN / OUT press lands where the tape is, but you hear a hit a little after the tape
// passes it and press a little after that: while playing, take the hit you most likely meant
// (the nearest within 200 ms before to 60 ms after the press, counting from 15 ms back).
void MainComponent::setSnap (SnapMode m)
{
    snap = m;
    loopIndicator.setSnapMode (m);
    timeline.setSnapMode (m);
    settingsFile->setValue ("loopSnap", (int) m);
}

void MainComponent::setLoopPointHere (bool isIn, bool freely)
{
    auto point = (int64_t) std::llround (engine.getPositionSamples());
    if (snapMode() == SnapMode::bars && ! freely)
        point = (int64_t) std::llround (engine.nearestBarLine ((double) point));
    else if (snapMode() == SnapMode::hits && ! freely && engine.getMode() == TapeEngine::Mode::playing)
        if (auto overview = analyser.get())
        {
            const double rate = TapeEngine::tapeRate, here = (double) point;
            if (auto* hit = overview->nearestHit (here - 0.015 * rate, here - 0.2 * rate, here + 0.06 * rate))
                point = hit->sample;
        }

    if (isIn)
        engine.setLoopIn (point);
    else
        engine.setLoopOut (point);
}

//==============================================================================
void MainComponent::refreshRack()
{
    rack.setTapes (library.listTapes(), library.getLoadedTape());
    std::array<juce::Array<TapeLibrary::TapeInfo>, TapeLibrary::numDrawers> drawerContents;
    int archivedCount = 0;
    for (int d = 0; d < TapeLibrary::numDrawers; ++d)
    {
        drawerContents[(size_t) d] = library.listDrawer (d);
        archivedCount += drawerContents[(size_t) d].size();
    }
    cabinet.setContents (drawerContents, library.drawerLabels());
    rack.setArchiveCount (archivedCount);
    rack.setLoadedDirty (isMainUi && library.needsSave (engine, uiState));

    if (auto* window = findParentComponentOfClass<juce::DocumentWindow>())
    {
        const auto name = TapeLibrary::readInfo (library.getLoadedTape()).name;
        window->setName (library.getLoadedTape() == juce::File() ? "PorterStudio" : "PorterStudio  -  " + name);
    }
}

void MainComponent::parentHierarchyChanged()
{
    refreshRack();
    if (auto* window = dynamic_cast<juce::DocumentWindow*> (getTopLevelComponent()))
        window->setBackgroundColour (Porta::ui.body);
}

void MainComponent::openInitialTape()
{
    const juce::File last (settingsFile->getValue ("lastTape"));
    if (last.isDirectory() && last.getParentDirectory() == library.getRoot())   // not one in the archive
    {
        loadTape (last);
        return;
    }

    const auto tapes = library.listTapes();
    loadTape (tapes.isEmpty() ? library.createTape ("Tape 1") : tapes.getFirst().folder);
}

void MainComponent::saveTape()
{
    if (! isMainUi)
        return;

    const auto result = library.save (engine, uiState);
    if (result.failed())
        status.setText ("Save failed: " + result.getErrorMessage(), juce::dontSendNotification);
    refreshRack();
}

void MainComponent::loadTape (const juce::File& folder)
{
    masterRenderer.cancelAndWait();   // it reads the tape being replaced
    masterSeenFp = masterDoneFp = masterStartedFp = {};
    const auto result = library.load (engine, folder, uiState);
    if (result.failed())
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                "Problem loading tape", result.getErrorMessage());

    if (isMainUi)
        settingsFile->setValue ("lastTape", folder.getFullPathName());
    syncUiFromEngine();
    refreshRack();
}

void MainComponent::switchToTape (const juce::File& folder, int attempts)
{
    // Let the motor wind down first, like ejecting a real cassette.
    if (! engine.isFullyStopped() && attempts < 40)
    {
        engine.stop();
        juce::Component::SafePointer<MainComponent> safe (this);
        juce::Timer::callAfterDelay (50, [safe, folder, attempts]
        {
            if (safe != nullptr)
                safe->switchToTape (folder, attempts + 1);
        });
        return;
    }

    saveTape();
    loadTape (folder);
}

void MainComponent::syncUiFromEngine()
{
    for (auto* s : strips)
        s->syncFromEngine();

    pitch.setValue (TapeEngine::semitonesForVarispeed (engine.getVarispeed()), juce::dontSendNotification);
    keepKnob.setValue (engine.overdubKeep.load() * 100.0, juce::dontSendNotification);
    pitchMarkers.repaint();
    grooveBox.setSelectedId (engine.metronome.groove.load() + 1, juce::dontSendNotification);
    clickLevel.setValue (engine.metronome.level.load() * 100.0, juce::dontSendNotification);
    tempo.setBpm (engine.metronome.bpm.load());
}

void MainComponent::askForName (const juce::String& title, const juce::String& initial,
                                std::function<void (const juce::String&)> onOk, const juce::String& prompt)
{
    auto* w = new juce::AlertWindow (title, prompt, juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", initial);
    w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    if (auto* editor = w->getTextEditor ("name"))
        editor->setHighlightedRegion ({ 0, initial.length() });

    w->enterModalState (true, juce::ModalCallbackFunction::create ([w, onOk] (int result)
    {
        const auto name = w->getTextEditorContents ("name").trim();
        if (result == 1 && name.isNotEmpty())
            onOk (name);
    }), true);

    // Opened from a click (a double-click on a tape, a menu item), the main window can keep
    // the keyboard once the mouse is let go, so the name shows selected but typing goes
    // nowhere. Once the click is over, make the dialog's window key and focus the field.
    juce::Component::SafePointer<juce::AlertWindow> safe (w);
    auto focusField = [safe]
    {
        if (safe == nullptr)
            return;
        safe->toFront (true);
        if (auto* editor = safe->getTextEditor ("name"))
            editor->grabKeyboardFocus();
    };
    juce::MessageManager::callAsync (focusField);
    juce::Timer::callAfterDelay (150, focusField);
}

void MainComponent::newTape()
{
    const auto suggestion = "Song idea " + juce::String (library.listTapes().size() + 1);
    askForName ("New tape", suggestion, [this] (const juce::String& name)
    {
        switchToTape (library.createTape (name));
    });
}

void MainComponent::renameTape (const juce::File& folder)
{
    askForName ("Rename tape", TapeLibrary::readInfo (folder).name, [this, folder] (const juce::String& name)
    {
        const auto result = library.renameTape (folder, name);
        if (result.failed())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Rename failed", result.getErrorMessage());
        if (folder == library.getLoadedTape() && engine.isFullyStopped())
            saveTape();
        refreshRack();
    });
}

juce::Rectangle<int> MainComponent::cabinetBounds (bool open) const
{
    return { rack.getRight(), 0, open ? ArchiveCabinet::fullWidth : 0, getHeight() };
}

void MainComponent::showCabinet (bool open)
{
    cabinetAutoOpened = false;
    if (open == cabinetOpen)
        return;
    cabinetOpen = open;
    rack.setCabinetOpen (open);
    if (isMainUi)
        settingsFile->setValue ("archiveOpen", open);
    juce::Desktop::getInstance().getAnimator().animateComponent (&cabinet, cabinetBounds (open), 1.0f, 200, false, 0.4, 0.0);
}

// Dragging a tape out of the rack opens the cabinet so it can be dropped in; it shuts again
// afterwards if it was shut before.
void MainComponent::dragOperationStarted (const juce::DragAndDropTarget::SourceDetails& d)
{
    if (d.description.toString().startsWith ("tape:") && ! cabinetOpen)
    {
        showCabinet (true);
        cabinetAutoOpened = true;
    }
}

void MainComponent::dragOperationEnded (const juce::DragAndDropTarget::SourceDetails&)
{
    if (! cabinetAutoOpened)
        return;
    cabinetAutoOpened = false;
    juce::Component::SafePointer<MainComponent> safe (this);
    juce::Timer::callAfterDelay (700, [safe]   // long enough to see the tape land
    {
        if (safe != nullptr && safe->cabinetOpen && ! safe->isDragAndDropActive())
            safe->showCabinet (false);
    });
}

// Into a drawer of the archive cabinet (from the rack or another drawer). The tape in the machine goes too: the next tape (or a fresh one)
// is loaded in its place first, once the tape has stopped.
void MainComponent::archiveTape (const juce::File& folder, int drawer)
{
    masterRenderer.cancelAndWait();
    if (folder == library.getLoadedTape())
    {
        if (! engine.isFullyStopped())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Stop the tape first",
                                                    "Stop the tape before archiving the one in the machine.");
            return;
        }
        saveTape();
        juce::File next;
        for (const auto& t : library.listTapes())
            if (t.folder != folder) { next = t.folder; break; }
        loadTape (next.exists() ? next : library.createTape ("Tape 1"));
    }

    const auto result = library.archiveTape (folder, drawer);
    if (result.failed())
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't archive", result.getErrorMessage());
    refreshRack();
}

void MainComponent::duplicateTape (const juce::File& folder)
{
    masterRenderer.cancelAndWait();
    if (folder == library.getLoadedTape())
    {
        if (! engine.isFullyStopped())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Stop the tape first",
                                                    "Stop the tape before duplicating the one in the machine.");
            return;
        }
        saveTape();
    }

    if (library.duplicateTape (folder) == juce::File())
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Duplicate failed",
                                                "Couldn't copy the tape folder.");
    refreshRack();
}

void MainComponent::deleteTape (const juce::File& folder)
{
    const auto name = TapeLibrary::readInfo (folder).name;
    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, "Move \"" + name + "\" to the Trash?",
        "The tape and all its tracks go to the Trash. You can restore the folder from there.",
        "Move to Trash", "Cancel", this,
        juce::ModalCallbackFunction::create ([this, folder] (int result)
        {
            if (result == 0)
                return;

            const bool wasLoaded = folder == library.getLoadedTape();
            if (wasLoaded)
                engine.stop();
            masterRenderer.cancelAndWait();

            const auto r = library.deleteTape (folder);
            if (r.failed())
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't delete", r.getErrorMessage());

            if (wasLoaded && r.wasOk())
            {
                const auto tapes = library.listTapes();
                loadTape (tapes.isEmpty() ? library.createTape ("Tape 1") : tapes.getFirst().folder);
            }
            refreshRack();
        }));
}

//==============================================================================
juce::String tapeLengthText (const TapeEngine& engine, int64_t samples)
{
    const auto seconds = juce::String ((double) samples / TapeEngine::tapeRate, 2) + " s";
    const double barLen = engine.barLengthSamples(), bars = (double) samples / barLen;
    const auto whole = std::llround (bars);
    if (whole >= 1 && std::abs (bars - (double) whole) * barLen < 0.002 * TapeEngine::tapeRate)
        return juce::String (whole) + (whole == 1 ? " BAR  " : " BARS  ") + seconds;
    return seconds;
}

void MainComponent::showTapeEditor()
{
    if (editorWindow == nullptr)
    {
        TapeEditor::Hooks hooks;
        hooks.getSnap = [this] { return snapMode(); };
        hooks.trackName = [this] (int t)
        {
            const auto& name = uiState.trackNames[(size_t) t];
            return name.isNotEmpty() ? name : "Track " + juce::String (t + 1);
        };
        editorWindow = std::make_unique<TapeEditorWindow> (engine, editing, std::move (hooks));
    }
    editorWindow->show();
}

// the looks in the order the Settings menu lists them
static constexpr Porta::Look lookOrder[] = { Porta::Look::original, Porta::Look::slate, Porta::Look::stone, Porta::Look::graphite, Porta::Look::ember,
                                             Porta::Look::charcoal, Porta::Look::walnut, Porta::Look::desk, Porta::Look::studio,
                                             Porta::Look::reel, Porta::Look::parlour, Porta::Look::gunmetal };
static constexpr int numLooks = (int) std::size (lookOrder);

void MainComponent::setLookByOrder (int index)
{
    const auto l = lookOrder[(size_t) juce::jlimit (0, numLooks - 1, index)];
    settingsFile->setValue ("look", 1 + (int) l);
    applyLook();
    for (int i = juce::TopLevelWindow::getNumTopLevelWindows(); --i >= 0;)   // an open Settings dialog follows
        if (auto* dw = dynamic_cast<juce::DialogWindow*> (juce::TopLevelWindow::getTopLevelWindow (i)))
        {
            dw->setBackgroundColour (Porta::ui.body);
            dw->sendLookAndFeelChange();
            if (auto* box = dynamic_cast<juce::ComboBox*> (dw->getContentComponent() != nullptr
                                                               ? dw->getContentComponent()->findChildWithID ("look") : nullptr))
                box->setSelectedId (1 + (int) l, juce::dontSendNotification);
        }
}

void MainComponent::stepLook (int delta)
{
    int at = 0;
    for (int i = 0; i < numLooks; ++i)
        if (lookOrder[i] == Porta::look)
            at = i;
    setLookByOrder ((at + delta + numLooks) % numLooks);
}

void MainComponent::applyLook()
{
    Porta::setLook ((Porta::Look) (juce::jlimit (1, 12, settingsFile->getIntValue ("look", 1)) - 1));
    panelSurface = {};   // redrawn for the new finish
    if (auto* laf = dynamic_cast<PortaLookAndFeel*> (&juce::LookAndFeel::getDefaultLookAndFeel()))
        laf->applyPalette();

    const auto& p = Porta::ui;
    counter.setColour (juce::Label::textColourId, p.display);
    counter.setColour (juce::Label::backgroundColourId, p.displayBg);
    counter.setColour (juce::Label::outlineColourId, p.bodyDark);
    for (auto* l : { &status, &latencyLabel, &calibrationState, &calibrateNote })
        l->setColour (juce::Label::textColourId, p.text.withAlpha (0.7f));
    clickLevel.setColour (juce::Slider::rotarySliderFillColourId, p.knobClick);
    keepKnob.setColour (juce::Slider::rotarySliderFillColourId, p.accent);
    master.restyle();
    for (auto* s : strips)
        s->restyle();

    if (auto* window = dynamic_cast<juce::DocumentWindow*> (getTopLevelComponent()))
        window->setBackgroundColour (p.body);
    if (editorWindow != nullptr)
        editorWindow->restyle();
    sendLookAndFeelChange();   // repaints everything, and refreshes colours the look-and-feel hands out
}

void MainComponent::drawPanelSurface()
{
    const int w = getWidth(), h = getHeight();
    if (w <= 0 || h <= 0)
        return;
    constexpr int scale = 2;   // drawn at retina resolution so hairlines and grain stay crisp
    panelSurface = juce::Image (juce::Image::RGB, w * scale, h * scale, false);
    juce::Graphics g (panelSurface);
    g.addTransform (juce::AffineTransform::scale ((float) scale));
    const auto& p = Porta::ui;
    juce::Random rng (1987);   // the same texture every time

    // the body, with a faint sheen falling off towards the front edge
    g.setGradientFill (juce::ColourGradient (p.body.brighter (0.05f), 0.0f, 0.0f, p.body.darker (0.06f), 0.0f, (float) h, false));
    g.fillAll();

    switch (p.finish)
    {
        case Porta::Finish::brushed:
        {
            // brushed aluminium under black paint: fine horizontal hairlines of varying brightness
            for (float y = 0.0f; y < (float) h; y += 0.5f)
            {
                const float v = rng.nextFloat();
                if (v < 0.55f)
                    continue;
                g.setColour ((v > 0.8f ? juce::Colours::white : juce::Colours::black).withAlpha (0.02f + 0.03f * rng.nextFloat()));
                const float x0 = rng.nextFloat() * (float) w * 0.3f;
                g.fillRect (x0, y, (float) w * (0.5f + rng.nextFloat() * 0.6f), 0.5f);
            }
            break;
        }
        case Porta::Finish::matte:
        {
            // textured plastic: a fine, even speckle
            const int dots = w * h / 6;
            for (int i = 0; i < dots; ++i)
            {
                const bool light = rng.nextBool();
                g.setColour ((light ? juce::Colours::white : juce::Colours::black).withAlpha (0.035f + 0.03f * rng.nextFloat()));
                g.fillRect (rng.nextFloat() * (float) w, rng.nextFloat() * (float) h, 0.5f, 0.5f);
            }
            break;
        }
        case Porta::Finish::aluminium:
        {
            // brushed aluminium: dense, fine horizontal hairlines, light and dark
            for (float y = 0.0f; y < (float) h; y += 0.5f)
            {
                const float v = rng.nextFloat();
                if (v < 0.25f)
                    continue;
                g.setColour ((v > 0.62f ? juce::Colours::white : juce::Colours::black).withAlpha (0.03f + 0.05f * rng.nextFloat()));
                const float x0 = rng.nextFloat() * (float) w * 0.4f - (float) w * 0.1f;
                g.fillRect (x0, y, (float) w * (0.4f + rng.nextFloat() * 0.8f), 0.5f);
            }
            break;
        }
        case Porta::Finish::enamel:
        {
            // baked enamel: a soft, uneven sheen (orange peel), no grain
            for (int i = 0; i < w * h / 1400; ++i)
            {
                const float r = 4.0f + rng.nextFloat() * 14.0f;
                g.setColour ((rng.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (0.012f + 0.012f * rng.nextFloat()));
                g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre ({ rng.nextFloat() * (float) w, rng.nextFloat() * (float) h }));
            }
            break;
        }
        case Porta::Finish::plastic:
            break;
    }

    if (p.woodCheek)
    {
        // a wooden end cheek down the right-hand side
        auto cheek = juce::Rectangle<float> ((float) w - 10.0f, 0.0f, 10.0f, (float) h);
        const auto wood = p.wood;
        g.setGradientFill (juce::ColourGradient (wood.brighter (0.25f), cheek.getX(), 0.0f, wood.darker (0.35f), cheek.getRight(), 0.0f, false));
        g.fillRect (cheek);
        for (int i = 0; i < 26; ++i)   // grain: long, slightly wandering streaks
        {
            juce::Path grain;
            float x = cheek.getX() + rng.nextFloat() * cheek.getWidth();
            grain.startNewSubPath (x, 0.0f);
            for (float y = 40.0f; y < (float) h + 40.0f; y += 40.0f)
            {
                x = juce::jlimit (cheek.getX(), cheek.getRight(), x + (rng.nextFloat() - 0.5f) * 1.2f);
                grain.lineTo (x, y);
            }
            g.setColour ((rng.nextBool() ? wood.darker (0.6f) : wood.brighter (0.5f)).withAlpha (0.25f + 0.25f * rng.nextFloat()));
            g.strokePath (grain, juce::PathStrokeType (0.3f + rng.nextFloat() * 0.6f));
        }
        g.setColour (juce::Colours::black.withAlpha (0.5f));   // where the panel meets the wood
        g.fillRect (cheek.getX() - 1.0f, 0.0f, 1.0f, (float) h);
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.fillRect (cheek.getX(), 0.0f, 0.5f, (float) h);
    }
}

void MainComponent::paint (juce::Graphics& g)
{
    if (panelSurface.isNull() || panelSurface.getWidth() != getWidth() * 2 || panelSurface.getHeight() != getHeight() * 2)
        drawPanelSurface();
    if (panelSurface.isValid())
        g.drawImage (panelSurface, getLocalBounds().toFloat());
    else
        g.fillAll (Porta::ui.body);

    // Slightly recessed bands behind the display/pitch area and the transport, like the panel's sections.
    // (they stop short of the wood cheek on the console finish)
    const int cheek = Porta::ui.woodCheek ? 11 : 0;
    const auto top = topBand.withTrimmedRight (cheek), bottomB = bottomBand.withTrimmedRight (cheek);
    g.setColour (Porta::ui.bodyDark.withAlpha (0.55f));
    g.fillRect (top);
    g.fillRect (bottomB);
    g.setColour (Porta::ui.bodyLight.withAlpha (0.6f));
    g.fillRect (top.getX(), top.getBottom(), top.getWidth(), 1);
    g.fillRect (bottomB.getX(), bottomB.getY(), bottomB.getWidth(), 1);

    // TRANSPORT and LOOP panels, each a recessed box with a printed title
    for (auto [panel, name] : { std::pair { transportPanel, "TRANSPORT" }, std::pair { loopPanel, "LOOP" } })
    {
        const auto p = panel.toFloat();
        g.setColour (Porta::ui.bodyDark.darker (0.25f).withAlpha (0.7f));
        g.fillRoundedRectangle (p, 6.0f);
        g.setColour (Porta::ui.bodyLight.withAlpha (0.5f));
        g.drawRoundedRectangle (p.reduced (0.5f), 6.0f, 1.0f);
        g.setColour (Porta::ui.textDim);
        g.setFont (Porta::legend (Porta::sectionSize));
        g.drawText (name, panel.reduced (12, 5).removeFromTop (14), juce::Justification::centredLeft);
    }
}

void MainComponent::resized()
{
    auto r = getLocalBounds();
    rack.setBounds (r.removeFromLeft (250));
    if (! juce::Desktop::getInstance().getAnimator().isAnimating (&cabinet))
        cabinet.setBounds (cabinetBounds (cabinetOpen));
    if (getIndexOfChildComponent (&cabinet) != getNumChildComponents() - 1)
        cabinet.toFront (false);   // over the panel (everything else is added after it)

    // export, settings and the shortcuts key live at the foot of the rack
    rack.setFooterHeight (82);
    auto footer = rack.getFooterArea() + rack.getPosition();
    exportButton.setBounds (footer.removeFromTop (30));
    footer.removeFromTop (8);
    {
        auto row = footer.removeFromTop (30);
        keysButton.setBounds (row.removeFromLeft (36));
        row.removeFromLeft (8);
        settings.setBounds (row);
    }

    topBand = r.withHeight (84);
    r.reduce (12, 12);

    // top bar: counter, then audio device info above the overdub latency setting
    auto top = r.removeFromTop (60);
    counter.setBounds (top.removeFromLeft (220));
    top.removeFromLeft (20);

    // click, at the right: tempo display, then CLICK / TAP over the groove menu, then the level knob
    {
        auto area = top.removeFromRight (300);
        tempo.setBounds (area.removeFromLeft (84));
        area.removeFromLeft (8);
        {
            auto knob = area.removeFromRight (48);
            clickLevelLabel.setBounds (knob.removeFromBottom (12).translated (0, 2));
            clickLevel.setBounds (knob.withSizeKeepingCentre (42, 42).translated (0, 1));
        }
        area.removeFromRight (6);
        auto row = area.removeFromTop (28);
        clickButton.setBounds (row.removeFromLeft (row.getWidth() * 3 / 5).withTrimmedRight (3));
        tapButton.setBounds (row.withTrimmedLeft (3));
        area.removeFromTop (4);
        grooveBox.setBounds (area.removeFromTop (28));
        top.removeFromRight (16);
    }

    status.setBounds (top.removeFromTop (28));
    top.removeFromTop (4);
    calibrateButton.setBounds (top.removeFromLeft (100).reduced (0, 1));
    top.removeFromLeft (10);
    calibrateNote.setBounds (top);

    r.removeFromTop (8);
    auto bottom = r.removeFromBottom (182);
    bottomBand = bottom.withX (rack.getRight()).withRight (getWidth()).withTrimmedTop (-10).withBottom (getHeight());

    master.setBounds (r.removeFromRight (120));
    auto stripWidth = r.getWidth() / TapeEngine::numTracks;
    for (auto* s : strips)
        s->setBounds (r.removeFromLeft (stripWidth));

    bottom.removeFromTop (4);
    loopPanel = bottom.removeFromRight (juce::jmax (440, (int) (bottom.getWidth() * 0.42f)));
    bottom.removeFromRight (12);
    transportPanel = bottom;

    {
        auto p = transportPanel.reduced (10, 6);
        p.removeFromTop (16);
        auto row = p.removeFromTop (40);
        const int w = juce::jmin (110, row.getWidth() / 7);
        for (auto* b : { &rew, &ff, &stopButton, &playButton, &recButton, &rtz, &zero })
            b->setBounds (row.removeFromLeft (w).reduced (3));
        p.removeFromTop (8);

        // pitch (varispeed) under the transport keys, with its semitone markers below the slider
        auto pitchRow = p.removeFromTop (28);
        pitchLabel.setBounds (pitchRow.removeFromLeft (52));
        pitch.setBounds (pitchRow);
        pitchMarkers.setBounds (pitch.getX(), pitch.getBottom(), pitch.getWidth(), 22);   // same x/width as slider
        p.removeFromTop (22 + 4);

        // the whole tape, click to jump
        auto timelineRow = p.removeFromTop (46);
        tapeLabel.setBounds (timelineRow.removeFromLeft (52).withHeight (36));
        timeline.setBounds (timelineRow);
    }
    {
        auto p = loopPanel.reduced (10, 6);
        p.removeFromTop (16);
        auto row = p.removeFromTop (40);
        auto keepArea = row.removeFromRight (56);
        keepKnob.setBounds (keepArea.withTrimmedBottom (10).withSizeKeepingCentre (44, 44).translated (0, -2));
        keepLabel.setBounds (keepArea.removeFromBottom (12).translated (0, 6));
        const int w = row.getWidth() / 4;
        for (auto* b : { &loopInButton, &loopOutButton, &loopButton, &sosButton })
            b->setBounds (row.removeFromLeft (w).reduced (3));
        p.removeFromTop (8);
        loopIndicator.setBounds (p.reduced (3, 0).withTrimmedBottom (2));
    }
}
