#include "Metronome.h"
#include <cmath>
#include <cstring>

namespace
{
    // One string per voice, one character per step: 'x' plays.
    struct Pattern
    {
        const char* kick;
        const char* snare;
        const char* closedHat;
        const char* openHat;
    };

    const Pattern& patternFor (int groove)
    {
        static const Pattern empty      { "", "", "", "" };
        static const Pattern rockP      { "x.......x.x.....", "....x.......x...", "x.x.x.x.x.x.x.x.", "" };
        static const Pattern fourP      { "x...x...x...x...", "....x.......x...", "x...x...x...x...", "..x...x...x...x." };
        static const Pattern hipHopP    { "x......x..x.....", "....x.......x...", "x.x.x.x.x.x.x.x.", "" };
        static const Pattern shuffleP   { "x.....x.....",     "...x.....x..",     "x.xx.xx.xx.x",     "" };
        static const Pattern halfTimeP  { "x.....x.........", "........x.......", "x.x.x.x.x.x.x.x.", "" };

        switch (groove)
        {
            case Metronome::rock:           return rockP;
            case Metronome::fourOnTheFloor: return fourP;
            case Metronome::hipHop:         return hipHopP;
            case Metronome::shuffle:        return shuffleP;
            case Metronome::halfTime:       return halfTimeP;
            default:                        return empty;
        }
    }

    bool on (const char* row, int step) { return step < (int) std::strlen (row) && row[step] == 'x'; }

    constexpr double twoPi = juce::MathConstants<double>::twoPi;
}

juce::String Metronome::grooveName (int g)
{
    switch (g)
    {
        case click44:        return "Click 4/4";
        case click34:        return "Click 3/4";
        case rock:           return "Rock";
        case fourOnTheFloor: return "Four on the floor";
        case hipHop:         return "Hip-hop";
        case shuffle:        return "Shuffle";
        case halfTime:       return "Half-time";
        default:             return {};
    }
}

double Metronome::stepLength (double beatsPerMinute, int g, double tapeRate)
{
    return tapeRate * 60.0 / juce::jlimit (minBpm, maxBpm, beatsPerMinute) / stepsPerBeat (g);
}

int Metronome::voicesAt (int g, int step)
{
    const int beatLen = stepsPerBeat (g);
    if (g == click44 || g == click34)
        return step == 0 ? (1 << accentClick) : (step % beatLen == 0 ? (1 << click) : 0);

    const auto& p = patternFor (g);
    int v = 0;
    if (on (p.kick, step))      v |= 1 << kick;
    if (on (p.snare, step))     v |= 1 << snare;
    if (on (p.closedHat, step)) v |= 1 << closedHat;
    if (on (p.openHat, step))   v |= 1 << openHat;
    return v;
}

void Metronome::prepare (double deviceRate)
{
    rate = deviceRate > 0.0 ? deviceRate : 48000.0;
    lastStep = INT64_MIN;
    for (auto& v : voices)
        v.active = false;
}

void Metronome::trigger (int mask)
{
    for (int v = 0; v < numVoices; ++v)
        if ((mask & (1 << v)) != 0)
            voices[v] = { true, 0.0, 0.0 };
    if ((mask & (1 << closedHat)) != 0)
        voices[openHat].active = false;   // a closed hat chokes the open one
}

float Metronome::noise() noexcept
{
    seed = seed * 1664525u + 1013904223u;
    return (float) (seed >> 8) / (float) (1u << 23) - 1.0f;
}

float Metronome::next (double tapePos, double tapeRate, bool rolling)
{
    const int g = juce::jlimit (0, numGrooves - 1, groove.load());

    if (! enabled.load() || ! rolling)
    {
        lastStep = INT64_MIN;
    }
    else
    {
        const double len = stepLength (bpm.load(), g, tapeRate);
        const auto step = (int64_t) std::floor (tapePos / len);

        if (step != lastStep)
        {
            // Moving on by a step or two is the tape playing through a step: play it. Anything
            // else is a jump (play from stopped, a loop wrap, a new tempo): play the step only if
            // the tape landed right on it, so a loop that starts on a beat starts with that beat.
            const bool playedThrough = lastStep != INT64_MIN && g == lastGroove && step > lastStep && step - lastStep <= 2;
            const bool landedOnIt = tapePos - (double) step * len < 0.03 * tapeRate;
            if (playedThrough || landedOnIt)
            {
                const int barLen = stepsPerBar (g);
                trigger (voicesAt (g, (int) (((step % barLen) + barLen) % barLen)));
            }
            lastStep = step;
            lastGroove = g;
        }
    }

    // ---- voices ----
    const double dt = 1.0 / rate;
    float out = 0.0f;
    for (int v = 0; v < numVoices; ++v)
    {
        auto& s = voices[v];
        if (! s.active)
            continue;

        const double t = s.t;
        float x = 0.0f;
        switch (v)
        {
            case kick:
            {
                // a sine that drops from ~140 Hz to 50 Hz, with a short click on the front
                const double f = 50.0 + 90.0 * std::exp (-t / 0.03);
                s.phase += twoPi * f * dt;
                x = (float) (0.9 * std::exp (-t / 0.22) * std::sin (s.phase)
                             + 0.25 * std::exp (-t / 0.002) * noise());
                if (t > 1.2) s.active = false;
                break;
            }
            case snare:
            {
                // brightened noise plus a 185 Hz body
                s.phase += twoPi * 185.0 * dt;
                const float n = noise();
                const float bright = n - 0.6f * snarePrev;
                snarePrev = n;
                x = (float) (0.45 * std::exp (-t / 0.07) * bright + 0.35 * std::exp (-t / 0.04) * std::sin (s.phase));
                if (t > 0.6) s.active = false;
                break;
            }
            case closedHat:
            case openHat:
            {
                // high-passed noise: short when closed, ringing when open
                const float n = noise();
                const float hp = n - hatPrev;
                hatPrev = n;
                const double decay = v == closedHat ? 0.018 : 0.14;
                x = (float) ((v == closedHat ? 0.22 : 0.18) * std::exp (-t / decay) * hp);
                if (t > decay * 8.0) s.active = false;
                break;
            }
            case accentClick:
            case click:
            {
                // a short woodblock-ish ping, higher on the downbeat
                const double f = v == accentClick ? 1760.0 : 1320.0;
                s.phase += twoPi * f * dt;
                const double attack = std::min (1.0, t / 0.0005);
                x = (float) ((v == accentClick ? 0.8 : 0.55) * attack * std::exp (-t / 0.012) * std::sin (s.phase));
                if (t > 0.1) s.active = false;
                break;
            }
            default:
                break;
        }
        out += x;
        s.t += dt;
    }

    return out * level.load();
}
