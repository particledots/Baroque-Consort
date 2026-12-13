// Holds the plugin's engine against the Scripter script: every note's time, length, channel, pitch and velocity.
//   node compare.js <path to baroque_dump>
//
// Both get the same blocks of time and the same settings. The only differences allowed are the approved fixes
// (Bryn, 2026-12-12), each tested below by showing that the script has the fault and the engine does not:
//   a. a note on the first slot after Play or a cycle is played even if Logic's first block starts a little after it
//   b. nothing sounds before bar 1 (count-in), also after a Stop
//   c. (kept, not a difference) Seed changes nothing while Variation is 0
//   d. no note is skipped when a block ends a hair past the start of a phrase
// and the plugin's own rules, which the script has no equivalent for: the Bass/Alto/Top/Tenor part switches, the
// own-BPM clock (the script is run with its beats), and "a note that starts again while still sounding is ended
// first" (possible only when a control moves in the middle of an eighth).
//
// Milestone 3, the five generated modes, has four more approved differences (Bryn, 2026-12-12). For these modes the
// script is run with each fault mended by replacing that piece of its text, and each is also shown in the script as it
// is written:
//   e. every Play starts fresh: after a Stop the same settings give the same music
//   f. nothing is composed before bar 1, so a count-in does not change the music
//   g. Cold Song Variation does not restart or change these modes
//   h. a locked part moves with the Key; a change of Mode, Phrase Length, Time Feel or Ground Source lets it go
// Left as it is: a Wandering bass can, rarely, sound a natural against a raised note above it.
//
// Milestone 2's controls are not in the script, so each is held against the script's notes changed in the one way the
// control says: From Bar = the script started that many bars later; Bow Length = every length multiplied; Play Once =
// cut after bar 36; Swell = the same notes, with a controller that follows the script's own velocities. And with all
// four at their defaults the engine must send exactly what 0.1.0 sent (a fingerprint taken from the 0.1.0 engine).
'use strict';
const { spawnSync } = require ('child_process');
const { makeHost } = require ('./harness');

const dump = process.argv[2];
if (! dump) { console.error ('usage: node compare.js <baroque_dump>'); process.exit (2); }

let rng = 12345;
const rand = () => { rng = (rng * 1664525 + 1013904223) >>> 0; return rng / 4294967296; };
const randInt = (lo, hi) => lo + Math.floor (rand() * (hi - lo + 1));
const pick = (a) => a[randInt (0, a.length - 1)];

const defaults = () => ({ root: 48, seed: 2468, variation: 0, singer: 1, part: [1, 1, 1, 1], source: 1, bpm: 40, newSeed: 0,
    once: 0, startBar: 1, bowLength: 100, swell: 0, depth: 100 });
const randomSettings = () => Object.assign (defaults(), {
    root: randInt (36, 64), seed: randInt (1000, 9999), variation: pick ([0, 1, 37, 100, randInt (0, 100)]),
    singer: rand() < 0.8 ? 1 : 0, part: [0, 0, 0, 0].map (() => (rand() < 0.85 ? 1 : 0)) });

const isGenerated = (s) => s.mode !== undefined && s.mode < 5;
// every control of the script but the Seed (which New Seed changes inside the script)
const scriptControls = (s) => Object.assign ({ 'Harmonic Mode': isGenerated (s) ? s.mode : 5, 'Root Pitch': s.root,
    'Cold Song Variation': s.variation, 'Singer (Ch 5)': s.singer ? 0 : 1 }, s.g === undefined ? {} : {
    'Phrase Length': s.g.phraseLength, 'Rhythmic Style': s.g.style, 'Suspensions': s.g.suspensions,
    'Cross-Relation / Chromatic': s.g.chromatic, 'Ornaments': s.g.ornaments, 'Passing Notes': s.g.passing,
    'Picardy Third %': s.g.picardy, 'Hemiola % (3/4 only)': s.g.hemiola, 'Lock Ground Bass': s.g.lockBass,
    'Lock Inner Voice': s.g.lockInner, 'Lock Upper Voice': s.g.lockUpper, 'Mutation % (Locked)': s.g.mutation,
    'Ground Source': s.g.wander, 'Pool Size': s.g.poolSize, 'Change Ground Every': s.g.changeEvery, 'Form': s.g.form,
    'Time Feel': s.g.timeFeel });
const scriptParams = (s) => Object.assign (scriptControls (s), { 'Seed': s.seed });

// The approved fixes to the generated modes, as replacements in the script's text.
const FIX = {
    e: [['state.cycleIndex = -1; state.phraseCount = 0; return;',
         'state.cycleIndex = -1; state.phraseCount = 0; state.signature = ""; return;']],
    f: [['for (var currentCycle = firstCycle; currentCycle <= lastCycle; currentCycle++) {',
         'for (var currentCycle = firstCycle; currentCycle <= lastCycle; currentCycle++) { if (currentCycle < 0) continue;']],
    g: [['timeFeel, seed, GetParameter("Cold Song Variation")]', 'timeFeel, seed, coldSong ? GetParameter("Cold Song Variation") : 0]']],
    h: [['var keepBass = lockBass && state.bassPhrase.length > 0, keepInner = lockInner && state.innerPhrase.length > 0, keepUpper = lockUpper && state.upperPhrase.length > 0; if (!lockBass) state.ground = -1; if (!lockBass && !lockInner && !lockUpper) state.plan = null;',
         'var lockKey = [modeIdx, beatsPerPhrase, timeFeel, usePool].join(","), released = state.lockKey !== lockKey; ' +
         'var holdBass = lockBass && !released, holdInner = lockInner && !released, holdUpper = lockUpper && !released; ' +
         'if (!released && rootPitch !== state.lockRoot) { var moved = rootPitch - state.lockRoot; [[holdBass, state.bassPhrase], [holdInner, state.innerPhrase], [holdUpper, state.upperPhrase]].forEach(function (h) { if (h[0]) h[1].forEach(function (n) { n.pitch = clampMidi(n.pitch + moved); if (n.home !== undefined) n.home = clampMidi(n.home + moved); }); }); } ' +
         'state.lockKey = lockKey; state.lockRoot = rootPitch; ' +
         'var keepBass = holdBass && state.bassPhrase.length > 0, keepInner = holdInner && state.innerPhrase.length > 0, keepUpper = holdUpper && state.upperPhrase.length > 0; if (!holdBass) state.ground = -1; if (!holdBass && !holdInner && !holdUpper) state.plan = null;']] };
