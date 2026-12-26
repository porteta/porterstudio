#include <functional>
// Headless checks for the tape engine: drives the audio callback directly.
#include "../Source/MasterRenderer.h"
#include "../Source/TapeEngine.h"
#include "../Source/TapeLibrary.h"
#include "../Source/TapeOverview.h"
#include "../Source/TapeEditing.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
    constexpr int block = 512;
    constexpr double fs = 48000.0;
    juce::AudioIODeviceCallbackContext ctx;

    // Runs `seconds` of audio. Input 1 carries `inputHz` (0 = silence); input 2 carries
    // `input2Hz`. Output L/R are appended to outL/outR if given.
    void run (TapeEngine& e, double seconds, double inputHz, double& phase, std::vector<float>* outL = nullptr,
              std::vector<float>* outR = nullptr, double input2Hz = 0.0)
    {
        static double phase2 = 0.0;
        std::vector<float> in (block), in2 (block), l (block), r (block);
        const float* ins[] = { in.data(), in2.data() };
        float* outs[] = { l.data(), r.data() };

        for (int done = 0; done < (int) (seconds * fs); done += block)
        {
            for (int i = 0; i < block; ++i)
            {
                in[(size_t) i]  = inputHz  > 0 ? (float) std::sin (phase)  * 0.5f : 0.0f;
                in2[(size_t) i] = input2Hz > 0 ? (float) std::sin (phase2) * 0.5f : 0.0f;
                phase  += juce::MathConstants<double>::twoPi * inputHz / fs;
                phase2 += juce::MathConstants<double>::twoPi * input2Hz / fs;
            }
            e.audioDeviceIOCallbackWithContext (ins, 2, outs, 2, block, ctx);
            if (outL) outL->insert (outL->end(), l.begin(), l.end());
            if (outR) outR->insert (outR->end(), r.begin(), r.end());
        }
    }

    // Feeds a constant `value` on input 1 for `seconds`, appending output L.
    void runDC (TapeEngine& e, double seconds, float value, std::vector<float>* outL = nullptr)
    {
        std::vector<float> in (block, value), in2 (block, 0.0f), l (block), r (block);
        const float* ins[] = { in.data(), in2.data() };
        float* outs[] = { l.data(), r.data() };
        for (int done = 0; done < (int) (seconds * fs); done += block)
        {
            e.audioDeviceIOCallbackWithContext (ins, 2, outs, 2, block, ctx);
            if (outL) outL->insert (outL->end(), l.begin(), l.end());
        }
    }

    // Records `passes` loop passes of DC `value` onto track 1, then returns the steady output
    // level of the loop's middle on playback.
    double loopLayerLevel (bool sos, float keep, int passes, double& loopInSec, double& loopOutSec, bool& stayedInLoop,
                           double latencyMs = 0.0)
    {
        TapeEngine e;
        e.userLatencyMs = latencyMs;
        e.play();               runDC (e, 0.6, 0.0f);
        e.setLoopInHere();      runDC (e, 1.0, 0.0f);
        e.setLoopOutHere();
        e.stop();               runDC (e, 0.6, 0.0f);
        e.setLoopEnabled (true);
        loopInSec = e.getLoopInCounterSeconds();
        loopOutSec = e.getLoopOutCounterSeconds();

        e.soundOnSound = sos;
        e.overdubKeep = keep;
        e.track (0).armed = true;
        e.toggleRecord();       // REC+PLAY: jumps to loop in
        for (int guard = 0; e.getLoopPasses() < passes && guard < 2000; ++guard)
            runDC (e, block / fs, 0.2f);
        e.toggleRecord();       // punch out right after the last wrap
        e.track (0).armed = false;

        std::vector<float> out;
        stayedInLoop = true;
        for (int b = 0; b < 300; ++b)   // ~3.2 s, several loop passes
        {
            runDC (e, block / fs, 0.0f, &out);
            const auto c = e.getCounterSeconds();
            if (c < loopInSec - 0.02 || c > loopOutSec + 0.02)
                stayedInLoop = false;
        }

        // median of the last second, which avoids the punch-out ramp and loop seams
        std::vector<float> tail (out.end() - (long) fs, out.end());
        std::nth_element (tail.begin(), tail.begin() + (long) tail.size() / 2, tail.end());
        return tail[tail.size() / 2];
    }

    double measureHz (const std::vector<float>& x, double fromSec, double toSec)
    {
        int crossings = 0;
        const auto a = (size_t) (fromSec * fs), b = (size_t) (toSec * fs);
        int first = -1, last = -1;
        for (size_t i = a + 1; i < b; ++i)
            if (x[i - 1] < 0.0f && x[i] >= 0.0f) { if (first < 0) first = (int) i; last = (int) i; ++crossings; }
        return crossings > 1 ? (crossings - 1) * fs / (last - first) : 0.0;
    }

    // exported stem files, without the master mix
    juce::Array<juce::File> stemFilesIn (const juce::File& folder)
    {
        auto files = folder.findChildFiles (juce::File::findFiles, false, "*.wav");
        files.removeIf ([] (const juce::File& f) { return f.getFileName().endsWith (" - Master.wav"); });
        return files;
    }

    juce::AudioBuffer<float> readMasterIn (const juce::File& folder)
    {
        const auto files = folder.findChildFiles (juce::File::findFiles, false, "* - Master.wav");
        if (files.size() != 1)
            return {};
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (files[0]));
        juce::AudioBuffer<float> b ((int) reader->numChannels, (int) reader->lengthInSamples);
        reader->read (&b, 0, b.getNumSamples(), 0, true, true);
        return b;
    }

    bool check (const char* name, double got, double want, double tol)
    {
        const bool ok = std::abs (got - want) <= tol;
        std::printf ("%s %-40s got %.2f, want %.2f +/- %.2f\n", ok ? "PASS" : "FAIL", name, got, want, tol);
        return ok;
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    bool ok = true;
    double phase = 0;

    for (double vs : { -0.10, 0.0, 0.10 })
    {
        TapeEngine e;
        e.track (0).armed = true;
        e.setVarispeed (vs);
        e.toggleRecord();                     // REC+PLAY from stop
        run (e, 3.0, 1000.0, phase);          // record 1 kHz
        e.stop();               run (e, 0.5, 0, phase);
        e.returnToZero();       run (e, 2.0, 0, phase);
        ok &= check ("returned to zero (s)", e.getCounterSeconds(), 0.0, 0.001);

        e.track (0).armed = false;
        e.setVarispeed (0.0);
        std::vector<float> out;
        e.play();
        run (e, 2.0, 0, phase, &out);

        char name[64];
        std::snprintf (name, sizeof name, "rec at %+.0f%%, play at 0%% (Hz)", vs * 100);
        ok &= check (name, measureHz (out, 0.8, 1.8), 1000.0 / (1.0 + vs), 2.0);
    }

    {
        // Record at 0%, play back at +12%: pitch should go up 12%.
        TapeEngine e;
        e.track (0).armed = true;
        e.toggleRecord();       run (e, 3.0, 500.0, phase);
        e.stop();               run (e, 0.5, 0, phase);
        e.returnToZero();       run (e, 2.0, 0, phase);
        e.track (0).armed = false;
        e.setVarispeed (0.12);
        std::vector<float> out;
        e.play();               run (e, 2.0, 0, phase, &out);
        ok &= check ("rec at 0%, play at +12% (Hz)", measureHz (out, 0.8, 1.8), 560.0, 2.0);
    }

    {
        // A full octave either way: record 500 Hz at normal speed, play it at half and double speed.
        // Double speed still plays at full level (fast winding is the only thing turned down).
        float normalPeak = 0.0f;
        for (auto [vs, wantHz] : { std::pair { 0.0, 500.0 }, std::pair { -0.5, 250.0 }, std::pair { 1.0, 1000.0 } })
        {
            TapeEngine e;
            e.track (0).armed = true;
            e.toggleRecord();       run (e, 6.0, 500.0, phase);
            e.stop();               run (e, 0.5, 0, phase);
            e.returnToZero();       run (e, 2.0, 0, phase);
            e.track (0).armed = false;
            e.setVarispeed (vs);
            std::vector<float> out;
            e.play();               run (e, 2.0, 0, phase, &out);
            char name[64];
            std::snprintf (name, sizeof name, "octave: play at %+.0f%% (Hz)", vs * 100);
            ok &= check (name, measureHz (out, 0.8, 1.8), wantHz, 2.0);
            float pk = 0.0f;
            for (size_t i = (size_t) (0.8 * fs); i < (size_t) (1.8 * fs); ++i) pk = std::max (pk, std::abs (out[i]));
            if (vs == 0.0)   // NOLINT: exact
                normalPeak = pk;
            else
                ok &= check ("octave: same level as normal speed (ratio)", pk / normalPeak, 1.0, 0.03);
        }
        TapeEngine e;
        e.setVarispeed (3.0);
        ok &= check ("octave: speed tops out at double", e.getVarispeed(), 1.0, 1e-9);
        e.setVarispeed (-0.9);
        ok &= check ("octave: and bottoms out at half", e.getVarispeed(), -0.5, 1e-9);
        ok &= check ("octave: 12 st is double speed", TapeEngine::varispeedForSemitones (12.0), 1.0, 1e-12);
    }

    {
        // Stereo track records an input pair and keeps the channels separate; mono tracks
        // can't change format once they hold audio.
        TapeEngine e;
        ok &= check ("set track 1 stereo (1 = ok)", e.setTrackStereo (0, true) ? 1 : 0, 1, 0);
        e.track (0).armed = true;
        e.track (0).inputChannel = 0;   // inputs 1+2
        e.toggleRecord();       run (e, 3.0, 400.0, phase, nullptr, nullptr, 700.0);
        e.stop();               run (e, 0.5, 0, phase);
        e.returnToZero();       run (e, 2.0, 0, phase);
        e.track (0).armed = false;
        std::vector<float> l, r;
        e.play();               run (e, 2.0, 0, phase, &l, &r);
        ok &= check ("stereo track, left channel (Hz)",  measureHz (l, 0.8, 1.8), 400.0, 2.0);
        ok &= check ("stereo track, right channel (Hz)", measureHz (r, 0.8, 1.8), 700.0, 2.0);
        ok &= check ("can't flip a recorded track (0 = refused)", e.setTrackStereo (0, false) ? 1 : 0, 0, 0);
        e.stop();               run (e, 0.5, 0, phase);
        e.eraseTrack (0);
        ok &= check ("flip allowed after erase (1 = ok)", e.setTrackStereo (0, false) ? 1 : 0, 1, 0);

        // Mono track 8 on input 2 still works alongside.
        TapeEngine e2;
        e2.track (7).armed = true;
        e2.track (7).inputChannel = 1;
        e2.toggleRecord();      run (e2, 3.0, 0, phase, nullptr, nullptr, 900.0);
        e2.stop();              run (e2, 0.5, 0, phase);
        e2.returnToZero();      run (e2, 2.0, 0, phase);
        e2.track (7).armed = false;
        std::vector<float> l2;
        e2.play();              run (e2, 2.0, 0, phase, &l2);
        ok &= check ("mono track 8 from input 2 (Hz)", measureHz (l2, 0.8, 1.8), 900.0, 2.0);
    }

    {
        double in = 0, outS = 0;
        bool inLoop = false;
        const double one = loopLayerLevel (true, 1.0f, 1, in, outS, inLoop);
        ok &= check ("loop length (s)", outS - in, 1.0, 0.1);
        ok &= check ("playhead stays inside loop (1 = yes)", inLoop ? 1 : 0, 1, 0);
        ok &= check ("1 S-O-S pass level", one, 0.2 * 0.8 * 0.9 * std::cos (juce::MathConstants<double>::pi / 4), 0.005);
        ok &= check ("2 S-O-S passes, keep 100% (x one pass)", loopLayerLevel (true, 1.0f, 2, in, outS, inLoop) / one, 2.0, 0.02);
        ok &= check ("3 S-O-S passes, keep 100% (x one pass)", loopLayerLevel (true, 1.0f, 3, in, outS, inLoop) / one, 3.0, 0.03);
        ok &= check ("2 S-O-S passes, keep 50% (x one pass)",  loopLayerLevel (true, 0.5f, 2, in, outS, inLoop) / one, 1.5, 0.02);
        ok &= check ("3 S-O-S passes with 30 ms latency (x one)", loopLayerLevel (true, 1.0f, 3, in, outS, inLoop, 30.0) / one, 3.0, 0.03);
        ok &= check ("2 replace passes (x one pass)",          loopLayerLevel (false, 1.0f, 2, in, outS, inLoop) / one, 1.0, 0.02);
    }

    {
        // Save a tape, load it into a fresh engine, and check audio + settings survive.
        juce::TemporaryFile tempRoot;
        TapeLibrary lib (tempRoot.getFile());
        auto folder = lib.createTape ("Song idea");

        TapeEngine a;
        TapeLibrary::UiState ui;
        ok &= check ("load empty tape (1 = ok)", lib.load (a, folder, ui).wasOk() ? 1 : 0, 1, 0);

        a.setTrackStereo (0, true);
        a.track (0).armed = true;
        a.track (2).armed = true;
        a.track (2).inputChannel = 1;
        a.toggleRecord();       run (a, 2.0, 400.0, phase, nullptr, nullptr, 700.0);
        a.stop();               run (a, 0.5, 0, phase);
        a.track (0).armed = a.track (2).armed = false;
        a.track (2).level = 0.5f;
        a.track (2).pan = -0.25f;
        a.track (5).muted = true;
        a.track (6).soloed = true;
        a.track (6).gainDb = -4.5f;
        a.setFlipStateDirect (true, 12345.0);
        a.setVarispeed (0.05);
        a.setLoopEnabled (true);
        a.soundOnSound = true;
        a.overdubKeep = 0.7f;
        ui.trackNames[2] = "Bass DI";
        ok &= check ("needs save after recording (1 = yes)", lib.needsSave (a, ui) ? 1 : 0, 1, 0);
        ok &= check ("save (1 = ok)", lib.save (a, ui).wasOk() ? 1 : 0, 1, 0);
        ok &= check ("clean after save (0 = clean)", lib.needsSave (a, ui) ? 1 : 0, 0, 0);
        ok &= check ("wrote track1.wav + track3.wav only", (folder.getChildFile ("track1.wav").existsAsFile() ? 1 : 0)
                                                             + (folder.getChildFile ("track3.wav").existsAsFile() ? 1 : 0)
                                                             + (folder.getChildFile ("track2.wav").existsAsFile() ? 10 : 0), 2, 0);

        TapeEngine b;
        TapeLibrary lib2 (tempRoot.getFile());
        TapeLibrary::UiState ui2;
        ok &= check ("reload (1 = ok)", lib2.load (b, folder, ui2).wasOk() ? 1 : 0, 1, 0);
        double maxDiff = 0;
        for (int t2 : { 0, 2 })
            for (int c = 0; c < (t2 == 0 ? 2 : 1); ++c)
                for (int64_t k = 0; k <= a.track (t2).extent.load(); ++k)
                    maxDiff = std::max (maxDiff, (double) std::abs (a.trackData (t2, c)[k] - b.trackData (t2, c)[k]));
        ok &= check ("audio identical after reload (max diff)", maxDiff, 0.0, 0.0);
        ok &= check ("extent restored", (double) b.track (0).extent.load(), (double) a.track (0).extent.load(), 0);
        ok &= check ("track 1 stereo restored", b.track (0).stereo.load() ? 1 : 0, 1, 0);
        ok &= check ("track 3 level", b.track (2).level.load(), 0.5, 1e-6);
        ok &= check ("track 3 pan", b.track (2).pan.load(), -0.25, 1e-6);
        ok &= check ("track 6 muted", b.track (5).muted.load() ? 1 : 0, 1, 0);
        ok &= check ("track 7 soloed", b.track (6).soloed.load() ? 1 : 0, 1, 0);
        ok &= check ("track 7 gain", b.track (6).gainDb.load(), -4.5, 1e-6);
        ok &= check ("flipped", b.isFlipped() ? 1 : 0, 1, 0);
        ok &= check ("click origin", b.getClickOrigin(), 12345.0, 1e-9);
        ok &= check ("varispeed", b.getVarispeed(), 0.05, 1e-9);
        ok &= check ("keep", b.overdubKeep.load(), 0.7, 1e-6);
        ok &= check ("track 3 name restored", ui2.trackNames[2] == "Bass DI" ? 1 : 0, 1, 0);
        ok &= check ("unnamed track stays empty", ui2.trackNames[0].isEmpty() ? 1 : 0, 1, 0);
        ok &= check ("position restored (s)", b.getAbsoluteSeconds(), a.getAbsoluteSeconds(), 1e-6);
        ok &= check ("clean right after load (0 = clean)", lib2.needsSave (b, ui2) ? 1 : 0, 0, 0);

        // Loading a different (empty) tape clears the machine.
        auto other = lib2.createTape ("Another");
        lib2.load (b, other, ui2);
        ok &= check ("empty tape after swap (extent)", (double) b.track (0).extent.load(), 0, 0);
        ok &= check ("mixer reset after swap (stereo)", b.track (0).stereo.load() ? 1 : 0, 0, 0);

        lib2.renameTape (folder, "Renamed idea");
        ok &= check ("rename persisted", TapeLibrary::readInfo (folder).name == "Renamed idea" ? 1 : 0, 1, 0);
        auto dup = lib2.duplicateTape (folder);
        ok &= check ("duplicate has audio + name", (dup.getChildFile ("track1.wav").existsAsFile()
                                                    && TapeLibrary::readInfo (dup).name == "Renamed idea (copy)") ? 1 : 0, 1, 0);
        ok &= check ("library lists 3 tapes", lib2.listTapes().size(), 3, 0);
        tempRoot.getFile().deleteRecursively();
    }

    {
        // New tape default: a tape's setup carries to new tapes; its audio and recording state don't.
        juce::TemporaryFile tempRoot;
        TapeLibrary lib (tempRoot.getFile());
        auto source = lib.createTape ("Setup");
        TapeEngine a;
        TapeLibrary::UiState ui;
        lib.load (a, source, ui);
        a.setTrackStereo (1, true);
        a.track (1).inputChannel = 4;
        a.track (1).level = 0.4f;
        a.track (1).tone = -0.3f;
        a.track (1).loCut = true;
        a.track (3).gainDb = 6.0f;
        ui.trackNames[1] = "Keys";
        a.metronome.enabled = true;
        a.metronome.bpm = 87.0;
        a.metronome.groove = 3;
        a.soundOnSound = true;
        a.setVarispeed (0.1);
        a.setLoopPoints (48000, 96000);
        a.setLoopEnabled (true);
        auto* d = a.trackData (0, 0);
        for (int i = 0; i < 4800; ++i) d[i] = 0.5f;
        a.setTrackExtent (0, 4799);

        ok &= check ("default: none to start with", lib.hasNewTapeDefault() ? 1 : 0, 0, 0);
        ok &= check ("default: set from the loaded tape (unsaved)", lib.setNewTapeDefault (source, a, ui).wasOk() ? 1 : 0, 1, 0);
        auto fresh = lib.createTape ("Next song");
        TapeEngine b;
        TapeLibrary::UiState ui2;
        lib.load (b, fresh, ui2);
        ok &= check ("default: new tape keeps its own name", TapeLibrary::readInfo (fresh).name == "Next song" ? 1 : 0, 1, 0);
        ok &= check ("default: stereo track", b.track (1).stereo.load() ? 1 : 0, 1, 0);
        ok &= check ("default: input", b.track (1).inputChannel.load(), 4, 0);
        ok &= check ("default: fader", b.track (1).level.load(), 0.4, 1e-6);
        ok &= check ("default: EQ", b.track (1).tone.load(), -0.3, 1e-6);
        ok &= check ("default: lo cut", b.track (1).loCut.load() ? 1 : 0, 1, 0);
        ok &= check ("default: gain", b.track (3).gainDb.load(), 6.0, 1e-6);
        ok &= check ("default: track name", ui2.trackNames[1] == "Keys" ? 1 : 0, 1, 0);
        ok &= check ("default: click on", b.metronome.enabled.load() ? 1 : 0, 1, 0);
        ok &= check ("default: click bpm", b.metronome.bpm.load(), 87.0, 1e-9);
        ok &= check ("default: groove", b.metronome.groove.load(), 3, 0);
        ok &= check ("default: S-O-S", b.soundOnSound.load() ? 1 : 0, 1, 0);
        ok &= check ("default: no audio", b.trackHasAudio (0) ? 1 : 0, 0, 0);
        ok &= check ("default: pitch not carried", b.getVarispeed(), 0.0, 0.0);
        ok &= check ("default: loop not carried", b.hasLoopIn() || b.isLoopEnabled() ? 1 : 0, 0, 0);

        lib.clearNewTapeDefault();
        auto plain = lib.createTape ("Plain");
        TapeEngine c;
        TapeLibrary::UiState ui3;
        lib.load (c, plain, ui3);
        ok &= check ("default: reset gives built-in defaults", c.track (1).stereo.load() || c.metronome.enabled.load() ? 1 : 0, 0, 0);
        ok &= check ("default: the default file isn't listed as a tape", lib.listTapes().size(), 3, 0);
        tempRoot.getFile().deleteRecursively();
    }

    {
        // Armed track: input shows on the meter but only reaches the output with monitoring on.
        TapeEngine e;
        e.track (0).armed = true;
        std::vector<float> out;
        double ph = 0;
        run (e, 0.2, 500.0, ph, &out);
        float outPeak = 0;
        for (auto v : out) outPeak = std::max (outPeak, std::abs (v));
        ok &= check ("monitoring off: armed input not in output", outPeak, 0.0, 1e-6);
        ok &= check ("monitoring off: meter still shows input", e.track (0).peak[0].exchange (0.0f), 0.5, 0.01);
        {
            const int n = e.track (0).sumCount.exchange (0);
            const double rms = n > 0 ? std::sqrt (e.track (0).sumSquares[0].exchange (0.0f) / n) : 0.0;
            ok &= check ("VU feed: average level of a 0.5 sine", rms, 0.5 / std::sqrt (2.0), 0.005);
        }

        e.monitorInputs = true;
        out.clear();
        run (e, 0.2, 500.0, ph, &out);
        outPeak = 0;
        for (auto v : out) outPeak = std::max (outPeak, std::abs (v));
        ok &= check ("monitoring on: armed input in output", outPeak > 0.1f ? 1 : 0, 1, 0);
    }

    {
        TapeEngine e;
        double ph = 0;
        e.setLoopPoints ((int64_t) (2.0 * fs), (int64_t) (1.0 * fs));   // reversed on purpose
        ok &= check ("setLoopPoints orders in/out (in s)", e.getLoopInCounterSeconds(), 1.0, 1e-9);
        {
            TapeEngine c;
            c.setLoopPoints (48000, 96000);
            c.setLoopEnabled (true);
            c.clearLoop();
            ok &= check ("clearLoop: no points, loop off",
                         c.hasLoopIn() || c.hasValidLoop() || c.isLoopEnabled() ? 1 : 0, 0, 0);
        }
        e.setLoopEnabled (true);
        e.play();               run (e, 1.6, 0, ph);
        ok &= check ("playing inside 1-2 s loop", (e.getAbsoluteSeconds() >= 1.0 && e.getAbsoluteSeconds() < 2.0) ? 1 : 0, 1, 0);
        e.setLoopPoints ((int64_t) (0.2 * fs), (int64_t) (0.6 * fs));   // shrink/move loop behind the playhead
        run (e, 0.05, 0, ph);
        ok &= check ("jumps into edited loop", (e.getAbsoluteSeconds() >= 0.2 && e.getAbsoluteSeconds() < 0.6) ? 1 : 0, 1, 0);
        bool stayed = true;
        for (int b = 0; b < 100; ++b)
        {
            run (e, block / fs, 0, ph);
            if (e.getAbsoluteSeconds() < 0.19 || e.getAbsoluteSeconds() > 0.61) stayed = false;
        }
        ok &= check ("stays in edited loop", stayed ? 1 : 0, 1, 0);
        e.setLoopEnabled (false);
        e.locateTo (5.0 * fs);  run (e, 0.02, 0, ph);
        ok &= check ("locateTo moves playhead (s)", e.getAbsoluteSeconds(), 5.0, 0.05);
    }

    {
        // A stopped tape is silent: no frozen sample (DC) left on the output.
        TapeEngine e;
        e.track (0).armed = true;
        e.toggleRecord();
        e.play();               runDC (e, 1.0, 0.5f);
        e.stop();
        e.track (0).armed = false;
        runDC (e, 0.5, 0.0f);
        e.locateTo (0.5 * fs);   // park the stopped head in the middle of the recording
        std::vector<float> out;
        runDC (e, 1.0, 0.0f, &out);
        float tailPeak = 0.0f;
        for (size_t i = out.size() / 2; i < out.size(); ++i) tailPeak = std::max (tailPeak, std::abs (out[i]));
        ok &= check ("stopped tape output is silent", tailPeak, 0.0, 1e-6);

        e.locateTo (0.0);
        e.play();
        out.clear();
        runDC (e, 0.6, 0.0f, &out);   // back over the recorded stretch
        float playPeak = 0.0f;
        for (auto v : out) playPeak = std::max (playPeak, std::abs (v));
        ok &= check ("playback still audible after stop", playPeak > 0.05f ? 1 : 0, 1, 0);
    }

    {
        // Latency calibration through a simulated loopback: output -> delay (+ gain, polarity,
        // echo, noise) -> input, driven through the engine's own callback.
        struct Loop { double delay; float gain, echoGain, noise; };
        auto measure = [&] (Loop lp) -> LatencyCalibrator::Result
        {
            TapeEngine e;
            if (! e.calibrator.startMeasurement (1, fs))
                return {};
            std::vector<float> history;   // everything the engine has output on the left channel
            juce::Random rng (7);
            std::vector<float> l (block), r (block), in0 (block), in1 (block);
            auto played = [&] (double idx) -> float   // fractional read into the output history
            {
                if (idx < 0.0) return 0.0f;
                const auto i = (size_t) idx;
                const float f = (float) (idx - (double) i);
                const float a = i < history.size() ? history[i] : 0.0f, b = i + 1 < history.size() ? history[i + 1] : 0.0f;
                return a + (b - a) * f;
            };
            for (int guard = 0; e.calibrator.getState() == LatencyCalibrator::State::measuring && guard < 1000; ++guard)
            {
                const auto start = (double) history.size();
                for (int i = 0; i < block; ++i)
                {
                    const double t = start + i;
                    in0[(size_t) i] = 0.0f;
                    in1[(size_t) i] = lp.gain * played (t - lp.delay) + lp.echoGain * played (t - lp.delay - 300.0)
                                    + lp.noise * (rng.nextFloat() * 2.0f - 1.0f);
                }
                const float* ins[] = { in0.data(), in1.data() };
                float* outs[] = { l.data(), r.data() };
                e.audioDeviceIOCallbackWithContext (ins, 2, outs, 2, block, ctx);
                history.insert (history.end(), l.begin(), l.end());
            }
            return e.calibrator.analyse();
        };

        auto cable = measure ({ 1523.0, 0.8f, 0.0f, 0.0f });
        ok &= check ("calibrate: cable loopback found (1 = ok)", cable.ok ? 1 : 0, 1, 0);
        ok &= check ("calibrate: cable round trip (samples)", cable.roundTripSamples, 1523.0, 0.05);

        auto mic = measure ({ 2000.5, -0.05f, 0.025f, 0.002f });   // quiet, inverted, echo, noise
        ok &= check ("calibrate: mic loopback found (1 = ok)", mic.ok ? 1 : 0, 1, 0);
        ok &= check ("calibrate: mic round trip (samples)", mic.roundTripSamples, 2000.5, 0.1);
        ok &= check ("calibrate: mic polarity flagged", mic.inverted ? 1 : 0, 1, 0);

        auto silent = measure ({ 1000.0, 0.0f, 0.0f, 0.0f });
        ok &= check ("calibrate: silence rejected (0 = rejected)", silent.ok ? 1 : 0, 0, 0);
        ok &= check ("calibrate: silence explained", silent.problem.isNotEmpty() ? 1 : 0, 1, 0);

        auto noiseOnly = measure ({ 1000.0, 0.0f, 0.0f, 0.1f });
        ok &= check ("calibrate: unrelated noise rejected", noiseOnly.ok ? 1 : 0, 0, 0);

        // the tape doesn't move while calibrating, and the engine plays normally afterwards
        TapeEngine e;
        e.play();
        e.calibrator.startLevelCheck (0, fs);
        double ph = 0;
        run (e, 0.5, 0, ph);
        ok &= check ("calibrate: tape holds still (s)", e.getAbsoluteSeconds(), 0.0, 1e-9);
        e.calibrator.stop();
        run (e, 0.5, 0, ph);
        ok &= check ("calibrate: tape moves after stop (1 = yes)", e.getAbsoluteSeconds() > 0.1 ? 1 : 0, 1, 0);
    }

    {
        // End to end: with the trim set to the loopback's round trip, an overdub of track 1's
        // playback lands on track 2 at the same tape position.
        auto overdubOffset = [&] (double delay, double trimMs) -> double
        {
            TapeEngine e;
            auto* t1 = e.trackData (0, 0);
            const int at = 24000;
            for (int j = 0; j < 64; ++j)   // a smooth pulse at 0.5 s
                t1[at + j] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) j / 64.0f);
            e.setTrackExtent (0, at + 64);
            e.track (1).inputChannel = 1;
            e.track (1).armed = true;
            e.userLatencyMs = trimMs;
            e.toggleRecord();
            e.play();

            std::vector<float> history, l (block), r (block), in0 (block, 0.0f), in1 (block);
            for (int b = 0; b < (int) (1.5 * fs) / block; ++b)
            {
                for (int i = 0; i < block; ++i)
                {
                    const auto idx = (int64_t) history.size() + i - (int64_t) delay;
                    in1[(size_t) i] = idx >= 0 && idx < (int64_t) history.size() ? history[(size_t) idx] : 0.0f;
                }
                const float* ins[] = { in0.data(), in1.data() };
                float* outs[] = { l.data(), r.data() };
                e.audioDeviceIOCallbackWithContext (ins, 2, outs, 2, block, ctx);
                history.insert (history.end(), l.begin(), l.end());
            }
            e.stop();

            auto peakIndex = [] (const float* d, int n)
            {
                int best = 0;
                for (int i = 0; i < n; ++i) if (std::abs (d[i]) > std::abs (d[best])) best = i;
                return best;
            };
            const int n = (int) (1.4 * fs);
            return (double) (peakIndex (e.trackData (1, 0), n) - peakIndex (t1, n));
        };
        const double delay = 1700.0;
        ok &= check ("overdub without trim is late (samples)", overdubOffset (delay, 0.0), delay, 15.0);
        ok &= check ("overdub with measured trim (samples)", overdubOffset (delay, delay / fs * 1000.0), 0.0, 1.0);
    }


    // ---- Hit detection for loop points ----
    {
        const auto len = (int64_t) (8.0 * fs);
        juce::Random rng (7);

        // Checks every true onset has one hit within [minAhead, maxAhead] ms ahead of it (loop
        // points sit about 4 ms before the attack) and that nothing else was found.
        auto checkHits = [&] (const char* name, const std::vector<float>& audio, const std::vector<double>& onsets,
                              double minAhead, double maxAhead)
        {
            auto ov = TapeOverview::build ({ { audio.data(), nullptr, (int64_t) audio.size() } }, fs);
            int matched = 0;
            double worst = 0.0, latest = 1.0e9;
            for (double t : onsets)
                if (auto* h = ov->nearestHit (t * fs, t * fs - 0.02 * fs, t * fs + 0.02 * fs))
                {
                    const double aheadMs = (t * fs - (double) h->sample) / fs * 1000.0;
                    worst = std::max (worst, aheadMs);
                    latest = std::min (latest, aheadMs);
                    if (aheadMs >= minAhead && aheadMs <= maxAhead)
                        ++matched;
                    else
                        std::printf ("    %s: hit at %.4f s is %.2f ms ahead of %.4f s\n", name, h->sample / fs, aheadMs, t);
                }
            bool ok = check ((std::string (name) + ": onsets found").c_str(), matched, (double) onsets.size(), 0.0);
            ok &= check ((std::string (name) + ": no extra hits").c_str(), (double) ov->hits.size(), (double) onsets.size(), 0.0);
            std::printf ("    (placed %.2f to %.2f ms ahead of the attacks)\n", latest, worst);
            return ok;
        };

        // drums: noise hits and 60 Hz kicks at 120 BPM over a sustained pad and a bass line
        {
            std::vector<float> a ((size_t) len, 0.0f);
            std::vector<double> onsets;
            for (int i = 0; i < (int) a.size(); ++i)
                a[(size_t) i] = 0.15f * (float) std::sin (juce::MathConstants<double>::twoPi * 220.0 * i / fs)
                              + 0.2f * (float) std::sin (juce::MathConstants<double>::twoPi * 55.0 * i / fs)
                              + 0.0005f * (rng.nextFloat() * 2.0f - 1.0f);
            for (int b = 0; b < 14; ++b)
            {
                const double t = 0.5 + b * 0.5 + (b % 3) * 0.0011;   // a bit of human timing
                onsets.push_back (t);
                const auto s0 = (int64_t) std::llround (t * fs);
                for (int i = 0; i < (int) (0.3 * fs); ++i)
                {
                    const double env = std::exp (-i / (0.04 * fs)) * std::min (1.0, i / (0.0005 * fs));
                    float v = (float) env * 0.5f * (rng.nextFloat() * 2.0f - 1.0f);
                    if (b % 2 == 0)   // kick under the snare-ish noise on every other beat
                        v += (float) (std::exp (-i / (0.12 * fs)) * 0.6 * std::sin (juce::MathConstants<double>::twoPi * 60.0 * i / fs));
                    a[(size_t) (s0 + i)] += v;
                }
            }
            ok &= checkHits ("hits: drums over pad and bass", a, onsets, 3.5, 4.5);
        }

        // plucked notes: harmonic tones with a 3 ms attack ringing into each other
        {
            std::vector<float> a ((size_t) len, 0.0f);
            std::vector<double> onsets;
            const double notes[] = { 196.0, 246.9, 293.7, 392.0, 329.6, 220.0, 261.6, 174.6, 196.0 };
            for (int k = 0; k < 9; ++k)
            {
                const double t = 0.4 + k * 0.73;
                onsets.push_back (t);
                const auto s0 = (int64_t) std::llround (t * fs);
                for (int i = 0; s0 + i < len; ++i)
                {
                    const double env = std::min (1.0, i / (0.003 * fs)) * std::exp (-i / (0.6 * fs));
                    double v = 0.0;
                    for (int hm = 1; hm <= 5; ++hm)
                        v += std::sin (juce::MathConstants<double>::twoPi * notes[k] * hm * i / fs) / hm;
                    a[(size_t) (s0 + i)] += (float) (0.15 * env * v);
                }
            }
            ok &= checkHits ("hits: plucked notes", a, onsets, -1.0, 6.0);   // soft, low 3 ms attacks are the hardest case
        }

        // nothing to find: silence, and a sustained note with tremolo
        {
            std::vector<float> silent ((size_t) len, 0.0f);
            ok &= check ("hits: silence has none",
                         (double) TapeOverview::build ({ { silent.data(), nullptr, len } }, fs)->hits.size(), 0.0, 0.0);

            std::vector<float> a ((size_t) len);
            for (int i = 0; i < (int) a.size(); ++i)
                a[(size_t) i] = (float) ((0.6 + 0.4 * std::sin (juce::MathConstants<double>::twoPi * 5.0 * i / fs))
                                         * 0.3 * std::sin (juce::MathConstants<double>::twoPi * 330.0 * i / fs));
            // fade in over 0.5 s so the start of the tape isn't a hit either
            for (int i = 0; i < (int) (0.5 * fs); ++i)
                a[(size_t) i] *= (float) i / (float) (0.5 * fs);
            ok &= check ("hits: tremolo note has none",
                         (double) TapeOverview::build ({ { a.data(), nullptr, len } }, fs)->hits.size(), 0.0, 0.0);
        }

        // how long a busy tape takes to analyse (runs in the background, but shouldn't lag)
        {
            const auto big = (int64_t) (300.0 * fs);
            std::vector<float> noise ((size_t) big);
            for (auto& v : noise)
                v = 0.1f * (rng.nextFloat() * 2.0f - 1.0f);
            for (int64_t i = 0; i < big; i += (int64_t) (0.25 * fs))   // a hit every quarter second
                for (int k = 0; k < 2000 && i + k < big; ++k)
                    noise[(size_t) (i + k)] += 0.6f * (float) std::exp (-k / 300.0) * (rng.nextFloat() * 2.0f - 1.0f);
            std::vector<TapeOverview::Source> eight (8, { noise.data(), nullptr, big });
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            auto ov = TapeOverview::build (eight, fs);
            std::printf ("    (8 tracks x 5 min analysed in %.0f ms, %zu hits)\n",
                         juce::Time::getMillisecondCounterHiRes() - t0, ov->hits.size());
            ok &= check ("hits: busy tape finds the quarter notes", (double) ov->hits.size(), 1200.0, 2.0);
        }

        // a stereo track counts as (L+R)/2 and is mixed with the mono ones
        {
            std::vector<float> l ((size_t) len, 0.0f), r ((size_t) len, 0.0f), m ((size_t) len, 0.0f);
            l[(size_t) (2 * fs)] = 0.8f;  r[(size_t) (2 * fs)] = 0.8f;
            m[(size_t) (5 * fs)] = 0.8f;
            auto ov = TapeOverview::build ({ { l.data(), r.data(), len }, { m.data(), nullptr, len } }, fs);
            ok &= check ("hits: stereo + mono tracks", (double) ov->hits.size(), 2.0, 0.0);
            ok &= check ("overview: peak of the stereo click", ov->peakBetween (1.99 * fs, 2.01 * fs), 0.8, 1.0e-6);
            ok &= check ("overview: nearest hit stays in range", ov->nearestHit (3.5 * fs, 3.0 * fs, 4.0 * fs) == nullptr ? 1.0 : 0.0, 1.0, 0.0);
        }
    }


    // ---- Metronome ----
    {
        // Start times (seconds of output) of each sound: where the output rises out of silence.
        auto onsetsIn = [] (const std::vector<float>& x, float threshold = 0.02f)
        {
            std::vector<double> t;
            int quiet = 1000;
            for (size_t i = 0; i < x.size(); ++i)
            {
                if (std::abs (x[i]) > threshold && quiet >= 2000)
                    t.push_back ((double) i / fs);
                quiet = std::abs (x[i]) > threshold ? 0 : quiet + 1;
            }
            return t;
        };
        // (from the 2nd beat: the first one, from a stop, waits for the motor to spin up)
        auto spacingOk = [] (const std::vector<double>& t, double want, double tolMs)
        {
            for (size_t i = 2; i < t.size(); ++i)
                if (std::abs ((t[i] - t[i - 1]) - want) * 1000.0 > tolMs)
                {
                    std::printf ("    gap %zu: %.4f s, want %.4f\n", i, t[i] - t[i - 1], want);
                    return false;
                }
            return ! t.empty();
        };

        {
            TapeEngine e;
            e.metronome.enabled = true;
            e.metronome.bpm = 120.0;
            e.play();
            std::vector<float> out;
            double ph = 0.0;
            run (e, 4.2, 0.0, ph, &out);
            const auto t = onsetsIn (out);
            ok &= check ("click: 120 BPM plays every beat from the top", (double) t.size(), 9.0, 0.0);
            ok &= check ("click: first beat once the motor is up (ms)", t.empty() ? 999.0 : t[0] * 1000.0, 60.0, 40.0);
            ok &= check ("click: beats 0.5 s apart", spacingOk (t, 0.5, 1.0) ? 1.0 : 0.0, 1.0, 0.0);

            // the downbeat is the louder, higher click
            auto peakNear = [&] (double sec)
            {
                float p = 0.0f;
                for (int i = 0; i < 400; ++i)
                    p = std::max (p, std::abs (out[(size_t) (sec * fs) + (size_t) i]));
                return p;
            };
            ok &= check ("click: bar 2 downbeat accented", peakNear (t[4]) > peakNear (t[5]) * 1.3f ? 1.0 : 0.0, 1.0, 0.0);
        }

        {
            // a loop from 1.0 to 3.0 s keeps the beat steady across the wrap
            TapeEngine e;
            e.metronome.enabled = true;
            e.metronome.bpm = 120.0;
            e.setLoopPoints ((int64_t) (1.0 * fs), (int64_t) (3.0 * fs));
            e.setLoopEnabled (true);
            e.play();
            std::vector<float> out;
            double ph = 0.0;
            run (e, 7.0, 0.0, ph, &out);
            const auto t = onsetsIn (out);
            ok &= check ("click: steady across loop wraps", spacingOk (t, 0.5, 1.5) ? 1.0 : 0.0, 1.0, 0.0);
            ok &= check ("click: beats while looping", (double) t.size(), 14.0, 0.0);
        }

        {
            // +10% varispeed: the tape's click runs 10% faster, like a recorded click track
            TapeEngine e;
            e.metronome.enabled = true;
            e.metronome.bpm = 100.0;
            e.setVarispeed (0.1);
            e.play();
            std::vector<float> out;
            double ph = 0.0;
            run (e, 4.0, 0.0, ph, &out);
            ok &= check ("click: follows varispeed", spacingOk (onsetsIn (out), 0.6 / 1.1, 1.0) ? 1.0 : 0.0, 1.0, 0.0);
        }

        {
            // a groove: kick/snare/hats at 90 BPM, 8th-note hats give a sound every 1/3 s
            TapeEngine e;
            e.metronome.enabled = true;
            e.metronome.bpm = 90.0;
            e.metronome.groove = Metronome::rock;
            e.play();
            std::vector<float> out;
            double ph = 0.0;
            run (e, 2.8, 0.0, ph, &out);
            float pk = 0.0f;
            for (float v : out) pk = std::max (pk, std::abs (v));
            ok &= check ("groove: plays and doesn't clip", pk > 0.1f && pk < 1.0f ? 1.0 : 0.0, 1.0, 0.0);
            ok &= check ("groove: rock bar has kick on 1 and 3", (Metronome::voicesAt (Metronome::rock, 0) & (1 << Metronome::kick)) != 0
                                                                 && (Metronome::voicesAt (Metronome::rock, 8) & (1 << Metronome::kick)) != 0 ? 1.0 : 0.0, 1.0, 0.0);
        }

        {
            // silent when off and when stopped
            TapeEngine e;
            e.metronome.bpm = 120.0;
            e.play();
            std::vector<float> out;
            double ph = 0.0;
            run (e, 1.2, 0.0, ph, &out);
            e.stop();
            e.metronome.enabled = true;
            run (e, 0.5, 0.0, ph);            // let the motor stop
            std::vector<float> stopped;
            run (e, 1.2, 0.0, ph, &stopped);
            float pk = 0.0f;
            for (float v : out) pk = std::max (pk, std::abs (v));
            for (float v : stopped) pk = std::max (pk, std::abs (v));
            ok &= check ("click: silent when off or stopped", pk, 0.0, 1.0e-6);
        }

        {
            // Overdub to the click through a 1700-sample loopback with the trim set: what lands on
            // tape sits on the beat, the same as playing along to the tape would. The click itself
            // is never written to tape.
            const double delay = 1700.0;
            TapeEngine e;
            e.metronome.enabled = true;
            e.metronome.bpm = 120.0;
            e.track (1).inputChannel = 1;
            e.track (1).armed = true;
            e.track (0).armed = true;   // armed on a silent input: must stay silent
            e.userLatencyMs = delay / fs * 1000.0;
            e.toggleRecord();
            e.play();

            std::vector<float> history, l (block), r (block), in0 (block, 0.0f), in1 (block);
            for (int b = 0; b < (int) (2.4 * fs) / block; ++b)
            {
                for (int i = 0; i < block; ++i)
                {
                    const auto idx = (int64_t) history.size() + i - (int64_t) delay;
                    in1[(size_t) i] = idx >= 0 && idx < (int64_t) history.size() ? history[(size_t) idx] : 0.0f;
                }
                const float* ins[] = { in0.data(), in1.data() };
                float* outs[] = { l.data(), r.data() };
                e.audioDeviceIOCallbackWithContext (ins, 2, outs, 2, block, ctx);
                history.insert (history.end(), l.begin(), l.end());
            }
            e.stop();

            // where the detector puts a click relative to its beat (it trips a few samples into the attack)
            Metronome ref;
            ref.enabled = true;
            ref.bpm = 120.0;
            std::vector<float> refOut;
            for (int i = 0; i < (int) (1.2 * fs); ++i)
                refOut.push_back (ref.next ((double) i, fs, true));
            const double shapeOffset = onsetsIn (refOut)[1] - 0.5;

            std::vector<float> onTape (e.trackData (1, 0), e.trackData (1, 0) + (int64_t) (2.2 * fs));
            const auto t = onsetsIn (onTape);
            double worst = 0.0;
            for (size_t k = 1; k < t.size(); ++k)   // beat 1 goes by while the motor spins up
            {
                const double sinceBeat = t[k] - shapeOffset;
                worst = std::max (worst, std::abs (sinceBeat - 0.5 * std::round (sinceBeat / 0.5)) * fs);
            }
            ok &= check ("click: overdub lands on the beat (samples)", t.size() >= 4 ? worst : 99.0, 0.0, 2.0);

            float leaked = 0.0f;
            for (int i = 0; i < (int) (2.2 * fs); ++i)
                leaked = std::max (leaked, std::abs (e.trackData (0, 0)[i]));
            ok &= check ("click: never recorded on an armed track", leaked, 0.0, 1.0e-6);
        }

        // Per-input overrides: the click goes out through a Y-cable into two inputs, one direct
        // (the 1700-sample round trip the trim corrects) and one through a digital pedal that
        // adds 333 samples (6.94 ms) and flips polarity, like the measured EPM6 path. Without an
        // override the pedal track lands late and upside down; with one, it matches the direct one.
        const auto yCable = [&] (bool overrideOn, std::vector<float>& direct, std::vector<float>& pedal)
        {
            const double delay = 1700.0, pedalDelay = 333.0;
            TapeEngine e;
            e.metronome.enabled = true;
            e.metronome.bpm = 120.0;
            e.track (0).inputChannel = 0;
            e.track (1).inputChannel = 1;
            e.track (0).armed = true;
            e.track (1).armed = true;
            e.userLatencyMs = delay / fs * 1000.0;
            if (overrideOn)
            {
                e.inputDelayMs[1] = (float) (pedalDelay / fs * 1000.0);
                e.inputFlip[1] = true;
            }
            e.toggleRecord();
            e.play();

            std::vector<float> history, l (block), r (block), in0 (block), in1 (block);
            for (int b = 0; b < (int) (2.4 * fs) / block; ++b)
            {
                for (int i = 0; i < block; ++i)
                {
                    const auto at = [&] (double d)
                    {
                        const auto idx = (int64_t) history.size() + i - (int64_t) d;
                        return idx >= 0 && idx < (int64_t) history.size() ? history[(size_t) idx] : 0.0f;
                    };
                    in0[(size_t) i] = at (delay);
                    in1[(size_t) i] = -at (delay + pedalDelay);
                }
                const float* ins[] = { in0.data(), in1.data() };
                float* outs[] = { l.data(), r.data() };
                e.audioDeviceIOCallbackWithContext (ins, 2, outs, 2, block, ctx);
                history.insert (history.end(), l.begin(), l.end());
            }
            e.stop();
            direct.assign (e.trackData (0, 0), e.trackData (0, 0) + (int64_t) (2.2 * fs));
            pedal.assign (e.trackData (1, 0), e.trackData (1, 0) + (int64_t) (2.2 * fs));
        };
        // best lag (pedal vs direct, in samples) and the sign of the match, over the second half
        const auto compare = [&] (const std::vector<float>& a, const std::vector<float>& b, double& sign)
        {
            int bestLag = 0;
            double best = 0.0;
            for (int lag = -600; lag <= 600; ++lag)
            {
                double acc = 0.0;
                for (size_t i = (size_t) (1.0 * fs); i < (size_t) (2.0 * fs); ++i)
                    acc += (double) a[i] * b[(size_t) ((int64_t) i + lag)];
                if (std::abs (acc) > std::abs (best)) { best = acc; bestLag = lag; }
            }
            sign = best < 0.0 ? -1.0 : 1.0;
            return bestLag;
        };
        {
            std::vector<float> direct, pedal;
            double sign = 0.0;
            yCable (false, direct, pedal);
            const int lag = compare (direct, pedal, sign);
            ok &= check ("input override off: pedal input lands late (samples)", lag, 333.0, 1.0);
            ok &= check ("input override off: ...and upside down", sign, -1.0, 0.0);
            yCable (true, direct, pedal);
            const int lag2 = compare (direct, pedal, sign);
            ok &= check ("input override on: pedal input lines up with direct (samples)", lag2, 0.0, 1.0);
            ok &= check ("input override on: ...the right way up", sign, 1.0, 0.0);
            float worst = 0.0f;
            for (size_t i = (size_t) (1.0 * fs); i < (size_t) (2.0 * fs); ++i)
                worst = std::max (worst, std::abs (direct[i] - pedal[i]));
            ok &= check ("input override on: the two takes match (worst sample off)", worst, 0.0, 0.01);
        }
    }


    {
        // Solo: only soloed tracks play; solo beats mute; no solo means normal.
        // Track 1 has 500 Hz, track 2 has 2 kHz.
        auto level = [&] (std::function<void (TapeEngine&)> setUp)
        {
            TapeEngine e;
            for (int t = 0; t < 2; ++t)
            {
                auto* d = e.trackData (t, 0);
                for (int i = 0; i < (int) (3 * fs); ++i)
                    d[i] = 0.2f * (float) std::sin (juce::MathConstants<double>::twoPi * (t == 0 ? 500.0 : 2000.0) * i / fs);
                e.setTrackExtent (t, (int64_t) (3 * fs));
            }
            setUp (e);
            e.play();
            std::vector<float> out;
            double ph = 0.0;
            run (e, 1.5, 0.0, ph, &out);
            // energy at 500 Hz and 2 kHz (Goertzel-ish via correlation)
            auto amp = [&] (double hz)
            {
                double c = 0, sn = 0;
                for (size_t i = (size_t) (0.5 * fs); i < (size_t) (1.5 * fs); ++i)
                {
                    c += out[i] * std::cos (juce::MathConstants<double>::twoPi * hz * (double) i / fs);
                    sn += out[i] * std::sin (juce::MathConstants<double>::twoPi * hz * (double) i / fs);
                }
                return 2.0 * std::sqrt (c * c + sn * sn) / fs;
            };
            return std::pair { amp (500.0), amp (2000.0) };
        };
        const auto [n1, n2] = level ([] (TapeEngine&) {});
        const auto [s1, s2] = level ([] (TapeEngine& e) { e.track (1).soloed = true; });
        const auto [m1, m2] = level ([] (TapeEngine& e) { e.track (0).soloed = true; e.track (0).muted = true; });
        ok &= check ("solo: both heard with no solo", n1 > 0.05 && n2 > 0.05 ? 1.0 : 0.0, 1.0, 0.0);
        ok &= check ("solo: soloed track heard", s2 / n2, 1.0, 0.01);
        ok &= check ("solo: the other is silent", s1, 0.0, 1.0e-4);
        ok &= check ("solo: beats mute", m1 / n1, 1.0, 0.01);
        ok &= check ("solo: ... and silences the rest", m2, 0.0, 1.0e-4);
    }

    {
        // REVERSE: flip the tape, record, flip back. Track 1 holds 500 Hz for the first second and
        // 1500 Hz for the next, so flipped it plays 1500 Hz first.
        TapeEngine e;
        auto* d = e.trackData (0, 0);
        const int n = (int) (2 * fs);
        for (int i = 0; i < n; ++i)
            d[i] = 0.4f * (float) std::sin (juce::MathConstants<double>::twoPi * (i < n / 2 ? 500.0 : 1500.0) * i / fs);
        e.setTrackExtent (0, n - 1);
        std::vector<float> original (d, d + n);
        e.setLoopPoints ((int64_t) (0.25 * fs), (int64_t) (0.5 * fs));
        e.metronome.bpm = 100.0;   // 0.6 s beats: 2 s isn't a whole number of them

        ok &= check ("reverse: flips while stopped", e.flipTape() ? 1.0 : 0.0, 1.0, 0.0);
        ok &= check ("reverse: is flipped", e.isFlipped() ? 1.0 : 0.0, 1.0, 0.0);
        ok &= check ("reverse: loop in mirrored (s)", (double) e.getLoopInSample() / fs, 1.5, 1e-4);
        ok &= check ("reverse: loop out mirrored (s)", (double) e.getLoopOutSample() / fs, 1.75, 1e-4);
        ok &= check ("reverse: head of tape stays the zero", e.getZeroSamples(), 0.0, 0.0);
        ok &= check ("reverse: click grid mirrored (s)", e.getClickOrigin() / fs, 2.0, 1e-4);

        double ph = 0.0;
        e.returnToZero();
        run (e, 0.5, 0.0, ph);
        {
            std::vector<float> out;
            e.play();
            run (e, 1.8, 0.0, ph, &out);
            e.stop();
            run (e, 0.5, 0.0, ph);
            ok &= check ("reverse: flipped tape plays the end first (Hz)", measureHz (out, 0.6, 0.95), 1500.0, 3.0);
            ok &= check ("reverse: ... then the start (Hz)", measureHz (out, 1.3, 1.7), 500.0, 3.0);
        }

        // record 1 kHz on track 2 over the first half of the flipped tape
        e.returnToZero();
        run (e, 0.5, 0.0, ph);
        e.track (1).armed = true;
        e.toggleRecord();
        run (e, 0.9, 1000.0, ph);
        e.stop();
        run (e, 0.5, 0.0, ph);
        e.track (1).armed = false;

        ok &= check ("reverse: flips back", e.flipTape() ? 1.0 : 0.0, 1.0, 0.0);
        ok &= check ("reverse: not flipped any more", e.isFlipped() ? 1.0 : 0.0, 0.0, 0.0);
        bool same = true;
        for (int i = 0; i < n && same; ++i)
            same = e.trackData (0, 0)[i] == original[(size_t) i];   // NOLINT: bit-exact on purpose
        ok &= check ("reverse: the original part is exactly back", same ? 1.0 : 0.0, 1.0, 0.0);
        ok &= check ("reverse: loop back where it was (s)", (double) e.getLoopInSample() / fs, 0.25, 1e-4);
        ok &= check ("reverse: click grid back where it was", e.getClickOrigin(), 0.0, 1e-6);

        // the new part now sits in the second half, under the 1500 Hz section
        auto energy = [&] (double from, double to)
        {
            double sum = 0.0;
            for (int i = (int) (from * fs); i < (int) (to * fs); ++i) sum += (double) e.trackData (1, 0)[i] * e.trackData (1, 0)[i];
            return sum;
        };
        ok &= check ("reverse: new part is silent in the first half", energy (0.0, 1.0), 0.0, 1e-6);
        ok &= check ("reverse: ... and there in the second (rms)", std::sqrt (energy (1.2, 1.9) / (0.7 * fs)), 0.5 / std::sqrt (2.0), 0.02);

        // a backward recording of a sine is a sine: check it plays in the second half, against the original
        std::vector<float> out;
        e.setLoopEnabled (false);
        e.returnToZero();
        run (e, 0.5, 0.0, ph);
        e.play();
        run (e, 2.0, 0.0, ph, &out);
        ok &= check ("reverse: together, first half is just the part (Hz)", measureHz (out, 0.6, 0.95), 500.0, 3.0);
    }

    // ---- Channel EQ and compressor ----
    {
        auto toneGainDb = [] (ChannelSettings settings, double hz, float amp = 0.1f)
        {
            ChannelDsp d;
            d.prepare (fs);
            d.setSettings (settings, true);
            double in = 0.0, out = 0.0;
            for (int i = 0; i < (int) fs; ++i)
            {
                const auto x = (float) (amp * std::sin (juce::MathConstants<double>::twoPi * hz * i / fs));
                float l = x, r = x;
                d.process (l, r);
                if (i > (int) (0.5 * fs)) { in += (double) x * x; out += (double) l * l; }
            }
            return 10.0 * std::log10 (out / in);
        };

        ChannelSettings flat;
        {
            ChannelDsp d;
            d.prepare (fs);
            d.setSettings (flat, true);
            juce::Random rng (3);
            bool same = d.isBypassed();
            for (int i = 0; i < 1000 && same; ++i)
            {
                const float x = rng.nextFloat() - 0.5f;
                float l = x, r = x;
                d.process (l, r);
                same = l == x && r == x;   // NOLINT: bit-exact on purpose
            }
            ok &= check ("eq: neutral settings leave the sound untouched", same ? 1.0 : 0.0, 1.0, 0.0);
        }

        ChannelSettings s = flat;
        s.tone = 1.0f;   // brighter: top up, bottom down, pivot unchanged
        ok &= check ("eq: brighter lifts 15 kHz (dB)", toneGainDb (s, 15000.0), 6.0, 0.6);
        ok &= check ("eq: brighter drops 30 Hz (dB)", toneGainDb (s, 30.0), -6.0, 0.6);
        ok &= check ("eq: brighter leaves 700 Hz alone (dB)", toneGainDb (s, 700.0), 0.0, 0.3);
        s.tone = -0.5f;  // halfway darker
        ok &= check ("eq: half darker drops 15 kHz (dB)", toneGainDb (s, 15000.0), -3.0, 0.4);
        ok &= check ("eq: half darker lifts 30 Hz (dB)", toneGainDb (s, 30.0), 3.0, 0.4);

        s = flat;
        s.gainDb = 6.0f;
        ok &= check ("gain: +6 dB", toneGainDb (s, 1000.0), 6.0, 0.01);
        s.gainDb = -20.0f;
        ok &= check ("gain: -20 dB", toneGainDb (s, 1000.0), -20.0, 0.01);
        {
            // turning it glides: no jumps on a steady signal
            ChannelDsp d;
            d.prepare (fs);
            d.setSettings (flat, true);
            ChannelSettings up = flat;
            up.gainDb = 20.0f;
            float worst = 0.0f, prev = 0.1f;
            for (int i = 0; i < (int) fs / 2; ++i)
            {
                if (i % 256 == 0)
                    d.setSettings (i >= 4800 ? up : flat);
                float l = 0.1f, r = 0.1f;
                d.process (l, r);
                worst = std::max (worst, std::abs (l - prev));
                prev = l;
            }
            ok &= check ("gain: changes glide (largest step)", worst, 0.0, 0.01);
            ok &= check ("gain: and arrive (+20 dB)", prev, 1.0, 0.001);
        }

        s = flat;
        s.loCut = true;
        ok &= check ("lo cut: 30 Hz well down (dB)", toneGainDb (s, 30.0), -17.0, 1.5);
        ok &= check ("lo cut: 80 Hz is the corner (dB)", toneGainDb (s, 80.0), -3.0, 0.3);
        ok &= check ("lo cut: 1 kHz untouched (dB)", toneGainDb (s, 1000.0), 0.0, 0.1);
        {
            // switching it in glides, so there's no step
            ChannelDsp d;
            d.prepare (fs);
            d.setSettings (flat, true);
            float worst = 0.0f, prev = 0.0f;
            for (int i = 0; i < (int) fs; ++i)
            {
                if (i % 256 == 0)
                    d.setSettings (i >= 12000 ? s : flat);
                float l = 0.5f, r = 0.5f;   // DC: the cut takes it all away eventually
                d.process (l, r);
                if (i > 0) worst = std::max (worst, std::abs (l - prev));
                prev = l;
            }
            ok &= check ("lo cut: switches in without a jump", worst, 0.0, 0.01);
            ok &= check ("lo cut: then removes DC", std::abs (prev), 0.0, 0.001);
        }

        // first-order tilt: matches the analogue curve g (s + w0/g) / (s + w0 g), with the pivot at 0 dB
        for (int pivot = 0; pivot < 3; ++pivot)
        {
            s = flat;
            s.tone = 1.0f;
            s.tonePivot = pivot;
            const double f0 = ChannelSettings::tiltPivots[(size_t) pivot], g = std::pow (10.0, 6.0 / 20.0);
            double worst = 0.0;
            for (double hz : { 100.0, 200.0, 400.0, 800.0, 1600.0, 3200.0 })
            {
                const double w = hz / f0;
                const double want = 20.0 * std::log10 (g * std::sqrt (w * w + 1.0 / (g * g)) / std::sqrt (w * w + g * g));
                worst = std::max (worst, std::abs (toneGainDb (s, hz) - want));
            }
            ok &= check ("eq: gentle first-order tilt at each pivot (worst dB off)", worst, 0.0, 0.25);
            ok &= check ("eq: the pivot itself is unchanged (dB)", toneGainDb (s, f0), 0.0, 0.05);
        }
    }

    {
        // COMP. Test material: drum-like hits at uneven levels, a quiet section, then a loud one.
        const int n = (int) (12 * fs);
        std::vector<float> material ((size_t) n);
        juce::Random rng (7);
        const float levels[] = { 1.0f, 0.35f, 0.7f, 0.2f, 0.9f, 0.5f, 0.25f, 0.8f };
        for (int hit = 0; hit < 48; ++hit)
        {
            const int start = hit * (int) (0.25 * fs);
            const float section = start < 4 * fs ? 1.0f : (start < 8 * fs ? 0.15f : 0.6f);
            const float amp = 0.5f * levels[hit % 8] * section;
            for (int i = 0; i < (int) (0.24 * fs) && start + i < n; ++i)
            {
                const double t = i / fs;
                material[(size_t) (start + i)] = amp * (float) std::exp (-t / 0.07)
                    * (0.7f * (float) std::sin (juce::MathConstants<double>::twoPi * 180.0 * t) + 0.3f * (rng.nextFloat() * 2.0f - 1.0f));
            }
        }
        const auto profile = ChannelDsp::analyse (material.data(), nullptr, n, fs);

        // render through the channel; returns overall RMS dB (non-silent) and per-section RMS dB
        struct Result { double overall, loud, quiet; };
        auto render = [&] (float comp, float gainDb)
        {
            ChannelDsp d;
            d.prepare (fs);
            ChannelSettings cs;
            cs.comp = comp;
            cs.gainDb = gainDb;
            cs.compRefDb = profile.refDb;
            cs.compMakeupDb = profile.makeupFor (comp);
            d.setSettings (cs, true);
            double all = 0.0, loud = 0.0, quiet = 0.0;
            for (int i = 0; i < n; ++i)
            {
                float l = material[(size_t) i], r = l;
                d.process (l, r);
                const double sq = (double) l * l;
                all += sq;
                if (i < 4 * fs) loud += sq; else if (i < 8 * fs) quiet += sq;
            }
            return Result { 10.0 * std::log10 (all / n), 10.0 * std::log10 (loud / (4 * fs)), 10.0 * std::log10 (quiet / (4 * fs)) };
        };

        const auto off = render (0.0f, 0.0f);
        double worstLevel = 0.0;
        for (float c : { 0.1f, 0.25f, 0.5f, 0.75f, 1.0f })
        {
            const double change = render (c, 0.0f).overall - off.overall;
            std::printf ("     (COMP %3.0f%%: level %+.2f dB, makeup %.1f dB)\n", c * 100.0, change, profile.makeupFor (c));
            worstLevel = std::max (worstLevel, std::abs (change));
        }
        ok &= check ("comp: level stays put across the knob (worst dB change)", worstLevel, 0.0, 0.5);

        {
            // measuring a long stereo track is quick enough for the background analyser
            const int len = (int) (300 * fs);
            std::vector<float> l ((size_t) len), r ((size_t) len);
            for (int i = 0; i < len; ++i)
                l[(size_t) i] = r[(size_t) i] = material[(size_t) (i % n)];
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            ChannelDsp::analyse (l.data(), r.data(), len, fs);
            const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
            std::printf ("     (measuring a 5 min stereo track for COMP: %.0f ms)\n", ms);
            ok &= check ("comp: measuring 5 min of stereo under 2 s", ms < 2000.0 ? 1.0 : 0.0, 1.0, 0.0);
        }

        const auto full = render (1.0f, 0.0f), half = render (0.5f, 0.0f);
        const double spreadOff = off.loud - off.quiet, spreadHalf = half.loud - half.quiet, spreadFull = full.loud - full.quiet;
        ok &= check ("comp: half way evens out the sections (dB less spread)", spreadOff - spreadHalf, 6.0, 4.0);
        ok &= check ("comp: full evens them out more (dB less spread)", spreadOff - spreadFull, 11.0, 5.0);
        ok &= check ("comp: ... more than half way does", spreadFull < spreadHalf ? 1.0 : 0.0, 1.0, 0.0);

        // GAIN in front doesn't change how hard it works: everything is just 10 dB up
        const auto hot = render (0.75f, 10.0f), normal = render (0.75f, 0.0f);
        ok &= check ("comp: GAIN just raises the level (dB)", hot.overall - normal.overall, 10.0, 0.1);
        ok &= check ("comp: ... with the same squeeze (dB spread difference)", (hot.loud - hot.quiet) - (normal.loud - normal.quiet), 0.0, 0.1);

        // program-dependent release: back to 3 dB of reduction much sooner after a short burst
        // than after holding a long passage down
        auto recoveryMs = [&] (double burstSeconds)
        {
            ChannelDsp d;
            d.prepare (fs);
            ChannelSettings cs;
            cs.comp = 1.0f;
            cs.compRefDb = -30.0f;
            d.setSettings (cs, true);
            const int burst = (int) (burstSeconds * fs);
            for (int i = 0; i < burst; ++i)
            {
                float l = 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 200.0 * i / fs), r = l;
                d.process (l, r);
            }
            for (int i = 0; i < (int) (4 * fs); ++i)
            {
                float l = 0.001f * (float) std::sin (juce::MathConstants<double>::twoPi * 200.0 * i / fs), r = l;
                d.process (l, r);
                if (d.getGainReductionDb() < 3.0f)
                    return 1000.0 * i / fs;
            }
            return 4000.0;
        };
        const double afterShort = recoveryMs (0.05), afterLong = recoveryMs (3.0);
        ok &= check ("comp: recovers fast after a short burst (under 400 ms)", afterShort < 400.0 ? 1.0 : 0.0, 1.0, 0.0);
        ok &= check ("comp: recovers slowly after a long passage (at least 5x slower)", afterLong / afterShort >= 5.0 ? 1.0 : 0.0, 1.0, 0.0);
        std::printf ("     (recovery: %.0f ms after a burst, %.0f ms after a long passage)\n", afterShort, afterLong);
    }

    {
        // in the engine: playback through the EQ, tape untouched, meters and output follow it
        auto playTone = [&] (float tone)
        {
            TapeEngine e;
            auto* d = e.trackData (0, 0);
            for (int i = 0; i < (int) (3 * fs); ++i)
                d[i] = 0.1f * (float) std::sin (juce::MathConstants<double>::twoPi * 12000.0 * i / fs);
            e.setTrackExtent (0, (int64_t) (3 * fs));
            e.track (0).tone = tone;
            e.play();
            std::vector<float> out;
            double ph = 0.0;
            run (e, 2.0, 0.0, ph, &out);
            double sum = 0.0;
            for (size_t i = out.size() / 2; i < out.size(); ++i) sum += (double) out[i] * out[i];
            const bool tapeKept = std::abs (d[48001] - 0.1f * (float) std::sin (juce::MathConstants<double>::twoPi * 12000.0 * 48001.0 / fs)) < 1.0e-6f;
            return std::pair { 10.0 * std::log10 (sum / (double) (out.size() / 2)), tapeKept };
        };
        const auto [flatDb, kept1] = playTone (0.0f);
        const auto [boostDb, kept2] = playTone (1.0f);
        ok &= check ("eq: playback brighter lifts 12 kHz (dB)", boostDb - flatDb, 6.0, 0.6);
        ok &= check ("eq: the tape itself is untouched", kept1 && kept2 ? 1.0 : 0.0, 1.0, 0.0);
    }

    {
        // stems: through EQ, at fader level and pan, always stereo
        TapeEngine e;
        auto* d = e.trackData (0, 0);
        for (int i = 0; i < (int) fs; ++i)
            d[i] = 0.25f * (float) std::sin (juce::MathConstants<double>::twoPi * 40.0 * i / fs);
        e.setTrackExtent (0, (int64_t) fs);
        e.track (0).level = 0.5f;
        e.track (0).pan = -1.0f;            // hard left
        e.track (0).loCut = true;
        ChannelSettings cutOnly;
        cutOnly.loCut = true;
        const double cutDb = [&]
        {
            ChannelDsp ref;
            ref.prepare (fs);
            ref.setSettings (cutOnly, true);
            float pk = 0.0f;
            for (int i = 0; i < (int) fs; ++i)
            {
                float l = d[i], r = d[i];
                ref.process (l, r);
                if (i >= 24000) pk = std::max (pk, std::abs (l));
            }
            return 20.0 * std::log10 (pk / 0.25);
        }();

        auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ps-stem-test");
        folder.deleteRecursively();
        const auto result = e.exportStems (folder, false);
        auto files = stemFilesIn (folder);
        ok &= check ("stems: exported", result.wasOk() && files.size() == 1 ? 1.0 : 0.0, 1.0, 0.0);
        if (files.size() == 1)
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (files[0]));
            juce::AudioBuffer<float> b (2, (int) reader->lengthInSamples);
            reader->read (&b, 0, b.getNumSamples(), 0, true, true);
            ok &= check ("stems: mono track comes out stereo", (double) reader->numChannels, 2.0, 0.0);
            // 40 Hz through the low cut, at level 0.5, all on the left
            ok &= check ("stems: low cut and fader level applied", b.getMagnitude (0, 24000, 24000), 0.25 * std::pow (10.0, cutDb / 20.0) * 0.5, 0.003);
            ok &= check ("stems: (the low cut really cut)", cutDb, -12.0, 2.0);
            ok &= check ("stems: pan applied", b.getMagnitude (1, 24000, 24000), 0.0, 1.0e-4);

            // the master is always there: the mix as heard, i.e. the post-fader stems times MASTER
            const auto m = readMasterIn (folder);
            ok &= check ("master: exported, stereo, as long as the stems",
                         m.getNumChannels() == 2 && m.getNumSamples() == b.getNumSamples() ? 1.0 : 0.0, 1.0, 0.0);
            if (m.getNumChannels() == 2 && m.getNumSamples() == b.getNumSamples())
            {
                float worst = 0.0f;
                for (int i = 0; i < b.getNumSamples(); ++i)
                    worst = std::max (worst, std::abs (m.getSample (0, i) - b.getSample (0, i) * e.masterLevel.load()));
                ok &= check ("master: the mix at the MASTER level (worst off)", worst, 0.0, 1.0e-5);
            }
        }
        folder.deleteRecursively();

        // the background master renderer writes the same mix to master.wav, plus its fingerprint
        {
            auto tapeFolder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ps-master-test");
            tapeFolder.deleteRecursively();
            tapeFolder.createDirectory();
            MasterRenderer renderer (e);
            renderer.start (tapeFolder, e.snapshotMix (false), "fp-1");
            for (int i = 0; i < 500 && renderer.isRendering(); ++i)
                juce::Thread::sleep (10);
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (TapeLibrary::masterFile (tapeFolder)));
            ok &= check ("master.wav: rendered in the background", reader != nullptr ? 1.0 : 0.0, 1.0, 0.0);
            if (reader != nullptr)
            {
                juce::AudioBuffer<float> m (2, (int) reader->lengthInSamples);
                reader->read (&m, 0, m.getNumSamples(), 0, true, true);
                ok &= check ("master.wav: peak as the mix (left)", m.getMagnitude (0, 24000, 24000),
                             0.25 * std::pow (10.0, cutDb / 20.0) * 0.5 * e.masterLevel.load(), 0.003);
            }
            ok &= check ("master.wav: fingerprint saved",
                         TapeLibrary::masterFingerprint (tapeFolder) == "fp-1" ? 1.0 : 0.0, 1.0, 0.0);

            // stopped part way: the old master and fingerprint stay
            renderer.start (tapeFolder, e.snapshotMix (false), "fp-2");
            renderer.cancelAndWait();
            ok &= check ("master.wav: a stopped render leaves the last one",
                         TapeLibrary::masterFingerprint (tapeFolder) == "fp-1" || TapeLibrary::masterFingerprint (tapeFolder) == "fp-2"
                             ? 1.0 : 0.0, 1.0, 0.0);
            ok &= check ("master.wav: no temporaries left",
                         (double) tapeFolder.findChildFiles (juce::File::findFiles, false, "*").size(), 2.0, 0.0);
            tapeFolder.deleteRecursively();
        }

        // a muted track is left out of the master (but still gets its stem)
        e.track (0).muted = true;
        e.exportStems (folder, false);
        ok &= check ("master: muted track left out", readMasterIn (folder).getMagnitude (0, 0, (int) fs), 0.0, 1.0e-6);
        ok &= check ("master: muted track still has a stem", stemFilesIn (folder).size(), 1.0, 0.0);
        e.track (0).muted = false;
        folder.deleteRecursively();

        // pre-fader: through the strip, but no fader or pan, and a mono track stays mono
        const auto pre = e.exportStems (folder, false, {}, TapeEngine::StemTap::preFader);
        files = stemFilesIn (folder);
        ok &= check ("stems pre-fader: exported", pre.wasOk() && files.size() == 1 ? 1.0 : 0.0, 1.0, 0.0);
        if (files.size() == 1)
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (files[0]));
            juce::AudioBuffer<float> b ((int) reader->numChannels, (int) reader->lengthInSamples);
            reader->read (&b, 0, b.getNumSamples(), 0, true, true);
            ok &= check ("stems pre-fader: mono track is a mono file", (double) reader->numChannels, 1.0, 0.0);
            ok &= check ("stems pre-fader: strip applied, no fader (peak)", b.getMagnitude (0, 24000, 24000),
                         0.25 * std::pow (10.0, cutDb / 20.0), 0.003);
        }
        folder.deleteRecursively();

        // a stereo track pre-fader stays stereo, and its balance isn't applied
        TapeEngine s2;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < (int) fs; ++i)
                s2.trackData (0, ch)[i] = 0.2f * (float) std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / fs);
        s2.setTrackStereo (0, true);
        s2.setTrackExtent (0, (int64_t) fs);
        s2.track (0).pan = -1.0f;
        s2.track (0).level = 0.3f;
        s2.exportStems (folder, false, {}, TapeEngine::StemTap::preFader);
        files = stemFilesIn (folder);
        if (files.size() == 1)
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (files[0]));
            juce::AudioBuffer<float> b ((int) reader->numChannels, (int) reader->lengthInSamples);
            reader->read (&b, 0, b.getNumSamples(), 0, true, true);
            ok &= check ("stems pre-fader: stereo track is stereo", (double) reader->numChannels, 2.0, 0.0);
            ok &= check ("stems pre-fader: right side not balanced away", b.getMagnitude (1, 24000, 24000), 0.2, 0.002);
        }
        else
            ok &= check ("stems pre-fader: stereo exported", 0.0, 1.0, 0.0);
        folder.deleteRecursively();

        // raw: exactly as recorded, strip skipped, mono stays mono
        e.exportStems (folder, false, {}, TapeEngine::StemTap::raw);
        files = stemFilesIn (folder);
        if (files.size() == 1)
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (files[0]));
            juce::AudioBuffer<float> b ((int) reader->numChannels, (int) reader->lengthInSamples);
            reader->read (&b, 0, b.getNumSamples(), 0, true, true);
            ok &= check ("stems raw: mono track is a mono file", (double) reader->numChannels, 1.0, 0.0);
            float worst = 0.0f;
            for (int i = 0; i < b.getNumSamples(); ++i)
                worst = std::max (worst, std::abs (b.getSample (0, i) - e.trackData (0, 0)[i]));
            ok &= check ("stems raw: the recording, untouched (worst sample off, 24-bit)", worst, 0.0, 1.0e-6);
        }
        else
            ok &= check ("stems raw: exported", 0.0, 1.0, 0.0);
        folder.deleteRecursively();
    }

    {
        // the bar grid follows the click: 120 bpm 4/4 = 2 s bars
        TapeEngine e;
        e.metronome.bpm = 120.0;
        ok &= check ("bars: length at 120", e.barLengthSamples(), 96000.0, 1e-6);
        ok &= check ("bars: nearest bar line", e.nearestBarLine (100000.0), 96000.0, 1e-6);
        e.metronome.groove = Metronome::click34;
        ok &= check ("bars: 3/4 bar", e.barLengthSamples(), 72000.0, 1e-6);
    }

    {
        // Takes: one per recording pass, found from silences on tapes without them, mirrored by a flip
        TapeEngine e;
        e.refreshTakes();   // a blank tape: no takes to find
        e.track (0).armed = true;
        e.play();               run (e, 1.0, 0, phase);
        e.toggleRecord();       run (e, 1.0, 500.0, phase);
        e.toggleRecord();       run (e, 1.0, 0, phase);
        e.refreshTakes();
        e.toggleRecord();       run (e, 0.5, 500.0, phase);
        e.toggleRecord();       run (e, 0.3, 0, phase);
        e.stop();               run (e, 1.0, 0, phase);
        e.refreshTakes();
        ok &= check ("takes: one per pass", (double) e.takes[0].size(), 2.0, 0);
        if (e.takes[0].size() == 2)
        {
            ok &= check ("takes: first lasts the pass (s)", (double) e.takes[0][0].length() / fs, 1.0, 0.03);
            ok &= check ("takes: second lasts the pass (s)", (double) e.takes[0][1].length() / fs, 0.5, 0.03);
        }
        ok &= check ("takes: other tracks have none", (double) e.takes[1].size(), 0.0, 0);

        const auto before = e.takes[0];
        const auto span = e.getHighWater() + 1;
        e.flipTape();
        ok &= check ("takes: flip mirrors them", e.takes[0].size() == 2 && e.takes[0][0].start == span - before[1].end
                                                 && e.takes[0][1].end == span - before[0].start ? 1 : 0, 1, 0);
        e.flipTape();
        ok &= check ("takes: flipping twice gives them back", e.takes[0] == before ? 1 : 0, 1, 0);

        // found from silence: two tones 1 s apart, then a pair 0.2 s apart (one take)
        TapeEngine f;
        float* d = f.trackData (2, 0);
        auto tone = [&] (double from, double to) { for (auto i = (int64_t) (from * fs); i < (int64_t) (to * fs); ++i) d[i] = 0.3f * (float) std::sin (0.05 * (double) i); };
        tone (1.0, 2.0); tone (3.0, 4.0); tone (6.0, 7.0); tone (7.2, 8.0);
        f.setTrackExtent (2, (int64_t) (8.5 * fs));
        f.refreshTakes();
        ok &= check ("takes found: three", (double) f.takes[2].size(), 3.0, 0);
        if (f.takes[2].size() == 3)
            ok &= check ("takes found: first starts just before the sound (s)", (double) f.takes[2][0].start / fs, 0.95, 0.011);
        ok &= check ("takes found: empty tracks known too", f.takesKnown[0] ? 1 : 0, 1, 0);

        // saved with the tape
        juce::TemporaryFile root;
        root.getFile().createDirectory();
        TapeLibrary lib (root.getFile());
        TapeLibrary::UiState ui;
        const auto folder = lib.createTape ("Takes");
        TapeEngine g;
        lib.load (g, folder, ui);
        std::copy (d, d + (int64_t) (9 * fs), g.trackData (2, 0));
        g.setTrackExtent (2, (int64_t) (8.5 * fs));
        ++g.track (2).audioGeneration;
        g.takes[2] = { { 48000, 96000 }, { 96000, 150000 } };   // touching, still separate
        g.takesKnown[2] = true;
        lib.save (g, ui);
        TapeEngine g2;
        TapeLibrary lib2 (root.getFile());
        lib2.load (g2, folder, ui);
        ok &= check ("takes: saved and loaded", g2.takes[2] == g.takes[2] && g2.takesKnown[2] ? 1 : 0, 1, 0);
        root.getFile().deleteRecursively();
    }

    {
        // Editing: lift, drop, split, join, slide and undo
        constexpr int h = TapeEditing::fade;
        auto value = [] (int64_t i) { return (float) ((i % 9973) + 1) / 10000.0f; };
        auto worst = [] (const float* d, int64_t from, int64_t to, auto&& want)
        {
            double w = 0.0;
            for (int64_t i = from; i < to; ++i)
                w = std::max (w, (double) std::abs (d[i] - want (i)));
            return w;
        };
        auto zero = [] (int64_t) { return 0.0f; };

        TapeEngine e;
        TapeEditing ed (e);
        const int64_t a0 = 48000, a1 = 96000, b0 = 144000, b1 = 192000;   // takes at 1-2 s and 3-4 s
        float* d = e.trackData (0, 0);
        for (int64_t i = a0; i < a1; ++i) d[i] = value (i);
        for (int64_t i = b0; i < b1; ++i) d[i] = value (i);
        e.setTrackExtent (0, b1 + 1000);
        e.takes[0] = { { a0, a1 }, { b0, b1 } };
        e.takesKnown[0] = true;
        std::vector<float> original (d, d + 300000);
        auto asBefore = [&] (int64_t i) { return original[(size_t) i]; };

        ok &= check ("edit: take under the head", (double) ed.takeAt (0, 60000), 0.0, 0);
        ok &= check ("edit: no take in a gap", (double) ed.takeAt (0, 120000), -1.0, 0);

        ok &= check ("edit: delete a take", ed.remove (ed.takeRangeAt (0, 60000), 0) ? 1 : 0, 1, 0);
        ok &= check ("delete: blank where it was", worst (d, a0 + h, a1 - h, zero), 0.0, 0.0);
        ok &= check ("delete: the rest stays put", worst (d, b0 - h, b1, asBefore), 0.0, 0.0);
        ok &= check ("delete: one take left", (double) e.takes[0].size(), 1.0, 0);
        ok &= check ("undo delete", ed.undo() ? 1 : 0, 1, 0);
        ok &= check ("undo: tape exactly as it was", worst (d, 0, 300000, asBefore), 0.0, 0.0);
        ok &= check ("undo: takes as they were", e.takes[0].size() == 2 && e.takes[0][0] == TapeEngine::Take { a0, a1 } ? 1 : 0, 1, 0);

        // copy: the original stays, an exact copy lands on blank tape
        ok &= check ("edit: copy a take", ed.slide (0, 0, 240000, true) ? 1 : 0, 1, 0);
        ok &= check ("copy: exact", worst (d, 240000, 240000 + (a1 - a0), [&] (int64_t i) { return value (i - 240000 + a0); }), 0.0, 0.0);
        ok &= check ("copy: original untouched", worst (d, 0, 230000, asBefore), 0.0, 0.0);
        ok &= check ("copy: three takes", (double) e.takes[0].size(), 3.0, 0);
        ed.undo();
        ok &= check ("undo copy", worst (d, 0, 300000, asBefore) == 0.0 && e.takes[0].size() == 2 ? 1 : 0, 1, 0);

        ok &= check ("edit: split", ed.split (0, 72000) ? 1 : 0, 1, 0);
        ok &= check ("split: three takes", (double) e.takes[0].size(), 3.0, 0);
        ok &= check ("split: audio untouched", worst (d, 0, 300000, asBefore), 0.0, 0.0);
        ok &= check ("edit: join", ed.join (0, 60000) ? 1 : 0, 1, 0);
        ok &= check ("join: two takes", (double) e.takes[0].size(), 2.0, 0);
        ok &= check ("join: back as one", e.takes[0][0] == TapeEngine::Take { a0, a1 } ? 1 : 0, 1, 0);
        ed.join (0, 60000);
        ok &= check ("join: across the gap", e.takes[0].size() == 1 && e.takes[0][0] == TapeEngine::Take { a0, b1 } ? 1 : 0, 1, 0);
        ed.undo(); ed.undo(); ed.undo();
        ok &= check ("undo split/join", e.takes[0].size() == 2 ? 1 : 0, 1, 0);

        // slide the second take into blank tape: an exact move
        ok &= check ("edit: slide", ed.slide (0, 1, 220000) ? 1 : 0, 1, 0);
        ok &= check ("slide: audio moved exactly", worst (d, 220000, 220000 + (b1 - b0), [&] (int64_t i) { return value (i - 220000 + b0); }), 0.0, 0.0);
        ok &= check ("slide: blank where it was", worst (d, b0, 220000, zero), 0.0, 0.0);
        ed.undo();
        ok &= check ("undo slide", worst (d, 0, 300000, asBefore), 0.0, 0.0);

        // slide it over the middle of the first: replaces that part, splitting the first take
        const int64_t over = 60000;   // the second take (48000 long) lands on 60000-108000
        ok &= check ("edit: slide over another take", ed.slide (0, 1, over) ? 1 : 0, 1, 0);
        ok &= check ("slide over: the moved take, inside the joins", worst (d, over + h, over + (b1 - b0) - h, [&] (int64_t i) { return value (i - over + b0); }), 0.0, 0.0);
        ok &= check ("slide over: the first take before it untouched", worst (d, a0, over - h, asBefore), 0.0, 0.0);
        ok &= check ("slide over: takes", e.takes[0].size() == 2 && e.takes[0][0] == TapeEngine::Take { a0, over }
                                           && e.takes[0][1] == TapeEngine::Take { over, over + (b1 - b0) } ? 1 : 0, 1, 0);
        double joinErr = 0.0;   // the join into it is a crossfade, never louder than both sides
        for (int64_t i = over - h; i < over + h; ++i)
        {
            const float take = i >= over ? value (i - over + b0) : 0.0f;
            const float lo = std::min (value (i), take), hi = std::max (value (i), take);
            joinErr = std::max (joinErr, (double) std::max (0.0f, std::max (lo - d[i], d[i] - hi)));
        }
        ok &= check ("slide over: join is a crossfade", joinErr, 0.0, 1e-6);
        ed.undo();
        ok &= check ("undo slide", worst (d, 0, 300000, asBefore), 0.0, 0.0);

        // a group: split the first take in two (touching pieces), add one on track 2, move all three
        {
            using P = TapeEditing::Piece;
            float* d2 = e.trackData (1, 0);
            for (int64_t i = b0; i < b1; ++i) d2[i] = value (i) * 0.25f;
            e.setTrackExtent (1, b1 + 1000);
            e.takes[1] = { { b0, b1 } };
            e.takesKnown[1] = true;
            ++e.track (1).audioGeneration;
            std::vector<float> original2 (d2, d2 + 300000);

            ed.split (0, 72000);
            const std::vector<P> group { { 0, a0, 72000 }, { 0, 72000, a1 }, { 1, b0, b1 } };
            const int64_t dl = 300000 - a0;   // pieces from 1 s land at 6.25 s, all blank tape
            ok &= check ("edit: move a group", ed.move (group, dl) ? 1 : 0, 1, 0);
            ok &= check ("move group: touching pieces stay exact", worst (d, a0 + dl, a1 + dl, [&] (int64_t i) { return value (i - dl); }), 0.0, 0.0);
            ok &= check ("move group: other track moved exactly", worst (d2, b0 + dl, b1 + dl, [&] (int64_t i) { return value (i - dl) * 0.25f; }), 0.0, 0.0);
            ok &= check ("move group: blank where they were", worst (d, a0, a1, zero) + worst (d2, b0, b1, zero), 0.0, 0.0);
            ok &= check ("move group: unselected piece stays", worst (d, b0, b1, asBefore), 0.0, 0.0);
            ok &= check ("move group: pieces", e.takes[0].size() == 3 && e.takes[0][1] == TapeEngine::Take { a0 + dl, 72000 + dl }
                                                && e.takes[0][2] == TapeEngine::Take { 72000 + dl, a1 + dl }
                                                && e.takes[1].size() == 1 && e.takes[1][0] == TapeEngine::Take { b0 + dl, b1 + dl } ? 1 : 0, 1, 0);
            ok &= check ("undo: one step", ed.undo() ? 1 : 0, 1, 0);
            ok &= check ("undo move group", worst (d, 0, 300000, asBefore) + worst (d2, 0, 300000, [&] (int64_t i) { return original2[(size_t) i]; }), 0.0, 0.0);

            ok &= check ("edit: copy a group", ed.move (group, dl, true) ? 1 : 0, 1, 0);
            ok &= check ("copy group: originals stay", worst (d, 0, 300000, asBefore), 0.0, 0.0);
            ok &= check ("copy group: copies exact", worst (d, a0 + dl, a1 + dl, [&] (int64_t i) { return value (i - dl); }), 0.0, 0.0);
            ok &= check ("copy group: pieces", e.takes[0].size() == 5 && e.takes[1].size() == 2 ? 1 : 0, 1, 0);
            ed.undo();

            ok &= check ("edit: delete a group", ed.remove (group) ? 1 : 0, 1, 0);
            ok &= check ("delete group: no blip between touching pieces", worst (d, a0 + h, a1 - h, zero), 0.0, 0.0);
            ok &= check ("delete group: other track blank", worst (d2, b0 + h, b1 - h, zero), 0.0, 0.0);
            ok &= check ("delete group: pieces", e.takes[0].size() == 1 && e.takes[1].empty() ? 1 : 0, 1, 0);
            ed.undo();
            ok &= check ("undo delete group", worst (d, 0, 300000, asBefore), 0.0, 0.0);
            ed.undo();   // the split
            e.eraseTrack (1);
        }

        // all tracks: a stretch deleted from every track
        for (int64_t i = a0; i < a1; ++i) e.trackData (2, 0)[i] = value (i) * 0.5f;
        e.setTrackExtent (2, a1);
        ++e.track (2).audioGeneration;
        ok &= check ("edit: delete a stretch, all tracks", ed.remove ({ 60000, 84000 }, TapeEditing::allTracks) ? 1 : 0, 1, 0);
        ok &= check ("delete all: track 1 blank there", worst (d, 60000 + h, 84000 - h, zero), 0.0, 0.0);
        ok &= check ("delete all: track 3 blank there", worst (e.trackData (2, 0), 60000 + h, 84000 - h, zero), 0.0, 0.0);
        ok &= check ("delete all: takes trimmed", e.takes[0].size() == 3 ? 1 : 0, 1, 0);

        e.eraseTrack (2);
        ok &= check ("edit: no undo after an erase", ed.canUndo() ? 1 : 0, 0, 0);
    }

    std::printf (ok ? "\nAll engine checks passed.\n" : "\nSOME CHECKS FAILED.\n");
    return ok ? 0 : 1;
}
