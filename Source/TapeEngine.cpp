#include "TapeEngine.h"
#include <algorithm>
#include <cstdlib>
#include <cmath>

namespace
{
    inline float hermite (float xm1, float x0, float x1, float x2, float t) noexcept
    {
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * t + c2) * t + c1) * t + x0;
    }

    inline void updatePeak (std::atomic<float>& p, float value) noexcept
    {
        float cur = p.load();
        while (value > cur && ! p.compare_exchange_weak (cur, value)) {}
    }
}

TapeEngine::TapeEngine()
{
    tapeLength = (int64_t) (tapeRate * tapeSeconds);

    // calloc of a large block maps zero pages lazily, so untouched tape (including
    // the right channel of every mono track) costs no RAM.
    for (auto& t : tape)
        for (auto& ch : t)
            ch = static_cast<float*> (std::calloc ((size_t) tapeLength, sizeof (float)));

    for (auto& d : channelDsp)
        d.prepare (48000.0);   // until a device says otherwise
}

void TapeEngine::panGains (float pan, bool stereo, float& gainL, float& gainR) noexcept
{
    if (stereo)
    {
        // balance: attenuate the opposite side only
        gainL = pan > 0.0f ? 1.0f - pan : 1.0f;
        gainR = pan < 0.0f ? 1.0f + pan : 1.0f;
    }
    else
    {
        // constant-power pan
        const float angle = (pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
        gainL = std::cos (angle);
        gainR = std::sin (angle);
    }
}

TapeEngine::~TapeEngine()
{
    for (auto& t : tape)
        for (auto* ch : t)
            std::free (ch);
}

//==============================================================================
void TapeEngine::play()          { rtzActive = false; locateToLoopInIfOutside(); mode = Mode::playing; }
void TapeEngine::stop()          { rtzActive = false; recordEngaged = false; mode = Mode::stopped; }
void TapeEngine::fastForward()   { rtzActive = false; recordEngaged = false; mode = Mode::fastForward; }
void TapeEngine::rewind()        { rtzActive = false; recordEngaged = false; mode = Mode::rewind; }
void TapeEngine::setZeroHere()   { zeroPos = publishedPos.load(); }

void TapeEngine::toggleRecord()
{
    if (recordEngaged)
    {
        recordEngaged = false;   // punch out
        return;
    }

    loopPasses = 0;
    recordEngaged = true;        // punch in (or REC+PLAY from stop)
    if (mode != Mode::playing)
    {
        rtzActive = false;
        locateToLoopInIfOutside();
        mode = Mode::playing;
    }
}

void TapeEngine::returnToZero()
{
    recordEngaged = false;
    const auto p = publishedPos.load(), z = zeroPos.load();

    if (std::abs (p - z) < 1.0)
        return;

    rtzActive = true;
    mode = p > z ? Mode::rewind : Mode::fastForward;
}

//==============================================================================
void TapeEngine::setLoopInHere()  { setLoopIn ((int64_t) std::llround (publishedPos.load())); }
void TapeEngine::setLoopOutHere() { setLoopOut ((int64_t) std::llround (publishedPos.load())); }

void TapeEngine::setLoopIn (int64_t sample)
{
    loopIn = juce::jlimit<int64_t> (0, tapeLength - 4, sample);
    if (loopOut >= 0 && loopIn > loopOut)
    {
        auto o = loopOut.load();
        loopOut = loopIn.load();
        loopIn = o;
    }
}

void TapeEngine::setLoopOut (int64_t sample)
{
    loopOut = juce::jlimit<int64_t> (0, tapeLength - 4, sample);
    if (loopIn >= 0 && loopIn > loopOut)
    {
        auto o = loopOut.load();
        loopOut = loopIn.load();
        loopIn = o;
    }
}

void TapeEngine::setLoopPoints (int64_t newIn, int64_t newOut)
{
    const auto maxSample = tapeLength - 4;
    newIn  = juce::jlimit<int64_t> (0, maxSample, newIn);
    newOut = juce::jlimit<int64_t> (0, maxSample, newOut);
    if (newIn > newOut)
        std::swap (newIn, newOut);

    loopIn = newIn;
    loopOut = newOut;
    loopEdited = true;
}

void TapeEngine::clearLoop()
{
    loopEnabled = false;
    loopIn = -1;
    loopOut = -1;
    loopEdited = true;
}

void TapeEngine::locateTo (double tapeSample)
{
    if (recordEngaged)
        return;
    locateRequest = juce::jlimit (0.0, (double) (tapeLength - 4), tapeSample);
    rtzActive = false;
}

bool TapeEngine::hasValidLoop() const
{
    const auto i = loopIn.load(), o = loopOut.load();
    return i >= 0 && o >= 0 && (double) (o - i) >= minLoopSeconds * tapeRate;
}

// Starting playback with the loop on but the tape outside it jumps to the loop start.
void TapeEngine::locateToLoopInIfOutside()
{
    if (! loopEnabled || ! hasValidLoop() || mode == Mode::playing)
        return;

    const auto p = publishedPos.load();
    if (p < (double) loopIn.load() || p >= (double) loopOut.load())
        locateRequest = (double) loopIn.load();
}

bool TapeEngine::setTrackStereo (int index, bool shouldBeStereo)
{
    auto& tr = tracks[(size_t) index];
    if (tr.stereo == shouldBeStereo)
        return true;
    if (trackHasAudio (index) || tr.armed)
        return false;

    tr.stereo = shouldBeStereo;
    return true;
}

bool TapeEngine::eraseTrack (int index)
{
    if (! isFullyStopped())
        return false;

    auto& tr = tracks[(size_t) index];
    // Only clear what was written, so erasing doesn't commit the whole tape to RAM.
    const auto n = std::min (tapeLength, tr.extent.load() + 4);
    for (auto* ch : tape[(size_t) index])
        std::fill (ch, ch + n, 0.0f);

    tr.extent = 0;
    ++tr.audioGeneration;
    takes[(size_t) index].clear();
    takesKnown[(size_t) index] = true;
    tr.recFrom = -1;
    tr.recTo = -1;

    int64_t hw = 0;
    for (auto& t : tracks)
        hw = std::max (hw, t.extent.load());
    highWater = hw;
    return true;
}

bool TapeEngine::flipTape()
{
    if (! isFullyStopped())
        return false;

    beginSwap();

    // Mirror around the end of what's recorded: sample i goes to span - 1 - i. Flipping twice is
    // the identity unless something was recorded past the end in between, which then just moves
    // everything along together.
    const int64_t span = std::min (tapeLength - 4, highWater.load() + 1);
    for (int t = 0; t < numTracks; ++t)
    {
        auto& tr = tracks[(size_t) t];
        if (tr.extent.load() <= 0 || span <= 1)
            continue;
        for (auto* ch : tape[(size_t) t])
            std::reverse (ch, ch + span);
        tr.extent = span - 1;
        ++tr.audioGeneration;

        // sample i goes to span - 1 - i, so [start, end) goes to [span - end, span - start)
        TakeList mirrored;
        for (auto it = takes[(size_t) t].rbegin(); it != takes[(size_t) t].rend(); ++it)
            if (std::min (it->end, span) > it->start)
                mirrored.push_back ({ span - std::min (it->end, span), span - it->start });
        takes[(size_t) t] = std::move (mirrored);
    }
    if (span > 1)
        highWater = span - 1;

    const auto mirror = [span] (double p) { return (double) span - p; };
    const auto mirrorSample = [&] (int64_t s) { return s < 0 ? s : juce::jlimit<int64_t> (0, tapeLength - 4, span - s); };
    const auto oldIn = loopIn.load(), oldOut = loopOut.load();
    const double z = zeroPos.load();
    setTransportDirect (mirror (pos),
                        z == 0.0 ? 0.0 : juce::jlimit (0.0, (double) (tapeLength - 4), mirror (z)),   // NOLINT: the head of the tape stays the head
                        mirrorSample (oldOut), mirrorSample (oldIn));
    clickOrigin = mirror (clickOrigin.load());
    flipped = ! flipped.load();
    for (auto& tr : tracks)
        tr.recGain = 0.0f;

    endSwap();
    return true;
}

//==============================================================================
void TapeEngine::beginSwap()
{
    mode = Mode::stopped;
    recordEngaged = false;
    rtzActive = false;
    swapping = true;

    // Wait until a callback has started after the flag was set: callbacks are serialised,
    // so any block that was mid-flight has then finished. Give up if no device is running.
    if (! audioRunning)
        return;

    const auto seen = callbackCount.load();
    const auto deadline = juce::Time::getMillisecondCounter() + 250;
    while (callbackCount.load() == seen && juce::Time::getMillisecondCounter() < deadline)
        juce::Thread::sleep (2);
}

void TapeEngine::clearAllAudio()
{
    jassert (swapping);
    for (int t = 0; t < numTracks; ++t)
    {
        auto& tr = tracks[(size_t) t];
        const auto n = std::min (tapeLength, tr.extent.load() + 4);
        for (auto* ch : tape[(size_t) t])
            std::fill (ch, ch + n, 0.0f);
        tr.extent = 0;
        ++tr.audioGeneration;
        takes[(size_t) t].clear();
        takesKnown[(size_t) t] = false;
        tr.recFrom = -1;
        tr.recTo = -1;
    }
    highWater = 0;
}

void TapeEngine::setTrackExtent (int t, int64_t lastSample)
{
    tracks[(size_t) t].extent = lastSample;
    int64_t hw = 0;
    for (auto& tr : tracks)
        hw = std::max (hw, tr.extent.load());
    highWater = hw;
}

void TapeEngine::setTransportDirect (double position, double zero, int64_t in, int64_t out)
{
    jassert (swapping);
    pos = juce::jlimit (0.0, (double) (tapeLength - 4), position);
    publishedPos = pos;
    curSpeed = 0.0;
    publishedSpeed = 0.0;
    writeHeadSynced = false;
    xfadeLeft = 0;
    zeroPos = zero;
    loopIn = in;
    loopOut = out;
}

void TapeEngine::resetMixer()
{
    for (auto& tr : tracks)
    {
        tr.armed = false;
        tr.muted = false;
        tr.soloed = false;
        tr.stereo = false;
        tr.level = 0.8f;
        tr.pan = 0.0f;
        tr.tone = 0.0f;
        tr.tonePivot = 1;
        tr.gainDb = 0.0f;
        tr.loCut = false;
        tr.comp = 0.0f;
    }
    for (int t = 0; t < numTracks; ++t)
        tracks[(size_t) t].inputChannel = t;
    varispeed = 0.0;
    loopEnabled = false;
    soundOnSound = false;
    overdubKeep = 1.0f;
}

//==============================================================================
float TapeEngine::readHermite (const float* d, double position) const noexcept
{
    auto i = (int64_t) std::floor (position);
    auto t = (float) (position - (double) i);
    i = juce::jlimit<int64_t> (1, tapeLength - 3, i);
    return hermite (d[i - 1], d[i], d[i + 1], d[i + 2], t);
}

void TapeEngine::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    posHistory.assign ((size_t) historySize, pos);
    incHistory.assign ((size_t) historySize, 0.0);
    historyIndex = 0;
    audioRunning = true;
    deviceRate = device->getCurrentSampleRate();
    deviceLatencySamples = (double) (device->getInputLatencyInSamples() + device->getOutputLatencyInSamples());
    metronome.prepare (device->getCurrentSampleRate());
    for (auto& d : channelDsp)
        d.prepare (device->getCurrentSampleRate());
}

