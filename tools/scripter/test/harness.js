// A small stand-in for Logic's Scripter: just enough of the API to run the Scripter script block by block, with
// Logic's timing information (playing, block start and end in beats, cycle). Beats are Logic's: bar 1 beat 1 = 1.
'use strict';
const fs = require ('fs'), vm = require ('vm'), path = require ('path');
const SCRIPT = path.join (__dirname, '..', 'purcellian_consort_v8.js');
const SOURCE = fs.readFileSync (SCRIPT, 'utf8');
const compiled = new Map();

// The script, with some of its text replaced first (the approved fixes; the file itself is never changed). Each piece
// to be replaced must be in the script exactly once.
function compile (patches)
{
    const key = JSON.stringify (patches);
    if (! compiled.has (key)) {
        let source = SOURCE;
        for (const [find, replace] of patches) {
            if (source.split (find).length !== 2) throw new Error ('patch text not found exactly once: ' + find);
            source = source.replace (find, () => replace);
        }
        compiled.set (key, new vm.Script (source + '\n;this.__PP = PluginParameters;'));
    }
    return compiled.get (key);
}

function makeHost (settings = {}, patches = [])
{
    const code = compile (patches);
    let info = { playing: false }, now = 0;
    const out = [];              // { on, beat, channel, pitch, velocity, immediate }
    class NoteOn  { send () { out.push ({ on: true,  beat: now, channel: this.channel, pitch: this.pitch, velocity: this.velocity, immediate: true }); }
                    sendAtBeat (b) { out.push ({ on: true,  beat: b, channel: this.channel, pitch: this.pitch, velocity: this.velocity }); } }
    class NoteOff { send () { out.push ({ on: false, beat: now, channel: this.channel, pitch: this.pitch, velocity: 0, immediate: true }); }
                    sendAtBeat (b) { out.push ({ on: false, beat: b, channel: this.channel, pitch: this.pitch, velocity: 0 }); } }
    const ctx = { NoteOn, NoteOff, Math, console, Trace () {}, NeedsTimingInfo: false, GetTimingInfo: () => info };
    vm.createContext (ctx);
    code.runInContext (ctx);
    const params = {};
    for (const p of ctx.__PP) params[p.name] = p.defaultValue;
    Object.assign (params, settings);
    ctx.GetParameter = (n) => params[n];
    ctx.SetParameter = (n, v) => { params[n] = v; };
    return {
        out, params,
        block (from, to, opts = {}) {
            info = { playing: true, blockStartBeat: from, blockEndBeat: to,
                     cycling: !! opts.cycling, leftCycleBeat: opts.left || 1, rightCycleBeat: opts.right || 1 };
            now = from;
            ctx.ProcessMIDI();
        },
        stop () { info = { playing: false }; ctx.ProcessMIDI(); },
    };
}
module.exports = { makeHost };
