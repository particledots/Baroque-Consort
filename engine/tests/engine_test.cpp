// Engine tests: the data, the player's transport rules and a stuck-note fuzz. The note-for-note comparison with the
// Scripter script is tools/scripter/test/compare.js.

#include <baroque/Player.h>

#include <cmath>
#include <cstdio>
#include <map>
#include <random>
#include <tuple>
#include <utility>
#include <vector>

using namespace baroque;

static long long checks = 0;
static int failures = 0;

#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        ++checks;                                                          \
        if (! (cond)) {                                                    \
            if (++failures <= 30) {                                        \
                std::printf ("FAIL line %d: %s   ", __LINE__, #cond);      \
                std::printf (__VA_ARGS__);                                 \
                std::printf ("\n");                                        \
            }                                                              \
        }                                                                  \
    } while (0)

// Where a controller rests: CC 11 and CC 2 full, the mod wheel down.
static int restOf (int controller) { return controller == 1 ? 0 : 127; }

// An instrument listening: every start needs a free note, every end a sounding one, offsets in order. It remembers
// where every controller was left.
struct Instrument
{
    std::map<int, int> on;
    std::map<std::pair<int, int>, int> cc;     // channel and controller number -> value
    int moved() const { int n = 0; for (auto& c : cc) n += c.second != restOf (c.first.second) ? 1 : 0; return n; }
    void take (const std::vector<Event>& ev, int numSamples)
    {
        int last = 0;
        for (const auto& e : ev)
        {
            CHECK (e.offset >= last && e.offset < std::max (1, numSamples), "offset %d after %d in a block of %d", e.offset, last, numSamples);
            last = e.offset;
            if (e.controller >= 0)
            {
                CHECK (e.controller == 1 || e.controller == 2 || e.controller == 11, "controller %d", e.controller);
                CHECK (e.channel >= 1 && e.channel <= 5 && e.velocity >= 0 && e.velocity <= 127, "channel %d value %d", e.channel, e.velocity);
                cc[{ e.channel, e.controller }] = e.velocity;
                continue;
            }
            const int key = e.channel * 128 + e.note;
            if (e.on) { CHECK (! on.count (key), "started twice"); CHECK (e.velocity >= 1 && e.velocity <= 127, "velocity %d", e.velocity); on[key] = 1; }
            else      { CHECK (on.count (key), "ended without start"); on.erase (key); }
        }
    }
};

static std::vector<Event> block (Player& p, const HostBlock& h, const Settings& s, int n = 512, double sr = 48000.0)
{
    std::vector<Event> ev;
    p.process (sr, n, h, s, ev);
    return ev;
}
static HostBlock at (double ppq, double bpm = 120.0) { HostBlock h; h.playing = true; h.havePpq = true; h.ppq = ppq; h.bpm = bpm; return h; }
static int ons (const std::vector<Event>& v) { int n = 0; for (auto& e : v) n += e.on ? 1 : 0; return n; }

// Plays from where the player is for a number of quarter notes; returns everything it sent.
static std::vector<Event> playFor (Player& p, const Settings& s, double& ppq, double beats, Instrument* in = nullptr,
                                   int n = 1024, double bpm = 120.0)
{
    std::vector<Event> all;
    const double end = ppq + beats;
    while (ppq < end - 1.0e-9)
    {
        const auto ev = block (p, at (ppq, bpm), s, n);
        if (in != nullptr) in->take (ev, n);
        all.insert (all.end(), ev.begin(), ev.end());
        ppq += n * bpm / (60.0 * 48000.0);
    }
    return all;
}
static double lastOnBeat (const std::vector<Event>& v) { double b = -1.0; for (auto& e : v) if (e.on) b = e.beat; return b; }
static int ccs (const std::vector<Event>& v) { int n = 0; for (auto& e : v) n += e.controller >= 0 ? 1 : 0; return n; }