const ALL_FIXES = [...FIX.e, ...FIX.f, ...FIX.g, ...FIX.h];

// A scenario: a list of steps { s: settings, from, n, hostBpm, playing, loop } built by the helpers below.
const PSR = 48000;
const beatsPer = (bpm) => bpm / (60 * PSR);

// ---- the reference: the script, run over the same blocks -----------------------------------------------------------
function scriptNotes (steps, patches)
{
    if (patches === undefined) patches = steps.some ((st) => isGenerated (st.s)) ? ALL_FIXES : [];
    const h = makeHost (scriptParams (steps[0].s), patches);
    const notes = [];
    let prevSeed = steps[0].s.seed;
    for (const st of steps) {
        const s = st.s;
        Object.assign (h.params, scriptControls (s));
        if (s.seed !== prevSeed) { h.params['Seed'] = s.seed; prevSeed = s.seed; }
        if (st.pressNewSeed) h.params['Force New Seed'] = 1;
        const mark = h.out.length;
        if (st.playing === false) { h.stop(); h.out.length = mark; continue; }
        const from = st.sFrom + 1, to = from + st.n * beatsPer (st.hostBpm);
        h.block (from, to, st.loop ? { cycling: true, left: st.loop[0] + 1, right: st.loop[1] + 1 } : {});
        const fresh = h.out.slice (mark).filter ((e) => ! e.immediate);
        for (let i = 0; i < fresh.length; i += 2) {
            const on = fresh[i], off = fresh[i + 1];
            if (! on.on || off.on || on.pitch !== off.pitch || on.channel !== off.channel) throw new Error ('script events not in pairs');
            if (on.channel <= 4 && ! s.part[on.channel - 1]) continue;
            notes.push ({ on: on.beat - 1, off: off.beat - 1, ch: on.channel, p: on.pitch, v: on.velocity, start: st.sFrom, looped: !! st.loop });
        }
    }
    return notes;
}

// ---- the engine -----------------------------------------------------------------------------------------------------
function engineInput (steps)
{
    const lines = ['S'];
    for (const st of steps) {
        const s = st.s;
        const g = s.g;
        const composed = isGenerated (s) ? ` ${s.mode} ${g.phraseLength} ${g.style} ${g.suspensions} ${g.chromatic} ${g.ornaments} ${g.passing} ${g.picardy} ${g.hemiola} ${g.lockBass} ${g.lockInner} ${g.lockUpper} ${g.mutation} ${g.wander} ${g.poolSize} ${g.changeEvery} ${g.form} ${g.timeFeel}` : '';
        lines.push (`P ${s.root} ${s.seed} ${s.variation} ${s.singer} ${s.part.join (' ')} ${s.source} ${s.bpm} ${s.newSeed} ${s.once} ${s.startBar} ${s.bowLength} ${s.swell} ${s.depth}${composed}`);
        lines.push (`B ${st.playing === false ? 0 : 1} 1 ${st.ppq} ${st.hostBpm} ${st.n} ${st.loop ? 1 : 0} ${st.loop ? st.loop[0] : 0} ${st.loop ? st.loop[1] : 0}`);
    }
    lines.push ('E');
    return lines;
}
// A batch at a time, so the whole run fits in the memory Node allows itself on the Mac build machines.
function engineRun (scenarios)
{
    const all = [];
    for (let i = 0; i < scenarios.length; i += 100) all.push (...engineBatch (scenarios.slice (i, i + 100)));
    return all;
}
function engineBatch (scenarios)
{
    const input = [];
    for (const sc of scenarios) input.push (...engineInput (sc.steps));
    const r = spawnSync (dump, { input: input.join ('\n') + '\n', encoding: 'utf8', maxBuffer: 1 << 30 });
    if (r.status !== 0) { console.error ('engine failed', r.status, r.stdout.slice (-500), r.stderr); process.exit (1); }
    const all = [];
    let notes = [], open = new Map(), count = 0, controls = [], level = {};
    for (const line of r.stdout.split ('\n')) {
        if (line === 'E') { all.push ({ notes, controls, stillOn: count }); notes = []; controls = []; level = {}; open = new Map(); count = 0; continue; }
        if (! line) continue;
        if (line[0] === 'C') {
            const [, beat, ch, cc, v] = line.split (' ').map (Number);
            controls.push ({ beat, ch, cc, v }); level[ch] = v;
            continue;
        }
        const [on, beat, ch, p, v] = line.split (' ').map (Number);
        const key = ch * 128 + p;
        if (on) {
            if (open.has (key)) throw new Error ('engine started a note twice');
            const n = { on: beat, off: null, ch, p, v, level: level[ch] };
            open.set (key, n); notes.push (n); ++count;
        } else {
            const n = open.get (key);
            if (! n) throw new Error ('engine ended a note that was not on');
            n.off = beat; open.delete (key); --count;
        }
    }
    return all;
}

// The plugin's rule for a note that starts again while it is still sounding: the first one ends there.
// (Notes of one pitch on one channel are listed in the order they are played, also round a cycle.)
function cutOverlaps (notes)
{
    const last = new Map(), lap = {}, latest = {};
    for (const n of notes) {
        // a channel's notes come in the order they are played, so one that is earlier than the last has gone round the cycle
        if (n.looped && n.on < latest[n.ch] - 1e-9) lap[n.ch] = (lap[n.ch] || 0) + 1;
        latest[n.ch] = n.on;
        const key = `${lap[n.ch] || 0} ${n.ch} ${n.p}`, before = last.get (key);
        if (before && before.on < n.on && before.off > n.on) before.off = n.on;   // not across a jump back
        last.set (key, n);
    }
    return notes;
}

