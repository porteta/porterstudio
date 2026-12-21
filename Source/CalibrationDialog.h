#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include "TapeEngine.h"

// Walks the user through measuring the overdub latency with a loopback:
//   1. connect a cable (or a mic in front of a speaker),
//   2. pick the input and check the level with test clicks,
//   3. measure, then apply the result as the trim.
class CalibrationDialog : public juce::Component, private juce::Timer
{
public:
    CalibrationDialog (TapeEngine&, juce::AudioDeviceManager*, int preferredInput,
                       std::function<void (double trimMs, int inputUsed)> onApply);
    ~CalibrationDialog() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // Dev aid for snapshots: show a step without audio, optionally with a made-up result.
    void showStepForSnapshot (int step, bool withResult);

    static void launch (TapeEngine&, juce::AudioDeviceManager&, int preferredInput,
                        std::function<void (double trimMs, int inputUsed)> onApply);

private:
    enum class Step { connect, level, measure };
    enum class Method { cable, mic };

    void timerCallback() override;
    void goTo (Step);
    void setMethod (Method);
    void toggleLevelCheck();
    void startMeasuring();
    void finishMeasuring();
    void showResult (const LatencyCalibrator::Result&);
    void closeDialog();
    int selectedInput() const   { return input.getSelectedId() - 1; }
    double reportedMs() const   { return engine.getReportedLatencyMs(); }

    TapeEngine& engine;
    juce::AudioDeviceManager* deviceManager;
    std::function<void (double, int)> onApply;

    Step step = Step::connect;
    Method method = Method::cable;
    juce::String deviceLine;

    juce::Label title, stepLabel, body, levelStatus, resultLabel;
    juce::TextButton cableButton { "Cable (recommended)" }, micButton { "Microphone" };
    juce::ComboBox input;
    juce::TextButton clicksButton { "Play test clicks" }, measureButton { "Measure" };
    juce::TextButton cancelButton { "Cancel" }, backButton { "Back" }, nextButton { "Next" };
    double progress = 0.0;
    juce::ProgressBar progressBar { progress };

    juce::Rectangle<int> meterArea;
    float meterLevel = 0.0f, heldPeak = 0.0f;
    bool measuring = false, waitingForStop = false, haveResult = false;
    double resultTrimMs = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CalibrationDialog)
};
