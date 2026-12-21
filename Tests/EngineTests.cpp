// Headless checks for the tape engine: drives the audio callback directly.
#include "../Source/TapeEngine.h"
#include "../Source/TapeLibrary.h"
#include "../Source/TapeOverview.h"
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

    std::printf (ok ? "\nAll engine checks passed.\n" : "\nSOME CHECKS FAILED.\n");
    return ok ? 0 : 1;
}
