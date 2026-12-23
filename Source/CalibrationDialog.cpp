#include "CalibrationDialog.h"
#include "PortaLookAndFeel.h"

namespace
{
    const char* cableSteps =
        "1.  Run a cable from an output that plays PorterStudio (a spare line out, monitor out or headphone out) "
        "into a spare input channel.\n\n"
        "2.  Keep that channel out of the mix you're listening to. On a mixer like the L12, pull its fader "
        "down or take it off the master bus, or the clicks will feed back into themselves.\n\n"
        "3.  Turn your speakers or headphones down a bit. PorterStudio plays short clicks while it measures.";

    const char* micSteps =
        "1.  Put a mic close to the speaker that plays PorterStudio, a few centimetres away. Every 34 cm of air "
        "adds 1 ms that isn't part of your real recording path.\n\n"
        "2.  Keep that mic's channel out of the speaker mix (fader down or off the master bus) so it can't feed back.\n\n"
        "3.  Keep the room quiet while measuring. PorterStudio plays short clicks through the speaker.";

    const char* levelText =
        "Pick the input the loopback comes into, then play the test clicks and set that input's gain "
        "so the meter sits in the green. Anything from quiet to fairly loud works; avoid the red.";

    const char* measureText =
        "PorterStudio stops the tape, plays 8 clicks (about 3 seconds) and finds each one on the input. "
        "Nothing is recorded to your tape.";

    juce::String signedMs (double ms)   { return (ms >= 0.0 ? "+" : "") + juce::String (ms, 1) + " ms"; }
}

CalibrationDialog::CalibrationDialog (TapeEngine& e, juce::AudioDeviceManager* dm, int preferredInput,
                                      std::function<void (double, int)> apply)
    : engine (e), deviceManager (dm), onApply (std::move (apply))
{
    setSize (600, 470);

    title.setText ("Calibrate overdub latency", juce::dontSendNotification);
    title.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    title.setColour (juce::Label::textColourId, Porta::ui.text);
    addAndMakeVisible (title);

    stepLabel.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    stepLabel.setColour (juce::Label::textColourId, Porta::ui.accent);
    addAndMakeVisible (stepLabel);

    for (auto* l : { &body, &levelStatus, &resultLabel })
    {
        l->setFont (juce::FontOptions (14.5f));
        l->setColour (juce::Label::textColourId, Porta::ui.text);
        l->setJustificationType (juce::Justification::topLeft);
        l->setMinimumHorizontalScale (1.0f);   // wrap rather than squash
        addAndMakeVisible (*l);
    }
    resultLabel.setFont (juce::FontOptions (15.0f));

    for (auto [b, m] : { std::pair { &cableButton, Method::cable }, std::pair { &micButton, Method::mic } })
    {
        b->setClickingTogglesState (false);
        b->onClick = [this, m = m] { setMethod (m); };
        addAndMakeVisible (*b);
    }

    // inputs as the engine sees them: the device's active input channels, in order
    if (deviceManager != nullptr)
    {
        if (auto* device = deviceManager->getCurrentAudioDevice())
        {
            auto all = device->getInputChannelNames();
            auto active = device->getActiveInputChannels();
            int n = 0;
            for (int i = 0; i < all.size(); ++i)
                if (active[i])
                {
                    input.addItem ("In " + juce::String (n + 1) + ": " + all[i], n + 1);
                    ++n;
                }
            deviceLine = device->getName() + "   |   " + juce::String (device->getCurrentSampleRate() / 1000.0, 1) + " kHz   |   "
                       + juce::String (device->getCurrentBufferSizeSamples()) + " samples   |   driver reports "
                       + juce::String (reportedMs(), 1) + " ms";
        }
    }
    if (deviceLine.isEmpty())
        deviceLine = "No audio device is running. Open Audio Settings first.";

    if (input.getNumItems() > 0)
        input.setSelectedId (juce::jlimit (1, input.getNumItems(), preferredInput + 1), juce::dontSendNotification);
    input.onChange = [this]
    {
        if (engine.calibrator.getState() == LatencyCalibrator::State::levelCheck)
        {
            engine.calibrator.stop();
            juce::Timer::callAfterDelay (60, [safe = juce::Component::SafePointer<CalibrationDialog> (this)]
            {
                if (safe != nullptr)
                    safe->toggleLevelCheck();
            });
        }
        heldPeak = 0.0f;
    };
    addAndMakeVisible (input);

    clicksButton.setClickingTogglesState (false);
    clicksButton.onClick = [this] { toggleLevelCheck(); };
    addAndMakeVisible (clicksButton);

    measureButton.onClick = [this] { startMeasuring(); };
    addAndMakeVisible (measureButton);

    progressBar.setPercentageDisplay (false);
    progressBar.setColour (juce::ProgressBar::foregroundColourId, Porta::ui.accent);
    addAndMakeVisible (progressBar);

    cancelButton.onClick = [this] { closeDialog(); };
    backButton.onClick = [this] { goTo (step == Step::measure ? Step::level : Step::connect); };
    nextButton.onClick = [this]
    {
        if (step == Step::connect)       goTo (Step::level);
        else if (step == Step::level)    goTo (Step::measure);
        else if (haveResult)
        {
            if (onApply)
                onApply (resultTrimMs, selectedInput());
            closeDialog();
        }
        else
            startMeasuring();
    };
    for (auto* b : { &cancelButton, &backButton, &nextButton })
        addAndMakeVisible (*b);

    engine.stop();   // the tape has to be still while the clicks play
    setMethod (Method::cable);
    goTo (Step::connect);
    startTimerHz (30);
}