static void testFromBar()
{
    // the singer comes in on the second beat of bar 9, so starting there brings them in one beat after Play
    Player p; Settings s; s.startBar = 9;
    double early = 0.0;
    const auto opening = playFor (p, s, early, 1.25, nullptr, 1024, 40.0);
    bool sang = false;
    for (auto& e : opening) sang = sang || (e.on && e.channel == 5 && e.beat == 1.0);
    CHECK (sang && p.bar() == 9, "own clock starts at bar 9 (bar %d)", p.bar());
    block (p, HostBlock(), s);
    block (p, at (0.0), s);
    s.startBar = 1;
    double ppq = 0.0;
    playFor (p, s, ppq, 4.5, nullptr, 1024, 40.0);
    CHECK (p.bar() == 10, "Own BPM: a change while playing waits (bar %d)", p.bar());
    block (p, HostBlock(), s);
    CHECK (ons (block (p, at (0.0), s)) == 4 && p.bar() == 1, "and applies at the next Play");

    Player f; Settings fs; fs.tempoSource = kFollowLogic;
    block (f, at (0.0), fs);
    CHECK (f.bar() == 1, "bar %d", f.bar());
    fs.startBar = 9;
    block (f, at (4.0), fs);
    CHECK (f.bar() == 10, "Follow Logic: applies at once (Logic bar 2 is bar %d)", f.bar());
}

static void testOnce()
{
    for (int source = 0; source < 2; ++source)
        for (int startBar : { 1, 9, 36 })
        {
            Player p; Settings s; s.once = true; s.startBar = startBar; s.tempoSource = source; s.bpm = 120;
            Instrument in;
            double ppq = 0.0;
            const double end = 4.0 * (37 - startBar);
            const auto ev = playFor (p, s, ppq, end + 40.0, &in);
            CHECK (std::abs (lastOnBeat (ev) - (end - 0.5)) < 1.0e-9, "source %d from %d: last note at %f", source, startBar, lastOnBeat (ev));
            CHECK (in.on.empty() && p.bar() == 0, "source %d from %d: quiet after (bar %d)", source, startBar, p.bar());
            // back to Repeat: picks up in time
            s.once = false;
            const auto again = playFor (p, s, ppq, 8.0, &in);
            CHECK (ons (again) > 0 && again.front().beat >= end + 40.0 - 0.6, "Repeat again (%f)", again.empty() ? -1.0 : again.front().beat);
            // and Stop then Play starts over
            block (p, HostBlock(), s);
            s.once = true;
            CHECK (ons (block (p, at (0.0), s)) > 0 && p.bar() == startBar, "plays again (bar %d)", p.bar());
        }
    // Follow Logic: moving the playhead back plays it again
    Player f; Settings fs; fs.once = true; fs.tempoSource = kFollowLogic;
    CHECK (ons (block (f, at (144.0), fs)) == 0, "past the end: silent");
    CHECK (ons (block (f, at (140.0), fs)) > 0 && f.bar() == 36, "back in bar 36");
}

static void testBowLength()
{
    for (int percent : { 25, 100, 139, 200 })
    {
        Player p; Settings s; s.bowLength = percent; s.bpm = 120;
        for (int v = 1; v < 4; ++v) s.part[v] = false;
        s.singer = false;                                   // the bass alone: it starts again every eighth
        double ppq = 0.0;
        const auto ev = playFor (p, s, ppq, 4.0, nullptr, 64);
        double on = -1.0, off = -1.0;
        for (auto& e : ev)
        {
            if (e.on && on < 0.0) on = e.beat;
            if (! e.on && off < 0.0) off = e.beat;
        }
        const double want = std::min (0.5, 0.36 * percent / 100.0);      // the next note on the same pitch ends it
        CHECK (on == 0.0 && std::abs (off - want) < 1.0e-9, "bow %d%%: first note ends at %f, wanted %f", percent, off, want);
    }
}