const fmt = (n) => `${n.on.toFixed (6)} ${n.off === null ? '?' : n.off.toFixed (6)} ch${n.ch} p${n.p} v${n.v}`;
const list = (notes, until) => notes.filter ((n) => n.on < until).map (fmt).sort();

let failures = 0, compared = 0, scenarioCount = 0;
function fail (msg) { if (++failures <= 25) console.log ('FAIL ' + msg); }
function same (name, a, b)
{
    ++scenarioCount;
    compared += a.length;
    if (a.length === b.length && a.every ((x, i) => x === b[i])) return true;
    const sa = new Set (a), sb = new Set (b);
    fail (`${name}: script ${a.length} notes, engine ${b.length}; only script [${a.filter ((x) => ! sb.has (x)).slice (0, 3).join (' | ')}] only engine [${b.filter ((x) => ! sa.has (x)).slice (0, 3).join (' | ')}]`);
    return false;
}

// ---- building blocks of time ------------------------------------------------------------------------------------------
// Steps from `start` for `beats` quarter notes. source 1 = Follow Logic (position = Logic's), 0 = own clock.
function walk (s, opts = {})
{
    const { start = 0, beats = 146, hostBpm = 120, minN = 64, maxN = 4096, loop = null, change = null, split = false } = opts;
    const steps = [];
    let ppq = start, own = 0, s0 = s, done = 0;
    while (done < beats) {
        if (change && rand() < change.chance) s0 = change.apply (s0);
        const bpmUsed = s0.source === 1 ? hostBpm : s0.bpm;
        let n = randInt (minN, maxN);
        const len = n * beatsPer (bpmUsed);
        const hb = hostBpm;
        const st = { s: s0, n, hostBpm: s0.source === 1 ? hb : hb, ppq, playing: true, loop };
        if (s0.source === 1) {
            st.sFrom = ppq;
            if (split && loop && ppq + len > loop[1] + 1e-7) {     // Logic cutting its block at the cycle's edge
                const first = Math.round ((loop[1] - ppq) / beatsPer (hostBpm));
                steps.push (Object.assign ({}, st, { n: first }));
                steps.push (Object.assign ({}, st, { n: Math.max (1, n - first), ppq: loop[0], sFrom: loop[0] }));
                ppq = loop[0] + Math.max (1, n - first) * beatsPer (hostBpm);
                done += len;
                continue;
            }
            steps.push (st);
            ppq += len;
            if (loop && ppq >= loop[1] - 1e-7) ppq = loop[0] + Math.max (0, ppq - loop[1]);
        } else {
            st.sFrom = own;                       // the script's beats are the plugin's own clock
            steps.push (st);
            own += len;
            ppq += n * beatsPer (hostBpm);        // Logic's position runs at its own tempo and is ignored
        }
        done += len;
    }
    return steps;
}
const forScript = (steps) => steps.map ((st) => (st.s.source === 0 ? Object.assign ({}, st, { hostBpm: st.s.bpm, loop: null }) : st));

// ---- 1. whole passes, many seeds and settings ------------------------------------------------------------------------
const scenarios = [];
const add = (name, steps, until, reference) => scenarios.push ({ name, steps, until, reference: reference || (() => cutOverlaps (scriptNotes (forScript (steps)))) });

add ('defaults, Follow Logic', walk (defaults(), { beats: 290 }), 288);
add ('defaults, own BPM 40', walk (Object.assign (defaults(), { source: 0, bpm: 40 }), { beats: 146, hostBpm: 87, minN: 1024, maxN: 8192 }), 144);
for (let i = 0; i < 60; ++i) add (`follow ${i}`, walk (randomSettings(), { maxN: 8192, hostBpm: pick ([40, 87, 120, 200]), minN: 512 }), Math.min (144, 30 + 2 * i));
for (let i = 0; i < 60; ++i) add (`own ${i}`, walk (Object.assign (randomSettings(), { source: 0, bpm: randInt (20, 200) }), { maxN: 8192, minN: 1024, hostBpm: pick ([40, 87, 120]) }), 144);
for (let i = 0; i < 40; ++i) add (`whole piece ${i}`, walk (randomSettings(), { beats: 146, minN: 2048, maxN: 8192, hostBpm: 200 }), 144);

// ---- 2. settings moved while playing ---------------------------------------------------------------------------------
const moves = { chance: 0.03, apply: (s) => {
    const n = Object.assign ({}, s, { part: s.part.slice() });
    switch (randInt (0, 4)) {
        case 0: n.root = randInt (36, 64); break;
        case 1: n.seed = randInt (1000, 9999); break;
        case 2: n.variation = randInt (0, 100); break;
        case 3: n.singer = 1 - n.singer; break;
        default: { const k = randInt (0, 3); n.part[k] = 1 - n.part[k]; }
    }
    return n;
} };
for (let i = 0; i < 60; ++i) add (`moving controls ${i}`, walk (randomSettings(), { change: moves, minN: 64, maxN: 2048 }), 144);

// ---- 3. Logic's cycle, the block straddling its edge or cut there -----------------------------------------------------
for (let i = 0; i < 40; ++i) {
    const left = 4 * randInt (0, 40), len = 4 * randInt (1, 9);
    const s = randomSettings();
    const saved = rng;
    const straddle = walk (s, { start: left, beats: len * 3.5, loop: [left, left + len], minN: 128, maxN: 2048 });
    // a little inside the last lap, so both have ended their notes
    add (`cycle ${i}`, straddle, 1e9, null);
    scenarios[scenarios.length - 1].name = `cycle ${i}`;
    const sc = scenarios[scenarios.length - 1];
    sc.trim = 1;
    rng = saved;
    const cut = walk (s, { start: left, beats: len * 3.5, loop: [left, left + len], minN: 128, maxN: 2048, split: true });
    add (`cycle cut at the edge ${i}`, cut, 1e9, () => cutOverlaps (scriptNotes (straddle)));
    scenarios[scenarios.length - 1].trim = 2;   // the two cut their last block differently
}

