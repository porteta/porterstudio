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
| I / O | set loop in / out at the current position (snapped to a hit while playing, or to a bar line, per SNAP; add Option to skip) |
| L | loop on/off |
| S | sound-on-sound on/off |
| C | click on/off |
| T | tap tempo |
| V | reverse (flip the tape) |
| E | open the tape editor |
| Cmd+S | save the tape now |
| Cmd+[ / Cmd+] | previous / next panel look |
| Cmd+1 to 9 | pick one of the first nine looks, in the Settings menu's order |
| Cmd+/ | show all keyboard shortcuts (or click the command-key button at the foot of the rack) |

## How it works
- The tape is 8 tracks, 15 min at 48 kHz, held in memory (lazily allocated, so untouched tape uses no RAM).
- Each track is mono or stereo. A stereo track records an input pair (1+2, 3+4, …), and its pan becomes balance. Format is locked once a track has audio; erase it to switch.
- A fractional playhead moves at the current speed, with Hermite interpolation. The motor has inertia, so starting and stopping wind up and down.
- Pitch runs a full octave either way (tape speed from half to double, −50% to +100%). The slider is in semitones, with a tick at every semitone and labels at 0, ±2, ±5, ±7 and ±1 octave. Click near a tick to jump to it exactly. Fast speeds read the tape without anti-aliasing, so near +1 octave bright material can pick up some grit.
- Recording at varispeed resamples the input into tape time, so recording slow and playing at 0% sounds higher, like real tape.
- Overdub latency: input is written where the tape was one round trip ago (the device's reported latency plus the trim), so overdubs line up with what you heard, including when recording starts from a stop. The latency readout and trim are at the top of Settings.
- Calibrate... (next to the trim in Settings; also at the top of the main window while the current interface has never been calibrated) measures the real round trip through a loopback cable or a mic in front of a speaker and sets the trim. The dialog walks through hookup, input choice and level, then plays 8 noise clicks and finds them by cross-correlation. The trim is saved per interface, sample rate and buffer size. A setup that hasn't been measured borrows a measurement from the same interface and says so.
- Input corrections, in Settings under the interface settings, correct an interface input for gear between the source and the interface, such as a digital pedal inserted on a submixer that adds a few milliseconds and inverts the signal. Each enabled input has a delay (in ms) and a Flip switch. Any track recording from a corrected input, mono or as part of a stereo pair, is moved earlier by its delay, on top of the latency trim, and flipped if set, so a live take through two paths still lines up. Corrections apply to new recordings only and are saved per interface. Channel input menus show them in brackets, e.g. "In 7: ... [+6.94 ms, flipped]".
- Panel (at the top of Settings) switches the look between twelve machines, grouped in the menu as cassette 4-tracks, mixers and consoles, and other gear. Original (silver, 1979): brushed aluminium with a walnut cheek, black knobs, silver faders, a white-on-black counter and warm needle VUs. Graphite (late-80s 4-track): dark grey, red and blue caps, grey faders with a blue line and a blue-green fluorescent display. Ember (early-80s compact): satin black with orange print and legends, square black keys, white fader caps and a red LED counter. Desk (70s British console): blue-grey enamel, red, blue, yellow and grey caps, square keys, amber lamps and amber-lit VUs. Studio (80s large console): light warm grey, caps coloured by function, white fader caps and a green LED display. Reel (70s silver tape deck): cool brushed silver, silver knobs, piano keys and blue-lit VUs and display. Parlour (80s cream studio gear): off-white enamel, brown print, orange accents and teak trim. Gunmetal (90s digital multitrack): dark gunmetal, soft grey rubber keys and an amber LCD with dark digits. Slate (teal 4-track): teal-blue plastic, pink, periwinkle, purple and teal knob caps, white fader caps with a red line, an orange fluorescent display and bar meters. Stone (grey 4-track): warm grey textured plastic with black print, all-grey knobs, dark grey fader caps and a blue-green fluorescent display. Charcoal (black 6-channel): a brushed black panel, red, orange, blue and cream caps on black skirts, black fader caps and keys, a red LED counter and warm-lit needle VU meters. Walnut (brown 8-track): a dark chocolate panel with a rosewood cheek, cream keys and fader caps, a red master, a green display and cool white needle VU meters. The needle meters are RMS with VU ballistics, 0 VU = -18 dBFS, and a peak light at -3 dBFS. The choice is remembered.
- Input monitoring: armed tracks don't send their input to the output by default, because your interface's direct monitoring already plays it. Their meters still show input level. Turn on "Monitor inputs through PorterStudio" (at the top of Settings) if your interface has no direct monitoring.
- MASTER strip: master fader and a stereo output meter with a clip light (click the light to reset it).
- TAPE timeline (TRANSPORT panel): the whole tape, with a thin lane per track (1 at the top), green where that track has audio, the loop (red) and the playhead. Click or drag to move the tape there (ignored while recording). The scale is always the full 15-minute tape.
- Loop bar (LOOP panel): shows the waveform of all tracks mixed, around the loop, with cream ticks on the hits (drum hits, picked or strummed notes). Drag the amber IN/OUT handles to resize the loop, drag inside it to move it, or drag elsewhere to draw a new loop (this turns LOOP on). Click to move the tape. Hold Shift for fine moves. Changes apply live; if the playhead ends up outside the loop, it jumps to the loop start.
- Each strip has GAIN, EQ, COMP and PAN knobs and a LO CUT button, in signal order GAIN → LO CUT → EQ → COMP → PAN. Hover a knob for its exact value. They act on tape playback only, so recordings stay as recorded and live input monitoring isn't processed. Knob changes glide, neutral settings are bypassed, double-click resets a knob, and settings are saved with the tape.
  - GAIN raises or lowers the track by up to 20 dB.
  - LO CUT is a 12 dB/octave high-pass at 80 Hz for rumble and boom. It fades in and out over 30 ms so it doesn't click.
  - EQ is a one-knob tilt with gentle 6 dB/octave slopes: right is brighter, left is darker, up to 6 dB at each end, and the pivot itself never changes. Right-click it to move the pivot: low (300 Hz), mid (700 Hz) or high (1.5 kHz).
  - COMP evens out the level with one knob. Each track's typical loudness is measured from the tape in the background, and the compressor works relative to it, so the same setting does the same job on a quiet track or a loud one, and GAIN doesn't change how hard it works. The same measurement sets the makeup gain for every knob position, so the track stays about as loud as with COMP off (within a fraction of a dB): turning it changes the dynamics, not the volume, and you can judge it by ear. Further right lowers the threshold, raises the ratio (up to 4:1, wide soft knee) and tightens the attack (25 ms to 8 ms). It reacts to the average level rather than peaks, and releases in two stages like an optical leveller: quickly after a short burst, slowly once it has been holding a passage down. The column of amber lights beside the knob shows how much it's turning down (lit at 1, 2, 4, 6 and 10 dB), and hovering shows the figure.
- Click (top right): a metronome or a basic drum groove (Click 4/4, Click 3/4, Rock, Four on the floor, Hip-hop, Shuffle, Half-time) to record to. It's locked to the tape, like a click track recorded on it: bar 1 starts at the head of the tape (00:00 absolute), and the beats fall at the same tape positions on every pass, through loop wraps, and they follow PITCH. Because it plays at the tape position being heard, overdubs played to it line up exactly as they do with the tape. It plays only while the tape rolls forward, goes to the outputs only (never recorded or exported), and its settings (on/off, BPM, groove, level) are saved with the tape. Set the tempo by dragging or scrolling the BPM display (Shift for tenths), double-clicking it to type, or tapping TAP. The drums are synthesized, so there are no samples.
- SNAP (top right of the LOOP window; click it to step through HITS, BARS and OFF): where loop marks land, from the keys or by dragging in the LOOP window or on the TAPE bar. HITS is the default. BARS puts them on the click's bar lines, from its tempo and time signature, even with the click off. HITS: dragged handles snap to a hit within 8 pixels, and a LOOP IN / OUT press (button or I / O) while playing moves back to the hit you most likely meant (within 200 ms before the press). Hold Option to place a point freely; Shift (fine moves) never snaps. Snap points sit 4 ms ahead of each attack, so the loop's 5 ms fade-in finishes before the hit and doesn't soften it. Hits are found in the background whenever the tape's audio changes (not during a take). The detector uses the rise in level for detection and linear prediction for placement. Drums land within a fraction of a millisecond; very soft, low attacks (a slow, bassy pluck) can land up to a millisecond into the note.
- Edit Tape... (in the loaded tape's menu in TAPES), or E, opens the tape editor, in the spirit of the OP-1's tape editing. It's its own window and stays open beside the main one.
  - Each track is a lane of pieces of tape: one per recording pass (joined with any piece it overlaps or touches). Tapes from before pieces, or WAVs dropped into a tape folder, get theirs found from silence, measured against each track's own noise floor. Pieces are saved with the tape.
  - The tape head stays in the middle and the tape moves under it. Drag the ruler or scroll to move it, click a spot to bring it to the head, Cmd-scroll (or - / +) to zoom. Option-Left / Right jump to piece starts, Left / Right to bar lines, and space plays and stops.
  - Click a lane (or press 1-8) to select its track. The piece under the head on it is blue.
  - Select pieces by dragging a box on empty tape (it can span lanes; Shift adds to the selection), by clicking a piece, or with Cmd-A for all; Shift-click adds or removes one. Selected pieces are outlined in blue. Esc clears the selection, and a click on empty tape does too.
  - Drag a selected piece and the whole selection moves together, keeping its spacing and tracks; Cmd-drag puts copies there and leaves the originals. Either way the pieces replace what they land on: pieces underneath are trimmed (or split, if one lands in their middle), and where they meet other audio the edges get a 5 ms crossfade. Pieces that touched stay butted together exactly, and over blank tape they move exactly. With SNAP on bars the first piece lands on a bar line (Option for anywhere). A move, copy or delete of several pieces is one undo step.
  - Drag the ruler or scroll to move the tape; a click on the tape brings that spot to the head.
  - SPLIT (S) cuts the piece under the head in two there. JOIN (J) joins it to its nearest neighbour on either side. DELETE (Delete) blanks the selected pieces, or with none selected the piece under the head, with a 5 ms fade either side.
  - ALL TRACKS (or hold Shift) makes SPLIT, DELETE and the piece jumps act on all eight tracks, over the same stretch.
  - UNDO (Cmd-Z) steps back through edits until something else (recording, erasing, loading, flipping) changes the tape. Edits need the tape stopped.
- Reverse: Flip Over in the loaded tape's menu in TAPES (right-click or Cmd-click it), or V, turns the tape over like a cassette, so every track plays backwards. A flipped tape's label shows upside down. Record a part, flip, record over it, flip back, and the new part plays backwards over the rest (a backwards guitar solo, say). The flip mirrors the recorded part of the tape, so the tracks stay in step. The playhead, loop points, counter zero and click grid are mirrored too, so a loop still covers the same section and the click stays on the beat. Flipping twice gives back exactly what was there. A recording that runs past the end of the original material moves everything along together when flipped back. Flipping while the tape moves stops it and flips once it has stopped. The flipped state is saved with the tape.
- Loop: LOOP IN and LOOP OUT mark a section, and LOOP repeats it while playing, with a 5 ms crossfade at the jump. With S-O-S (sound-on-sound) on, recording adds to the tape instead of replacing it, so each pass stacks a layer. Armed tracks then hear tape plus input. KEEP sets how much of the old tape survives each pass (100% stacks layers, lower fades them out). The write head wraps at the same loop points, so layers stay in sync.
- M mutes a track. S solos it: while any track is soloed, only the soloed tracks play from tape, and solo beats mute. Armed tracks still let you hear their live input (with software monitoring on), so you can solo a guide track and play along. Mute and solo are saved with the tape.
- Export Stems... (foot of the rack) asks what to export, then where: it writes a 24-bit WAV for each recorded track, all the same length, optionally at the current pitch, for dragging into a DAW. The Stems menu in that dialog sets where each stem is taken from. **Post-fader** (the default) is the track as it sounds in the mix: through its GAIN, LO CUT, EQ and COMP, at its fader level and pan, always stereo, so the stems add up to the mix (before MASTER). **Pre-fader** goes through GAIN, LO CUT, EQ and COMP but skips the fader and pan, for setting levels in the DAW. **Raw** is the track exactly as recorded, for redoing the processing in the DAW. Pre-fader and Raw keep mono tracks as mono files. Mute and solo are ignored, so every recorded track exports.

## Tapes
The rack on the left is your tape library, one tape per song idea. Click a tape to swap it in; the current tape is saved first. Track names (double-click the name under a track number) are saved with the tape and used in exported stem file names. Double-click to rename, right-click (or Cmd-click) to duplicate or move to the Trash.

To start new tapes from your usual setup, right-click a tape set up the way you like and choose **Use as Default for New Tapes**. New tapes then get its track names, mono/stereo, inputs and mixer (fader, pan, GAIN, EQ, COMP, LO CUT, mute, solo), the click settings, and S-O-S and KEEP, but not its audio, pitch, loop points, counter zero, position or reverse. **Reset New Tape Default** goes back to the built-in defaults. The default is kept in `New Tape Default.json` in the Tapes folder. The master level and SNAP are app-wide already.

Tapes live in `~/Music/PorterStudio/Tapes/`. Each one is a folder with `tape.json` (name, track names, mixer, pitch, loop, counter) and one 32-bit float WAV per recorded track. The tape autosaves every couple of seconds while stopped, on swap and on quit. Set `PORTERSTUDIO_LIBRARY=/some/folder` to use a different library.

## Roadmap
4. Mixer EQ, aux, and bounce routing (any tracks → a target track)
6. Tape character (saturation, HF rolloff, hiss, wow and flutter)
7. Hardware-style UI