static void testSwell()
{
    Instrument in;
    Player p; Settings s; s.bpm = 120;
    double ppq = 0.0;
    CHECK (ccs (playFor (p, s, ppq, 20.0, &in)) == 0, "Swell off: nothing sent");

    s.swell = kSwellCc11;
    in.take (block (p, HostBlock(), s), 512);
    auto first = block (p, at (0.0), s);
    CHECK (ccs (first) == 5 && first.front().controller == 11 && first.front().offset == 0, "the level is set before the first note (%d)", ccs (first));
    in.take (first, 512);
    ppq = 512 * 120.0 / (60.0 * 48000.0);
    playFor (p, s, ppq, 20.0, &in);
    CHECK (in.moved() > 0 || ! in.cc.empty(), "moving");

    // another controller: the old one goes back to rest
    s.swell = kSwellCc1;
    playFor (p, s, ppq, 1.0, &in);
    for (int ch = 1; ch <= 5; ++ch) CHECK ((in.cc[{ ch, 11 }] == 127), "CC 11 back to full on channel %d", ch);
    CHECK ((in.cc.count ({ 1, 1 }) == 1), "CC 1 sent");
    // a part unlit: its channel goes back, the others carry on
    s.part[2] = false;
    playFor (p, s, ppq, 1.0, &in);
    CHECK ((in.cc[{ 3, 1 }] == 0), "channel 3 back to rest, %d", in.cc[{ 3, 1 }]);
    s.part[2] = true;
    // bypass, Stop and Swell off all leave every controller at rest
    for (int how = 0; how < 3; ++how)
    {
        for (int kind : { kSwellCc11, kSwellCc1, kSwellCc2 })
        {
            s.swell = kind; s.muted = false;
            playFor (p, s, ppq, 0.3, &in);
            if (how == 0) { s.muted = true;       in.take (block (p, at (ppq), s), 512); }
            if (how == 1) { HostBlock stopped;    in.take (block (p, stopped, s), 512); }
            if (how == 2) { s.swell = kSwellOff;  in.take (block (p, at (ppq), s), 512); }
            CHECK (in.moved() == 0, "way %d, controller %d: %d channels left moved", how, kind, in.moved());
            s.muted = false;
        }
    }

    // Play Once: put back two quarter notes after the end, not before
    for (int kind : { kSwellCc11, kSwellCc1 })
    {
        Player q; Settings o; o.once = true; o.startBar = 36; o.swell = kind; o.bpm = 120;
        Instrument heard;
        double at0 = 0.0;
        const auto ev = playFor (q, o, at0, 12.0, &heard, 256);
        double rested = -1.0;
        for (auto& e : ev) if (e.controller >= 0 && e.velocity == restOf (e.controller) && e.beat >= 3.9) { rested = e.beat; break; }
        if (kind == kSwellCc1) CHECK (std::abs (rested - 6.0) < 0.05, "mod wheel back down at beat %f", rested);
        CHECK (heard.moved() == 0 && q.heldCount() == 0, "at rest after Play Once");
    }

    // the same controller messages however Logic cuts its blocks
    std::vector<std::tuple<double, int, int>> runs[2];
    for (int k = 0; k < 2; ++k)
    {
        Player q; Settings o; o.tempoSource = kFollowLogic; o.swell = kSwellCc2; o.variation = 80;
        double at0 = 0.0;
        for (auto& e : playFor (q, o, at0, 70.0, nullptr, k == 0 ? 64 : 3000))
            if (e.controller >= 0 && e.beat < 68.0) runs[k].push_back ({ e.beat, e.channel, e.velocity });
    }
    CHECK (runs[0].size() > 200 && runs[0] == runs[1], "%d and %d messages", (int) runs[0].size(), (int) runs[1].size());
}

static void testData()
{
    CHECK (kEighths == 288 && kBars == 36, "36 bars");
    Note notes[kMaxNotesPerEighth];
    int total = 0, firstSinger = -1;
    for (int i = 0; i < kEighths; ++i)
    {
        const int n = eighthNotes (i, 2468, 0, 0, notes);
        total += n;
        for (int k = 0; k < n; ++k) if (notes[k].voice == kSinger && firstSinger < 0) firstSinger = i;
    }
    CHECK (total == 1442, "one pass as written has %d notes", total);
    CHECK (firstSinger / 8 == 8, "the singer comes in at bar %d", firstSinger / 8 + 1);
    CHECK (deriveNextSeed (2468) == 9828, "next seed %d", deriveNextSeed (2468));
    // the most notes any eighth can make fits the buffer
    for (int i = 0; i < kEighths; ++i)
        for (int seed = 1000; seed < 1400; ++seed)
            CHECK (eighthNotes (i, seed, 100, 0, notes) <= kMaxNotesPerEighth, "too many notes");
}

