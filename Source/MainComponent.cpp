#include "MainComponent.h"
#include "PortaLookAndFeel.h"

namespace Colours
{
    const juce::Colour panel   = Porta::body;
    const juce::Colour text    = Porta::text;
    const juce::Colour accent  = Porta::knobOrange;
}

//==============================================================================
void LevelMeter::setLevels (float left, float right, bool stereo)
{
    levels[0] = std::max (left,  levels[0] * 0.85f);
    levels[1] = std::max (right, levels[1] * 0.85f);
    isStereo = stereo;
    repaint();
}

void LevelMeter::paint (juce::Graphics& g)
{
    // Red fluorescent bar-graph, like the 424's display.
    auto r = getLocalBounds().toFloat();
    g.setColour (Porta::vfdBg);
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
            g.setColour (s < lit ? (s >= segments - 2 ? Porta::vfdRed.brighter (0.4f) : Porta::vfdRed) : Porta::vfdDim);
            g.fillRect (seg);
        }
    }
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

    const char* const noteNames[] = { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
}

juce::Array<int> PitchMarkers::visibleSteps() const
{
    juce::Array<int> steps;
    for (int st = -3; st <= 3; ++st)
    {
        const auto pct = percentForSemitones (st);
        if (pct >= slider.getMinimum() - 1.0e-6 && pct <= slider.getMaximum() + 1.0e-6)
            steps.add (st);
    }
    return steps;
}

float PitchMarkers::xForStep (int st) const
{
    // Slider and markers share the same x origin and width (see MainComponent::resized).
    return slider.getPositionOfValue (percentForSemitones (st));
}

