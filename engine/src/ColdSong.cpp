#include <baroque/ColdSong.h>

#include <algorithm>
#include <cmath>

namespace baroque
{
namespace
{
    // A "chord run" is a stretch of eighths with exactly the same string notes (the singer does not count).
    bool sameChord (const Eighth& a, const Eighth& b)
    {
        if (a.bass != b.bass || a.alto != b.alto || a.top != b.top || a.tenorCount != b.tenorCount) return false;
        for (int i = 0; i < a.tenorCount; ++i)
            if (a.tenor[i] != b.tenor[i]) return false;
        return true;
    }

    struct Runs
    {
        int start[kEighths], len[kEighths];
        Runs()
        {
            int s = 0;
            for (int i = 1; i <= kEighths; ++i)
                if (i == kEighths || ! sameChord (kColdSong[i], kColdSong[s]))
                {
                    for (int j = s; j < i; ++j) { start[j] = s; len[j] = i - s; }
                    s = i;
                }
        }
    };
    const Runs runs;   // made once, before any audio runs

    int roundHalfUp (double v) { return (int) std::floor (v + 0.5); }   // JavaScript's Math.round

    // How a chord's loudness moves from its start (frac 0) to its last eighth (frac 1): 0 quiet to 1 loud.
    double chordCurve (int runStart, int seed, double amt, double frac)
    {
        int shape = 0;   // 0 grow (the usual), 1 fade, 2 swell then fall
        if (scriptRand (seed, runStart, 1) < amt * 0.6) shape = scriptRand (seed, runStart, 2) < 0.5 ? 1 : 2;
        return shape == 0 ? frac : shape == 1 ? 1.0 - frac : 1.0 - std::abs (frac * 2.0 - 1.0);
    }
}

double scriptRand (int seed, int a, int b)
{
    const std::int64_t sum = (std::int64_t) seed * 374761393 + (std::int64_t) a * 668265263 + (std::int64_t) b * 1274126177;
    std::uint32_t x = (std::uint32_t) (std::uint64_t) sum;
    x = (x ^ (x >> 13)) * 1103515245u;
    x ^= x >> 16;
    return (double) x / 4294967296.0;
}

int deriveNextSeed (int seed)
{
    std::int64_t value = seed;
    if (value < 1000 || value > 9999) value = 2468;
    int next = (int) (1000 + (value * 48271) % 9000);
    if (next == value) next = value == 9999 ? 1000 : (int) value + 1;
    return next;
}

int eighthNotes (int i, int seed, int variation, int transpose, Note (&out)[kMaxNotesPerEighth])
{
    if (i < 0 || i >= kEighths) return 0;
    const Eighth& d = kColdSong[i];
    const int runStart = runs.start[i], runLen = runs.len[i];
    const int pos = i - runStart;
    const double amt = variation / 100.0;
    const double frac = runLen > 1 ? (double) pos / (double) (runLen - 1) : 0.0;

    const double curve = chordCurve (runStart, seed, amt, frac);
    const double vel = 62.0 + 30.0 * curve + (i % 4 == 0 ? 8 : 0);

    const bool shiver = scriptRand (seed, runStart, 3) < amt * 0.25;   // two quick bows per eighth
    const bool thin = scriptRand (seed, runStart, 4) < amt * 0.2;      // drop a voice that is doubled

    int parts[kVoices][kMaxTenor] = {};
    int count[kVoices] = { 1, 1, 1, d.tenorCount, d.singer != 0 ? 1 : 0 };
    parts[0][0] = d.bass; parts[1][0] = d.alto; parts[2][0] = d.top; parts[4][0] = d.singer;
    for (int k = 0; k < d.tenorCount; ++k) parts[3][k] = d.tenor[k];

    if (thin)
    {
        const int inner = scriptRand (seed, runStart, 5) < 0.5 ? 1 : 3;
        bool safe = true;
        for (int k = 0; k < count[inner] && safe; ++k)
        {
            bool doubled = false;
            for (int q = 0; q < kVoices - 1; ++q)
                if (q != inner)
                    for (int m = 0; m < count[q]; ++m)
                        doubled = doubled || parts[q][m] % 12 == parts[inner][k] % 12;
            safe = doubled;
        }
        if (safe) count[inner] = 0;
    }

    int n = 0;
    for (int v = 0; v < kVoices; ++v)
        for (int k = 0; k < count[v]; ++k)
        {
            const int p = parts[v][k] + transpose;
            const int level = roundHalfUp (std::max (1.0, std::min (127.0, v == 4 ? vel + 10 : (v == 0 || v == 2) ? vel : vel - 8)));
            if (shiver && v > 0 && v < 4)
            {
                out[n++] = { v, p, 0.0, 0.17, level };
                out[n++] = { v, p, 0.25, 0.17, std::max (1, level - 12) };
            }
            else
                out[n++] = { v, p, 0.0, v == 4 ? 0.42 : 0.36, level };
        }
    return n;
}

int swellValue (int i, double within, int seed, int variation, int depth)
{
    if (i < 0 || i >= kEighths) return 127;
    const int runStart = runs.start[i], runLen = runs.len[i];
    // A smooth line from the chord's first eighth to the start of its last, which is where the notes' loudness arrives.
    const double frac = runLen > 1 ? std::min (1.0, ((double) (i - runStart) + within) / (double) (runLen - 1)) : 0.0;
    const double curve = chordCurve (runStart, seed, variation / 100.0, frac);
    return roundHalfUp (127.0 - (depth / 100.0) * 63.0 * (1.0 - curve));
}
}