// ---- 4. New Seed ------------------------------------------------------------------------------------------------------
for (let i = 0; i < 20; ++i) {
    const s = Object.assign (randomSettings(), { variation: randInt (20, 100) });
    const steps = walk (s, { beats: 60, minN: 512, maxN: 2048 });
    const at = randInt (3, Math.floor (steps.length / 2));
    steps[at].pressNewSeed = true;
    for (let k = at; k < steps.length; ++k) steps[k].s = Object.assign ({}, steps[k].s, { newSeed: 1 });
    add (`new seed ${i}`, steps, 56);
}

// ---- 5. the approved fixes --------------------------------------------------------------------------------------------
const ideal = (s, beats = 40) => scriptNotes (forScript (walk (s, { beats, minN: 700, maxN: 701 })));
const fixes = [];
{   // a: the first block starts 0.015 quarter notes after bar 1
    const s = Object.assign (defaults(), { variation: 50 });
    const late = walk (s, { start: 0.015, beats: 40, minN: 512, maxN: 1024 });
    add ('fix a: late first block', late, 32, () => ideal (s));
    fixes.push (['a', scriptNotes (late).filter ((n) => n.on === 0).length === 0, 'the script loses the notes on beat 1']);
}
for (const source of [1, 0]) {   // b: a count-in, first Play and Play after a Stop
    const s = Object.assign (defaults(), { source, bpm: 40, variation: 30 });
    const countIn = () => {
        const steps = [];
        for (let ppq = -4; ppq < 40; ppq += 1000 * beatsPer (40)) steps.push ({ s, n: 1000, hostBpm: 40, ppq, sFrom: ppq, playing: true });
        return steps;
    };
    const stop = { s, n: 1000, hostBpm: 40, ppq: 0, sFrom: 0, playing: false };
    const twice = [...countIn(), stop, ...countIn()];
    const want = () => { const one = ideal (s); return [...one.filter ((n) => n.on < 32), ...one.filter ((n) => n.on < 32)]; };
    ++scenarioCount;
    const [got] = engineRun ([{ steps: twice }]);
    const a = list (want(), 32), b = list (got.notes, 32);
    // the own clock starts inside a block, so its notes sit on the same beats but the block edges differ
    same (`fix b: count-in, ${source ? 'Follow Logic' : 'own BPM'}, twice`, a, b);
    if (got.notes.some ((n) => n.on < 0)) fail ('fix b: the engine played before bar 1');
    const early = scriptNotes (countIn()).filter ((n) => n.on < 0).length;
    const afterStop = scriptNotes (twice).filter ((n) => n.on < 0).length;
    if (source === 1) fixes.push (['b', early > 0 && afterStop > early, `the script plays ${early} notes before bar 1, and more after a Stop`]);
}
{   // d: blocks ending a hair past the start of a 4-bar phrase
    const s = Object.assign (defaults(), { variation: 20 });
    const steps = [];
    let ppq = 0;
    while (ppq < 70) {
        const edge = (Math.floor (ppq / 16) + 1) * 16;
        let n = Math.min (2000, Math.ceil ((edge - ppq) / beatsPer (120)));
        if (n < 1) n = 1;
        steps.push ({ s, n, hostBpm: 120, ppq, sFrom: ppq, playing: true });
        ppq += n * beatsPer (120);
        if (Math.abs (ppq - edge) < 1e-9) {               // end this block a hair past the edge
            steps[steps.length - 1].sFrom = steps[steps.length - 1].ppq;
            ppq = edge + 2e-10;
        }
    }
    // the script's block end is given exactly, as Logic would
    const h = makeHost (scriptParams (s));
    for (let i = 0; i < steps.length; ++i) {
        const from = steps[i].ppq + 1, to = (i + 1 < steps.length ? steps[i + 1].ppq : steps[i].ppq + 1) + 1;
        h.block (from, to);
    }
    const scriptHas = new Set (h.out.filter ((e) => e.on).map ((e) => e.beat.toFixed (3)));
    add ('fix d: blocks ending just past a phrase start', steps, 64, () => ideal (s, 72));
    fixes.push (['d', ! scriptHas.has ('17.000') || ! scriptHas.has ('33.000'), 'the script skips a downbeat']);
}
{   // c: kept: Seed changes nothing at Variation 0
    const a = list (scriptNotes (walk (defaults(), { beats: 146, minN: 4000, maxN: 4001 })), 144);
    const s2 = Object.assign (defaults(), { seed: 7777 });
    add ('c: another seed at Variation 0', walk (s2, { beats: 146, minN: 512, maxN: 4096 }), 144,
         () => scriptNotes (walk (defaults(), { beats: 146, minN: 4000, maxN: 4001 })));
    fixes.push (['c', a.length > 1000, 'kept as it is']);
}

// ---- 6 to 9. milestone 2 -------------------------------------------------------------------------------------------
const older = scenarios.length;       // everything above is what 0.1.0 was tested with: it must come out as it did then

// The script, started (startBar - 1) bars later, with its beats brought back.
function laterScript (steps, startBar)
{
    const off = 4 * (startBar - 1);
    return scriptNotes (forScript (steps).map ((st) => Object.assign ({}, st, { sFrom: st.sFrom + off })))
        .map ((n) => Object.assign (n, { on: n.on - off, off: n.off - off }));
}
const longer = (notes, percent) => notes.map ((n) => Object.assign (n, { off: n.on + (n.off - n.on) * percent / 100 }));
const extraSettings = (source, extra) => Object.assign (randomSettings(), source ? {} : { source: 0, bpm: randInt (20, 200) }, extra);

