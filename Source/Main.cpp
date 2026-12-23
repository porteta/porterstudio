#include <juce_gui_basics/juce_gui_basics.h>
#include <exception>
#include <typeinfo>
#include "MainComponent.h"
#include "PortaLookAndFeel.h"
#include "AppIcon.h"
#include "CalibrationDialog.h"

class PorterStudioApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override          { return isSnapshotRun(); }

    static bool isSnapshotRun() { return getCommandLineParameters().contains ("--snapshot") || getCommandLineParameters().contains ("--render-icon"); }

    void initialise (const juce::String&) override
    {
        installCrashLogger();
        juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);

        if (! isSnapshotRun())
            migrateFromOldNames();

        // Dev aid: `PorterStudio --snapshot out.png` renders the main window to a PNG and quits.
        // Dev aid: `PorterStudio --snapshot-calibrate out.png <step 1-3> [result]` renders the calibration dialog.
        if (getCommandLineParameterArray().contains ("--snapshot-calibrate"))
        {
            auto args = getCommandLineParameterArray();
            const int at = args.indexOf ("--snapshot-calibrate");
            auto out = juce::File::getCurrentWorkingDirectory().getChildFile (args[at + 1]);
            const int step = args[at + 2].getIntValue();
            const bool withResult = args.contains ("result");
            juce::Timer::callAfterDelay (300, [out, step, withResult]
            {
                TapeEngine engine;
                CalibrationDialog dialog (engine, nullptr, 0, nullptr);
                dialog.showStepForSnapshot (step, withResult);
                auto image = dialog.createComponentSnapshot (dialog.getLocalBounds(), true, 2.0f);
                out.deleteFile();
                juce::FileOutputStream stream (out);
                juce::PNGImageFormat().writeImageToStream (image, stream);
                quit();
            });
            return;
        }

        // Dev aid: `PorterStudio --render-icon out.png` draws the app icon at 1024 px.
        if (getCommandLineParameterArray().contains ("--render-icon"))
        {
            auto args = getCommandLineParameterArray();
            auto out = juce::File::getCurrentWorkingDirectory().getChildFile (args[args.indexOf ("--render-icon") + 1]);
            juce::Timer::callAfterDelay (100, [out]
            {
                juce::Image image (juce::Image::ARGB, 1024, 1024, true);
                {
                    juce::Graphics g (image);
                    AppIcon::draw (g, 1024.0f);
                }
                out.deleteFile();
                juce::FileOutputStream stream (out);
                juce::PNGImageFormat().writeImageToStream (image, stream);
                quit();
            });
            return;
        }

        if (isSnapshotRun())
        {
            auto args = getCommandLineParameterArray();
            auto out = juce::File::getCurrentWorkingDirectory().getChildFile (args[args.indexOf ("--snapshot") + 1]);
            juce::Timer::callAfterDelay (300, [out]
            {
                MainComponent ui (false);
                ui.setSize (1440, 800);
                ui.refreshDisplays();
                auto image = ui.createComponentSnapshot (ui.getLocalBounds(), true, 2.0f);
                out.deleteFile();
                juce::FileOutputStream stream (out);
                juce::PNGImageFormat().writeImageToStream (image, stream);
                quit();
            });
            return;
        }

        mainWindow = std::make_unique<MainWindow> (getApplicationName());
    }

    void shutdown() override
    {
        mainWindow = nullptr;
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }
    void systemRequestedQuit() override { quit(); }

    class MainWindow : public juce::DocumentWindow
    {
    public:
        explicit MainWindow (const juce::String& name)
            : DocumentWindow (name, Porta::ui.body, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent(), true);
            setResizable (true, true);
            setResizeLimits (1300, 720, 2800, 1600);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }

        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }

    private:
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
    };

private:
    // An exception nothing catches ends the app, and the system's crash report doesn't say what it
    // was. Note its type and message in ~/Library/Logs/PorterStudio/crash.log first.
    static void installCrashLogger()
    {
        std::set_terminate ([]
        {
            juce::String what = "no exception (std::terminate called directly)";
            if (auto e = std::current_exception())
            {
                try { std::rethrow_exception (e); }
                catch (const std::exception& x) { what = juce::String (typeid (x).name()) + ": " + x.what(); }
                catch (...)                     { what = "an exception that isn't a std::exception"; }
            }
            const auto log = juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                                 .getChildFile ("Library/Logs/PorterStudio/crash.log");
            log.getParentDirectory().createDirectory();
            log.appendText (juce::Time::getCurrentTime().toString (true, true, true, true) + "  PorterStudio "
                            + JUCE_APPLICATION_VERSION_STRING + "  uncaught " + what + "\n");
            std::abort();
        });
    }

    // One-time move of the library and settings from the app's old names ("Tracker", then "FourTrack").
    static void migrateFromOldNames()
    {
        for (const auto* oldName : { "Tracker", "FourTrack" })
            migrateFrom (oldName);
    }

    static void migrateFrom (const juce::String& oldName)
    {
        const auto music = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
        const auto oldTapes = music.getChildFile (oldName).getChildFile ("Tapes");
        const auto newTapes = music.getChildFile ("PorterStudio").getChildFile ("Tapes");

        if (oldTapes.isDirectory() && ! newTapes.exists()
            && juce::SystemStats::getEnvironmentVariable ("PORTERSTUDIO_LIBRARY", {}).isEmpty())
        {
            newTapes.getParentDirectory().createDirectory();
            if (oldTapes.moveFileTo (newTapes))
                if (auto oldParent = oldTapes.getParentDirectory(); oldParent.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 0)
                    oldParent.deleteFile();
        }

        const auto support = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Application Support");
        const auto oldSettings = support.getChildFile (oldName).getChildFile (oldName + ".settings");
        const auto newSettings = support.getChildFile ("PorterStudio").getChildFile ("PorterStudio.settings");

        if (oldSettings.existsAsFile() && ! newSettings.exists())
        {
            newSettings.getParentDirectory().createDirectory();
            // keep the audio device choice and latency calibration; point "last tape" at the moved library
            const auto text = oldSettings.loadFileAsString().replace (oldTapes.getFullPathName(), newTapes.getFullPathName());
            if (newSettings.replaceWithText (text))
            {
                oldSettings.deleteFile();
                oldSettings.getParentDirectory().deleteFile();   // only succeeds if empty
            }
        }
    }

    PortaLookAndFeel lookAndFeel;
    std::unique_ptr<MainWindow> mainWindow;
};

START_JUCE_APPLICATION (PorterStudioApplication)
