/*
  PURCELLIAN CONSORT & GROUND ENGINE v8.1 (Logic Pro Scripter)
  v2 fixes: phrases start on the bar line with their first note, ornaments no
  longer cut notes short, finished notes are forgotten, mutation stays in key
  v3 music: true tied suspensions, voices that listen to each other, a steadier
  ground, and a cadence in the last bar of every phrase
  v4: no two voices sound the natural and raised form of a note together
  v5: a pool of eight grounds (chord sequences) that swap at random
  v6: A A' B A form, with the opening tune carried into the B section
  v7: triple time (sarabande, chaconne, hemiola), Major and Mixolydian.
  v7.6: prepared suspensions, controlled weak-beat passing notes, melodic arch and leap recovery.
  v8.1: Cold Song plays all 36 bars of an arrangement of Purcell, with a singer on channel 5.
  For the 3/4 feels, set the Logic project to 3/4 as well.
*/

var NeedsTimingInfo = true;
var MIDI_OUT_CH_BASS = 1;
var MIDI_OUT_CH_INNER = 2;
var MIDI_OUT_CH_UPPER = 3;
var MIDI_OUT_CH_TENOR = 4;
var MIDI_OUT_CH_SINGER = 5;

var PluginParameters = [
  { name: "Root Pitch", type: "lin", minValue: 36, maxValue: 64, numberOfSteps: 28, defaultValue: 50 },
  { name: "Seed", type: "lin", minValue: 1000, maxValue: 9999, numberOfSteps: 8999, defaultValue: 2468, disableAutomation: true },
  { name: "Harmonic Mode", type: "menu", valueStrings: ["Dorian (minor mode)", "Harmonic Minor", "Phrygian Shade", "Major", "Mixolydian", "Cold Song (Chromatic Minor)"], defaultValue: 1 },
  { name: "Phrase Length", type: "menu", valueStrings: ["2 Bars", "4 Bars", "8 Bars"], defaultValue: 1 },
  { name: "Rhythmic Style", type: "menu", valueStrings: ["Dotted Baroque", "Consort Flowing", "Lament Passacaglia"], defaultValue: 0 },
  { name: "Suspensions", type: "lin", minValue: 0, maxValue: 100, numberOfSteps: 100, defaultValue: 65 },
  { name: "Cross-Relation / Chromatic", type: "lin", minValue: 0, maxValue: 100, numberOfSteps: 100, defaultValue: 35 },
  { name: "Ornaments", type: "lin", minValue: 0, maxValue: 100, numberOfSteps: 100, defaultValue: 40 },
  { name: "Lock Ground Bass", type: "menu", valueStrings: ["Unlocked", "Locked"], defaultValue: 0 },
  { name: "Lock Inner Voice", type: "menu", valueStrings: ["Unlocked", "Locked"], defaultValue: 0 },
  { name: "Lock Upper Voice", type: "menu", valueStrings: ["Unlocked", "Locked"], defaultValue: 0 },
  { name: "Mutation % (Locked)", type: "lin", minValue: 0, maxValue: 50, numberOfSteps: 50, defaultValue: 0 },
  { name: "Force New Seed", type: "menu", valueStrings: ["Normal", "Reseed Next Process Block"], defaultValue: 0, disableAutomation: true },
  { name: "Picardy Third %", type: "lin", minValue: 0, maxValue: 100, numberOfSteps: 100, defaultValue: 50 },
  { name: "Ground Source", type: "menu", valueStrings: ["Chord Pool", "Wandering"], defaultValue: 0 },
  { name: "Pool Size", type: "menu", valueStrings: ["4 Grounds", "8 Grounds"], defaultValue: 1 },
  { name: "Change Ground Every", type: "menu", valueStrings: ["Phrase", "2 Phrases", "4 Phrases"], defaultValue: 1 },
  { name: "Form", type: "menu", valueStrings: ["Off", "A A' B A"], defaultValue: 1 },
  { name: "Time Feel", type: "menu", valueStrings: ["Common Time (4/4)", "Sarabande (3/4)", "Chaconne (3/4)"], defaultValue: 0 },
  { name: "Hemiola % (3/4 only)", type: "lin", minValue: 0, maxValue: 100, numberOfSteps: 100, defaultValue: 50 },
  { name: "Passing Notes", type: "lin", minValue: 0, maxValue: 100, numberOfSteps: 100, defaultValue: 30 },
  { name: "Cold Song Variation", type: "lin", minValue: 0, maxValue: 100, numberOfSteps: 100, defaultValue: 0 },
  { name: "Singer (Ch 5)", type: "menu", valueStrings: ["On", "Off"], defaultValue: 0 }
];

var CADENCE_BEATS = 4;
var ENGINE_SEED_DEFAULT = 2468, engineRandomState = ENGINE_SEED_DEFAULT;
function seedEngine(seed) { var value = Math.floor(Number(seed)); if (!isFinite(value)) value = ENGINE_SEED_DEFAULT; value = value % 2147483647; if (value <= 0) value += 2147483646; engineRandomState = value; }
function random() { engineRandomState = (engineRandomState * 48271) % 2147483647; return (engineRandomState - 1) / 2147483646; }
function deriveNextSeed(seed) { var value = Math.floor(Number(seed)); if (!isFinite(value) || value < 1000 || value > 9999) value = ENGINE_SEED_DEFAULT; var next = 1000 + ((value * 48271) % 9000); if (next === value) next = value === 9999 ? 1000 : value + 1; return next; }
var plan = { feel: 0, slots: [0, 2], hemiola: null };

function makePlan(totalBeats, feel, hemiolaPct) {
      var bar = feel === 0 ? 4 : 3;
      var body = totalBeats - bar;
      var p = { feel: feel, slots: [], hemiola: null };
      var t = 0;
      if (feel === 0) {
        var len = body >= 24 ? 4 : 2;
        for (t = 0; t < body; t += len) p.slots.push(t);
        return p;
      }
      if (body >= 9 && random() * 100 < hemiolaPct) p.hemiola = body - 6;
      while (t < body) {
        if (t === p.hemiola) {
          p.slots.push(t, t + 2, t + 4);
          t += 6;
        } else {
          p.slots.push(t);
          if (body < 15) p.slots.push(t + 1);
          t += 3;
        }
      }
      return p;
    }

function slotEnd(beat, bodyEnd) {
      for (var i = 0; i < plan.slots.length; i++) {
        if (plan.slots[i] > beat + 0.001) return plan.slots[i];
      }
      return bodyEnd;
    }

function evalFragmentStrong(startBeat, originalIsStrong) {
      if (plan.feel === 0) {
        var beatInBar = ((startBeat % 4) + 4) % 4;
        return Math.abs(beatInBar) < 0.001 || Math.abs(beatInBar - 2.0) < 0.001;
      }
      if (plan.hemiola !== null && startBeat >= plan.hemiola && startBeat < plan.hemiola + 6) {
        return Math.abs(((startBeat - plan.hemiola) % 2)) < 0.001;
      }
      var beatInTripleBar = ((startBeat % 3) + 3) % 3;
      if (Math.abs(beatInTripleBar) < 0.001 || Math.abs(beatInTripleBar - 1.0) < 0.001) {
        return true;
      }
      return !!originalIsStrong && Math.abs(beatInTripleBar - 2.0) > 0.001;
    }

function tripleGrid(totalBeats) {
      var patterns = plan.feel === 1
        ? [[1, 2], [1, 2], [1, 1.5, 0.5], [1, 1, 1]]
        : [[1, 1.5, 0.5], [1, 1.5, 0.5], [1.5, 0.5, 1], [1, 1, 0.5, 0.5]];
      var events = [];
      var start = 0;
      while (start < totalBeats - 0.001) {
        var hemiola = start === plan.hemiola;
        var cell = hemiola ? (random() < 0.7 ? [2, 2, 2] : [2, 1, 1, 2])
                           : patterns[Math.floor(random() * patterns.length)];
        var at = 0;
        for (var i = 0; i < cell.length; i++) {
          if (start + at >= totalBeats - 0.001) break;
          var stepDur = Math.min(cell[i], totalBeats - (start + at));
          var strong = hemiola ? at % 2 === 0 : (at === 0 || at === 1);
          var vel = at === 0 ? 96 : (strong ? (hemiola ? 92 : 90) : 74);
          events.push({
            startBeat: start + at,
            rawDur: stepDur,
            dur: Math.max(0.15, stepDur * 0.92),
            velocity: clampMidi(vel + Math.round(randFloat(-5, 5))),
            isStrong: strong
          });
          at += stepDur;
        }
        start += Math.max(0.5, at);
      }
      return events;
    }