for (let i = 0; i < 48; ++i) {      // From Bar, both tempo settings, round the repeat
    const startBar = i < 4 ? [2, 9, 36, 36][i] : randInt (1, 36);
    const s = extraSettings (i % 2, { startBar });
    const steps = walk (s, { beats: 160, minN: 1024, maxN: 8192, hostBpm: pick ([40, 87, 120]) });
    add (`from bar ${startBar} #${i}`, steps, 156, () => cutOverlaps (laterScript (steps, startBar)));
}
for (let i = 0; i < 48; ++i) {      // Bow Length
    const bowLength = i < 6 ? [25, 25, 139, 140, 200, 200][i] : randInt (25, 200);
    const s = extraSettings (i % 2, { bowLength });
    const steps = walk (s, { beats: 146, minN: 1024, maxN: 8192, hostBpm: pick ([40, 87, 120]) });
    add (`bow ${bowLength} #${i}`, steps, 144, () => cutOverlaps (longer (scriptNotes (forScript (steps)), bowLength)));
}
for (let i = 0; i < 24; ++i) {      // Play Once: nothing after bar 36, however long Logic runs on
    const startBar = i < 2 ? 1 : randInt (1, 36);
    const end = 4 * (37 - startBar);
    const s = extraSettings (i % 2, { once: 1, startBar });
    const steps = walk (s, { beats: end + 60, minN: 1024, maxN: 8192, hostBpm: 120 });
    add (`once from ${startBar} #${i}`, steps, 1e9, () => cutOverlaps (laterScript (steps, startBar)).filter ((n) => n.on < end));
}
for (let i = 0; i < 12; ++i) {      // Own BPM: Once chosen during the second time through finishes that time
    const s = Object.assign (randomSettings(), { source: 0, bpm: randInt (60, 200) });
    const steps = walk (s, { beats: 330, minN: 1024, maxN: 4096 });
    const at = 150 + 10 * i;
    for (const st of steps) if (st.sFrom >= at) st.s = Object.assign ({}, st.s, { once: 1 });
    add (`once chosen at ${at}`, steps, 1e9, () => cutOverlaps (scriptNotes (forScript (steps))).filter ((n) => n.on < 288));
}
const swells = [];
for (let i = 0; i < 36; ++i) {      // Swell: the notes do not change
    const s = extraSettings (i % 2, { swell: 1 + (i % 3), depth: i < 6 ? 100 : pick ([0, 25, 50, 100]), startBar: i < 6 ? 1 : randInt (1, 36) });
    const steps = walk (s, { beats: 146, minN: 256, maxN: 8192, hostBpm: pick ([40, 87, 120]) });
    swells.push ({ index: scenarios.length, s });
    add (`swell ${i}`, steps, 144, () => cutOverlaps (laterScript (steps, s.startBar)));
}

// ---- 10. milestone 3: the five generated modes ----------------------------------------------------------------------
const cold = scenarios.length;        // everything above is what 0.2.0 was tested with: it must come out as it did then

const barsOf = (s) => [2, 4, 8][s.g.phraseLength];
const barOf = (s) => (s.g.timeFeel === 0 ? 4 : 3);
const phraseOf = (s) => barsOf (s) * barOf (s);
const gDefaults = () => ({ phraseLength: 1, style: 0, suspensions: 65, chromatic: 35, ornaments: 40, passing: 30, picardy: 50,
    hemiola: 50, lockBass: 0, lockInner: 0, lockUpper: 0, mutation: 0, wander: 0, poolSize: 1, changeEvery: 1, form: 1, timeFeel: 0 });
const amount = () => pick ([0, 100, randInt (0, 100), randInt (0, 100), randInt (0, 100)]);
const chance = (p) => (rand() < p ? 1 : 0);
const randomG = () => ({ phraseLength: randInt (0, 2), style: randInt (0, 2), suspensions: amount(), chromatic: amount(),
    ornaments: amount(), passing: amount(), picardy: amount(), hemiola: amount(), lockBass: chance (0.12),
    lockInner: chance (0.12), lockUpper: chance (0.12), mutation: pick ([0, 0, 25, 50, randInt (0, 50)]),
    wander: chance (0.3), poolSize: chance (0.6), changeEvery: randInt (0, 2), form: chance (0.6), timeFeel: pick ([0, 0, 1, 2]) });
const generated = (extra = {}, g = {}) => Object.assign (defaults(), { mode: 0, g: Object.assign (gDefaults(), g) }, extra);
const randomGenerated = (extra = {}, g = {}) => Object.assign (randomSettings(), { mode: randInt (0, 4), g: Object.assign (randomG(), g) }, extra);
const own = (source) => (source ? {} : { source: 0, bpm: randInt (40, 200) });
const playedByScript = (steps) => cutOverlaps (scriptNotes (forScript (steps)));
const addG = (name, steps, until, reference) => add (name, steps, until, reference || (() => playedByScript (steps)));

for (let mode = 0; mode < 5; ++mode) {
    addG (`mode ${mode} defaults, Follow Logic`, walk (generated ({ mode }), { beats: 210 }), 208);
    addG (`mode ${mode} defaults, own BPM`, walk (generated ({ mode, source: 0, bpm: 40 }), { beats: 82, hostBpm: 87, minN: 1024, maxN: 8192 }), 80);
}
for (let i = 0; i < 500; ++i) {      // any settings, several phrases
    const s = randomGenerated (own (i % 2));
    const beats = phraseOf (s) * randInt (5, 10);
    addG (`composed ${i}`, walk (s, { beats: beats + 4, minN: 512, maxN: 8192, hostBpm: pick ([87, 120, 200]) }), beats);
}

const movesG = { chance: 0.03, apply: (s) => {
    const n = Object.assign ({}, s, { part: s.part.slice(), g: Object.assign ({}, s.g) });
    const g = randomG();
    const key = pick (Object.keys (g));
    switch (randInt (0, 7)) {
        case 0: n.root = pick ([Math.min (64, n.root + 1), Math.max (36, n.root - 2), randInt (36, 64)]); break;
        case 1: n.seed = randInt (1000, 9999); break;
        case 2: { if (rand() < 0.4) n.mode = randInt (0, 4); else n.variation = randInt (0, 100); break; }
        case 3: { const k = pick (['lockBass', 'lockInner', 'lockUpper']); n.g[k] = 1 - n.g[k]; break; }
        case 4: { const k = randInt (0, 2); n.part[k] = 1 - n.part[k]; break; }
        default: n.g[key] = g[key];
    }
    return n;
} };
for (let i = 0; i < 300; ++i)
    addG (`moving composing controls ${i}`, walk (randomGenerated (own (i % 3)), { beats: 150, change: movesG, minN: 256, maxN: 8192, hostBpm: 120 }), 144);

