// Engine tests: the data, the player's transport rules and a stuck-note fuzz. The note-for-note comparison with the
// Scripter script is tools/scripter/test/compare.js.

#include <baroque/Player.h>

#include <cmath>
#include <cstdio>
#include <map>
#include <random>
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

// An instrument listening: every start needs a free note, every end a sounding one, offsets in order.
struct Instrument
{
    std::map<int, int> on;
    void take (const std::vector<Event>& ev, int numSamples)
    {
        int last = 0;
        for (const auto& e : ev)
        {
            CHECK (e.offset >= last && e.offset < std::max (1, numSamples), "offset %d after %d in a block of %d", e.offset, last, numSamples);
            last = e.offset;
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

// Every control moved at random, Logic stopping, jumping and cycling, odd block sizes: nothing may stay on.
static void fuzz (unsigned start, int blocks)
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
        const int n = r (0, 9) == 0 ? r (0, 2) : r (16, 8192);
        in.take (block (p, h, s, n, sr), n);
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
}

int main()
{
    testData();
    testTransport();
    for (unsigned k = 0; k < 8; ++k) fuzz (100 + k, 40000);
    std::printf ("stuck-note fuzz: 320000 blocks\n");
    std::printf ("engine tests: %lld checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