var MODE_INTERVALS = {
  0: [0, 2, 3, 5, 7, 9, 10, 12, 14, 15, 17, 19],
  1: [0, 2, 3, 5, 7, 8, 11, 12, 14, 15, 17, 19],
  2: [0, 1, 3, 5, 7, 8, 10, 12, 13, 15, 17, 19],
  3: [0, 2, 4, 5, 7, 9, 11, 12, 14, 16, 17, 19],
  4: [0, 2, 4, 5, 7, 9, 10, 12, 14, 16, 17, 19],
  5: [0, 2, 3, 5, 7, 8, 10, 12, 14, 15, 17, 19]
};

var GROUNDS = [
  { name: "Lament",           chords: [0, 0, 6, 5, 5, 4], high: true },
  { name: "Romanesca",        chords: [2, 6, 0, 4, 2, 6], high: true },
  { name: "La Folia",         chords: [0, 4, 0, 6, 2, 6] },
  { name: "Passamezzo",       chords: [0, 6, 0, 4, 0, 6] },
  { name: "Circle of Fifths", chords: [0, 3, 6, 2, 5, 3] },
  { name: "Rising Bass",      chords: [0, 2, 3, 3, 5, 6] },
  { name: "Plagal Sway",      chords: [0, 3, 0, 3, 5, 3] },
  { name: "Pedal",            chords: [0, 3, 0, 6, 0, 3], pedal: true }
];

var NATURAL_SCALES = [
  [0, 2, 3, 5, 7, 9, 10],
  [0, 2, 3, 5, 7, 8, 10],
  [0, 1, 3, 5, 7, 8, 10],
  [0, 2, 4, 5, 7, 9, 11],
  [0, 2, 4, 5, 7, 9, 10],
  [0, 2, 3, 5, 7, 8, 10]
];

var state = { cycleIndex: -1, signature: "", ground: -1, phraseCount: 0, themeA: null, plan: null, phraseBeats: 16, bassPhrase: [], tenorPhrase: [], singerPhrase: [], innerPhrase: [], upperPhrase: [], activeNotes: [] };

function clampMidi(n) { return Math.max(21, Math.min(108, Math.round(n))); }
function randFloat(min, max) { return min + random() * (max - min); }
function pickWeighted(items, weights) {
      var total = 0;
      for (var i = 0; i < weights.length; i++) total += weights[i];
      var r = random() * total;
      var acc = 0;
      for (var j = 0; j < items.length; j++) {
        acc += weights[j];
        if (r <= acc) return items[j];
      }
      return items[items.length - 1];
    }
function stopAllActive() {
      for (var i = 0; i < state.activeNotes.length; i++) {
        var noteOff = new NoteOff();
        noteOff.pitch = state.activeNotes[i].pitch;
        noteOff.channel = state.activeNotes[i].channel;
        noteOff.send();
      }
      state.activeNotes = [];
    }
function pruneActive(beat) { state.activeNotes = state.activeNotes.filter(function (n) { return n.offBeat >= beat; }); }
function buildRhythmGrid(totalBeats, styleIdx) {
      if (plan.feel > 0) return tripleGrid(totalBeats);
      var events = [];
      var cursor = 0;
      var stepIndex = 0;

      while (cursor < totalBeats - 0.001) {
        var beatInBar = cursor % 4;
        var isDownbeat = Math.abs(beatInBar) < 0.001;
        var isHalfBar = Math.abs(beatInBar - 2.0) < 0.001;
        var dur = 1.0;

        if (styleIdx === 0) {
          if (isDownbeat && totalBeats - cursor >= 1.5 && random() < 0.55) {
            dur = 1.5;
          } else if (stepIndex % 2 === 1 && random() < 0.45) {
            dur = 0.5;
          } else {
            dur = pickWeighted([0.5, 1.0, 1.5], [0.3, 0.5, 0.2]);
          }
        } else if (styleIdx === 1) {
          dur = pickWeighted([0.5, 1.0, 2.0], [0.35, 0.5, 0.15]);
        } else {
          if (isDownbeat && random() < 0.5) {
            dur = 2.0;
          } else {
            dur = pickWeighted([0.5, 1.0, 1.5, 2.0], [0.2, 0.4, 0.2, 0.2]);
          }
        }

        if (cursor + dur > totalBeats) {
          dur = totalBeats - cursor;
        }

        var vel = isDownbeat ? 98 : (isHalfBar ? 86 : 74);
        vel = clampMidi(vel + Math.round(randFloat(-6, 6)));

        events.push({
          startBeat: cursor,
          dur: Math.max(0.2, dur * 0.92),
          rawDur: dur,
          velocity: vel,
          isStrong: isDownbeat || isHalfBar
        });

        cursor += dur;
        stepIndex++;
      }
      return events;
    }
function generateBassLine(rootPitch, modeIdx, chromaticPct, totalBeats, styleIdx) {
      var scale = MODE_INTERVALS[modeIdx] || MODE_INTERVALS[1];
      var grid = buildRhythmGrid(totalBeats - CADENCE_BEATS, styleIdx === 1 ? 2 : styleIdx);
      var notes = [];
      var degIdx = 7;

      for (var i = 0; i < grid.length; i++) {
        var g = grid[i];
        var isCadenceEnd = (totalBeats - CADENCE_BEATS - (g.startBeat + g.rawDur)) < 1.05;

        if (i === 0) {
          degIdx = 0;
        } else if (isCadenceEnd) {
          degIdx = random() < 0.6 ? 4 : 0;
        } else {
          var stepChoice = pickWeighted([-1, -2, 0, 1], [0.52, 0.18, 0.12, 0.18]);
          degIdx = Math.max(0, Math.min(scale.length - 1, degIdx + stepChoice));
        }

        var pitch = rootPitch - 12 + scale[degIdx];

        notes.push({
          group: i,
          pitch: clampMidi(pitch),
          startBeat: g.startBeat,
          dur: g.dur,
          velocity: g.velocity,
          degree: degIdx,
          isStrong: g.isStrong
        });
      }

      for (var p = 1; p < notes.length - 1; p++) {
        var before = notes[p - 1].pitch;
        var after = notes[p + 1].pitch;
        if (before - notes[p].pitch === 2 && after < notes[p].pitch &&
            random() * 100 < chromaticPct) {
          notes[p].pitch += 1;
        }
      }
      return notes;
    }
function chordTones(degree, modeIdx) {
      if (degree === 4) return [7, 11, 2];
      var sc = NATURAL_SCALES[modeIdx] || NATURAL_SCALES[1];
      var chord = [sc[degree], sc[(degree + 2) % 7], sc[(degree + 4) % 7]];
      if ((chord[2] - chord[0] + 12) % 12 === 6) return chordTones((degree + 5) % 7, modeIdx);
      return chord;
    }