void TapeEngine::audioDeviceIOCallbackWithContext (const float* const* in, int numIn,
                                                   float* const* out, int numOut,
                                                   int numSamples, const juce::AudioIODeviceCallbackContext&)
{
    for (int c = 0; c < numOut; ++c)
        if (out[c] != nullptr)
            juce::FloatVectorOperations::clear (out[c], numSamples);

    ++callbackCount;
    if (swapping.load())
        return;   // a tape is being loaded/saved: silence, don't touch the tape

    if (calibrator.process (in, numIn, out, numOut, numSamples))
        return;   // latency calibration is playing its clicks: the tape stays where it is

    const double devRate = deviceRate.load();
    const double devToTape = tapeRate / devRate;

    Mode m = mode.load();
    const bool recording = recordEngaged.load() && m == Mode::playing;

    double targetSpeed = 0.0, tau = 0.12;   // tau = "motor" time constant in seconds
    switch (m)
    {
        case Mode::playing:     targetSpeed = 1.0 + varispeed.load(); tau = 0.10; break;
        case Mode::fastForward: targetSpeed =  shuttleSpeed;          tau = 0.35; break;
        case Mode::rewind:      targetSpeed = -shuttleSpeed;          tau = 0.35; break;
        case Mode::stopped:     targetSpeed = 0.0;                    tau = 0.08; break;
    }
    const double coef = 1.0 - std::exp (-1.0 / (tau * devRate));

    // Round-trip latency in device samples; the write head trails the playhead by this much
    // so overdubs line up with what the player heard.
    const double latency = deviceLatencySamples.load() + userLatencyMs.load() * 0.001 * devRate;
    const int latencySamples = juce::jlimit (0, historySize - 2, (int) std::lround (latency));
    if (posHistory.size() != (size_t) historySize)   // no device start yet (tests drive the callback directly)
    {
        posHistory.assign ((size_t) historySize, pos);
        incHistory.assign ((size_t) historySize, 0.0);
    }

    const float master = masterLevel.load();
    const bool softwareMonitoring = monitorInputs.load();
    const float recStep = (float) (1.0 / (0.005 * devRate));   // 5 ms punch ramps
    const bool rtz = rtzActive.load();
    const double zero = zeroPos.load();
    const auto lastPos = (double) (tapeLength - 4);

    const int xfadeSamples = juce::jmax (1, (int) (0.005 * devRate));   // 5 ms crossfade on jumps
    const float tapeOutCoef = (float) (1.0 - std::exp (-1.0 / (0.005 * devRate)));

    // Crossfade from the old position so jumps while the tape is moving don't click.
    auto jumpTo = [&] (double target)
    {
        if (std::abs (curSpeed) > 0.01)
        {
            xfadePos = pos;
            xfadeLeft = xfadeLen = xfadeSamples;
        }
        else
        {
            xfadeLeft = 0;
        }
        pos = target;
        writeHeadSynced = false;
    };

    if (const auto req = locateRequest.exchange (-1.0); req >= 0.0)
        jumpTo (req);

    const bool loopOn = loopEnabled.load() && hasValidLoop();
    const double loopStart = (double) loopIn.load(), loopEnd = (double) loopOut.load();
    const double loopLen = loopEnd - loopStart;
    const bool sos = soundOnSound.load();
    const float keep = sos ? overdubKeep.load() : 0.0f;

    // The loop was resized/moved under a playing tape and the playhead is now outside it:
    // go back to the loop start, as the wrap would have.
    if (loopEdited.exchange (false) && loopOn && m == Mode::playing && (pos >= loopEnd || pos < loopStart))
        jumpTo (loopStart);

    // Tape read, crossfading from the pre-jump position for a few ms after a loop wrap.
    auto readTape = [this] (const float* d) noexcept
    {
        float v = readHermite (d, pos);
        if (xfadeLeft > 0)
        {
            const float w = (float) xfadeLeft / (float) xfadeLen;
            v = v * (1.0f - w) + readHermite (d, xfadePos) * w;
        }
        return v;
    };

    // Snapshot per-track settings once per block.
    struct Snap
    {
        float lvl, gL, gR, peak[2], sumSq[2];
        bool armed, muted, soloed, stereo, wrote;
        int64_t wroteFrom, wroteTo;   // tape samples written this block
        const float* src[2];
        float sign[2];       // input polarity
        int latency;         // round trip plus the input's extra delay, in device samples
        int64_t extent;
    };
    std::array<Snap, numTracks> sn {};

    auto inputPtr = [&] (int ch) -> const float* { return (ch >= 0 && ch < numIn) ? in[ch] : nullptr; };

    for (int t = 0; t < numTracks; ++t)
    {
        auto& tr = tracks[(size_t) t];
        auto& s = sn[(size_t) t];
        s.lvl    = tr.level.load();
        s.armed  = tr.armed.load();
        s.muted  = tr.muted.load();
        s.soloed = tr.soloed.load();
        s.stereo = tr.stereo.load();
        s.extent = tr.extent.load();

        const int ch = tr.inputChannel.load();
        s.src[0] = inputPtr (ch);
        s.src[1] = s.stereo ? (inputPtr (ch + 1) != nullptr ? inputPtr (ch + 1) : s.src[0]) : nullptr;

        const int ch2 = s.stereo && inputPtr (ch + 1) != nullptr ? ch + 1 : ch;
        const auto inRange = [] (int c) { return c >= 0 && c < maxInputs; };
        s.sign[0] = inRange (ch)  && inputFlip[(size_t) ch].load()  ? -1.0f : 1.0f;
        s.sign[1] = inRange (ch2) && inputFlip[(size_t) ch2].load() ? -1.0f : 1.0f;
        float extraMs = inRange (ch) ? inputDelayMs[(size_t) ch].load() : 0.0f;
        if (s.stereo && inRange (ch2) && std::abs (inputDelayMs[(size_t) ch2].load()) > std::abs (extraMs))
            extraMs = inputDelayMs[(size_t) ch2].load();
        extraMs = juce::jlimit (minInputDelayMs, maxInputDelayMs, extraMs);
        s.latency = juce::jlimit (0, historySize - 2, (int) std::lround (latency + extraMs * 0.001 * devRate));

        panGains (tr.pan.load(), s.stereo, s.gL, s.gR);
        channelDsp[(size_t) t].setSettings (tr.settings());
    }

    // Solo: while any track is soloed, only soloed tracks play from tape (solo beats mute).
    // Armed tracks' live input monitoring isn't affected, so you can solo a guide track and
    // still hear what you're playing.
    bool anySolo = false;
    for (auto& s : sn)
        anySolo = anySolo || s.soloed;
    for (auto& s : sn)
        s.muted = anySolo ? ! s.soloed : s.muted;
    const bool soloing = anySolo;

    float outPk[2] { 0.0f, 0.0f }, outSumSq[2] { 0.0f, 0.0f };
    const int64_t hwAtStart = highWater.load();
    int64_t hw = hwAtStart;

    for (int i = 0; i < numSamples; ++i)
    {
        curSpeed += (targetSpeed - curSpeed) * coef;
        if (targetSpeed == 0.0 && std::abs (curSpeed) < 0.005)
            curSpeed = 0.0;

        const double inc = curSpeed * devToTape;
        // A stopped tape is silent, like a real one: playback fades out as the motor winds down
        // instead of holding the sample under the head (a DC offset that thumps on any glitch).
        const float tapeOutTarget = (float) std::min (1.0, std::abs (curSpeed) / 0.1);
        tapeOut += (tapeOutTarget - tapeOut) * tapeOutCoef;
        // fast winding is turned down; anything up to the top of the varispeed range plays at full level
        const float shuttleGain = (std::abs (curSpeed) > 1.0 + maxVarispeed + 0.5 ? 0.25f : 1.0f) * tapeOut;

        float x[numTracks][2];
        float busL = 0.0f, busR = 0.0f;
        bool anyRec = false;

        for (int t = 0; t < numTracks; ++t)
        {
            auto& tr = tracks[(size_t) t];
            auto& s = sn[(size_t) t];
            const auto& d = tape[(size_t) t];

            x[t][0] = s.src[0] != nullptr ? s.src[0][i] * s.sign[0] : 0.0f;
            x[t][1] = s.src[1] != nullptr ? s.src[1][i] * s.sign[1] : 0.0f;

            const float target = (recording && s.armed) ? 1.0f : 0.0f;
            tr.recGain = tr.recGain < target ? std::min (1.0f, tr.recGain + recStep)
                                             : std::max (target, tr.recGain - recStep);
            anyRec = anyRec || tr.recGain > 0.0f;

            // Unarmed tracks play tape. Armed tracks are record-ready: their meter shows the input,
            // which only reaches the output with software monitoring on (otherwise it would double
            // the interface's direct monitoring). With sound-on-sound, armed tracks still play the
            // earlier layers from tape.
            float tapeL = 0.0f, tapeR = 0.0f;
            if (! s.armed || sos)
            {
                tapeL = readTape (d[0]) * shuttleGain;
                tapeR = s.stereo ? readTape (d[1]) * shuttleGain : tapeL;

                // the channel's EQ and compressor act on playback only: what's on tape stays as recorded
                if (auto& dsp = channelDsp[(size_t) t]; ! dsp.isBypassed())
                {
                    dsp.process (tapeL, tapeR);
                    if (! s.stereo)
                        tapeR = tapeL;
                }
            }
            const float inL = s.armed ? x[t][0] : 0.0f;
            const float inR = s.armed ? (s.stereo ? x[t][1] : x[t][0]) : 0.0f;

            const float monL = tapeL + (softwareMonitoring ? inL : 0.0f);
            const float monR = tapeR + (softwareMonitoring ? inR : 0.0f);

            s.peak[0] = std::max (s.peak[0], std::abs (tapeL + inL));
            s.peak[1] = std::max (s.peak[1], std::abs (tapeR + inR));
            s.sumSq[0] += (tapeL + inL) * (tapeL + inL);
            s.sumSq[1] += (tapeR + inR) * (tapeR + inR);

            if (! s.muted)
            {
                busL += monL * s.lvl * s.gL;
                busR += monR * s.lvl * s.gR;
            }
            else if (soloing && softwareMonitoring && s.armed && ! tr.muted.load (std::memory_order_relaxed))
            {
                // soloed out, but still hear the live input
                busL += inL * s.lvl * s.gL;
                busR += inR * s.lvl * s.gR;
            }
        }

        // ---- metronome: plays at the tape position being heard, so overdubs line up with it
        // exactly as they do with the tape ----
        if (const float clickOut = metronome.next (pos - clickOrigin.load (std::memory_order_relaxed), tapeRate, m == Mode::playing && curSpeed > 0.5); clickOut != 0.0f)
        {
            busL += clickOut;
            busR += clickOut;
        }

        // ---- record: write each input where the tape was one round trip ago (plus any extra
        // delay set for that input, so it lands where the player heard it) ----
        posHistory[(size_t) historyIndex] = pos;
        incHistory[(size_t) historyIndex] = inc;
        const int nowIndex = historyIndex;
        historyIndex = (historyIndex + 1) & (historySize - 1);

        if (anyRec)
        {
            const bool sync = ! writeHeadSynced;
            writeHeadSynced = true;

            for (int t = 0; t < numTracks; ++t)
            {
                auto& tr = tracks[(size_t) t];
                auto& s = sn[(size_t) t];
                const auto then = (size_t) ((nowIndex - s.latency) & (historySize - 1));
                const double writePos = posHistory[then], writeInc = incHistory[then];
                const float g = tr.recGain;

                if (! sync && g > 0.0f && writeInc > 0.0)
                {
                    double base = writePos, wpNew = writePos + writeInc;

                    // Tape samples to write this step: k in (base, base + inc]. When the write head
                    // crosses the loop end it wraps to the loop start, so it splits into two spans.
                    struct Span { int64_t k0, k1; double base; };
                    Span spans[2];
                    int numSpans = 0;

                    if (loopOn && m == Mode::playing && base < loopEnd && wpNew >= loopEnd)
                    {
                        spans[numSpans++] = { (int64_t) std::floor (base) + 1, (int64_t) loopEnd - 1, base };
                        base -= loopLen;
                        wpNew -= loopLen;
                        spans[numSpans++] = { std::max ((int64_t) std::floor (base) + 1, (int64_t) loopStart),
                                              (int64_t) std::floor (wpNew), base };
                    }
                    else
                    {
                        spans[numSpans++] = { (int64_t) std::floor (base) + 1, (int64_t) std::floor (wpNew), base };
                    }

                    const int numCh = s.stereo ? 2 : 1;
                    // replace: old * (1 - g); sound-on-sound: old fades only by (1 - keep) as g rises
                    const float oldGain = 1.0f - g + g * keep;

                    for (int sp = 0; sp < numSpans; ++sp)
                    {
                        const auto k0 = std::max<int64_t> (0, spans[sp].k0);
                        const auto k1 = std::min<int64_t> (tapeLength - 1, spans[sp].k1);
                        if (k1 < k0)
                            continue;

                        for (int c = 0; c < numCh; ++c)
                        {
                            float* d = tape[(size_t) t][(size_t) c];
                            for (auto k = k0; k <= k1; ++k)
                            {
                                const auto frac = (float) (((double) k - spans[sp].base) / writeInc);
                                const float v = tr.prevIn[c] + (x[t][c] - tr.prevIn[c]) * frac;
                                d[k] = d[k] * oldGain + v * g;
                            }
                        }
                        s.extent = std::max (s.extent, k1);
                        hw = std::max (hw, k1);
                        s.wroteFrom = s.wrote ? std::min (s.wroteFrom, k0) : k0;
                        s.wroteTo = s.wrote ? std::max (s.wroteTo, k1) : k1;
                        s.wrote = true;
                    }
                }

                tr.prevIn[0] = x[t][0];
                tr.prevIn[1] = x[t][1];
            }
        }
        else
        {
            writeHeadSynced = false;
        }

        // ---- move the tape ----
        const double prevPos = pos;
        pos += inc;

        if (xfadeLeft > 0)
        {
            xfadePos += inc;
            --xfadeLeft;
        }

        if (loopOn && m == Mode::playing && prevPos < loopEnd && pos >= loopEnd)
        {
            xfadePos = pos;
            xfadeLeft = xfadeLen = xfadeSamples;
            pos -= loopLen;
            if (anyRec)
                ++loopPasses;
        }

        if (rtz && ((m == Mode::rewind && pos <= zero) || (m == Mode::fastForward && pos >= zero)))
        {
            pos = zero;
            curSpeed = targetSpeed = 0.0;
            m = Mode::stopped;
            rtzActive = false;
            mode = Mode::stopped;
        }
        else if (pos <= 0.0 || pos >= lastPos)
        {
            pos = juce::jlimit (0.0, lastPos, pos);
            curSpeed = targetSpeed = 0.0;
            m = Mode::stopped;
            recordEngaged = false;
            mode = Mode::stopped;
        }

        busL *= master;
        busR *= master;
        outPk[0] = std::max (outPk[0], std::abs (busL));
        outPk[1] = std::max (outPk[1], std::abs (busR));
        outSumSq[0] += busL * busL;
        outSumSq[1] += busR * busR;

        if (numOut >= 2)
        {
            if (out[0] != nullptr) out[0][i] = busL;
            if (out[1] != nullptr) out[1][i] = busR;
        }
        else if (numOut == 1 && out[0] != nullptr)
        {
            out[0][i] = 0.5f * (busL + busR);
        }
    }

    publishedPos = pos;
    publishedSpeed = curSpeed;
    updatePeak (outputPeak[0], outPk[0]);
    updatePeak (outputPeak[1], outPk[1]);
    outputSumSquares[0].fetch_add (outSumSq[0]);
    outputSumSquares[1].fetch_add (outSumSq[1]);
    outputSumCount.fetch_add (numSamples);

    if (hw != hwAtStart)
        highWater = hw;   // only publish when we recorded, so a concurrent erase isn't undone

    for (int t = 0; t < numTracks; ++t)
    {
        auto& tr = tracks[(size_t) t];
        auto& s = sn[(size_t) t];
        if (s.wrote)
        {
            tr.extent = s.extent;
            ++tr.audioGeneration;
            const auto from = tr.recFrom.load(), to = tr.recTo.load();
            tr.recFrom = from < 0 ? s.wroteFrom : std::min (from, s.wroteFrom);
            tr.recTo = std::max (to, s.wroteTo);
        }
        updatePeak (tr.peak[0], s.peak[0]);
        updatePeak (tr.peak[1], s.peak[1]);
        tr.sumSquares[0].fetch_add (s.sumSq[0]);
        tr.sumSquares[1].fetch_add (s.sumSq[1]);
        tr.sumCount.fetch_add (numSamples);
        tr.gainReduction = channelDsp[(size_t) t].getGainReductionDb();
    }
}