static void testTransport()
{
    // Own BPM: Play starts at bar 1 wherever Logic is; Stop ends everything; Play starts again
    Player p; Settings s;
    auto a = block (p, at (64.25), s);
    CHECK (ons (a) == 4 && a.front().offset == 0 && a.front().beat == 0.0, "own clock starts the piece (%d notes)", ons (a));
    CHECK (p.bar() == 1, "bar %d", p.bar());
    HostBlock stopped;
    auto b = block (p, stopped, s);
    CHECK (ons (b) == 0 && (int) b.size() == 4 && p.heldCount() == 0 && p.bar() == 0, "stop ends the notes");
    CHECK (ons (block (p, at (8.0), s)) == 4, "and Play starts again");

    // Own BPM ignores a cycle and a moved playhead: the piece does not restart
    Player q;
    HostBlock h = at (0.0);
    h.looping = true; h.loopStart = 0.0; h.loopEnd = 4.0;
    int count = 0; double lastBeat = -1.0; bool backwards = false;
    double ppq = 0.0;
    for (int i = 0; i < 3000; ++i)
    {
        h.ppq = ppq;
        for (auto& e : block (q, h, s, 1024)) if (e.on) { ++count; backwards = backwards || e.beat < lastBeat; lastBeat = e.beat; }
        ppq += 1024 * 120.0 / (60.0 * 48000.0);
        if (ppq >= 4.0) ppq -= 4.0;
    }
    CHECK (! backwards && lastBeat > 30.0 && count > 100, "own clock runs on through Logic's cycle (to beat %f)", lastBeat);

    // Own BPM with a count-in: nothing before bar 1, then the piece exactly at bar 1
    Player r;
    std::vector<Event> first;
    double pos = -4.0; long long samples = 0, firstAt = -1;
    for (int i = 0; i < 1000 && firstAt < 0; ++i)
    {
        const auto ev = block (r, at (pos, 120.0), s, 500);
        for (auto& e : ev) if (e.on && firstAt < 0) firstAt = samples + e.offset;
        samples += 500; pos += 500 * 120.0 / (60.0 * 48000.0);
    }
    CHECK (std::llabs (firstAt - 96000) <= 1, "count-in of 4 beats at 120: first note at sample %lld, wanted 96000", firstAt);

    // Follow Logic: locked to the song; a jump ends notes and takes up the new place
    Player f; Settings fs; fs.tempoSource = kFollowLogic;
    block (f, at (0.0), fs);
    auto jumped = block (f, at (32.0), fs);
    CHECK (f.bar() == 9 && ons (jumped) > 0 && ! jumped.front().on, "jump to bar 9: old notes end first, then the new place");
    CHECK (jumped.back().beat == 32.0, "plays the notes of the new place");

    // the piece repeats after 36 bars
    Player g1, g2;
    auto x = block (g1, at (0.0), fs), y = block (g2, at (144.0), fs);
    CHECK (x.size() == y.size() && ons (x) == 4, "bar 37 is bar 1 again");

    // bypass: silent, the clock runs on, un-bypass picks up in time
    Player m; Settings ms;
    block (m, at (0.0), ms);
    ms.muted = true;
    auto quiet = block (m, at (0.0), ms, 48000);
    CHECK (ons (quiet) == 0 && m.heldCount() == 0, "bypass ends the notes and plays none");
    ms.muted = false;
    auto back = block (m, at (0.0), ms, 48000);
    CHECK (ons (back) > 0 && back.front().beat > 0.6, "carries on in time (beat %f)", back.empty() ? -1.0 : back.front().beat);

    // New Seed: taken once, the next seed, only while playing
    Player n; Settings ns; ns.newSeed = true;
    int seed = 0;
    HostBlock idle;
    block (n, idle, ns);
    CHECK (! n.takeNewSeed (seed), "waits for Play");
    block (n, at (0.0), ns);
    CHECK (n.takeNewSeed (seed) && seed == 9828, "seed %d", seed);
    block (n, at (0.0), ns);
    CHECK (! n.takeNewSeed (seed), "only once per press");
}