function generateGroundBass(groundIdx, rootPitch, modeIdx, chromPct, totalBeats, styleIdx) {
      var ground = GROUNDS[groundIdx];
      var bodyEnd = totalBeats - CADENCE_BEATS;
      var count = plan.slots.length;
      var roots = [];
      var chords = [];
      var last = ground.high ? 12 : 0;

      for (var i = 0; i < count; i++) {
        var chord = chordTones(i < ground.chords.length ? ground.chords[i] : 4, modeIdx);
        var best = ground.high ? 12 : 0;
        if (i > 0 && !ground.pedal) {
          best = null;
          for (var oct = -12; oct <= 12; oct += 12) {
            var c = chord[0] + oct;
            if (c >= -5 && c <= 14 && (best === null || Math.abs(c - last) < Math.abs(best - last))) best = c;
          }
        }
        if (ground.pedal) best = 0;
        last = best;
        roots.push(rootPitch - 12 + best);
        chords.push(chord);
      }

      var notes = [];
      function add(pitch, start, raw, vel, chord, isHemiola) {
        notes.push({
          group: notes.length,
          pitch: clampMidi(pitch),
          startBeat: start,
          dur: raw * 0.92,
          velocity: clampMidi(vel),
          chord: chord,
          chordTone: true,
          isHemiola: !!isHemiola,
          isStrong: evalFragmentStrong(start, start % 2 === 0)
        });
      }

      for (var k = 0; k < count; k++) {
        var start = plan.slots[k];
        var len = slotEnd(start, bodyEnd) - start;
        var inHemiola = plan.feel > 0 && plan.hemiola !== null &&
                        start >= plan.hemiola - 0.001 && start < plan.hemiola + 6 - 0.001;
        var vel = (start % CADENCE_BEATS === 0 ? 98 : (inHemiola ? 92 : 86)) + Math.round(randFloat(-5, 5));
        var here = roots[k];
        var next = k + 1 < count ? roots[k + 1] : rootPitch - 5;

        // v7.6: Keep hemiola slots unsplit so the 6-beat hemiola has room to breathe
        var split = !inHemiola && (styleIdx === 2 ? (random() < 0.25) : (random() < (styleIdx === 0 ? 0.7 : 0.85)));
        if (!split) {
          add(here, start, len, vel, chords[k], inHemiola);
          continue;
        }
        var first = plan.feel > 0 ? (len === 3 ? 2 : len / 2) : (styleIdx === 0 ? len - 0.5 : len / 2);
        add(here, start, first, vel, chords[k], false);

        var second = here;
        var gap = next - here;
        if (Math.abs(gap) === 3 || Math.abs(gap) === 4) {
          second = scaleStep(here, gap > 0 ? 1 : -1, rootPitch, NATURAL_SCALES[modeIdx]);
        } else if (gap === -2 && random() * 100 < chromPct) {
          second = here - 1;
        }
        add(second, start + first, len - first, vel - 12, chords[k], false);
      }
      return notes;
    }
// Cold Song: G. A. Macfarren's voice-and-piano arrangement of Purcell's "What Power Art Thou"
// (Mutopia Project, public domain), shared into four string parts plus the singer. 36 bars.
// One entry per eighth note: [bass, alto, top, [tenor notes], singer], or 0 for silence.
var DATA = [[48,63,67,[60],0],[48,63,67,[60],0],[48,63,67,[60],0],[48,63,67,[60],0],[41,65,68,[60],0],[41,65,68,[60],0],[41,65,68,[60],0],[41,65,68,[60],0],[46,62,65,[58],0],[46,62,65,[58],0],[46,62,65,[58],0],[46,62,65,[58],0],[51,63,67,[58],0],[51,63,67,[58],0],[51,58,63,[55],0],[51,58,63,[55],0],[48,60,64,[56],0],[48,60,64,[58],0],[48,60,64,[55],0],[48,60,64,[55],0],[45,60,65,[53],0],[45,60,65,[53],0],[45,63,65,[51],0],[45,63,65,[51],0],[47,62,65,[55],0],[47,62,65,[55],0],[47,62,65,[55],0],[47,62,65,[55],0],[48,60,63,[55],0],[48,60,63,[55],0],[48,60,63,[55],0],[48,60,63,[55],0],[43,60,62,[55],0],[43,60,62,[55],0],[43,60,62,[55],0],[43,60,62,[55],0],[43,58,63,[55],0],[43,58,63,[55],0],[43,58,63,[55],0],[43,58,63,[55],0],[42,57,62,[50],0],[42,57,62,[50],0],[42,57,62,[50],0],[42,57,62,[50],0],[41,56,61,[53],0],[41,56,61,[53],0],[41,56,61,[53],0],[41,56,61,[53],0],[41,55,59,[50],0],[41,55,59,[50],0],[41,55,59,[50],0],[41,55,59,[50],0],[39,55,60,[51],0],[39,55,60,[51],0],[39,55,60,[51],0],[39,55,60,[51],0],[41,56,60,[50],0],[41,56,60,[50],0],[41,56,60,[50],0],[41,56,60,[50],0],[43,55,60,[50],0],[43,55,60,[50],0],[43,55,60,[50],0],[43,55,59,[50],0],[48,55,60,[55],0],[48,55,60,[55],0],[48,60,67,[60],48],[48,59,67,[59],48],[48,63,68,[60],48],[48,63,68,[60],48],[48,63,68,[60],48],[48,63,68,[60],48],[48,65,68,[62],50],[48,65,68,[62],50],[48,65,68,[62],50],[48,65,68,[62],50],[47,65,67,[62],50],[47,65,67,[62],50],[47,65,67,[62],50],[47,65,67,[62],50],[48,63,67,[60],51],[48,63,67,[60],51],[48,63,67,[60],51],[48,63,67,[60],51],[46,67,72,[60,64],52],[46,67,72,[60,64],52],[46,67,72,[60,64],52],[46,67,72,[60,64],52],[44,65,72,[60],53],[44,65,72,[60],53],[44,65,72,[60],53],[44,65,72,[60],53],[45,66,72,[48,63],54],[45,66,72,[48,63],54],[45,66,72,[48,62],54],[45,66,72,[48,60],54],[43,67,71,[55,62],55],[43,67,71,[55,62],55],[43,67,71,[55,62],55],[43,67,71,[55,62],55],[43,69,72,[54,63],0],[43,69,72,[54,63],0],[43,69,72,[54,63],57],[43,69,72,[54,63],57],[43,70,74,[55,62],58],[43,70,74,[55,62],58],[55,70,74,[67],58],[55,70,74,[67],58],[53,71,74,[55,67],59],[53,71,74,[55,67],59],[53,71,74,[55,67],59],[53,71,74,[55,67],59],[52,67,74,[55],60],[52,67,74,[55],60],[51,67,74,[55],60],[51,67,72,[55],60],[50,72,74,[57,65],60],[50,72,74,[57,65],60],[50,72,74,[62,65],60],[50,71,74,[62,65],59],[48,72,75,[55,67],60],[48,72,75,[55,67],60],[48,72,75,[55],60],[48,72,75,[67],60],[41,74,77,[68],0],[41,74,77,[68],0],[41,74,77,[68],0],[41,74,77,[68],0],[42,72,75,[69],0],[42,72,75,[69],0],[42,72,75,[69],0],[42,72,75,[69],0],[43,72,74,[67],0],[43,72,74,[67],0],[43,71,74,[65],0],[43,71,74,[65],0],[48,64,72,[64],0],[48,67,72,[64],0],[48,67,72,[64],0],[48,67,72,[64],0],[48,72,76,[60,68],60],[48,72,76,[60,68],60],[48,72,76,[60,68],60],[48,72,76,[60,68],60],[50,72,77,[53,68],60],[50,70,77,[53,68],58],[50,70,77,[53,68],58],[50,70,77,[53,68],58],[52,70,79,[60,67],58],[52,70,79,[60,67],58],[52,72,79,[60,70],58],[52,72,79,[60,70],58],[53,72,79,[60,70],58],[53,72,79,[60,69],57],[53,72,79,[60,69],57],[53,72,79,[65,69],57],[47,74,77,[68],56],[47,74,77,[68],56],[47,74,77,[68],56],[47,74,77,[68],56],[48,72,76,[67],55],[48,72,76,[67],55],[48,72,76,[67],55],[48,72,76,[67,70],60],[49,72,77,[65,68],60],[49,72,77,[65,68],53],[49,67,70,[61],53],[49,65,70,[61],53],[48,67,70,[55,64],52],[48,67,70,[55,64],52],[48,67,70,[60,64],52],[48,67,70,[60,64],52],[47,65,68,[62],53],[47,65,68,[62],53],[47,65,68,[62],53],[47,65,68,[62],47],[48,65,67,[63],48],[48,65,67,[63],48],[48,65,67,[60],48],[48,64,67,[60],48],[53,65,68,[60],53],[53,65,68,[60],53],[53,65,68,[60],53],[53,65,68,[60],53],[46,65,67,[61],0],[46,65,67,[61],0],[46,65,67,[61],0],[46,65,67,[61],0],[48,65,67,[60],0],[48,65,67,[60],0],[48,65,67,[60],0],[48,64,67,[60],0],[53,65,69,[60],0],[53,65,69,[60],0],[53,65,69,[60],53],[53,65,69,[60],53],[50,65,70,[62],53],[50,65,70,[62],53],[50,65,70,[62],53],[50,65,70,[62],53],[51,67,70,[58],55],[51,67,70,[58],55],[51,67,70,[55,63],55],[51,67,70,[55,63],55],[48,69,72,[60,63],57],[48,69,72,[60,63],57],[48,69,72,[60,63],57],[48,69,72,[60,63],57],[46,70,73,[53,65],58],[46,70,73,[53,65],58],[46,70,73,[65],58],[46,70,73,[65],58],[50,71,74,[62,65],59],[50,71,74,[62,65],59],[50,71,74,[62,65],59],[50,71,74,[62,65],59],[48,72,75,[55,67],60],[48,72,75,[55,67],60],[48,72,75,[63,67],60],[48,72,75,[63,67],60],[43,67,71,[62],62],[43,67,71,[62],62],[43,67,71,[62],62],[43,67,71,[62],62],[48,67,72,[60,63],63],[48,67,72,[60,63],63],[48,67,72,[60,63],63],[48,67,72,[60,63],63],[50,66,72,[57,63],0],[50,66,72,[57,63],0],[50,66,72,[57,63],63],[50,66,70,[57,62],62],[52,67,70,[55,62],62],[52,67,70,[55,62],62],[52,67,70,[55,62],62],[52,67,70,[55,60],60],[53,65,68,[56,62],62],[53,65,68,[56,62],62],[53,65,68,[62],62],[53,65,68,[62],62],[53,62,67,[55,59],59],[53,62,67,[55,59],59],[53,62,67,[55,59],59],[53,62,67,[55,59],59],[52,60,67,[55],0],[52,60,67,[55],0],[51,60,67,[55],60],[51,60,67,[55],60],[50,62,65,[56,60],60],[50,62,65,[58],58],[50,62,65,[53,58],58],[50,58,65,[53],58],[48,60,63,[55,58],58],[48,60,63,[56],56],[48,68,75,[56,60,63],56],[48,68,75,[56,60,63],56],[47,68,74,[56,62,65],56],[47,68,74,[56,62,65],56],[46,70,74,[55,62,67],55],[46,70,74,[55,62,67],55],[45,63,72,[55,60],55],[45,63,72,[55,60],55],[44,65,72,[55,60],55],[44,65,72,[53,60],53],[43,67,71,[53,62],53],[43,67,71,[51,62],51],[42,69,72,[51,60],51],[42,69,72,[51,60],51],[43,70,72,[50,55],50],[43,68,72,[50,55],50],[43,67,72,[50,55],50],[43,65,71,[50,55],48],[48,63,72,[55],48],[48,63,72,[55],48],[42,60,63,[57],48],[42,60,63,[57],48],[43,60,62,[55],0],[43,60,62,[55],0],[43,60,62,[55],0],[43,59,62,[55],0],[36,55,60,[48],0],[36,55,60,[48],0],[36,55,60,[48],0],[36,55,60,[48],0],[36,55,60,[48],0],[36,55,60,[48],0],[36,55,60,[48],0],[36,55,60,[48],0]];

