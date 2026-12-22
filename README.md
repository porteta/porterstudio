# PorterStudio

A cassette-style multitrack recorder for macOS (JUCE / C++), inspired by the 4-track Portastudio workflow: 8 tracks, each mono or stereo, punch in and out, varispeed, shuttle, and bouncing (soon).

## Build
```
git submodule update --init
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
open build/PorterStudio_artefacts/Release/PorterStudio.app
```
Engine tests: `cmake --build build --target EngineTests && ./build/EngineTests_artefacts/Release/EngineTests`

## Keys
| Key | Action |
|---|---|
| Space | play / stop |
| R | record (punch in/out; from stop = REC+PLAY) |
| 1–8 | arm track |
| [ / ] | rewind / fast-forward |
| Z or Home | return to zero |
| I / O | set loop in / out at the current position (snaps to a hit while playing; add Option to skip) |
| L | loop on/off |
| S | sound-on-sound on/off |
| C | click on/off |
| T | tap tempo |
| Cmd+S | save the tape now |

## How it works
- The tape is 8 tracks, 15 min at 48 kHz, held in memory (lazily allocated, so untouched tape uses no RAM).
- Each track is mono or stereo. A stereo track records an input pair (1+2, 3+4, …), and its pan becomes balance. Format is locked once a track has audio; erase it to switch.
- A fractional playhead moves at the current speed, with Hermite interpolation. The motor has inertia, so starting and stopping wind up and down.
- Pitch runs a full octave either way (tape speed from half to double, −50% to +100%). The slider is in semitones, with a tick at every semitone and labels at 0, ±2, ±5, ±7 and ±1 octave. Click near a tick to jump to it exactly. Fast speeds read the tape without anti-aliasing, so near +1 octave bright material can pick up some grit.
- Recording at varispeed resamples the input into tape time, so recording slow and playing at 0% sounds higher, like real tape.
- Overdub latency: input is written where the tape was one round trip ago (the device's reported latency plus the trim), so overdubs line up with what you heard, including when recording starts from a stop.
- Calibrate... (next to the trim) measures the real round trip through a loopback cable or a mic in front of a speaker and sets the trim. The dialog walks through hookup, input choice and level, then plays 8 noise clicks and finds them by cross-correlation. The trim is saved per interface, sample rate and buffer size. A setup that hasn't been measured borrows a measurement from the same interface and says so.
- Input monitoring: armed tracks don't send their input to the output by default, because your interface's direct monitoring already plays it. Their meters still show input level. Turn on "Monitor inputs through PorterStudio" (bottom of the rack) if your interface has no direct monitoring.
- MASTER strip: master fader and a stereo output meter with a clip light (click the light to reset it).
- TAPE timeline (TRANSPORT panel): the whole tape, with recorded sections in green (brighter where more tracks have audio), the loop (red) and the playhead. Click or drag to move the tape there (ignored while recording). The scale is always the full 15-minute tape.
- Loop bar (LOOP panel): shows the waveform of all tracks mixed, around the loop, with cream ticks on the hits (drum hits, picked or strummed notes). Drag the amber IN/OUT handles to resize the loop, drag inside it to move it, or drag elsewhere to draw a new loop (this turns LOOP on). Click to move the tape. Hold Shift for fine moves. Changes apply live; if the playhead ends up outside the loop, it jumps to the loop start.
- Channel EQ and COMP (knobs on each strip): HI shelf at 10 kHz (±10 dB), LO shelf at 100 Hz (±10 dB), MID peak (±12 dB) swept by FREQ from 250 Hz to 5 kHz, then a one-knob compressor. Turning COMP up lowers the threshold (to -30 dB), raises the ratio (to 6:1) and adds gain makeup automatically; its light shows it working. They act on tape playback only, so recordings stay as recorded and live input monitoring isn't processed. Knob changes glide over about 30 ms, so they don't click. Neutral settings are bypassed. Double-click a knob to reset it. Settings are saved with the tape.
- Click (top right): a metronome or a basic drum groove (Click 4/4, Click 3/4, Rock, Four on the floor, Hip-hop, Shuffle, Half-time) to record to. It's locked to the tape, like a click track recorded on it: bar 1 starts at the head of the tape (00:00 absolute), and the beats fall at the same tape positions on every pass, through loop wraps, and they follow PITCH. Because it plays at the tape position being heard, overdubs played to it line up exactly as they do with the tape. It plays only while the tape rolls forward, goes to the outputs only (never recorded or exported), and its settings (on/off, BPM, groove, level) are saved with the tape. Set the tempo by dragging or scrolling the BPM display (Shift for tenths), double-clicking it to type, or tapping TAP. The drums are synthesized, so there are no samples.
- SNAP TO HITS (LOOP panel, on by default): dragged handles snap to a hit within 8 pixels, and a LOOP IN / OUT press (button or I / O) while playing moves back to the hit you most likely meant (within 200 ms before the press). Hold Option to place a point freely; Shift (fine moves) never snaps. Snap points sit 4 ms ahead of each attack, so the loop's 5 ms fade-in finishes before the hit and doesn't soften it. Hits are found in the background whenever the tape's audio changes (not during a take). The detector uses the rise in level for detection and linear prediction for placement. Drums land within a fraction of a millisecond; very soft, low attacks (a slow, bassy pluck) can land up to a millisecond into the note.
- Loop: LOOP IN and LOOP OUT mark a section, and LOOP repeats it while playing, with a 5 ms crossfade at the jump. With S-O-S (sound-on-sound) on, recording adds to the tape instead of replacing it, so each pass stacks a layer. Armed tracks then hear tape plus input. KEEP sets how much of the old tape survives each pass (100% stacks layers, lower fades them out). The write head wraps at the same loop points, so layers stay in sync.
- Export Stems writes a 24-bit stereo WAV for each recorded track, all the same length, optionally at the current pitch, for dragging into a DAW. Each stem is the track as it sounds in the mix: through its EQ and COMP, at its fader level and pan, so the stems add up to the mix (before MASTER). Mute is ignored, so muted tracks still export.

## Tapes
The rack on the left is your tape library, one tape per song idea. Click a tape to swap it in; the current tape is saved first. Track names (double-click the name under a track number) are saved with the tape and used in exported stem file names. Double-click to rename, right-click to duplicate or move to the Trash.

Tapes live in `~/Music/PorterStudio/Tapes/`. Each one is a folder with `tape.json` (name, track names, mixer, pitch, loop, counter) and one 32-bit float WAV per recorded track. The tape autosaves every couple of seconds while stopped, on swap and on quit. Set `PORTERSTUDIO_LIBRARY=/some/folder` to use a different library.

## Roadmap
4. Mixer EQ, aux, and bounce routing (any tracks → a target track)
6. Tape character (saturation, HF rolloff, hiss, wow and flutter)
7. Hardware-style UI