void PitchMarkers::paint (juce::Graphics& g)
{
    const double currentSt = semitonesForPercent (slider.getValue());
    g.setFont (juce::FontOptions (12.0f));

    for (auto st : visibleSteps())
    {
        const float x = xForStep (st);
        const bool active = std::abs (currentSt - st) < 0.02;
        const bool wholeTone = st % 2 == 0;

        g.setColour (active ? Colours::accent : Colours::text.withAlpha (wholeTone ? 0.8f : 0.5f));
        g.drawLine (x, 0.0f, x, wholeTone ? 7.0f : 5.0f, active ? 2.0f : 1.0f);

        juce::String text;
        if (tapeKey >= 0)
            text = noteNames[((tapeKey + st) % 12 + 12) % 12];
        else
            text = st == 0 ? "0" : (st > 0 ? "+" : "-") + juce::String (std::abs (st)) + " st";

        g.drawText (text, juce::Rectangle<float> (x - 24.0f, 7.0f, 48.0f, (float) getHeight() - 7.0f),
                    juce::Justification::centredTop);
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
    if (bestDist < 30.0f)
        slider.setValue (percentForSemitones (best), juce::sendNotificationSync);
}

//==============================================================================
ChannelStrip::ChannelStrip (TapeEngine& e, int i) : engine (e), index (i)
{
    auto& tr = engine.track (index);

    number.setText (juce::String (index + 1), juce::dontSendNotification);
    number.setJustificationType (juce::Justification::centred);
    number.setFont (juce::FontOptions (28.0f, juce::Font::bold));
    number.setColour (juce::Label::textColourId, Colours::text);
    addAndMakeVisible (number);

    // Item IDs are (first input channel + 1), so stereo pairs and mono inputs share one scheme.
    input.onChange = [this]
    {
        if (input.getSelectedId() > 0)
            engine.track (index).inputChannel = input.getSelectedId() - 1;
    };
    addAndMakeVisible (input);

    format.setClickingTogglesState (true);
    format.setColour (juce::TextButton::buttonOnColourId, Porta::knobBlue);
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
    addAndMakeVisible (mute);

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
    pan.setColour (juce::Slider::rotarySliderFillColourId, Porta::knobGrey);
    pan.onValueChange = [this] { engine.track (index).pan = (float) pan.getValue(); };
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

    if (stereo)
    {
        // pairs 1+2, 3+4, ...; a lone last input (or a single-input device) becomes dual-mono
        for (int ch = 0; ch < n; ch += 2)
        {
            const auto label = ch + 1 < n ? "In " + juce::String (ch + 1) + "+" + juce::String (ch + 2)
                                          : "In " + juce::String (ch + 1) + " (dual mono)";
            input.addItem (label, ch + 1);
        }
    }
    else
    {
        for (int ch = 0; ch < n; ++ch)
            input.addItem ("In " + juce::String (ch + 1) + ": " + inputNames[ch], ch + 1);
    }

    auto wanted = std::min (tr.inputChannel.load(), n - 1);
    if (stereo)
        wanted -= wanted % 2;
    input.setSelectedId (wanted + 1, juce::sendNotificationSync);
}

void ChannelStrip::refresh()
{
    auto& tr = engine.track (index);
    const bool stereo = tr.stereo.load();
    meter.setLevels (tr.peak[0].exchange (0.0f), tr.peak[1].exchange (0.0f), stereo);
    arm.setToggleState (tr.armed.load(), juce::dontSendNotification);

    const bool locked = engine.trackHasAudio (index) || tr.armed.load();
    format.setAlpha (locked ? 0.5f : 1.0f);
    format.setTooltip (locked ? "Locked: erase (and disarm) the track to change mono/stereo"
                              : "Switch between a mono and a stereo track");
    pan.setTooltip (stereo ? "Balance" : "Pan");
}

void ChannelStrip::paint (juce::Graphics& g)
{
    // Channel dividers pressed into the panel: a dark groove with a light edge.
    auto r = getLocalBounds();
    g.setColour (Porta::bodyDark);
    g.fillRect (r.getRight() - 2, r.getY() + 6, 1, r.getHeight() - 12);
    g.setColour (Porta::bodyLight);
    g.fillRect (r.getRight() - 1, r.getY() + 6, 1, r.getHeight() - 12);
}

void ChannelStrip::resized()
{
    auto r = getLocalBounds().reduced (10);
    number.setBounds (r.removeFromTop (34));
    format.setBounds (r.removeFromTop (24));
    r.removeFromTop (6);
    input.setBounds (r.removeFromTop (26));
    r.removeFromTop (8);
    arm.setBounds (r.removeFromTop (30));
    r.removeFromTop (6);
    pan.setBounds (r.removeFromTop (54));
    erase.setBounds (r.removeFromBottom (24));
    r.removeFromBottom (6);
    mute.setBounds (r.removeFromBottom (26));
    r.removeFromBottom (6);
    meter.setBounds (r.removeFromRight (16));
    fader.setBounds (r);
}

//==============================================================================
MainComponent::MainComponent (bool startAudio)
{
    for (int i = 0; i < TapeEngine::numTracks; ++i)
        addAndMakeVisible (strips.add (new ChannelStrip (engine, i)));

    counter.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 40.0f, juce::Font::bold));
    counter.setColour (juce::Label::textColourId, Porta::vfdRed);
    counter.setColour (juce::Label::backgroundColourId, Porta::vfdBg);
    counter.setColour (juce::Label::outlineColourId, Porta::bodyDark);
    counter.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (counter);

    status.setColour (juce::Label::textColourId, Colours::text.withAlpha (0.7f));
    addAndMakeVisible (status);

    pitchLabel.setColour (juce::Label::textColourId, Colours::text);
    addAndMakeVisible (pitchLabel);
    pitch.setRange (-TapeEngine::maxVarispeed * 100.0, TapeEngine::maxVarispeed * 100.0, 0.01);
    pitch.setTextBoxStyle (juce::Slider::TextBoxRight, false, 150, 22);
    pitch.textFromValueFunction = [] (double pct)
    {
        const auto st = PitchMarkers::semitonesForPercent (pct);
        return (pct >= 0 ? "+" : "") + juce::String (pct, 2) + " %  ("
             + (st >= 0 ? "+" : "") + juce::String (st, 2) + " st)";
    };
    pitch.valueFromTextFunction = [] (const juce::String& text) { return text.getDoubleValue(); };
    pitch.updateText();
    pitch.setDoubleClickReturnValue (true, 0.0);
    pitch.onValueChange = [this]
    {
        engine.setVarispeed (pitch.getValue() / 100.0);
        pitchMarkers.repaint();
    };
    addAndMakeVisible (pitch);

    pitchMarkers.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    pitchMarkers.setTooltip ("Click a marker to jump to that pitch");
    addAndMakeVisible (pitchMarkers);

    keyLabel.setColour (juce::Label::textColourId, Colours::text.withAlpha (0.7f));
    keyLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (keyLabel);
    tapeKey.addItem ("None", 1);
    for (int k = 0; k < 12; ++k)
        tapeKey.addItem (noteNames[k], k + 2);
    tapeKey.setSelectedId (1, juce::dontSendNotification);
    tapeKey.setTooltip ("The key the tape was recorded in at 0%. Markers then show the key each pitch lands on.");
    tapeKey.onChange = [this] { pitchMarkers.setTapeKey (tapeKey.getSelectedId() - 2); };
    addAndMakeVisible (tapeKey);

    latencyLabel.setColour (juce::Label::textColourId, Colours::text.withAlpha (0.7f));
    addAndMakeVisible (latencyLabel);
    latencyTrim.setRange (-50.0, 50.0, 0.1);
    latencyTrim.setTextValueSuffix (" ms");
    latencyTrim.setDoubleClickReturnValue (true, 0.0);
    latencyTrim.setTooltip ("Extra overdub alignment. Positive moves new recordings earlier.");
    latencyTrim.onValueChange = [this] { engine.userLatencyMs = latencyTrim.getValue(); };
    addAndMakeVisible (latencyTrim);

    rew.onClick        = [this] { engine.rewind(); };
    ff.onClick         = [this] { engine.fastForward(); };
    stopButton.onClick = [this] { engine.stop(); };
    playButton.onClick = [this] { engine.play(); };
    recButton.onClick  = [this] { engine.toggleRecord(); };
    rtz.onClick        = [this] { engine.returnToZero(); };
    zero.onClick       = [this] { engine.setZeroHere(); };
    settings.onClick   = [this] { showAudioSettings(); };
    exportButton.onClick = [this] { exportStems(); };

    loopInButton.onClick  = [this] { engine.setLoopInHere(); };
    loopOutButton.onClick = [this] { engine.setLoopOutHere(); };
    loopButton.onClick    = [this] { engine.setLoopEnabled (! engine.isLoopEnabled()); };
    sosButton.onClick     = [this] { engine.soundOnSound = ! engine.soundOnSound.load(); };
    Porta::setLed (loopButton, Porta::ledAmber);
    Porta::setLed (sosButton, Porta::ledRed);
    loopInButton.setTooltip ("Set the loop start at the current tape position (I)");
    loopOutButton.setTooltip ("Set the loop end at the current tape position (O)");
    loopButton.setTooltip ("Loop between IN and OUT while playing (L)");
    sosButton.setTooltip ("Sound-on-sound: recording adds to the tape instead of replacing it (S)");

    keepKnob.setRange (0.0, 100.0, 1.0);
    keepKnob.setValue (100.0, juce::dontSendNotification);
    keepKnob.setDoubleClickReturnValue (true, 100.0);
    keepKnob.setColour (juce::Slider::rotarySliderFillColourId, Porta::knobOrange);
    keepKnob.setTooltip ("Sound-on-sound: how much of the existing tape survives each pass. "
                         "100% stacks layers; lower fades older layers out.");
    keepKnob.textFromValueFunction = [] (double v) { return juce::String ((int) v) + "%"; };
    keepKnob.setPopupDisplayEnabled (true, true, this);
    keepKnob.onValueChange = [this] { engine.overdubKeep = (float) (keepKnob.getValue() / 100.0); };
    addAndMakeVisible (keepKnob);

    keepLabel.setJustificationType (juce::Justification::centred);
    keepLabel.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    addAndMakeVisible (keepLabel);
    loopInfo.setColour (juce::Label::textColourId, Porta::text);
    addAndMakeVisible (loopInfo);

    Porta::setLed (recButton, Porta::ledRed);
    Porta::setLed (playButton, Porta::ledGreen);
    for (auto* b : { &rew, &ff, &stopButton, &playButton, &recButton, &rtz, &zero, &settings, &exportButton,
                     &loopInButton, &loopOutButton, &loopButton, &sosButton })
    {
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }

    exportVarispeed.setToggleState (true, juce::dontSendNotification);
    exportVarispeed.setColour (juce::ToggleButton::textColourId, Colours::text);
    addAndMakeVisible (exportVarispeed);

    setWantsKeyboardFocus (true);
    setSize (1200, 680);

    if (startAudio)
    juce::RuntimePermissions::request (juce::RuntimePermissions::recordAudio, [this] (bool granted)
    {
        const int inputs = granted ? 16 : 0;   // enough for 8 stereo tracks
        auto error = deviceManager.initialise (inputs, 2, nullptr, true);
        if (error.isNotEmpty())
            status.setText ("Audio error: " + error, juce::dontSendNotification);

        deviceManager.addChangeListener (this);
        deviceManager.addAudioCallback (&engine);
        updateInputNames();
    });

    startTimerHz (30);
}