CalibrationDialog::~CalibrationDialog()
{
    engine.calibrator.stop();
}

void CalibrationDialog::launch (TapeEngine& engine, juce::AudioDeviceManager& dm, int preferredInput,
                                std::function<void (double, int)> onApply)
{
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (new CalibrationDialog (engine, &dm, preferredInput, std::move (onApply)));
    o.dialogTitle = "Calibrate Overdub Latency";
    o.dialogBackgroundColour = Porta::ui.body;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.launchAsync();
}

void CalibrationDialog::closeDialog()
{
    engine.calibrator.stop();
    if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
        dw->exitModalState (0);
}

void CalibrationDialog::setMethod (Method m)
{
    method = m;
    Porta::setLed (cableButton, m == Method::cable ? Porta::ledAmber : juce::Colours::transparentBlack);
    Porta::setLed (micButton, m == Method::mic ? Porta::ledAmber : juce::Colours::transparentBlack);
    cableButton.setToggleState (m == Method::cable, juce::dontSendNotification);
    micButton.setToggleState (m == Method::mic, juce::dontSendNotification);
    if (step == Step::connect)
        body.setText (m == Method::cable ? cableSteps : micSteps, juce::dontSendNotification);
}

void CalibrationDialog::goTo (Step s)
{
    if (measuring)
        return;
    if (engine.calibrator.getState() == LatencyCalibrator::State::levelCheck)
        engine.calibrator.stop();

    step = s;
    const bool hasInputs = input.getNumItems() > 0;

    cableButton.setVisible (s == Step::connect);
    micButton.setVisible (s == Step::connect);
    input.setVisible (s == Step::level);
    clicksButton.setVisible (s == Step::level);
    levelStatus.setVisible (s == Step::level);
    measureButton.setVisible (false);
    progressBar.setVisible (s == Step::measure);
    resultLabel.setVisible (s == Step::measure);
    backButton.setVisible (s != Step::connect);

    switch (s)
    {
        case Step::connect:
            stepLabel.setText ("STEP 1 OF 3   CONNECT A LOOPBACK", juce::dontSendNotification);
            setMethod (method);
            nextButton.setButtonText ("Next");
            nextButton.setEnabled (true);
            break;
        case Step::level:
            stepLabel.setText ("STEP 2 OF 3   CHOOSE THE INPUT AND SET THE LEVEL", juce::dontSendNotification);
            body.setText (levelText, juce::dontSendNotification);
            levelStatus.setText (hasInputs ? "Press Play test clicks." : "This audio device has no inputs turned on. Enable one in Audio Settings.",
                                 juce::dontSendNotification);
            nextButton.setButtonText ("Next");
            nextButton.setEnabled (hasInputs);
            break;
        case Step::measure:
            stepLabel.setText ("STEP 3 OF 3   MEASURE", juce::dontSendNotification);
            body.setText (measureText, juce::dontSendNotification);
            haveResult = false;
            progress = 0.0;
            resultLabel.setText ({}, juce::dontSendNotification);
            nextButton.setButtonText ("Measure");
            nextButton.setEnabled (hasInputs);
            break;
    }
    clicksButton.setButtonText ("Play test clicks");
    Porta::setLed (clicksButton, juce::Colours::transparentBlack);
    resized();
    repaint();
}

void CalibrationDialog::toggleLevelCheck()
{
    auto& cal = engine.calibrator;
    if (cal.getState() == LatencyCalibrator::State::levelCheck)
    {
        cal.stop();
        clicksButton.setButtonText ("Play test clicks");
        Porta::setLed (clicksButton, juce::Colours::transparentBlack);
        return;
    }

    if (! engine.isFullyStopped())
    {
        engine.stop();
        levelStatus.setText ("Stopping the tape...", juce::dontSendNotification);
        return;
    }

    if (cal.startLevelCheck (selectedInput(), engine.getDeviceRate()))
    {
        clicksButton.setButtonText ("Stop clicks");
        Porta::setLed (clicksButton, Porta::ledGreen);
        heldPeak = 0.0f;
    }
}