//==============================================================================
juce::Result TapeEngine::exportStems (const juce::File& folder, bool applyVarispeed, const juce::StringArray& trackNames,
                                      StemTap tap)
{
    // Every stem gets the same length, so they line up when dropped into a DAW at bar 1.
    const auto length = highWater.load();
    if (length <= 0)
        return juce::Result::fail ("Nothing has been recorded yet.");

    if (! folder.createDirectory())
        return juce::Result::fail ("Couldn't create " + folder.getFullPathName());

    const double speed = applyVarispeed ? 1.0 + varispeed.load() : 1.0;
    const auto outLength = (int64_t) ((double) length / speed);
    const auto stamp = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H%M%S");

    juce::WavAudioFormat wav;
    constexpr int chunk = 1 << 16;
    juce::AudioBuffer<float> buffer (2, chunk);
    int written = 0;

    // Post-fader, each stem is the track as it sounds in the mix: through its strip, at its fader
    // level and pan (so every stem is stereo, and the stems add up to the mix before MASTER).
    // Pre-fader stops after the strip; raw skips the strip too. Both keep mono tracks mono.
    const bool postFader = tap == StemTap::postFader, throughStrip = tap != StemTap::raw;
    for (int t = 0; t < numTracks; ++t)
    {
        if (! trackHasAudio (t))
            continue;

        const auto& tr = tracks[(size_t) t];
        const bool stereo = tr.stereo.load();
        const float level = postFader ? tr.level.load() : 1.0f;
        float gainL = 1.0f, gainR = 1.0f;
        if (postFader)
            panGains (tr.pan.load(), stereo, gainL, gainR);
        const int channels = postFader || stereo ? 2 : 1;
        ChannelDsp dsp;
        dsp.prepare (tapeRate);
        dsp.setSettings (tr.settings(), true);

        const auto name = juce::File::createLegalFileName (trackNames[t].trim());
        auto file = folder.getChildFile ("PorterStudio " + stamp + " - " + juce::String (t + 1) + " "
                                         + (name.isNotEmpty() ? name : "Track " + juce::String (t + 1)) + ".wav");
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);

        if (static_cast<juce::FileOutputStream*> (stream.get())->failedToOpen())
            return juce::Result::fail ("Couldn't write " + file.getFullPathName());

        auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}
                                                       .withSampleRate (tapeRate)
                                                       .withNumChannels (channels)
                                                       .withBitsPerSample (24));
        if (writer == nullptr)
            return juce::Result::fail ("Couldn't create a WAV writer.");

        const float* left = tape[(size_t) t][0];
        const float* right = stereo ? tape[(size_t) t][1] : left;
        for (int64_t start = 0; start < outLength; start += chunk)
        {
            const int n = (int) std::min<int64_t> (chunk, outLength - start);
            auto* wl = buffer.getWritePointer (0);
            auto* wr = buffer.getWritePointer (1);
            for (int i = 0; i < n; ++i)
            {
                const auto at = (double) (start + i) * speed;
                float l = speed == 1.0 ? left[start + i] : readHermite (left, at);
                float r = speed == 1.0 ? right[start + i] : readHermite (right, at);
                if (throughStrip)
                    dsp.process (l, r);
                wl[i] = l * level * gainL;
                wr[i] = (stereo ? r : l) * level * gainR;
            }

            juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(), channels, n);
            writer->writeFromAudioSampleBuffer (view, 0, n);
        }
        ++written;
    }

    if (written == 0)
        return juce::Result::fail ("Nothing has been recorded yet.");

    // The master: the whole mix as it sounds now, whatever the stem tap, the same length as the stems.
    {
        const auto mix = snapshotMix (applyVarispeed);
        auto file = folder.getChildFile ("PorterStudio " + stamp + " - Master.wav");
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
        if (static_cast<juce::FileOutputStream*> (stream.get())->failedToOpen())
            return juce::Result::fail ("Couldn't write " + file.getFullPathName());
        auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}
                                                       .withSampleRate (tapeRate)
                                                       .withNumChannels (2)
                                                       .withBitsPerSample (24));
        if (writer == nullptr)
            return juce::Result::fail ("Couldn't create a WAV writer.");
        if (auto r = renderMix (mix, *writer); r.failed())
            return r;
    }

    return juce::Result::ok();
}