MainComponent::~MainComponent()
{
    deviceManager.removeAudioCallback (&engine);
    deviceManager.removeChangeListener (this);
}

void MainComponent::changeListenerCallback (juce::ChangeBroadcaster*)
{
    updateInputNames();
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

    for (auto* s : strips)
        s->setInputNames (names);
}

void MainComponent::showAudioSettings()
{
    auto* selector = new juce::AudioDeviceSelectorComponent (deviceManager, 0, 16, 2, 2, false, false, true, false);
    selector->setSize (520, 420);

    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (selector);
    o.dialogTitle = "Audio Settings";
    o.dialogBackgroundColour = Colours::panel;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.launchAsync();
}

void MainComponent::exportStems()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a folder for the stems",
                                                   juce::File::getSpecialLocation (juce::File::userMusicDirectory));

    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& fc)
    {
        auto folder = fc.getResult();
        if (folder == juce::File())
            return;

        auto result = engine.exportStems (folder, exportVarispeed.getToggleState());
        if (result.failed())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Export failed", result.getErrorMessage());
        else
            folder.revealToUser();
    });
}

void MainComponent::timerCallback()
{
    const double t = engine.getCounterSeconds();
    counter.setText ((t < 0.0 ? "" : " ") + formatCounter (t), juce::dontSendNotification);

    loopButton.setToggleState (engine.isLoopEnabled(), juce::dontSendNotification);
    sosButton.setToggleState (engine.soundOnSound.load(), juce::dontSendNotification);
    keepKnob.setAlpha (engine.soundOnSound.load() ? 1.0f : 0.5f);
    {
        juce::String info = "Loop  " + (engine.hasLoopIn()  ? formatCounter (engine.getLoopInCounterSeconds())  : juce::String ("--:--.-"))
                          + "  to  " + (engine.hasLoopOut() ? formatCounter (engine.getLoopOutCounterSeconds()) : juce::String ("--:--.-"));
        if (engine.isLoopEnabled() && ! engine.hasValidLoop())
            info << "   (set IN and OUT)";
        else if (engine.isLoopEnabled() && engine.isRecordEngaged())
            info << "   layer " << (engine.getLoopPasses() + 1);
        loopInfo.setText (info, juce::dontSendNotification);
    }

    const auto mode = engine.getMode();
    playButton.setToggleState (mode == TapeEngine::Mode::playing, juce::dontSendNotification);
    recButton.setToggleState (engine.isRecordEngaged(), juce::dontSendNotification);

    latencyLabel.setText ("Overdub latency: " + juce::String (engine.getReportedLatencyMs(), 1) + " ms + trim",
                          juce::dontSendNotification);

    for (auto* s : strips)
        s->refresh();
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    const auto c = key.getTextCharacter();

    if (key == juce::KeyPress::spaceKey)
    {
        if (engine.getMode() == TapeEngine::Mode::playing) engine.stop(); else engine.play();
        return true;
    }
    if (c == 'r' || c == 'R')                    { engine.toggleRecord(); return true; }
    if (key == juce::KeyPress::homeKey || c == 'z') { engine.returnToZero(); return true; }
    if (c == '[')                                { engine.rewind(); return true; }
    if (c == ']')                                { engine.fastForward(); return true; }
    if (c == 'i' || c == 'I')                    { engine.setLoopInHere(); return true; }
    if (c == 'o' || c == 'O')                    { engine.setLoopOutHere(); return true; }
    if (c == 'l' || c == 'L')                    { engine.setLoopEnabled (! engine.isLoopEnabled()); return true; }
    if (c == 's' || c == 'S')                    { engine.soundOnSound = ! engine.soundOnSound.load(); return true; }
    if (c >= '1' && c < '1' + TapeEngine::numTracks)
    {
        auto& tr = engine.track (c - '1');
        tr.armed = ! tr.armed.load();
        return true;
    }
    return false;
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (Porta::body);

    // Slightly recessed bands behind the display/pitch area and the transport, like the panel's sections.
    const auto b = getLocalBounds();
    g.setColour (Porta::bodyDark.withAlpha (0.55f));
    g.fillRect (b.withHeight (102));
    g.fillRect (b.withTop (b.getBottom() - 104));
    g.setColour (Porta::bodyLight.withAlpha (0.6f));
    g.fillRect (0, 102, b.getWidth(), 1);
    g.fillRect (0, b.getBottom() - 104, b.getWidth(), 1);
}

