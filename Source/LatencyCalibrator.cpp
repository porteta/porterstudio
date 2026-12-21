#include "LatencyCalibrator.h"
#include <algorithm>
#include <cmath>

LatencyCalibrator::LatencyCalibrator()
{
    // Big enough for a full measurement at 192 kHz, so nothing is allocated while running.
    const double seconds = leadInSeconds + numClicks * spacingSeconds + maxRoundTripSeconds + 0.1;
    capture.assign ((size_t) (seconds * 192000.0) + 1, 0.0f);
}

// Hann-windowed white noise, a different pattern per click. A pure function of (click, index),
// so the analysis can regenerate exactly what was played.
float LatencyCalibrator::clickSample (int click, int index, int length) noexcept
{
    uint32_t h = (uint32_t) index * 0x9E3779B1u ^ ((uint32_t) click + 1u) * 0x85EBCA77u;
    h ^= h >> 15; h *= 0x2C1B3C6Du;
    h ^= h >> 12; h *= 0x297A2D39u;
    h ^= h >> 15;
    const float noise = (float) (h >> 8) / 8388608.0f - 1.0f;   // -1..1
    const float window = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * ((float) index + 0.5f) / (float) length);
    return clickLevel * noise * window;
}

bool LatencyCalibrator::begin (State mode, int inputChannel, double sampleRate)
{
    const auto s = state.load();
    if (s != State::idle && s != State::finished)
        return false;
    if (sampleRate <= 0.0 || sampleRate > 192000.0 || inputChannel < 0)
        return false;

    rate = sampleRate;
    channel = inputChannel;
    clickLen = clickLength (sampleRate);
    spacing = (int) (spacingSeconds * sampleRate);
    leadIn = (int) (leadInSeconds * sampleRate);
    captureLength = std::min ((int) capture.size(),
                              leadIn + numClicks * spacing + (int) ((maxRoundTripSeconds + 0.05) * sampleRate));
    sampleCounter = 0;
    captured = 0;
    inputPeak = 0.0f;
    stopRequested = false;
    state.store (mode);   // publishes the fields above to the audio thread
    return true;
}

bool LatencyCalibrator::startLevelCheck (int inputChannel, double sampleRate)  { return begin (State::levelCheck, inputChannel, sampleRate); }
bool LatencyCalibrator::startMeasurement (int inputChannel, double sampleRate) { return begin (State::measuring, inputChannel, sampleRate); }

void LatencyCalibrator::stop()
{
    if (state.load() == State::finished)
        state = State::idle;
    else
        stopRequested = true;
}

double LatencyCalibrator::getProgress() const
{
    if (state.load() == State::finished)
        return 1.0;
    return captureLength > 0 ? (double) captured.load() / (double) captureLength : 0.0;
}

bool LatencyCalibrator::process (const float* const* in, int numIn, float* const* out, int numOut, int numSamples) noexcept
{
    const auto s = state.load();
    if (s != State::levelCheck && s != State::measuring)
        return false;

    if (stopRequested.load())
    {
        state = State::idle;
        return false;
    }

    const float* input = (channel < numIn) ? in[channel] : nullptr;
    float peak = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        const int64_t t = sampleCounter + i;

        // which click (if any) is sounding at this sample
        float v = 0.0f;
        if (s == State::levelCheck)
        {
            const auto pos = (int) (t % spacing);
            if (pos < clickLen)
                v = clickSample ((int) ((t / spacing) % numClicks), pos, clickLen);
        }
        else if (t >= leadIn)
        {
            const auto k = (int) ((t - leadIn) / spacing), pos = (int) ((t - leadIn) % spacing);
            if (k < numClicks && pos < clickLen)
                v = clickSample (k, pos, clickLen);
        }

        if (numOut >= 2)
        {
            if (out[0] != nullptr) out[0][i] = v;
            if (out[1] != nullptr) out[1][i] = v;
        }
        else if (numOut == 1 && out[0] != nullptr)
        {
            out[0][i] = v;
        }

        const float x = input != nullptr ? input[i] : 0.0f;
        peak = std::max (peak, std::abs (x));
        if (s == State::measuring && t < captureLength)
            capture[(size_t) t] = x;
    }

    sampleCounter += numSamples;

    float prev = inputPeak.load();
    while (peak > prev && ! inputPeak.compare_exchange_weak (prev, peak)) {}

    if (s == State::measuring)
    {
        captured = (int) std::min<int64_t> (sampleCounter, captureLength);
        if (sampleCounter >= captureLength)
            state = State::finished;
    }
    return true;
}

LatencyCalibrator::Result LatencyCalibrator::analyse() const
{
    if (state.load() != State::finished)
    {
        Result r;
        r.problem = "The measurement didn't finish.";
        return r;
    }
    return analyseCapture (capture, captureLength, rate);
}