//==============================================================================
// The master mix

TapeEngine::MixSnapshot TapeEngine::snapshotMix (bool applyVarispeed) const
{
    MixSnapshot mix;
    mix.speed = applyVarispeed ? 1.0 + varispeed.load() : 1.0;
    mix.length = (int64_t) ((double) highWater.load() / mix.speed);
    mix.master = masterLevel.load();

    bool anySolo = false;
    for (const auto& tr : tracks)
        anySolo = anySolo || tr.soloed.load();

    juce::String fp;
    fp << "len " << mix.length << " speed " << juce::String (mix.speed, 6) << " master " << juce::String (mix.master, 5);
    for (int t = 0; t < numTracks; ++t)
    {
        const auto& tr = tracks[(size_t) t];
        const bool audible = anySolo ? tr.soloed.load() : ! tr.muted.load();
        if (! trackHasAudio (t) || ! audible)
            continue;

        MixSnapshot::Track m;
        m.index = t;
        m.stereo = tr.stereo.load();
        m.level = tr.level.load();
        panGains (tr.pan.load(), m.stereo, m.gainL, m.gainR);
        m.settings = tr.settings();
        mix.tracks.push_back (m);

        const auto& s = m.settings;
        fp << " | " << t << " st " << (int) m.stereo
           << " lv " << juce::String (m.level, 5) << " pan " << juce::String (tr.pan.load(), 5)
           << " g " << juce::String (s.gainDb, 3) << " t " << juce::String (s.tone, 4) << " p " << s.tonePivot
           << " lc " << (int) s.loCut << " c " << juce::String (s.comp, 4);
        if (s.comp > 0.0f)
            fp << " cr " << juce::String (s.compRefDb, 2) << " cm " << juce::String (s.compMakeupDb, 2);
    }
    mix.fingerprint = fp;
    return mix;
}