void CalibrationDialog::startMeasuring()
{
    if (measuring || selectedInput() < 0)
        return;

    engine.stop();
    haveResult = false;
    measuring = true;
    waitingForStop = true;   // the timer starts the run once the motor has stopped
    progress = 0.0;
    resultLabel.setColour (juce::Label::textColourId, Porta::ui.text);
    resultLabel.setText ("Measuring... keep quiet for a moment.", juce::dontSendNotification);
    nextButton.setEnabled (false);
    backButton.setEnabled (false);
}

void CalibrationDialog::finishMeasuring()
{
    measuring = false;
    const auto result = engine.calibrator.analyse();
    engine.calibrator.stop();   // back to idle
    showResult (result);
}

void CalibrationDialog::showResult (const LatencyCalibrator::Result& r)
{
    backButton.setEnabled (true);
    nextButton.setEnabled (true);

    if (! r.ok)
    {
        haveResult = false;
        resultLabel.setColour (juce::Label::textColourId, Porta::meterAmber);
        resultLabel.setText (r.problem, juce::dontSendNotification);
        nextButton.setButtonText ("Measure again");
        return;
    }

    resultTrimMs = r.roundTripMs - reportedMs();
    haveResult = true;

    juce::String text;
    text << "Round trip:  " << juce::String (r.roundTripMs, 2) << " ms\n"
         << "Driver reports:  " << juce::String (reportedMs(), 2) << " ms\n"
         << "Trim needed:  " << signedMs (resultTrimMs) << "\n\n"
         << r.clicksFound << " of " << r.clicksPlayed << " clicks agreed within "
         << juce::String (r.spreadMs, 2) << " ms.";
    if (r.inverted)
        text << " The loopback flips polarity, which doesn't matter here.";
    if (r.inputPeak >= 0.99f)
        text << "\nThe input was clipping. The result is still usable, but turning the gain down is better.";
    text << "\n\nThe trim is saved for this interface at this sample rate and buffer size.";

    resultLabel.setColour (juce::Label::textColourId, Porta::ui.text);
    resultLabel.setText (text, juce::dontSendNotification);
    nextButton.setButtonText ("Use " + signedMs (resultTrimMs));
    measureButton.setButtonText ("Measure again");
    measureButton.setVisible (true);
    resized();
}

void CalibrationDialog::showStepForSnapshot (int s, bool withResult)
{
    goTo (s <= 1 ? Step::connect : s == 2 ? Step::level : Step::measure);
    if (s == 2)
    {
        meterLevel = heldPeak = 0.22f;
        levelStatus.setColour (juce::Label::textColourId, Porta::meterGreen);
        levelStatus.setText ("Good level.", juce::dontSendNotification);
    }
    if (withResult)
    {
        LatencyCalibrator::Result r;
        r.ok = true; r.roundTripMs = 31.84; r.clicksFound = 8; r.clicksPlayed = 8; r.spreadMs = 0.02;
        progress = 1.0;
        showResult (r);
    }
}

void CalibrationDialog::timerCallback()
{
    auto& cal = engine.calibrator;

    if (step == Step::level)
    {
        const float peak = cal.takeInputPeak();
        meterLevel = std::max (peak, meterLevel * 0.9f);
        heldPeak = std::max (heldPeak * 0.995f, peak);

        if (cal.getState() == LatencyCalibrator::State::levelCheck)
        {
            juce::String text;
            juce::Colour colour = Porta::ui.text;
            if (heldPeak < 0.001f)      { text = "Nothing on this input yet. Check the cable or mic, and the input choice."; colour = Porta::ui.textDim; }
            else if (heldPeak < 0.03f)  { text = "Quiet. It may still work, but turn the input gain up if you can."; colour = Porta::meterAmber; }
            else if (heldPeak < 0.9f)   { text = "Good level."; colour = Porta::meterGreen; }
            else                        { text = "Too hot. Turn the input gain down."; colour = Porta::ledRed; }
            levelStatus.setColour (juce::Label::textColourId, colour);
            levelStatus.setText (text, juce::dontSendNotification);
        }
        else if (levelStatus.getText() == "Stopping the tape..." && engine.isFullyStopped())
        {
            toggleLevelCheck();
        }
        repaint (meterArea.expanded (2));
    }

    if (measuring)
    {
        if (waitingForStop)
        {
            if (engine.isFullyStopped() && cal.startMeasurement (selectedInput(), engine.getDeviceRate()))
                waitingForStop = false;
        }
        else
        {
            progress = cal.getProgress();
            if (cal.getState() == LatencyCalibrator::State::finished)
                finishMeasuring();
            else if (cal.getState() == LatencyCalibrator::State::idle)   // stopped from elsewhere
            {
                measuring = false;
                LatencyCalibrator::Result r;
                r.problem = "The measurement was interrupted. Try again.";
                showResult (r);
            }
        }
    }
}