// The five generated modes: what the comparison with the script cannot show (the plugin's own rules).
static void testGenerated()
{
    for (int mode = 0; mode < 5; ++mode)
    {
        Player p; Settings s; s.mode = mode;
        const auto a = block (p, at (0.0), s);
        CHECK (ons (a) == 3 && a.front().offset == 0, "mode %d: Play starts at once on three notes (%d)", mode, ons (a));
        CHECK (p.bar() == 1 && p.phraseBars() == 4 && p.section() == 0 && p.ground() >= 0 && ! p.locked(), "mode %d: the panel says bar 1 of 4, A", mode);
        CHECK (block (p, HostBlock(), s).size() == 3 && p.heldCount() == 0, "mode %d: Stop ends them", mode);
    }
    {   // Play Once: a round of four phrases, then silence until Stop and Play
        Player p; Settings s; s.mode = 0; s.once = true; s.tempoSource = kFollowLogic;
        double ppq = 0.0;
        Instrument in;
        const auto a = playFor (p, s, ppq, 63.0, &in);
        CHECK (lastOnBeat (a) > 56.0, "four phrases are played (to %f)", lastOnBeat (a));
        const auto b = playFor (p, s, ppq, 40.0, &in);
        CHECK (lastOnBeat (b) < 64.0 && in.on.empty() && p.bar() == 0, "then nothing (%f)", lastOnBeat (b));
        in.take (block (p, HostBlock(), s), 512);
        CHECK (ons (block (p, at (0.0), s)) == 3, "and Play starts again");
    }
    {   // every section of A A' B A, on any phrase length and feel
        for (int len = 0; len < 3; ++len)
            for (int feel = 0; feel < 3; ++feel)
            {
                Player p; Settings s; s.mode = 0; s.tempoSource = kFollowLogic;
                s.compose.phraseLength = len; s.compose.timeFeel = feel;
                const int phrase = barsPerPhrase (len) * beatsPerBar (feel);
                double ppq = 0.0;
                for (int i = 0; i < 6; ++i)
                {
                    block (p, at (ppq = i * phrase), s);
                    CHECK (p.section() == i % 4 && p.phraseBars() == barsPerPhrase (len) && p.bar() == 1,
                           "phrase %d of length %d feel %d: section %d bar %d", i, len, feel, p.section(), p.bar());
                }
            }
    }
    {   // parts: only the three; Tenor and Singer change nothing
        Player p, q; Settings s, t; s.mode = t.mode = 2;
        t.part[3] = false; t.singer = false;
        double a = 0.0, b = 0.0;
        const auto x = playFor (p, s, a, 40.0), y = playFor (q, t, b, 40.0);
        bool only = true;
        for (auto& e : x) only = only && e.channel >= 1 && e.channel <= 3;
        CHECK (only && x.size() == y.size(), "channels 1 to 3 only");
        Player r; Settings u; u.mode = 2; u.part[1] = false;
        double c = 0.0;
        for (auto& e : playFor (r, u, c, 40.0)) CHECK (e.channel != 2, "Alto unlit is silent");
    }
    {   // in and out of Cold Song while playing
        Player p; Settings s; s.tempoSource = kFollowLogic;
        Instrument in;
        double ppq = 0.0;
        for (int i = 0; i < 40; ++i)
        {
            s.mode = i % 2 == 0 ? kColdSongMode : i % 5;
            const auto ev = playFor (p, s, ppq, 3.3, &in);
            CHECK (ons (ev) > 0, "mode %d plays after a switch", s.mode);
        }
        in.take (block (p, HostBlock(), s), 512);
        CHECK (in.on.empty() && p.heldCount() == 0, "nothing left on");
    }
}