function rand(seed, a, b) {
  var x = (seed * 374761393 + a * 668265263 + b * 1274126177) | 0;
  x = Math.imul(x ^ (x >>> 13), 1103515245);
  x ^= x >>> 16;
  return (x >>> 0) / 4294967296;
}

// A "chord run" is a stretch of eighths with exactly the same notes
var RUNS = (function () {
  var out = [], start = 0, key = function (i) {
    var d = DATA[i]; return d ? JSON.stringify([d[0], d[1], d[2], d[3]]) : "";
  };
  for (var i = 1; i <= DATA.length; i++) {
    if (i === DATA.length || key(i) !== key(start)) {
      for (var j = start; j < i; j++) out[j] = { start: start, len: i - start };
      start = i;
    }
  }
  return out;
})();

// Notes for eighth number i. Variation never changes which chord you hear.
// Returns { v: voice 0-4, p: pitch, at: beats after the eighth, dur, vel }
function eighthNotes(i, seed, variation, transpose) {
  var d = DATA[i], out = [];
  if (!d) return out;
  var run = RUNS[i], pos = i - run.start, amt = variation / 100;
  var frac = run.len > 1 ? pos / (run.len - 1) : 0;

  var shape = 0; // 0 grow (the usual), 1 fade, 2 swell then fall
  if (rand(seed, run.start, 1) < amt * 0.6) shape = rand(seed, run.start, 2) < 0.5 ? 1 : 2;
  var curve = shape === 0 ? frac : shape === 1 ? 1 - frac : 1 - Math.abs(frac * 2 - 1);
  var vel = 62 + 30 * curve + (i % 4 === 0 ? 8 : 0);

  var shiver = rand(seed, run.start, 3) < amt * 0.25; // two quick bows per eighth
  var thin = rand(seed, run.start, 4) < amt * 0.2;    // drop a voice that is doubled

  var parts = [[d[0]], [d[1]], [d[2]], d[3], d[4] ? [d[4]] : []];
  if (thin) {
    var inner = rand(seed, run.start, 5) < 0.5 ? 1 : 3;
    var other = [];
    for (var q = 0; q < parts.length - 1; q++) if (q !== inner) other = other.concat(parts[q]);
    var safe = parts[inner].every(function (p) {
      return other.filter(function (q) { return q % 12 === p % 12; }).length > 0;
    });
    if (safe) parts[inner] = [];
  }
  for (var v = 0; v < 5; v++) {
    for (var k = 0; k < parts[v].length; k++) {
      var p = parts[v][k] + transpose;
      var level = Math.round(Math.max(1, Math.min(127, v === 4 ? vel + 10 : v === 0 || v === 2 ? vel : vel - 8)));
      if (shiver && v > 0 && v < 4) {
        out.push({ v: v, p: p, at: 0, dur: 0.17, vel: level });
        out.push({ v: v, p: p, at: 0.25, dur: 0.17, vel: Math.max(1, level - 12) });
      } else {
        out.push({ v: v, p: p, at: 0, dur: v === 4 ? 0.42 : 0.36, vel: level });
      }
    }
  }
  return out;
}

// Fills the current phrase with its slice of the piece; after bar 36 it starts again.
// Root Pitch C3 (48) is the written key (C minor); other roots transpose.
function coldSongPhrase(rootPitch, totalBeats) {
  var seed = Math.round(GetParameter("Seed"));
  var variation = GetParameter("Cold Song Variation");
  var voices = [[], [], [], [], []];
  var first = state.cycleIndex * totalBeats * 2;
  for (var e = 0; e < totalBeats * 2; e++) {
    var n = (((first + e) % DATA.length) + DATA.length) % DATA.length;
    var notes = eighthNotes(n, seed, variation, rootPitch - 48);
    for (var k = 0; k < notes.length; k++) {
      var x = notes[k];
      voices[x.v].push({ group: voices[x.v].length, pitch: x.p, startBeat: e * 0.5 + x.at, dur: x.dur, velocity: x.vel });
    }
  }
  state.bassPhrase = voices[0];
  state.innerPhrase = voices[1];
  state.upperPhrase = voices[2];
  state.tenorPhrase = voices[3];
  state.singerPhrase = voices[4];
  state.ground = 0;
  state.themeA = null;
  state.formStep = -1;
  state.plan = plan = { feel: 0, slots: [0], hemiola: null };
  state.lastCadenceType = "As written";
}

function chordAt(bassNotes, beat) { var chord = bassNotes.length ? bassNotes[0].chord : undefined; for (var i = 0; i < bassNotes.length; i++) if (bassNotes[i].startBeat <= beat + 0.01 && !bassNotes[i].fixed) chord = bassNotes[i].chord; return chord; }
function inChord(pitch, chord, rootPitch) { return chord.indexOf(intervalClass(pitch, rootPitch)) >= 0; }
function splitAtChords(grid, bodyEnd) {
      var out = [];
      for (var i = 0; i < grid.length; i++) {
        var start = grid[i].startBeat;
        var end = start + grid[i].rawDur;
        var fragIdx = 0;
        while (start < end - 0.001) {
          var stop = Math.min(end, slotEnd(start, bodyEnd));
          var fragStrong = fragIdx === 0
            ? evalFragmentStrong(start, grid[i].isStrong)
            : evalFragmentStrong(start, false);
          out.push({
            startBeat: start,
            rawDur: stop - start,
            dur: Math.max(0.2, (stop - start) * 0.92),
            velocity: grid[i].velocity,
            isStrong: fragStrong
          });
          start = stop;
          fragIdx++;
        }
      }
      return out;
    }