juce::Result TapeEngine::renderMix (const MixSnapshot& mix, juce::AudioFormatWriter& writer, const std::atomic<bool>* abort) const
{
    constexpr int chunk = 1 << 15;
    juce::AudioBuffer<float> buffer (2, chunk);

    std::vector<std::unique_ptr<ChannelDsp>> dsp;
    for (const auto& m : mix.tracks)
    {
        dsp.push_back (std::make_unique<ChannelDsp>());
        dsp.back()->prepare (tapeRate);
        dsp.back()->setSettings (m.settings, true);
    }

    const bool resample = std::abs (mix.speed - 1.0) > 1.0e-9;
    for (int64_t start = 0; start < mix.length; start += chunk)
    {
        if (abort != nullptr && abort->load())
            return juce::Result::fail ("Stopped.");

        const int n = (int) std::min<int64_t> (chunk, mix.length - start);
        buffer.clear();
        auto* wl = buffer.getWritePointer (0);
        auto* wr = buffer.getWritePointer (1);
        for (size_t k = 0; k < mix.tracks.size(); ++k)
        {
            const auto& m = mix.tracks[k];
            const float* left = tape[(size_t) m.index][0];
            const float* right = m.stereo ? tape[(size_t) m.index][1] : left;
            auto& d = *dsp[k];
            for (int i = 0; i < n; ++i)
            {
                const auto at = (double) (start + i) * mix.speed;
                float l = resample ? readHermite (left, at) : left[start + i];
                float r = resample ? readHermite (right, at) : right[start + i];
                d.process (l, r);
                wl[i] += l * m.level * m.gainL;
                wr[i] += (m.stereo ? r : l) * m.level * m.gainR;
            }
        }
        buffer.applyGain (0, n, mix.master);
        if (! writer.writeFromAudioSampleBuffer (buffer, 0, n))
            return juce::Result::fail ("Disk write failed.");
    }
    return juce::Result::ok();
}