// Every control moved at random, Logic stopping, jumping and cycling, odd block sizes: nothing may stay on.
static void fuzz (unsigned start, int blocks, bool extras, bool modes = false)
{
    std::mt19937 rng (start);
    auto r = [&] (int lo, int hi) { return (int) (rng() % (unsigned) (hi - lo + 1)) + lo; };
    Player p; Settings s; HostBlock h = at (0.0);
    Instrument in;
    double sr = 48000.0;
    for (int i = 0; i < blocks; ++i)
    {
        if (r (0, 19) == 0) s.rootPitch = r (36, 64);
        if (r (0, 29) == 0) s.seed = r (1000, 9999);
        if (r (0, 19) == 0) s.variation = r (0, 100);
        if (r (0, 39) == 0) s.singer = r (0, 1) != 0;
        if (r (0, 29) == 0) s.part[r (0, 3)] = r (0, 1) != 0;
        if (r (0, 99) == 0) s.tempoSource = r (0, 1);
        if (r (0, 49) == 0) s.bpm = r (20, 200);
        if (r (0, 99) == 0) s.newSeed = r (0, 1) != 0;
        if (r (0, 199) == 0) s.muted = ! s.muted;
        if (r (0, 99) == 0) h.playing = ! h.playing;
        if (r (0, 59) == 0) h.ppq = r (-400, 40000) / 100.0;
        if (r (0, 199) == 0) h.bpm = r (20, 300);
        if (r (0, 199) == 0) { h.looping = r (0, 1) != 0; h.loopStart = 4.0 * r (0, 8); h.loopEnd = h.loopStart + r (1, 32); h.ppq = h.loopStart; }
        if (r (0, 299) == 0) h.havePpq = ! h.havePpq;
        if (extras)
        {
            if (r (0, 59) == 0) s.once = r (0, 1) != 0;
            if (r (0, 59) == 0) s.startBar = r (1, 36);
            if (r (0, 39) == 0) s.bowLength = r (25, 200);
            if (r (0, 29) == 0) s.swell = r (0, 3);
            if (r (0, 39) == 0) s.swellDepth = r (0, 100);
        }
        if (modes)
        {
            auto& c = s.compose;
            if (r (0, 49) == 0) s.mode = r (0, 5);
            if (r (0, 59) == 0) c.phraseLength = r (0, 2);
            if (r (0, 59) == 0) c.style = r (0, 2);
            if (r (0, 29) == 0) c.suspensions = r (0, 100);
            if (r (0, 29) == 0) c.chromatic = r (0, 100);
            if (r (0, 29) == 0) c.ornaments = r (0, 100);
            if (r (0, 29) == 0) c.passing = r (0, 100);
            if (r (0, 29) == 0) c.picardy = r (0, 100);
            if (r (0, 29) == 0) c.hemiola = r (0, 100);
            if (r (0, 49) == 0) c.lockBass = r (0, 2) == 0;
            if (r (0, 49) == 0) c.lockInner = r (0, 2) == 0;
            if (r (0, 49) == 0) c.lockUpper = r (0, 2) == 0;
            if (r (0, 29) == 0) c.mutation = r (0, 50);
            if (r (0, 69) == 0) c.wander = r (0, 1) != 0;
            if (r (0, 69) == 0) c.poolSize = r (0, 1);
            if (r (0, 69) == 0) c.changeEvery = r (0, 2);
            if (r (0, 69) == 0) c.form = r (0, 1) != 0;
            if (r (0, 69) == 0) c.timeFeel = r (0, 2);
        }
        const int n = r (0, 9) == 0 ? r (0, 2) : r (16, 8192);
        in.take (block (p, h, s, n, sr), n);
        int movedPerChannel[6] = {};
        for (auto& c : in.cc) if (c.second != restOf (c.first.second)) ++movedPerChannel[c.first.first];
        for (int ch = 1; ch <= 5; ++ch) CHECK (movedPerChannel[ch] <= 1, "two controllers moved on channel %d", ch);
        if (n > 0 && (! h.playing || s.swell == 0 || s.muted)) CHECK (in.moved() == 0, "%d controllers left moved", in.moved());
        for (int ch = 1; n > 0 && ch <= 5; ++ch)
            if (! (ch == 5 ? s.singer : s.part[ch - 1]) || (ch > 3 && s.mode != kColdSongMode))
            {
                for (auto& c : in.cc) if (c.first.first == ch) CHECK (c.second == restOf (c.first.second), "unlit part %d left moved", ch);
            }
        CHECK (p.heldCount() == (int) in.on.size(), "player holds %d, instrument %d", p.heldCount(), (int) in.on.size());
        CHECK (p.heldCount() <= 16, "too many notes held: %d", p.heldCount());
        if (h.playing)
        {
            h.ppq += n * h.bpm / (60.0 * sr);
            if (h.looping && h.ppq > h.loopEnd) h.ppq = h.loopStart + (h.ppq - h.loopEnd);
        }
    }
    HostBlock stopped;
    in.take (block (p, stopped, s), 512);
    CHECK (in.on.empty(), "%d notes left on after Stop", (int) in.on.size());
    CHECK (in.moved() == 0, "%d controllers left moved after Stop", in.moved());
}

int main()
{
    testData();
    testTransport();
    testFromBar();
    testOnce();
    testBowLength();
    testSwell();
    testGenerated();
    for (unsigned k = 0; k < 8; ++k) fuzz (100 + k, 40000, false);
    for (unsigned k = 0; k < 8; ++k) fuzz (900 + k, 40000, true);
    for (unsigned k = 0; k < 8; ++k) fuzz (1700 + k, 40000, true, true);
    std::printf ("stuck-note fuzz: 960000 blocks\n");
    std::printf ("engine tests: %lld checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
