# FourTrack

A cassette-style multitrack recorder for macOS (JUCE / C++), inspired by the 4-track Portastudio workflow: 8 tracks, each mono or stereo, punch in and out, varispeed, shuttle, and bouncing (soon).

## Build
```
git submodule update --init
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
open build/FourTrack_artefacts/Release/FourTrack.app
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
| I / O | set loop in / out at the current position |
| L | loop on/off |
| S | sound-on-sound on/off |

## How it works
- The tape is 8 tracks, 15 min at 48 kHz, held in memory (lazily allocated, so untouched tape uses no RAM).
- Each track is mono or stereo. A stereo track records an input pair (1+2, 3+4, …), and its pan becomes balance. Format is locked once a track has audio; erase it to switch.
- A fractional playhead moves at the current speed, with Hermite interpolation. The motor has inertia, so starting and stopping wind up and down.
- Pitch runs ±12.5%, with clickable semitone markers at −2 (−10.91%), −1 (−5.61%), +1 (+5.95%) and +2 (+12.25%). Set a Tape key and the markers show the key each pitch lands on.
- Recording at varispeed resamples the input into tape time, so recording slow and playing at 0% sounds higher, like real tape.
- The overdub write head trails the playhead by the device's reported round-trip latency plus the trim slider.
- Loop: LOOP IN and LOOP OUT mark a section, and LOOP repeats it while playing, with a 5 ms crossfade at the jump. With S-O-S (sound-on-sound) on, recording adds to the tape instead of replacing it, so each pass stacks a layer. Armed tracks then hear tape plus input. KEEP sets how much of the old tape survives each pass (100% stacks layers, lower fades them out). The write head wraps at the same loop points, so layers stay in sync.
- Export Stems writes a 24-bit WAV for each recorded track (stereo tracks as stereo files), all the same length, optionally at the current pitch, for dragging into a DAW.

## Roadmap
4. Mixer EQ, aux, and bounce routing (any tracks → a target track)
5. Save and load tape (multichannel WAV + JSON)
6. Tape character (saturation, HF rolloff, hiss, wow and flutter)
7. Hardware-style UI