function findBassPitchAt(bassNotes, beat) { var current = bassNotes.length > 0 ? bassNotes[0].pitch : 38; for (var i = 0; i < bassNotes.length; i++) { if (bassNotes[i].startBeat <= beat + 0.01) current = bassNotes[i].pitch; else break; } return current; }
function intervalClass(high, low) { return ((high - low) % 12 + 12) % 12; }
function isConsonant(pitch, bass) { return [0, 3, 4, 7, 8, 9].indexOf(intervalClass(pitch, bass)) >= 0; }
function isSuspendable(pitch, bass) { return [1, 2, 5, 10, 11].indexOf(intervalClass(pitch, bass)) >= 0; }
function soundingAt(notes, beat) { var current = notes[0]; for (var i = 0; i < notes.length; i++) if (notes[i].startBeat <= beat + 0.01) current = notes[i]; return current.pitch; }
function lowestBetween(notes, from, to) { var low = soundingAt(notes, from); for (var i = 0; i < notes.length; i++) if (notes[i].startBeat > from && notes[i].startBeat < to - 0.01) low = Math.min(low, notes[i].pitch); return low; }
function findPassingPath(g, next, bassNotes, upperNotes, rootPitch, scale, isUpper, prev) {
  if (!prev || !prev.plain || !next || g.isStrong || g.rawDur > 1.5) return null;

  var previousBeat = Math.max(0, g.startBeat - 0.05);
  var previousBass = findBassPitchAt(bassNotes, previousBeat);
  var previousChord = chordAt(bassNotes, previousBeat);
  var prepared = previousChord
    ? inChord(prev.pitch, previousChord, rootPitch)
    : isConsonant(prev.pitch, previousBass);
  if (!prepared) return null;

  var bassNow = findBassPitchAt(bassNotes, g.startBeat);
  var bassNext = findBassPitchAt(bassNotes, next.startBeat);
  var chordNow = chordAt(bassNotes, g.startBeat);
  var chordNext = chordAt(bassNotes, next.startBeat);
  var lo = isUpper ? rootPitch + 7 : rootPitch - 2;
  var hi = isUpper ? rootPitch + 24 : rootPitch + 14;
  var ceiling = isUpper ? 108 : lowestBetween(upperNotes, next.startBeat, next.startBeat + next.rawDur) - 1;
  var centre = rootPitch + (isUpper ? 15 : 7);
  var best = null;
  var bestScore = Infinity;

  for (var target = Math.min(hi, ceiling); target >= lo; target--) {
    if (target <= bassNext + 2) continue;
    if (chordNext) {
      if (!inChord(target, chordNext, rootPitch)) continue;
    } else if (!inMode(target, rootPitch, scale) || !isConsonant(target, bassNext)) {
      continue;
    }

    var move = target - prev.pitch;
    if (Math.abs(move) < 3 || Math.abs(move) > 4) continue;
    var passing = scaleStep(prev.pitch, move > 0 ? 1 : -1, rootPitch, scale);
    if (passing === prev.pitch || passing === target ||
        Math.abs(passing - prev.pitch) > 2 || Math.abs(target - passing) > 2) continue;
    if (passing <= bassNow + 2) continue;

    // The passing pitch must be a genuine weak-beat non-chord tone.
    if (chordNow ? inChord(passing, chordNow, rootPitch) : isConsonant(passing, bassNow)) continue;
    var bassInterval = intervalClass(passing, bassNow);
    if (bassInterval === 1 || bassInterval === 11 || bassInterval === 6) continue;

    if (!isUpper && upperNotes && upperNotes.length) {
      var top = soundingAt(upperNotes, g.startBeat);
      if (passing >= top - 1 || target >= ceiling + 1) continue;
      var topInterval = intervalClass(top, passing);
      if (topInterval === 0 || topInterval === 1 || topInterval === 6 || topInterval === 11) continue;
    }

    var score = Math.abs(move) + Math.abs(target - centre) * 0.06;
    if (score < bestScore) {
      bestScore = score;
      best = { passingPitch: passing, resolutionPitch: target };
    }
  }
  return best;
}

function chooseNote(g, bassNotes, upperNotes, rootPitch, scale, isUpper, prev, phraseProgress) {
  var bass = findBassPitchAt(bassNotes, g.startBeat);
  var bassBefore = findBassPitchAt(bassNotes, Math.max(0, g.startBeat - 0.5));
  var lo = isUpper ? rootPitch + 7 : rootPitch - 2;
  var hi = isUpper ? rootPitch + 24 : rootPitch + 14;
  var ceiling = isUpper ? 108 : lowestBetween(upperNotes, g.startBeat, g.startBeat + g.rawDur) - 1;
  var progress = Math.max(0, Math.min(1, phraseProgress));
  var arch = Math.sin(Math.PI * progress);
  var centre = (isUpper ? rootPitch + 15 : rootPitch + 7) + (isUpper ? 1.6 : 0.7) * arch;
  var items = [];
  var weights = [];
  var chord = chordAt(bassNotes, g.startBeat);

  for (var p = Math.min(lo, ceiling - 12); p <= Math.min(hi, ceiling); p++) {
    var inScale = false;
    for (var s = 0; s < scale.length; s++) {
      if (scale[s] % 12 === intervalClass(p, rootPitch)) inScale = true;
    }
    if (!inScale || p <= bass) continue;
    if (chord ? !inChord(p, chord, rootPitch) : !isConsonant(p, bass)) continue;

    var move = prev === null ? p - centre : p - prev.pitch;
    var size = Math.abs(move);
    var w = size === 0 ? 0.4 : (size <= 2 ? 6 : (size <= 4 ? 3 : (size <= 7 ? 1 : 0.15)));
    w *= 1 / (1 + Math.abs(p - centre) / 6);
    if (intervalClass(p, bass) === 3 || intervalClass(p, bass) === 4 ||
        intervalClass(p, bass) === 8 || intervalClass(p, bass) === 9) w *= 2;

    if (prev !== null) {
      var bassMove = bass - bassBefore;
      if (move * bassMove < 0) w *= 2;
      var ic = intervalClass(p, bass);
      if (move * bassMove > 0 && (ic === 0 || ic === 7)) w *= 0.05;

      // After a wide leap, prefer a contrary step whenever the harmony allows it.
      // The final candidate filter below makes this a real preference, not just a hint.
      var priorLeap = prev.intervalFromPrevious || 0;
      if (Math.abs(priorLeap) >= 5 && move * priorLeap > 0 && size > 2) w *= 0.08;
      if (Math.abs(priorLeap) >= 5 && move * priorLeap < 0 && size <= 2) w *= 2.6;
    }

    if (!isUpper && upperNotes && upperNotes.length > 0) {
      var top = soundingAt(upperNotes, g.startBeat);
      var topBefore = soundingAt(upperNotes, Math.max(0, g.startBeat - 0.5));
      var gap = intervalClass(top, p);
      if (gap === 1 || gap === 2 || gap === 6 || gap === 10 || gap === 11) w *= 0.15;
      if (prev !== null) {
        var topMove = top - topBefore;
        if (move * topMove < 0) w *= 2.5;
        if (move * topMove > 0 && (gap === 0 || gap === 7)) w *= 0.05;
      }
    }
    items.push(p);
    weights.push(w);
  }

  if (prev !== null && Math.abs(prev.intervalFromPrevious || 0) >= 5) {
    var recoveryItems = [];
    var recoveryWeights = [];
    for (var r = 0; r < items.length; r++) {
      var recoveryMove = items[r] - prev.pitch;
      if (recoveryMove * prev.intervalFromPrevious < 0 && Math.abs(recoveryMove) <= 2) {
        recoveryItems.push(items[r]);
        recoveryWeights.push(weights[r]);
      }
    }
    if (recoveryItems.length) {
      items = recoveryItems;
      weights = recoveryWeights;
    }
  }

  if (items.length === 0 && chord) {
    for (var q = ceiling; q > bass; q--) if (inChord(q, chord, rootPitch)) return q;
  }
  if (items.length === 0) return Math.min(ceiling, bass + 12);
  return pickWeighted(items, weights);
}