void CalibrationDialog::paint (juce::Graphics& g)
{
    g.fillAll (Porta::ui.body);

    auto r = getLocalBounds().reduced (24, 0);
    g.setColour (Porta::ui.textDim);
    g.setFont (juce::FontOptions (12.5f));
    g.drawText (deviceLine, r.withY (52).withHeight (18), juce::Justification::centredLeft);

    g.setColour (Porta::ui.bodyDark);
    g.fillRect (0, getHeight() - 62, getWidth(), 62);

    if (step == Step::level && ! meterArea.isEmpty())
    {
        auto m = meterArea.toFloat();
        g.setColour (Porta::ui.displayBg);
        g.fillRoundedRectangle (m, 3.0f);

        // segments across -60..0 dBFS: dim green zone, amber below, red at the top
        auto inner = m.reduced (4.0f);
        const int segments = 40;
        const float segW = inner.getWidth() / (float) segments;
        const float db = juce::Decibels::gainToDecibels (meterLevel, -60.0f);
        const float lit = juce::jmap (db, -60.0f, 0.0f, 0.0f, (float) segments);
        for (int s = 0; s < segments; ++s)
        {
            const float segDb = -60.0f + 60.0f * ((float) s + 0.5f) / (float) segments;
            const bool on = (float) s < lit;
            juce::Colour c = segDb > -1.0f ? (on ? Porta::ledRed : Porta::vfdDim)
                           : segDb < -30.0f ? (on ? Porta::meterAmber : Porta::meterAmberDim)
                                            : (on ? Porta::meterGreen : Porta::meterGreenDim);
            g.setColour (c);
            g.fillRect (inner.getX() + (float) s * segW, inner.getY(), segW - 1.5f, inner.getHeight());
        }

        g.setColour (Porta::ui.textDim);
        g.setFont (juce::FontOptions (11.0f));
        for (int dbMark : { -60, -48, -36, -24, -12, 0 })
        {
            const float x = inner.getX() + inner.getWidth() * (float) (dbMark + 60) / 60.0f;
            g.drawText (juce::String (dbMark), juce::Rectangle<float> (x - 20.0f, m.getBottom() + 2.0f, 40.0f, 14.0f),
                        juce::Justification::centred);
        }
    }
}

void CalibrationDialog::resized()
{
    auto r = getLocalBounds().reduced (24, 0);
    title.setBounds (r.withY (16).withHeight (30));
    stepLabel.setBounds (r.withY (78).withHeight (20));

    auto content = r.withTop (106).withBottom (getHeight() - 72);

    auto footer = getLocalBounds().removeFromBottom (62).reduced (24, 14);
    cancelButton.setBounds (footer.removeFromLeft (100));
    nextButton.setBounds (footer.removeFromRight (150));
    footer.removeFromRight (10);
    backButton.setBounds (footer.removeFromRight (100));

    meterArea = {};
    switch (step)
    {
        case Step::connect:
        {
            auto row = content.removeFromTop (36);
            cableButton.setBounds (row.removeFromLeft (200));
            row.removeFromLeft (10);
            micButton.setBounds (row.removeFromLeft (160));
            content.removeFromTop (14);
            body.setBounds (content);
            break;
        }
        case Step::level:
        {
            body.setBounds (content.removeFromTop (48));
            content.removeFromTop (12);
            auto row = content.removeFromTop (32);
            input.setBounds (row.removeFromLeft (300));
            row.removeFromLeft (12);
            clicksButton.setBounds (row.removeFromLeft (160));
            content.removeFromTop (18);
            meterArea = content.removeFromTop (26);
            content.removeFromTop (24);
            levelStatus.setBounds (content.removeFromTop (44));
            break;
        }
        case Step::measure:
        {
            body.setBounds (content.removeFromTop (48));
            content.removeFromTop (10);
            auto row = content.removeFromTop (14);
            if (measureButton.isVisible())
            {
                row = content.removeFromTop (30);
                measureButton.setBounds (row.removeFromRight (150));
                row.removeFromRight (12);
            }
            progressBar.setBounds (row.withSizeKeepingCentre (row.getWidth(), 12));
            content.removeFromTop (16);
            resultLabel.setBounds (content);
            break;
        }
    }
}