//==============================================================================
// The click's bar grid

double TapeEngine::barLengthSamples() const
{
    const int g = juce::jlimit (0, Metronome::numGrooves - 1, metronome.groove.load());
    return Metronome::stepLength (metronome.bpm.load(), g, tapeRate) * Metronome::stepsPerBar (g);
}

double TapeEngine::nearestBarLine (double tapeSample) const
{
    const double len = barLengthSamples(), origin = clickOrigin.load();
    auto bar = origin + std::round ((tapeSample - origin) / len) * len;
    while (bar < 0.0)
        bar += len;
    return std::min (bar, (double) (tapeLength - 4));
}

//==============================================================================
// Takes

void TapeEngine::addTake (TakeList& list, Take take)
{
    if (take.end <= take.start)
        return;
    TakeList out;
    for (const auto& t : list)
    {
        if (t.end < take.start || t.start > take.end)
            out.push_back (t);   // apart (touching counts as joined)
        else
            take = { std::min (t.start, take.start), std::max (t.end, take.end) };
    }
    out.push_back (take);
    std::sort (out.begin(), out.end(), [] (const Take& a, const Take& b) { return a.start < b.start; });
    list = std::move (out);
}

void TapeEngine::removeRange (TakeList& list, int64_t from, int64_t to)
{
    if (to <= from)
        return;
    TakeList out;
    for (const auto& t : list)
    {
        if (t.end <= from || t.start >= to)
        {
            out.push_back (t);
            continue;
        }
        if (t.start < from) out.push_back ({ t.start, from });
        if (t.end > to)     out.push_back ({ to, t.end });
    }
    list = std::move (out);
}

