# Baroque Consort

An AU MIDI effect for Logic Pro, made from Bryn's own Scripter script, Purcellian Consort v8.1
(`tools/scripter/purcellian_consort_v8.js`, copied unchanged; it is the specification). It has the script's six
harmonic modes: Purcell's **Cold Song** ("What Power Art Thou") for a string consort and singer, on MIDI channels 1 to
5 (the default), and five modes that **compose as they play** for bass, inner and upper voices, on channels 1 to 3.

The notes are G. A. Macfarren's voice-and-piano arrangement (Mutopia Project, public domain), shared into four string
parts plus the singer. In Logic the plugin is **Baroque Consort**, manufacturer particledots, in a MIDI FX slot.

Status: **0.3.0 (milestone 3) finished: tested in Logic on the Intel Mac on 2026-12-12, and it works.** This is the
last planned milestone. 0.2.0 (milestone 2) was tested on the Intel Mac and 0.1.0 (milestone 1) on both Macs the same
day.

## Cold Song

Press Play in Logic and it plays: 36 bars, then it repeats (or stops there: see **Ending**).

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

## The Playing row (0.2.0)

With all of these at their defaults the plugin plays exactly what 0.1.0 played.

- **Ending:** *Repeat* (default) or *Play Once*. After bar 36 the last notes finish and it goes quiet; Logic keeps
  running. Own BPM: Stop then Play starts again, and choosing Once during a repeat finishes that time through. Follow
  Logic: it plays one time through from Logic's start and is silent after that until the playhead is moved back.
- **From Bar** (1 to 36, default 1): where you first come into the piece. With Repeat, after bar 36 it goes to bar 1.
  Own BPM: Play starts at that bar, and a change made while playing waits for the next Play. Follow Logic: Logic's bar 1
  plays that bar (From Bar 9: the singer enters on beat 2 of Logic bar 1, and the piece ends at Logic bar 28), and a
  change applies from the next note.
- **Bow Length** (25 to 200 %, default 100 %): all five parts, singer included. A note must end before the same pitch
  can start again, so above about 140 % (singer 120 %) repeated notes have no gap between them; where the pitch changes,
  the old note rings over the new one.
- **Swell** (Off by default, CC 11 Expression, CC 1 Mod Wheel or CC 2 Breath) and **Depth** (0 to 100 %): for sounds
  that ignore how hard a note is played. It sends each chord's rise and fall in loudness, on each lit part's channel.
  A chord that lasts one eighth has no time to rise. The extra weight on beats 1 and 3 stays in the notes only. The top
  is 127; the bottom is 64 at 100 % Depth, 96 at 50 %, and at 0 % it stays at 127.
- **Swell tidies up after itself.** Stop, bypass, Swell off, another controller or an unlit part put CC 11 and CC 2 back
  to 127 and CC 1 back to 0. After Play Once this happens two beats after the end, so a fading sound does not jump in
  level. With Swell off from the start nothing is sent.

## The five composing modes (0.3.0)

Choose **Dorian**, **Harmonic Minor**, **Phrygian Shade**, **Major** or **Mixolydian** in the menu at the top left.

- **Parts.** Bass (channel 1), Alto lamp = the inner voice (channel 2), Top lamp = the upper voice (channel 3). Tenor,
  Singer and Variation do nothing here and are dimmed.
- **Tempo** works as above. The default BPM of 40 is slow: raise it, or use Follow Logic. In the 3/4 feels, Own BPM
  works in any project; with Follow Logic, set Logic to 3/4.
- **Key** shows the mode, for example "D Dorian, +2" (semitones from C).
- **Ground:** *Pool* (a ground bass from 4 or 8 patterns) or *Wander* (a free bass line). **Change** sets how many
  phrases a ground lasts when the form is off. **Form** A A′ B A shapes four phrases.