function generateUpperVoice(bassNotes, upperNotes, rootPitch, modeIdx, suspPct, chromPct, ornPct, passingPct, totalBeats, styleIdx, isUpper) {
  var scale = MODE_INTERVALS[modeIdx] || MODE_INTERVALS[1];
  var bodyBeats = Math.max(3, totalBeats - CADENCE_BEATS);
  var grid = buildRhythmGrid(bodyBeats, styleIdx);
  if (bassNotes && bassNotes.length > 0 && bassNotes[0].chord) grid = splitAtChords(grid, bodyBeats);
  var notes = [];
  var prev = null;
  var resolveFrom = null;
  var pendingPassing = null;

  for (var i = 0; i < grid.length; i++) {
    var g = grid[i];
    var bass = findBassPitchAt(bassNotes, g.startBeat);
    var pitch;
    var isPassingTone = false;
    var isPassingResolution = false;
    var isSuspensionResolution = false;

    if (resolveFrom !== null) {
      pitch = scaleStep(resolveFrom, -1, rootPitch, scale);
      resolveFrom = null;
      isSuspensionResolution = true;
    } else if (pendingPassing !== null) {
      pitch = pendingPassing;
      pendingPassing = null;
      isPassingResolution = true;
    } else {
      var next = grid[i + 1];
      var chordNow = chordAt(bassNotes, g.startBeat);
      var nextBass = next ? findBassPitchAt(bassNotes, next.startBeat) : bass;
      var resolvedPitch = prev ? scaleStep(prev.pitch, -1, rootPitch, scale) : clampMidi(rootPitch + 12);
      var previousBeat = Math.max(0, g.startBeat - 0.05);
      var previousBass = findBassPitchAt(bassNotes, previousBeat);
      var previousChord = chordAt(bassNotes, previousBeat);
      var prepared = prev !== null && (previousChord
        ? inChord(prev.pitch, previousChord, rootPitch)
        : isConsonant(prev.pitch, previousBass));
      var nextChord = next ? chordAt(bassNotes, next.startBeat) : undefined;
      var resolvesByStep = prev !== null && resolvedPitch < prev.pitch &&
                           prev.pitch - resolvedPitch <= 2;

      // Prepared dissonance: consonant note before the change, held over the
      // strong-beat change, then resolved down by step into the next chord.
      if (prev !== null && next && prev.plain && prepared && g.isStrong &&
          g.startBeat < bodyBeats - 1.0 &&
          intervalClass(prev.pitch, rootPitch) !== 11 &&
          !(intervalClass(prev.pitch, rootPitch) === 10 && (chordNow || []).indexOf(11) >= 0) &&
          resolvesByStep && isSuspendable(prev.pitch, bass) &&
          (chordNow
            ? !inChord(prev.pitch, chordNow, rootPitch) && nextChord &&
              inChord(resolvedPitch, nextChord, rootPitch)
            : isConsonant(resolvedPitch, nextBass)) &&
          resolvedPitch > nextBass &&
          (isUpper || prev.pitch < lowestBetween(upperNotes, g.startBeat, g.startBeat + g.rawDur)) &&
          random() * 100 < suspPct) {
        prev.dur = Math.max(0.08, next.startBeat - prev.startBeat - 0.015);
        prev.suspensionAtBeat = g.startBeat;
        prev.suspensionResolvesAtBeat = next.startBeat;
        prev.plain = false;
        prev.isSuspension = true;
        resolveFrom = prev.pitch;
        continue;
      }

      // Weak-beat diatonic passing motion is planned as a pair: approach by
      // step from a prepared consonance, then resolve by step to the next chord.
      var path = null;
      if (prev !== null && next && prev.plain && passingPct > 0 &&
          random() * 100 < passingPct) {
        path = findPassingPath(g, next, bassNotes, upperNotes, rootPitch, scale, isUpper, prev);
      }
      if (path) {
        pitch = path.passingPitch;
        pendingPassing = path.resolutionPitch;
        isPassingTone = true;
      } else {
        pitch = chooseNote(g, bassNotes, upperNotes, rootPitch, scale, isUpper, prev,
                           g.startBeat / Math.max(1, bodyBeats));
      }

      var degree = intervalClass(pitch, rootPitch);
      if (!g.isStrong && !chordNow && random() * 100 < chromPct * 0.6) {
        if (degree === 8 || degree === 10) pitch += 1;
        else if (degree === 9 || degree === 11) pitch -= 1;
      }
    }

    pitch = clampMidi(pitch);
    var head = {
      group: notes.length,
      plain: !isPassingTone,
      pitch: pitch,
      startBeat: g.startBeat,
      dur: g.dur,
      velocity: isUpper ? clampMidi(g.velocity + 4) : clampMidi(g.velocity - 6),
      isUpper: isUpper,
      isPassingTone: isPassingTone,
      isPassingResolution: isPassingResolution,
      isSuspensionResolution: isSuspensionResolution,
      isStrong: !!g.isStrong,
      intervalFromPrevious: prev === null ? 0 : pitch - prev.pitch
    };
    var sounding = chordAt(bassNotes, g.startBeat);
    head.chordTone = !!sounding && inChord(head.pitch, sounding, rootPitch);
    notes.push(head);
    prev = head;

    if (isUpper && !isPassingTone && g.rawDur >= 1.0 && ornPct > 0 &&
        random() * 100 < ornPct * 0.5) {
      var ornStart = g.startBeat + g.rawDur * 0.5;
      var bassAtOrnament = findBassPitchAt(bassNotes, ornStart);
      var direction = random() < 0.6 ? 1 : -1;
      var neighbour = scaleStep(pitch, direction, rootPitch, scale);
      var neighbourInterval = intervalClass(neighbour, bassAtOrnament);
      if (neighbour <= bassAtOrnament + 2 || neighbourInterval === 1 ||
          neighbourInterval === 11 || neighbourInterval === 6) {
        neighbour = scaleStep(pitch, -direction, rootPitch, scale);
        neighbourInterval = intervalClass(neighbour, bassAtOrnament);
      }
      if (neighbour !== pitch && neighbour > bassAtOrnament + 2 &&
          neighbourInterval !== 1 && neighbourInterval !== 11 && neighbourInterval !== 6) {
        head.dur = Math.max(0.08, g.rawDur * 0.5 - 0.02);
        head.plain = false;
        notes.push({
          group: head.group,
          pitch: clampMidi(neighbour),
          startBeat: ornStart,
          dur: 0.18,
          velocity: clampMidi(g.velocity - 12),
          isUpper: true,
          isOrnament: true,
          isNeighbourTone: true
        });
        notes.push({
          group: head.group,
          pitch: pitch,
          startBeat: ornStart + 0.2,
          dur: Math.max(0.08, g.dur - (g.rawDur * 0.5 + 0.2)),
          velocity: clampMidi(g.velocity - 8),
          isUpper: true,
          isOrnament: true
        });
      }
    }
  }
  return notes;
}
function stripFixedNotes(phrase) {
      return phrase.filter(function (n) { return !n.fixed; });
    }
function addCadence(rootPitch, totalBeats, picardyPct) {
      state.bassPhrase = stripFixedNotes(state.bassPhrase);
      state.upperPhrase = stripFixedNotes(state.upperPhrase);
      state.innerPhrase = stripFixedNotes(state.innerPhrase);

      var t = totalBeats - CADENCE_BEATS;
      var isPicardy = random() * 100 < picardyPct;
      var third = isPicardy ? 4 : 3;
      state.lastCadenceType = isPicardy ? "Picardy" : "Minor";

      var parts = CADENCE_BEATS === 3 ? [
        [state.bassPhrase,  [[rootPitch - 5, 0, 1, 92], [rootPitch - 12, 1, 2, 98]]],
        [state.upperPhrase, [[rootPitch + 12, 0, 0.5, 94], [rootPitch + 11, 0.5, 0.5, 84], [rootPitch + 12, 1, 2, 98]]],
        [state.innerPhrase, [[rootPitch + 2, 0, 1, 80], [rootPitch + third, 1, 2, 86]]]
      ] : [
        [state.bassPhrase,  [[rootPitch - 5, 0, 2, 92], [rootPitch - 12, 2, 2, 96]]],
        [state.upperPhrase, [[rootPitch + 12, 0, 1, 94], [rootPitch + 11, 1, 1, 84], [rootPitch + 12, 2, 2, 96]]],
        [state.innerPhrase, [[rootPitch + 2, 0, 2, 80], [rootPitch + third, 2, 2, 84]]]
      ];

      for (var v = 0; v < parts.length; v++) {
        var phrase = parts[v][0];
        var list = parts[v][1];
        for (var i = 0; i < list.length; i++) {
          phrase.push({
            group: phrase.length,
            fixed: true,
            pitch: clampMidi(list[i][0]),
            startBeat: t + list[i][1],
            dur: list[i][2] * 0.96,
            velocity: list[i][3]
          });
        }
      }
    }