// In and out of Cold Song while playing.
for (let i = 0; i < 40; ++i) {
    let s = randomGenerated();
    const to = { chance: 0.015, apply: (x) => Object.assign ({}, x, { mode: x.mode === 5 ? randInt (0, 4) : 5 }) };
    addG (`in and out of Cold Song ${i}`, walk (s, { beats: 140, change: to, minN: 512, maxN: 4096, hostBpm: 120 }), 136);
}

// Logic's cycle: one phrase (it repeats), or several (new music on every lap), the block straddling the edge or cut there.
for (let i = 0; i < 60; ++i) {
    const s = randomGenerated ({}, i % 2 ? { lockBass: 0, lockInner: 0, lockUpper: 0 } : {});
    const bar = barOf (s);
    const left = bar * randInt (0, 24), len = i < 30 ? phraseOf (s) : bar * randInt (1, 12);
    const saved = rng;
    const straddle = walk (s, { start: left, beats: len * 3.5, loop: [left, left + len], minN: 128, maxN: 2048 });
    addG (`composed cycle ${i}`, straddle, 1e9);
    scenarios[scenarios.length - 1].trim = 1;
    rng = saved;
    const cut = walk (s, { start: left, beats: len * 3.5, loop: [left, left + len], minN: 128, maxN: 2048, split: true });
    addG (`composed cycle cut at the edge ${i}`, cut, 1e9, () => playedByScript (straddle));
    scenarios[scenarios.length - 1].trim = 2;
}

for (let i = 0; i < 40; ++i) {      // New Seed
    const s = randomGenerated (own (i % 2), i % 4 ? { lockBass: 0, lockInner: 0, lockUpper: 0 } : {});
    const beats = phraseOf (s) * 7;
    const steps = walk (s, { beats: beats + 4, minN: 512, maxN: 2048, hostBpm: 120 });
    const at = randInt (3, Math.floor (steps.length / 2));
    steps[at].pressNewSeed = true;
    for (let k = at; k < steps.length; ++k) steps[k].s = Object.assign ({}, steps[k].s, { newSeed: 1 });
    addG (`composed new seed ${i}`, steps, beats);
}

// From Bar: the script is first given the bars before in one silent block, then played from there.
function composedLater (steps, offset)
{
    const played = forScript (steps).map ((st) => Object.assign ({}, st, { sFrom: st.sFrom + offset }));
    const first = steps[0].sFrom;
    const before = offset > 0 ? [{ s: steps[0].s, n: PSR, hostBpm: offset * 60, sFrom: first, playing: true }] : [];
    return scriptNotes ([...before, ...played])
        .filter ((n) => ! (offset > 0 && n.start === first))          // the silent block's notes are not heard
        .map ((n) => Object.assign (n, { on: n.on - offset, off: n.off - offset }))
        .filter ((n) => n.on >= first - 1e-6);
}
for (let i = 0; i < 80; ++i) {
    const startBar = i < 4 ? [2, 5, 9, 36][i] : randInt (1, 36);
    const s = randomGenerated (Object.assign ({ startBar }, own (i % 2)));
    const offset = barOf (s) * (startBar - 1);
    const beats = phraseOf (s) * 5;
    const start = i % 8 === 3 ? phraseOf (s) * randInt (1, 6) : 0;
    const steps = walk (s, { start, beats: beats + 4, minN: 1024, maxN: 8192, hostBpm: pick ([87, 120]) });
    const firstBeat = steps[0].sFrom;
    addG (`composed from bar ${startBar} #${i}`, steps, firstBeat + beats, () => cutOverlaps (composedLater (steps, offset)));
}
for (let i = 0; i < 60; ++i) {      // Bow Length
    const bowLength = i < 6 ? [25, 25, 139, 140, 200, 200][i] : randInt (25, 200);
    const s = randomGenerated (Object.assign ({ bowLength }, own (i % 2)));
    const beats = phraseOf (s) * 5;
    const steps = walk (s, { beats: beats + 4, minN: 1024, maxN: 8192, hostBpm: 120 });
    addG (`composed bow ${bowLength} #${i}`, steps, beats, () => cutOverlaps (longer (scriptNotes (forScript (steps)), bowLength)));
}
for (let i = 0; i < 40; ++i) {      // Play Once: a round of four phrases, however long Logic runs on
    const startBar = i < 10 ? 1 : randInt (1, 36);
    const s = randomGenerated (Object.assign ({ once: 1, startBar }, own (i % 2)));
    const offset = barOf (s) * (startBar - 1);
    const composedByThen = Math.floor (offset / phraseOf (s)) + 1;
    const end = Math.ceil (composedByThen / 4) * 4 * phraseOf (s) - offset;
    const steps = walk (s, { beats: end + 3 * phraseOf (s), minN: 1024, maxN: 8192, hostBpm: 120 });
    addG (`composed once from bar ${startBar} #${i}`, steps, 1e9, () => cutOverlaps (composedLater (steps, offset)).filter ((n) => n.on < end - 1e-6));
}
const composedSwells = [];
for (let i = 0; i < 60; ++i) {      // Swell: the notes do not change
    const s = randomGenerated (Object.assign ({ swell: 1 + (i % 3), depth: i < 30 ? 100 : pick ([0, 25, 50, 100]) }, own (i % 2)), { wander: i % 2 ? 1 : 0 });
    const beats = phraseOf (s) * 5;
    const steps = walk (s, { beats: beats + 4, minN: 256, maxN: 8192, hostBpm: 120 });
    composedSwells.push ({ index: scenarios.length, s, beats });
    addG (`composed swell ${i}`, steps, beats);
}