- **Time & rhythm:** 4/4, Sarabande or Chaconne; three styles; phrases of 2, 4 or 8 bars.
- **Lines:** Suspensions, Chromatic, Ornaments, Passing, Picardy third (always major in Major and Mixolydian) and
  Hemiola (3/4 with 4 or 8 bar phrases).
- **The same settings give the same music** every time you press Play.
- **Changing a control.** Mode, Key, Phrase Length, Style, Ground Source, Pool Size, Form, Time Feel and Seed start
  again at A from the next note. Everything else applies from the next phrase.
- **Lock** (Bass, Inner, Upper) holds the current phrase of that voice; **Mutation** lets it drift a step at a time.
  While any lock is on, the A A′ B A form and the changes of ground pause. A lock survives Stop; the held notes are not
  saved with the project. A locked voice moves with the Key. Changing Mode, Phrase Length, Time Feel or Ground Source,
  or playing Cold Song, lets the held notes go and the lock takes the new phrase. A few notes of a locked voice can
  still be adjusted so it does not clash with the others, as in the script.
- **Ending.** *Repeat* composes for ever. *Play Once* plays one round of four phrases and is quiet until Stop and Play.
- **From Bar** skips that far into the music (9 leaves out the first eight bars). It is read when Play starts.
- **Swell** makes each chord grow from soft to full (each bass note, when wandering), using Depth.
- **Bow Length** changes every note; short weakens the suspensions, long blurs them and the ornaments.
- **Logic's cycle** (Follow Logic): a cycle of exactly one phrase, lined up with the phrases, repeats it; a longer
  cycle composes new music on each lap. With Own BPM the cycle is ignored.
- **Moving the playhead** (Follow Logic) ends the sounding notes; landing in another phrase composes the next one.
  Play from the middle of a song starts at A.
- **Dimmed** controls do nothing at the moment. They can still be set, and the value counts when they come alive.
- The strip shows the bar of the phrase, its place in the form (A, A′, B, A) and the ground.

## Five sounds in Logic

1. Make a software instrument track with a bass sound and put Baroque Consort in its MIDI FX slot.
2. In the plugin leave only **Bass** lit.
3. Make four copies of the track with **New Track with Duplicate Settings**.
4. On each copy choose a sound and light only that track's part (Alto, Top, Tenor, Singer).
5. Keep Tempo, BPM, Key, Variation, Seed, Ending and From Bar the same on all five. Bow Length, Swell and Depth may
   differ from part to part.

Logic only sends the tracks' instruments what their own copy of the plugin makes, which is why each track has one.

In the five composing modes use three tracks (Bass, Alto, Top). Keep the mode and every composing control and Lock the
same on all copies, and change them while stopped: changed while playing, the copies can drift apart.

## Behaviour worth knowing

- One pass of Cold Song at 40 BPM lasts 3 min 36 s: make the project long enough.
- With Own BPM, after a count-in the piece starts at bar 1; nothing sounds before it.
- With Follow Logic, a jump of the playhead or a cycle ends the sounding notes and carries on from the new place. The
  Cold Song is in 4/4, so a project with other bar lengths will not line up with Logic's bar numbers.
- Changing a control: sounding notes finish, the change applies from the next note. No control sends a note by itself.
- Stop, bypass, All Notes Off and reset end every note the plugin has sent. Other MIDI passes through unchanged.
- The bar strip shows the bar of the piece being played. After Play Once it shows no bar.
- A 0.1.0 or 0.2.0 project that used automation to choose one of the five other modes now plays that mode (before, it
  played Cold Song). Otherwise old projects sound as they did.
- A note that starts again while the same note is still sounding on that channel ends the first one.

## Differences from the script (approved 2026-12-12)

Everything else is the same note for note: time, length, channel, pitch and velocity.

