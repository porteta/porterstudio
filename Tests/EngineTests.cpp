// Headless checks for the tape engine: drives the audio callback directly.
#include "../Source/TapeEngine.h"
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
    double loopLayerLevel (bool sos, float keep, int passes, double& loopInSec, double& loopOutSec, bool& stayedInLoop)
    {
        TapeEngine e;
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
        ok &= check ("2 replace passes (x one pass)",          loopLayerLevel (false, 1.0f, 2, in, outS, inLoop) / one, 1.0, 0.02);
    }

    std::printf (ok ? "\nAll engine checks passed.\n" : "\nSOME CHECKS FAILED.\n");
    return ok ? 0 : 1;
}