// The controller starts soft where a chord starts: at the start of every phrase and at both chords of the cadence, and
// (Wandering) at every bass note; in between it rises to full. Only the three lit parts get it.
function checkComposedSwells (results)
{
    let looked = 0, highest = 0;
    for (const { index, s, beats } of composedSwells) {
        const { notes, controls } = results[index];
        const cc = [0, 11, 1, 2][s.swell];
        const soft = 127 - (s.depth / 100) * 63;
        if (controls.some ((c) => c.cc !== cc)) fail (`composed swell: a controller other than CC ${cc}`);
        for (let ch = 1; ch <= 5; ++ch) {
            const got = controls.filter ((c) => c.ch === ch);
            const lit = ch <= 3 && !! s.part[ch - 1];
            if ((got.length > 0) !== lit) fail (`composed swell: channel ${ch} is ${lit ? 'lit and got nothing' : 'unlit and got a controller'}`);
        }
        for (const c of controls) {
            if (c.v < Math.floor (soft) || c.v > 127) fail (`composed swell: value ${c.v} at depth ${s.depth}`);
            if (s.depth === 100) highest = Math.max (highest, c.v);
        }
        const phrase = phraseOf (s), bar = barOf (s);
        for (const n of notes) {
            if (n.ch !== 1 || n.on >= beats) continue;
            const rel = n.on - Math.floor ((n.on + 1e-6) / phrase) * phrase;
            const atStart = rel < 1e-6 || Math.abs (rel - (phrase - bar)) < 1e-6 || (s.g.wander === 1 && rel < phrase - bar - 0.001);
            if (! atStart) continue;
            ++looked;
            if (n.level === undefined || Math.abs (n.level - soft) > 1.6)
                fail (`composed swell: at beat ${n.on} the controller is ${n.level}, a chord starts there so ${soft.toFixed (1)} was expected`);
        }
    }
    if (looked < 300 || highest !== 127) fail (`composed swell: ${looked} chord starts looked at, highest ${highest}`);
    console.log (`composed swell: soft at ${looked} chord starts, full at ${highest}`);
}

// ---- 11. the approved fixes to the generated modes: the script as written has each fault, the engine does not ----------
const without = (fix) => Object.keys (FIX).filter ((k) => k !== fix).flatMap ((k) => FIX[k]);
const onList = (notes, until) => list (notes, until).join ('\n');
function composedFixes()
{
    const s = generated ({ mode: 0 });
    const stop = { s, n: 1000, hostBpm: 120, ppq: 0, sFrom: 0, playing: false };
    const once = walk (s, { beats: 66, minN: 1000, maxN: 1001 });
    const onceMusic = onList (scriptNotes (once), 64);
    {   // e: stopped during the second phrase, then played again
        const first = walk (s, { beats: 24, minN: 1000, maxN: 1001 }), again = walk (s, { beats: 34, minN: 1000, maxN: 1001 });
        const steps = [...first, stop, ...again];
        const [got] = engineRun ([{ steps }]);
        same ('fix e: Play, Stop, Play', list (scriptNotes (steps), 32), list (got.notes, 32));
        const second = scriptNotes (steps, without ('e')).slice (scriptNotes (first, without ('e')).length);
        fixes.push (['e', onList (second, 32) !== onList (scriptNotes (again), 32), 'as written, a second Play composes different music']);
    }
    {   // f: a count-in of one bar
        const steps = [];
        for (let ppq = -4; ppq < 66; ppq += 3000 * beatsPer (120)) steps.push ({ s, n: 3000, hostBpm: 120, ppq, sFrom: ppq, playing: true });
        const [got] = engineRun ([{ steps }]);
        same ('fix f: count-in', list (scriptNotes (steps), 64), list (got.notes, 64));
        fixes.push (['f', onList (scriptNotes (steps, without ('f')).filter ((n) => n.on >= 0), 64) !== onceMusic, 'as written, a count-in changes the music']);
    }
    {   // g: Variation moved during play
        const steps = walk (s, { beats: 66, minN: 1000, maxN: 1001 });
        const moved = steps.map ((st) => (st.sFrom >= 20 ? Object.assign ({}, st, { s: Object.assign ({}, st.s, { variation: 60 }) }) : st));
        const [got] = engineRun ([{ steps: moved }]);
        same ('fix g: Variation moved', list (scriptNotes (steps), 64), list (got.notes, 64));
        fixes.push (['g', onList (scriptNotes (moved, without ('g')), 64) !== onceMusic, 'as written, Cold Song Variation changes the music']);
    }
    {   // h: a locked bass, then the Key up one
        const a = generated ({ mode: 0 }, { lockBass: 1 }), b = generated ({ mode: 0, root: a.root + 1 }, { lockBass: 1 });
        const steps = walk (a, { beats: 66, minN: 1000, maxN: 1001 });
        const moved = steps.map ((st) => (st.sFrom >= 32 ? Object.assign ({}, st, { s: b }) : st));
        const bassAt = (notes, from) => notes.filter ((n) => n.ch === 1 && n.on >= from && n.on < from + 16).map ((n) => n.p);
        const [got] = engineRun ([{ steps: moved }]);
        same ('fix h: locked bass, Key up', list (scriptNotes (moved), 64), list (got.notes, 64));
        const before = bassAt (got.notes, 16), after = bassAt (got.notes, 48);
        if (before.length === 0 || before.map ((p) => p + 1).join() !== after.join()) fail (`fix h: the locked bass did not move with the Key (${before} then ${after})`);
        const raw = scriptNotes (moved, without ('h'));
        const kept = bassAt (raw, 48)[0] === bassAt (raw, 16)[0];     // (only its cadence is in the new key)
        // and from 4 bars to 8: as written the locked bass stays 4 bars long and leaves bars 5 to 7 empty
        const long = generated ({ mode: 0 }, { lockBass: 1, phraseLength: 2 });
        const grown = walk (a, { beats: 98, minN: 1000, maxN: 1001 }).map ((st) => (st.sFrom >= 32 ? Object.assign ({}, st, { s: long }) : st));
        const silent = (notes) => notes.filter ((n) => n.ch === 1 && n.on >= 80 && n.on < 92).length === 0;
        const [grew] = engineRun ([{ steps: grown }]);
        same ('fix h: 4 bars to 8 with the bass locked', list (scriptNotes (grown), 96), list (grew.notes, 96));
        if (silent (grew.notes)) fail ('fix h: the engine left the bass silent after 4 bars became 8');
        fixes.push (['h', kept && silent (scriptNotes (grown, without ('h'))), 'as written, a locked bass keeps the old key and goes silent in a longer phrase']);
    }
}