function scaleStep(pitch, dir, rootPitch, scale) { for (var q = pitch + dir; q >= 21 && q <= 108; q += dir) { var pc = ((q - rootPitch) % 12 + 12) % 12; for (var s = 0; s < scale.length; s++) if (scale[s] % 12 === pc) return q; } return pitch; }
function mutatePhrase(phrase, mutationPct, rootPitch, modeIdx) {
      if (!phrase || phrase.length === 0 || mutationPct <= 0) return phrase;
      var scale = MODE_INTERVALS[modeIdx] || MODE_INTERVALS[1];
      var first = phrase[0].group;
      var last = phrase[phrase.length - 1].group;
      var moves = {};
      var copy = [];

      for (var i = 0; i < phrase.length; i++) {
        var item = {};
        for (var key in phrase[i]) item[key] = phrase[i][key];
        if (item.home === undefined) item.home = item.pitch;

        if (moves[item.group] === undefined) {
          var chosen = !item.fixed && item.group !== first && item.group !== last && random() * 100 < mutationPct;
          var dir = random() < 0.5 ? 1 : -1;
          if (chosen && Math.abs(item.pitch - item.home) >= 3) dir = item.pitch > item.home ? -1 : 1;
          moves[item.group] = chosen ? dir : 0;
        }
        if (moves[item.group] !== 0) {
          item.pitch = scaleStep(item.pitch, moves[item.group], rootPitch, scale);
        }
        copy.push(item);
      }
      return copy;
    }
function emitVoiceNotes(notes, channel, phraseStartBeat, from, to, limit) {
      for (var i = 0; i < notes.length; i++) {
        var n = notes[i];
        var absBeat = phraseStartBeat + n.startBeat;
        if (absBeat >= from && absBeat < to) {
          var noteOn = new NoteOn();
          noteOn.pitch = n.pitch;
          noteOn.velocity = n.velocity;
          noteOn.channel = channel;
          noteOn.sendAtBeat(absBeat);

          var offBeat = Math.min(absBeat + n.dur, limit);
          var noteOff = new NoteOff();
          noteOff.pitch = n.pitch;
          noteOff.channel = channel;
          noteOff.sendAtBeat(offBeat);
          state.activeNotes.push({ pitch: n.pitch, channel: channel, offBeat: offBeat });
        }
      }
    }