TapeEngine::TakeList TapeEngine::findTakes (int t) const
{
    // Peaks over 10 ms blocks. Sound is anything well above the track's own noise floor (hiss and
    // hum from the interface sit around -70 dBFS on many), and a take is sound with no more than
    // `gap` of quiet inside it. Blips shorter than `minLength` on their own aren't takes.
    constexpr int blockLen = 480;
    const auto gapBlocks = (int64_t) (0.5 * tapeRate / blockLen), padBlocks = (int64_t) 5, minBlocks = (int64_t) 5;
    const auto used = std::min (tapeLength - 4, tracks[(size_t) t].extent.load() + 1);
    const int numCh = tracks[(size_t) t].stereo.load() ? 2 : 1;
    const auto numBlocks = (used + blockLen - 1) / blockLen;
    if (numBlocks <= 0)
        return {};

    std::vector<float> peaks ((size_t) numBlocks, 0.0f);
    for (int64_t b = 0; b < numBlocks; ++b)
        for (int c = 0; c < numCh; ++c)
        {
            const float* d = tape[(size_t) t][(size_t) c];
            for (auto i = b * blockLen; i < std::min (used, (b + 1) * blockLen); ++i)
                peaks[(size_t) b] = std::max (peaks[(size_t) b], std::abs (d[i]));
        }

    // the noise floor: a quiet-ish block among those with anything on them
    std::vector<float> nonZero;
    for (auto p : peaks)
        if (p > 1.0e-7f)
            nonZero.push_back (p);
    if (nonZero.empty())
        return {};
    const auto nth = nonZero.begin() + (std::ptrdiff_t) (nonZero.size() / 5);
    std::nth_element (nonZero.begin(), nth, nonZero.end());
    const float threshold = juce::jlimit (0.0005f, 0.01f, *nth * 4.0f);   // 12 dB over it, -66 to -40 dBFS

    TakeList found;
    int64_t start = -1, lastLoud = -1;
    auto close = [&]
    {
        if (lastLoud - start + 1 >= minBlocks)
            found.push_back ({ std::max<int64_t> (0, (start - padBlocks) * blockLen),
                               std::min (used, (lastLoud + 1 + padBlocks) * blockLen) });
    };
    for (int64_t b = 0; b < numBlocks; ++b)
    {
        if (peaks[(size_t) b] <= threshold)
            continue;
        if (start >= 0 && b - lastLoud > gapBlocks)
        {
            close();
            start = -1;
        }
        if (start < 0)
            start = b;
        lastLoud = b;
    }
    if (start >= 0)
        close();

    // padding can make neighbours touch: tidy them into one list
    TakeList tidy;
    for (const auto& take : found)
        addTake (tidy, take);
    return tidy;
}

void TapeEngine::refreshTakes()
{
    const bool recording = recordEngaged.load();
    for (int t = 0; t < numTracks; ++t)
    {
        auto& tr = tracks[(size_t) t];
        if (! (recording && tr.armed.load()) && tr.recFrom.load() >= 0)
        {
            const auto from = tr.recFrom.exchange (-1), to = tr.recTo.exchange (-1);
            if (from >= 0 && to >= from)
                addTake (takes[(size_t) t], { from, to + 1 });
        }
        if (! takesKnown[(size_t) t] && ! (recording && tr.armed.load()))
        {
            if (tr.extent.load() > 0)
            {
                auto found = findTakes (t);
                for (const auto& take : takes[(size_t) t])   // anything recorded since loading stays
                    addTake (found, take);
                takes[(size_t) t] = std::move (found);
            }
            takesKnown[(size_t) t] = true;
        }
    }
}