void MainComponent::resized()
{
    auto r = getLocalBounds().reduced (12);

    auto top = r.removeFromTop (84);
    counter.setBounds (top.removeFromLeft (220).withSizeKeepingCentre (220, 60));
    top.removeFromLeft (16);
    auto pitchRow = top.removeFromTop (30);
    pitchLabel.setBounds (pitchRow.removeFromLeft (56));
    pitch.setBounds (pitchRow);
    pitchMarkers.setBounds (pitch.getX(), top.getY(), pitch.getWidth(), 24);   // same x/width as slider
    top.removeFromTop (26);
    tapeKey.setBounds (top.removeFromRight (90).reduced (0, 2));
    keyLabel.setBounds (top.removeFromRight (70));
    status.setBounds (top);

    r.removeFromTop (8);
    auto bottom = r.removeFromBottom (92);

    auto stripWidth = r.getWidth() / TapeEngine::numTracks;
    for (auto* s : strips)
        s->setBounds (r.removeFromLeft (stripWidth));

    bottom.removeFromTop (10);
    auto transport = bottom.removeFromTop (40);
    auto keepArea = transport.removeFromRight (52);
    keepKnob.setBounds (keepArea.withTrimmedBottom (10).withSizeKeepingCentre (44, 44).translated (0, -2));
    keepLabel.setBounds (keepArea.removeFromBottom (12).translated (0, 6));
    const int w = juce::jmin (104, transport.getWidth() / 11);
    for (auto* b : { &rew, &ff, &stopButton, &playButton, &recButton, &rtz, &zero })
        b->setBounds (transport.removeFromLeft (w).reduced (3));
    for (auto* b : { &sosButton, &loopButton, &loopOutButton, &loopInButton })
        b->setBounds (transport.removeFromRight (w).reduced (3));

    bottom.removeFromTop (8);
    latencyLabel.setBounds (bottom.removeFromLeft (200));
    latencyTrim.setBounds (bottom.removeFromLeft (220));
    settings.setBounds (bottom.removeFromRight (130).reduced (2));
    exportButton.setBounds (bottom.removeFromRight (120).reduced (2));
    exportVarispeed.setBounds (bottom.removeFromRight (190));
    bottom.removeFromLeft (16);
    loopInfo.setBounds (bottom);
}