function inMode(pitch, rootPitch, scale) { for (var s = 0; s < scale.length; s++) if (scale[s] % 12 === intervalClass(pitch, rootPitch)) return true; return false; }
function clashes(note, others) { for (var i = 0; i < others.length; i++) { var o = others[i], together = note.startBeat < o.startBeat + o.dur - 0.01 && o.startBeat < note.startBeat + note.dur - 0.01, apart = intervalClass(note.pitch, o.pitch); if (together && (apart === 1 || apart === 11)) return true; } return false; }
function tidyClashes(rootPitch, modeIdx) { var scale = MODE_INTERVALS[modeIdx] || MODE_INTERVALS[1], voices = [state.bassPhrase, state.upperPhrase, state.innerPhrase]; for (var v = 0; v < voices.length; v++) { var others = voices[(v + 1) % 3].concat(voices[(v + 2) % 3]); for (var i = 0; i < voices[v].length; i++) { var n = voices[v][i]; if (n.fixed || n.chordTone || inMode(n.pitch, rootPitch, scale) || !clashes(n, others)) continue; var down = { pitch: scaleStep(n.pitch, -1, rootPitch, scale), startBeat: n.startBeat, dur: n.dur }; var fixedPitch = clashes(down, others) ? scaleStep(n.pitch, 1, rootPitch, scale) : down.pitch; var old = n.pitch; for (var j = 0; j < voices[v].length; j++) if (voices[v][j].group === n.group && voices[v][j].pitch === old) voices[v][j].pitch = fixedPitch; } } }
function tidyGround(rootPitch) { var above = state.upperPhrase.concat(state.innerPhrase), bass = state.bassPhrase; for (var i = 1; i < bass.length; i++) { var n = bass[i]; if (n.chord && !inChord(n.pitch, n.chord, rootPitch) && clashes(n, above)) n.pitch = bass[i - 1].pitch; } }
function copyBody(phrase) { var out = []; for (var i = 0; i < phrase.length; i++) { if (phrase[i].fixed) continue; var item = {}; for (var key in phrase[i]) item[key] = phrase[i][key]; out.push(item); } return out; }
function splice(head, tail, at) { var out = copyBody(head).filter(function (n) { return n.startBeat < at - 0.001; }); for (var i = 0; i < out.length; i++) out[i].dur = Math.min(out[i].dur, at - out[i].startBeat - 0.04); var rest = copyBody(tail).filter(function (n) { return n.startBeat >= at - 0.001; }); for (var j = 0; j < rest.length; j++) rest[j].group += 1000; return out.concat(rest); }
function fitPitch(want, note, bass, rootPitch, scale) { var chord = chordAt(bass, note.startBeat), low = findBassPitchAt(bass, note.startBeat); for (var d = 0; d <= 7; d++) { var tries = [want + d, want - d]; for (var t = 0; t < 2; t++) { var p = tries[t]; if (p <= low) continue; if (chord ? inChord(p, chord, rootPitch) : (inMode(p, rootPitch, scale) && isConsonant(p, low))) return p; } } return want; }
function carryMotif(theme, bass, rootPitch, modeIdx, length) { var scale = MODE_INTERVALS[modeIdx] || MODE_INTERVALS[1], motif = copyBody(theme.upper).filter(function (n) { return n.startBeat < length - 0.001; }); var shift = ((findBassPitchAt(bass, 0) - findBassPitchAt(theme.bass, 0)) % 12 + 12) % 12; if (shift > 6) shift -= 12; if (shift === 0) shift = 3; var heads = {}; for (var i = 0; i < motif.length; i++) { var n = motif[i], head = heads[n.group], old = n.pitch; if (!head) { n.pitch = clampMidi(fitPitch(old + shift, n, bass, rootPitch, scale)); heads[n.group] = { was: old, now: n.pitch }; } else if (old === head.was) n.pitch = head.now; else n.pitch = scaleStep(head.now, old > head.was ? 1 : -1, rootPitch, scale); var edge = slotEnd(n.startBeat, length); n.dur = Math.min(n.dur, edge - n.startBeat - 0.04); var chord = chordAt(bass, n.startBeat); n.chordTone = !!chord && inChord(n.pitch, chord, rootPitch); n.isCarriedMotif = true; } return motif; }
function ProcessMIDI() {
  var info = GetTimingInfo();
  if (!info.playing) { if (state.activeNotes.length > 0) stopAllActive(); state.cycleIndex = -1; state.phraseCount = 0; return; }
  pruneActive(info.blockStartBeat);
  var barsIdx = Math.round(GetParameter("Phrase Length")), bars = barsIdx === 0 ? 2 : (barsIdx === 1 ? 4 : 8);
  var timeFeel = Math.round(GetParameter("Time Feel")), hemiolaPct = GetParameter("Hemiola % (3/4 only)");
  var rootPitch = Math.round(GetParameter("Root Pitch")), modeIdx = Math.round(GetParameter("Harmonic Mode")), styleIdx = Math.round(GetParameter("Rhythmic Style"));
  var coldSong = modeIdx === 5; if (coldSong) timeFeel = 0;
  var barBeats = timeFeel === 0 ? 4 : 3;
  CADENCE_BEATS = coldSong ? 0 : barBeats; var beatsPerPhrase = bars * barBeats;
  var suspPct = GetParameter("Suspensions"), chromPct = GetParameter("Cross-Relation / Chromatic"), ornPct = GetParameter("Ornaments"), passingPct = GetParameter("Passing Notes");
  var lockBass = Math.round(GetParameter("Lock Ground Bass")) === 1, lockInner = Math.round(GetParameter("Lock Inner Voice")) === 1, lockUpper = Math.round(GetParameter("Lock Upper Voice")) === 1;
  var mutationPct = GetParameter("Mutation % (Locked)"), forceReseed = Math.round(GetParameter("Force New Seed")) === 1, picardyPct = GetParameter("Picardy Third %"), seed = Math.round(GetParameter("Seed"));
  var usePool = Math.round(GetParameter("Ground Source")) === 0, poolSize = Math.round(GetParameter("Pool Size")) === 0 ? 4 : 8, every = [1, 2, 4][Math.round(GetParameter("Change Ground Every"))];
  var formOn = Math.round(GetParameter("Form")) === 1;
  var limit = 1e9, spans = [[info.blockStartBeat, info.blockEndBeat]];
  if (info.cycling && info.rightCycleBeat > info.leftCycleBeat) { limit = info.rightCycleBeat - 0.001; if (info.blockEndBeat > info.rightCycleBeat) spans = [[info.blockStartBeat, info.rightCycleBeat], [info.leftCycleBeat, info.leftCycleBeat + (info.blockEndBeat - info.rightCycleBeat)]]; }
  if (forceReseed) { seed = deriveNextSeed(seed); SetParameter("Seed", seed); seedEngine(seed); } else if (state.cycleIndex === -1) seedEngine(seed);
  for (var k = 0; k < spans.length; k++) {
    var from = spans[k][0], to = spans[k][1];
    var firstCycle = Math.floor((from - 1) / beatsPerPhrase), lastCycle = Math.floor((to - 1 - 0.000001) / beatsPerPhrase);
    for (var currentCycle = firstCycle; currentCycle <= lastCycle; currentCycle++) {
      var signature = [rootPitch, modeIdx, beatsPerPhrase, styleIdx, usePool, poolSize, formOn, timeFeel, seed, GetParameter("Cold Song Variation")].join(",");
      if (signature !== state.signature) { if (!forceReseed) seedEngine(seed); state.signature = signature; var keepBass = lockBass && state.bassPhrase.length > 0, keepInner = lockInner && state.innerPhrase.length > 0, keepUpper = lockUpper && state.upperPhrase.length > 0; if (!lockBass) state.ground = -1; if (!lockBass && !lockInner && !lockUpper) state.plan = null; if (!keepBass) state.bassPhrase = []; if (!keepInner) state.innerPhrase = []; if (!keepUpper) state.upperPhrase = []; state.cycleIndex = null; state.phraseCount = 0; state.themeA = null; state.tenorPhrase = []; state.singerPhrase = []; }
      if (currentCycle !== state.cycleIndex || forceReseed) {
        state.cycleIndex = currentCycle; state.phraseBeats = beatsPerPhrase;
        var anyLock = lockBass || lockInner || lockUpper;
        if (coldSong) coldSongPhrase(rootPitch, beatsPerPhrase);
        else {
        state.tenorPhrase = [];
        state.singerPhrase = [];
        plan = (anyLock && state.plan && state.bassPhrase.length ? state.plan : makePlan(beatsPerPhrase, timeFeel, hemiolaPct));
        var shaped = formOn && !anyLock;
        if (forceReseed && shaped) state.phraseCount = 0;
        var step = shaped ? state.phraseCount % 4 : -1;
        if (step > 0 && !state.themeA) { step = 0; state.phraseCount = 0; }
        var sectionRootPitch = rootPitch;
        if (step === -1) {
          state.themeA = null;
          var held = anyLock && state.ground >= 0 && state.ground < poolSize;
          if (!held && (state.ground < 0 || state.ground >= poolSize || state.phraseCount % every === 0 || forceReseed)) { var pick = Math.floor(random() * (poolSize - 1)); if (state.ground >= 0 && pick >= state.ground) pick++; state.ground = state.ground < 0 ? Math.floor(random() * poolSize) : pick % poolSize; }
          state.phraseCount++;
          if (!lockBass || state.bassPhrase.length === 0 || forceReseed && !lockBass) { state.bassPhrase = usePool ? generateGroundBass(state.ground, sectionRootPitch, modeIdx, chromPct, beatsPerPhrase, styleIdx) : generateBassLine(sectionRootPitch, modeIdx, chromPct, beatsPerPhrase, styleIdx); if (usePool) Trace("Ground: " + GROUNDS[state.ground].name); } else if (mutationPct > 0) state.bassPhrase = mutatePhrase(state.bassPhrase, mutationPct, sectionRootPitch, modeIdx);
          if (!lockUpper || state.upperPhrase.length === 0 || forceReseed && !lockUpper) state.upperPhrase = generateUpperVoice(state.bassPhrase, null, sectionRootPitch, modeIdx, suspPct, chromPct, ornPct, passingPct, beatsPerPhrase, styleIdx, true); else if (mutationPct > 0) state.upperPhrase = mutatePhrase(state.upperPhrase, mutationPct, sectionRootPitch, modeIdx);
          if (!lockInner || state.innerPhrase.length === 0 || forceReseed && !lockInner) state.innerPhrase = generateUpperVoice(state.bassPhrase, state.upperPhrase, sectionRootPitch, modeIdx, suspPct, chromPct, 0, passingPct, beatsPerPhrase, styleIdx, false); else if (mutationPct > 0) state.innerPhrase = mutatePhrase(state.innerPhrase, mutationPct, sectionRootPitch, modeIdx);
        } else {
          state.phraseCount++;
          var theme = state.themeA, body = beatsPerPhrase - CADENCE_BEATS;
          if (step === 1 || step === 3) plan = theme.plan;
          var half = 0; for (var h = 1; h < plan.slots.length; h++) if (half === 0 || plan.slots[h] <= body / 2) half = plan.slots[h];
          var bass, upper, inner;
          if (step === 0 || step === 2) { var next = Math.floor(random() * poolSize), avoid = step === 2 ? theme.ground : state.ground; if (next === avoid) next = (next + 1) % poolSize; state.ground = next; bass = usePool ? generateGroundBass(next, sectionRootPitch, modeIdx, chromPct, beatsPerPhrase, styleIdx) : generateBassLine(sectionRootPitch, modeIdx, chromPct, beatsPerPhrase, styleIdx); } else { state.ground = theme.ground; bass = copyBody(theme.bass); }
          if (step === 3) { upper = copyBody(theme.upper); inner = copyBody(theme.inner); } else {
            upper = generateUpperVoice(bass, null, sectionRootPitch, modeIdx, suspPct, chromPct, ornPct, passingPct, beatsPerPhrase, styleIdx, true);
            if (step === 1) upper = splice(theme.upper, upper, half);
            if (step === 2) { var length = Math.min(CADENCE_BEATS, half); upper = splice(carryMotif(theme, bass, sectionRootPitch, modeIdx, length), upper, length); }
            inner = generateUpperVoice(bass, upper, sectionRootPitch, modeIdx, suspPct, chromPct, 0, passingPct, beatsPerPhrase, styleIdx, false);
            if (step === 1) inner = splice(theme.inner, inner, half);
          }
          state.bassPhrase = bass; state.upperPhrase = upper; state.innerPhrase = inner;
          Trace("Section " + ["A", "A'", "B", "A"][step] + (usePool ? " - " + GROUNDS[state.ground].name : ""));
        }
        state.plan = plan;
        addCadence(sectionRootPitch, beatsPerPhrase, modeIdx >= 3 && modeIdx <= 4 ? 100 : picardyPct);
        tidyGround(sectionRootPitch);
        tidyClashes(sectionRootPitch, modeIdx);
        if (step === 0) state.themeA = { ground: state.ground, plan: plan, bass: copyBody(state.bassPhrase), upper: copyBody(state.upperPhrase), inner: copyBody(state.innerPhrase) };
        }
        if (forceReseed) { SetParameter("Force New Seed", 0); forceReseed = false; }
      }
      var phraseStartBeat = currentCycle * beatsPerPhrase + 1;
      emitVoiceNotes(state.bassPhrase, MIDI_OUT_CH_BASS, phraseStartBeat, from, to, limit);
      emitVoiceNotes(state.tenorPhrase, MIDI_OUT_CH_TENOR, phraseStartBeat, from, to, limit);
      emitVoiceNotes(state.innerPhrase, MIDI_OUT_CH_INNER, phraseStartBeat, from, to, limit);
      emitVoiceNotes(state.upperPhrase, MIDI_OUT_CH_UPPER, phraseStartBeat, from, to, limit);
      if (coldSong && Math.round(GetParameter("Singer (Ch 5)")) === 0) emitVoiceNotes(state.singerPhrase, MIDI_OUT_CH_SINGER, phraseStartBeat, from, to, limit);
    }
  }
}