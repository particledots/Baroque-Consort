# Baroque Consort

An AU MIDI effect for Logic Pro, made from Bryn's own Scripter script, Purcellian Consort v8.1
(`tools/scripter/purcellian_consort_v8.js`, copied unchanged; it is the specification). This first version plays
Purcell's **Cold Song** ("What Power Art Thou") for a string consort and singer, on MIDI channels 1 to 5. The script's
five other harmonic modes are a later milestone.

The notes are G. A. Macfarren's voice-and-piano arrangement (Mutopia Project, public domain), shared into four string
parts plus the singer. In Logic the plugin is **Baroque Consort**, manufacturer particledots, in a MIDI FX slot.

Status: **0.1.0 (milestone 1) finished: tested in Logic on both Macs on 2026-12-12, and it works.**

## What it does

Press Play in Logic and it plays: 36 bars, then it repeats.

| Channel | Part |
| --- | --- |
| 1 | Bass |
| 2 | Alto |
| 3 | Top |
| 4 | Tenor |
| 5 | Singer (comes in at bar 9) |

- **Tempo.** *Own BPM* (the default, 40): Logic's Play starts the piece from the beginning and Stop ends it. A Cycle
  region or a moved playhead does not restart it. *Follow Logic*: the piece is locked to Logic's bars.
- **Key.** Starts at the written key, shown as "C minor, as written" (the script's Root Pitch 48). Other keys show the
  change, for example "D minor, +2". Range -12 to +16, as in the script.
- **Parts.** A lamp each for Bass, Alto, Top, Tenor and Singer.
- **Variation** (0 to 100 %) changes bowing, swells and the thickness of chords. **Seed** picks which changes. Seed and
  New Seed do nothing while Variation is 0, so they are dimmed.
- **Zoom** 75 to 200 %, saved with the project.

## Five sounds in Logic

1. Make a software instrument track with a bass sound and put Baroque Consort in its MIDI FX slot.
2. In the plugin leave only **Bass** lit.
3. Make four copies of the track with **New Track with Duplicate Settings**.
4. On each copy choose a sound and light only that track's part (Alto, Top, Tenor, Singer).
5. Keep Tempo, BPM, Key, Variation and Seed the same on all five.

Logic only sends the tracks' instruments what their own copy of the plugin makes, which is why each track has one.

## Behaviour worth knowing

- One pass at 40 BPM lasts 3 min 36 s: make the project long enough.
- With Own BPM, after a count-in the piece starts at bar 1; nothing sounds before it.
- With Follow Logic, a jump of the playhead or a cycle ends the sounding notes and carries on from the new place. The
  piece is in 4/4, so a project with other bar lengths will not line up with Logic's bar numbers.
- Changing a control: sounding notes finish, the change applies from the next note. No control sends a note by itself.
- Stop, bypass, All Notes Off and reset end every note the plugin has sent. Other MIDI passes through unchanged.
- Choosing one of the five unbuilt modes (by automation) leaves Cold Song playing, and the panel says so.
- A note that starts again while the same note is still sounding on that channel ends the first one.

## Differences from the script (approved 2026-12-12)

Everything else is the same note for note: time, length, channel, pitch and velocity.

| | The script | The plugin | Tested by |
| --- | --- | --- | --- |
| a | Loses the first notes if Logic's first block starts a little late, also after a cycle | Plays them | `compare.js` "fix a" |
| b | Plays notes during a count-in, more after a Stop | Silent before bar 1 | `compare.js` "fix b" |
| c | Seed changes nothing while Variation is 0 | The same; the panel dims Seed and says "needs Variation" | `compare.js` "fix c" |
| d | Can skip a downbeat when a block ends a hair past a phrase start | Plays every note exactly once | `compare.js` "fix d" |

Two defaults differ: Key starts at the written key (the script: 50) and Harmonic Mode at Cold Song.

## Controls

The list is complete from 0.1.0, so later milestones add nothing in between: saved projects and automation stay good.
Controls 1 to 23 are the script's, with its names, ranges and menus. 24 to 29 are the plugin's own (Tempo, BPM, the
four part switches), 30 to 34 are milestone 2's. The exact list is `check/golden/layout-0.1.0.txt`. Seed and Force New
Seed cannot be automated, as in the script.

## Milestones

1. **This one.** All of Cold Song, the whole window, all controls reserved.
2. Expression swell (loudness rise and fall sent as a controller), play once or repeat, start at bar 1 to 36, bow
   length.
3. The five other harmonic modes, matching the script.

## Later

- Factory presets.

## Tested in Logic (0.1.0, 2026-12-12)

Bryn ran the test list on the M4 Mac mini (macOS Tahoe, Logic Pro 11.2.2) and the Intel Mac (macOS 12.7.8,
Logic Pro 10.7.8), using the build of commit `d270547`. Everything worked as described:

1. The installer installs it.
2. Play starts on the first note, the bar counter moves and the singer joins at bar 9.
3. Stop silences everything; with Own BPM a Cycle region does not restart the piece.
4. Follow Logic plays from bar 9 and repeats a cycle of bars 9 to 11 with no hanging notes.
5. Five tracks, one part lit on each, play five sounds.
6. Key and Variation changes apply from the next notes; Key, Variation and zoom come back after save and reopen.

## How it is checked (every push)

- **Engine test:** the player's transport rules and a stuck-note fuzz.
- **Script comparison** (`tools/scripter/test/compare.js`): the Scripter script, run in a small stand-in for Logic, and
  the plugin's engine get the same blocks of time and settings; every note's start, end, channel, pitch and velocity
  must match. The note table is generated from the script and checked against it.
- **Plugin check** (`check/`): control list and saved state against golden files, MIDI path, automation of every
  control, stuck-note fuzz, and the panel (title fits at every zoom, nothing overlaps, redrawing is cheap).
- **macOS:** universal build (Apple Silicon and Intel), ad-hoc signed, Apple's `auval` and Tracktion's `pluginval`.
  Any failure turns the build red.

## What came from where

- Reused from **Continuo**: repository layout, build workflow, the check program's approach, installer, stuck-note checks.
- Reused from **Anamnesis**: the look (`Style.h` colours, fonts and drawing helpers unchanged under a new namespace;
  knob and switch drawing).
- Following Logic's position is modelled on **Fractal Garden**.
- New: the Cold Song engine, the own-BPM clock, the 36-bar strip, the comparison with the script.

The fonts (Space Grotesk, Marcellus) are under the SIL Open Font License (`plugin/Fonts/OFL-*.txt`).