// The controller is where the script's loudness is, at every bass note (the bass carries the script's velocity as it
// is: 62 + 30 x the chord's rise or fall, + 8 on beats 1 and 3). It is set before the note, on every part alike.
function checkSwells (results)
{
    let looked = 0, lowest = 127, highest = 0;
    for (const { index, s } of swells) {
        const { notes, controls } = results[index];
        const cc = [0, 11, 1, 2][s.swell];
        if (controls.some ((c) => c.cc !== cc)) fail (`swell: a controller other than CC ${cc}`);
        const parts = [s.part[0], s.part[1], s.part[2], s.part[3], s.singer];
        for (let ch = 1; ch <= 5; ++ch) {
            const got = controls.filter ((c) => c.ch === ch);
            if ((got.length > 0) !== !! parts[ch - 1]) fail (`swell: channel ${ch} is ${parts[ch - 1] ? 'lit and got nothing' : 'unlit and got a controller'}`);
        }
        const first = controls.length ? controls[0].ch : 0;
        for (let ch = first + 1; ch <= 5; ++ch)
            if (parts[ch - 1] && controls.filter ((c) => c.ch === ch).map ((c) => `${c.beat} ${c.v}`).join () !==
                                controls.filter ((c) => c.ch === first).map ((c) => `${c.beat} ${c.v}`).join ())
                fail (`swell: channels ${first} and ${ch} differ`);
        for (const n of notes) {
            if (n.ch !== 1 || n.on >= 144) continue;
            const eighth = Math.round (n.on * 2) + 8 * (s.startBar - 1);
            const curve = (n.v - 62 - (eighth % 4 === 0 ? 8 : 0)) / 30;
            const want = 127 - (s.depth / 100) * 63 * (1 - curve);
            ++looked;
            if (n.level === undefined || Math.abs (n.level - want) > 1.6) fail (`swell: at beat ${n.on} the controller is ${n.level}, the script's loudness says ${want.toFixed (1)}`);
        }
        if (s.depth === 100) for (const c of controls) { lowest = Math.min (lowest, c.v); highest = Math.max (highest, c.v); }
    }
    if (looked < 1000 || lowest !== 64 || highest !== 127) fail (`swell: ${looked} notes looked at, values ${lowest} to ${highest}`);
    console.log (`swell: controller matches the script's loudness at ${looked} bass notes, ${lowest} to ${highest} at full depth`);
}

// What 0.1.0 sent for the runs it was tested with: every note-on in order with its length, channel, pitch, velocity.
const FINGERPRINT_010 = '40fdbdc116695b2c290cf158437fd13937662cc5d82c123687a23926ed81f5f5';
function checkAsBefore (results)
{
    const hash = require ('crypto').createHash ('sha256');
    let notes = 0, controls = 0;
    for (const r of results.slice (0, older)) {
        for (const n of r.notes) hash.update (fmt (n) + '\n');
        hash.update ('E\n');
        notes += r.notes.length;
        controls += r.controls.length;
    }
    const got = hash.digest ('hex');
    if (got !== FINGERPRINT_010) fail (`defaults: not what 0.1.0 played (fingerprint ${got})`);
    if (controls) fail (`defaults: ${controls} controller messages with Swell off`);
    console.log (`defaults: ${older} runs, ${notes} notes, the same as 0.1.0, no controller sent`);
}

// What 0.2.0 sent for everything it was tested with: every note and every controller message of Cold Song.
const FINGERPRINT_020 = 'c26c29c5584fbe377e1a6eef4bce13085032cc55e42104f64d21b9dc885d59cb';
function checkColdSong (results)
{
    const hash = require ('crypto').createHash ('sha256');
    for (const r of results.slice (0, cold)) {
        for (const n of r.notes) hash.update (fmt (n) + '\n');
        for (const c of r.controls) hash.update (`C ${c.beat} ${c.ch} ${c.cc} ${c.v}\n`);
        hash.update ('E\n');
    }
    const got = hash.digest ('hex');
    if (cold !== 493 || got !== FINGERPRINT_020) fail (`Cold Song: not what 0.2.0 played (${cold} runs, fingerprint ${got})`);
    else console.log (`Cold Song: ${cold} runs, notes and controllers the same as 0.2.0`);
}

// ---- run ----------------------------------------------------------------------------------------------------------------
const results = engineRun (scenarios);
if (results.length !== scenarios.length) { console.error ('engine answered', results.length, 'of', scenarios.length); process.exit (1); }
scenarios.forEach ((sc, i) => {
    let ref = sc.reference(), got = results[i].notes;
    let until = sc.until;
    if (sc.trim) {   // cycle scenarios: compare everything but the last block or two, in playing order
        const n = Math.min (ref.length, got.length) - 24;
        ref = ref.slice(); got = got.slice();
        const ordered = (x) => { const out = []; let lap = 0, prev = -1e9;
            for (const note of x) { if (note.on < prev - 1) ++lap; prev = note.on; out.push (`lap${lap} ${fmt (note)}`); }
            return out; };
        const a = ordered (ref).slice (0, n).sort(), b = ordered (got).slice (0, n).sort();
        same (sc.name, a, b);
        return;
    }
    same (sc.name, list (ref, until), list (got, until));
});
checkSwells (results);
checkComposedSwells (results);
checkAsBefore (results);
checkColdSong (results);
composedFixes();
for (const [name, ok, what] of fixes) {
    if (! ok) fail (`fix ${name}: the script did not show the expected behaviour (${what})`);
    else console.log (`fix ${name}: ${what}`);
}
console.log (`script comparison: ${scenarioCount} runs, ${compared} notes compared, ${failures} failed`);
process.exit (failures ? 1 : 0);