LatencyCalibrator::Result LatencyCalibrator::analyseCapture (const std::vector<float>& x, int length, double sampleRate)
{
    Result r;
    r.clicksPlayed = numClicks;
    length = std::min (length, (int) x.size());

    for (int i = 0; i < length; ++i)
        r.inputPeak = std::max (r.inputPeak, std::abs (x[(size_t) i]));

    if (r.inputPeak < 0.001f)   // about -60 dBFS
    {
        r.problem = "PorterStudio didn't hear anything on that input. Check the cable or mic, and that you picked the right input.";
        return r;
    }

    const int len = clickLength (sampleRate);
    const int sp = (int) (spacingSeconds * sampleRate), lead = (int) (leadInSeconds * sampleRate);
    const int maxLag = (int) (maxRoundTripSeconds * sampleRate);

    std::vector<double> lags;
    int invertedVotes = 0;
    std::vector<float> tmpl ((size_t) len);
    std::vector<double> corr;

    for (int k = 0; k < numClicks; ++k)
    {
        double templEnergy = 0.0;
        for (int j = 0; j < len; ++j)
        {
            tmpl[(size_t) j] = clickSample (k, j, len);
            templEnergy += (double) tmpl[(size_t) j] * tmpl[(size_t) j];
        }

        const int emitted = lead + k * sp;
        const int lastLag = std::min (maxLag, length - len - emitted - 1);
        if (lastLag < 2)
            continue;

        // normalised cross-correlation over every lag, with a running window energy
        corr.assign ((size_t) lastLag + 1, 0.0);
        double windowEnergy = 0.0;
        for (int j = 0; j < len; ++j)
            windowEnergy += (double) x[(size_t) (emitted + j)] * x[(size_t) (emitted + j)];

        int best = 0;
        for (int lag = 0; lag <= lastLag; ++lag)
        {
            const float* w = x.data() + emitted + lag;
            double dot = 0.0;
            for (int j = 0; j < len; ++j)
                dot += (double) tmpl[(size_t) j] * w[j];
            corr[(size_t) lag] = dot / std::sqrt (templEnergy * std::max (windowEnergy, templEnergy * 1.0e-6));
            if (std::abs (corr[(size_t) lag]) > std::abs (corr[(size_t) best]))
                best = lag;

            const double out = w[0], in = w[len];
            windowEnergy = std::max (0.0, windowEnergy - out * out + in * in);
        }

        const double peak = corr[(size_t) best];
        if (std::abs (peak) < 0.3 || best == 0 || best == lastLag)
            continue;   // not convincingly there

        // sub-sample position from a parabola through the peak
        const double sign = peak < 0.0 ? -1.0 : 1.0;
        const double a = sign * corr[(size_t) best - 1], b = sign * peak, c = sign * corr[(size_t) best + 1];
        const double denom = a - 2.0 * b + c;
        const double offset = std::abs (denom) > 1.0e-12 ? juce::jlimit (-0.5, 0.5, 0.5 * (a - c) / denom) : 0.0;

        lags.push_back ((double) best + offset);
        if (peak < 0.0)
            ++invertedVotes;
    }

    if (lags.empty())
    {
        r.problem = "PorterStudio heard sound on that input, but not its clicks. Make sure the input is fed by PorterStudio's output "
                    "(not just a live mic), and that nothing else is playing.";
        return r;
    }

    // keep the clicks that agree with the median
    auto sorted = lags;
    std::sort (sorted.begin(), sorted.end());
    const double median = sorted[sorted.size() / 2];
    const double tolerance = 0.0005 * sampleRate;   // 0.5 ms
    std::vector<double> agree;
    for (auto l : lags)
        if (std::abs (l - median) <= tolerance)
            agree.push_back (l);

    r.clicksFound = (int) agree.size();
    r.inverted = invertedVotes * 2 > (int) lags.size();
    const auto [lo, hi] = std::minmax_element (agree.begin(), agree.end());
    r.spreadMs = (*hi - *lo) / sampleRate * 1000.0;

    double sum = 0.0;
    for (auto l : agree)
        sum += l;
    r.roundTripSamples = sum / (double) agree.size();
    r.roundTripMs = r.roundTripSamples / sampleRate * 1000.0;

    if (r.clicksFound < 6)
    {
        r.problem = "Only " + juce::String (r.clicksFound) + " of " + juce::String (numClicks)
                  + " clicks were clear. Turn the input up a little, move the mic closer to the speaker, "
                    "or make the room quieter, then measure again.";
        return r;
    }

    r.ok = true;
    return r;
}