| | The script | The plugin | Tested by |
| --- | --- | --- | --- |
| a | Loses the first notes if Logic's first block starts a little late, also after a cycle | Plays them | `compare.js` "fix a" |
| b | Plays notes during a count-in, more after a Stop | Silent before bar 1 | `compare.js` "fix b" |
| c | Seed changes nothing while Variation is 0 | The same; the panel dims Seed and says "needs Variation" | `compare.js` "fix c" |
| d | Can skip a downbeat when a block ends a hair past a phrase start | Plays every note exactly once | `compare.js` "fix d" |

The five composing modes have four more. In `compare.js` the script is run with each fault mended by replacing that
piece of its text (the file itself is unchanged), and each fault is also shown in the script as written.

| | The script | The plugin | Tested by |
| --- | --- | --- | --- |
| e | A second Play can compose different music from the same settings | Every Play starts fresh | "fix e" |
| f | Composes during a count-in, which changes the music | Composes nothing before bar 1 | "fix f" |
| g | The Cold Song Variation knob restarts and changes these modes | Ignores it | "fix g" |
| h | A locked voice stays in the old key; from 4 bars to 8 a locked bass goes silent | Moves with the Key; lets go when the phrase's shape changes | "fix h" |

Left as in the script: a wandering bass can, rarely, sound a natural note against a raised one above it.

Two defaults differ: Key starts at the written key (the script: 50) and Harmonic Mode at Cold Song.

## Controls

The list is complete from 0.1.0, so later milestones add nothing in between: saved projects and automation stay good.
Controls 1 to 23 are the script's, with its names, ranges and menus. 24 to 29 are the plugin's own (Tempo, BPM, the
four part switches), 30 to 34 are the Playing row. The exact list is `check/golden/layout-0.1.0.txt`. Seed and Force New
Seed cannot be automated, as in the script.

## Milestones

1. **This one.** All of Cold Song, the whole window, all controls reserved.
2. The Playing row: Swell, play once or repeat, start at bar 1 to 36, bow length. **Finished.**
3. The five other harmonic modes, matching the script. **Finished.**

## Later

- Factory presets.

## Tested in Logic (0.3.0, 2026-12-12)

Bryn ran the test list on the Intel Mac (macOS 12.7.8, Logic Pro 10.7.8), using the build of commit `8391f7d`.
Everything worked:

1. A project saved with 0.2.0 sounds as before.
2. Dorian plays three voices, and the panel shows the bar, the place in the form and the ground.
3. Stop then Play gives the same music from the start.
4. Harmonic Minor, Phrygian Shade, Major and Mixolydian each start new music.
5. A locked bass with Mutation moves to the new key when Key is raised.
6. Sarabande plays in three.
7. Stop leaves no hanging notes; settings come back after save and reopen.

## Tested in Logic (0.2.0, 2026-12-12)

Bryn ran the test list on the Intel Mac (macOS 12.7.8, Logic Pro 10.7.8), using the build of commit `ef99ab5`.
Everything worked as described:

1. A project saved with 0.1.0 opens and sounds as before, with the Playing row lit.
2. Play Once from bar 33 plays to the end and goes quiet while Logic runs on.
3. Repeat from bar 9 starts at bar 9, the singer coming in on the second beat.
4. Bow Length 200 % and 25 % make the notes longer and shorter.
5. Swell on CC 11 makes held chords grow, and switching it off leaves the sound at its normal level.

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
  must match. The note table is generated from the script and checked against it. The Playing row, which the script
  does not have, is held against the script's notes changed only as each control says (started later, lengths
  multiplied, cut after bar 36, the controller following the script's own loudness); and at their defaults the engine
  must send exactly what 0.1.0 sent. The five composing modes are compared the same way over many seeds and settings,
  controls moved while playing, cycles, New Seed, From Bar, Play Once, Bow Length and Swell; and Cold Song must send
  exactly what 0.2.0 sent, notes and controllers.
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
- New in 0.3.0: the composer (`engine/src/Consort.cpp`, the script's composing code carried over function by
  function), played by the same clock.

The fonts (Space Grotesk, Marcellus) are under the SIL Open Font License (`plugin/Fonts/OFL-*.txt`).
