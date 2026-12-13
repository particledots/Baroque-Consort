#include <baroque/Consort.h>

#include <algorithm>
#include <cmath>

namespace baroque
{
namespace
{
    constexpr int kModeIntervals[5][12] = {
        { 0, 2, 3, 5, 7, 9, 10, 12, 14, 15, 17, 19 },
        { 0, 2, 3, 5, 7, 8, 11, 12, 14, 15, 17, 19 },
        { 0, 1, 3, 5, 7, 8, 10, 12, 13, 15, 17, 19 },
        { 0, 2, 4, 5, 7, 9, 11, 12, 14, 16, 17, 19 },
        { 0, 2, 4, 5, 7, 9, 10, 12, 14, 16, 17, 19 } };

    constexpr int kNaturalScales[5][7] = {
        { 0, 2, 3, 5, 7, 9, 10 },
        { 0, 2, 3, 5, 7, 8, 10 },
        { 0, 1, 3, 5, 7, 8, 10 },
        { 0, 2, 4, 5, 7, 9, 11 },
        { 0, 2, 4, 5, 7, 9, 10 } };

    struct Ground { int chords[6]; bool high, pedal; };
    constexpr Ground kGrounds[8] = {
        { { 0, 0, 6, 5, 5, 4 }, true,  false },   // Lament
        { { 2, 6, 0, 4, 2, 6 }, true,  false },   // Romanesca
        { { 0, 4, 0, 6, 2, 6 }, false, false },   // La Folia
        { { 0, 6, 0, 4, 0, 6 }, false, false },   // Passamezzo
        { { 0, 3, 6, 2, 5, 3 }, false, false },   // Circle of Fifths
        { { 0, 2, 3, 3, 5, 6 }, false, false },   // Rising Bass
        { { 0, 3, 0, 3, 5, 3 }, false, false },   // Plagal Sway
        { { 0, 3, 0, 6, 0, 3 }, false, true  } }; // Pedal

    // Math.sin, the way the script's engine works it out (fdlibm), so every Mac rounds as Logic does. 0 to pi.
    double kSin (double x, double y, bool haveY)
    {
        constexpr double S1 = -1.66666666666666324348e-01, S2 = 8.33333333332248946124e-03, S3 = -1.98412698298579493134e-04,
                         S4 = 2.75573137070700676789e-06, S5 = -2.50507602534068634195e-08, S6 = 1.58969099521155010221e-10;
        if (std::abs (x) < 7.450580596923828125e-9) return x;
        const double z = x * x, v = z * x;
        const double r = S2 + z * (S3 + z * (S4 + z * (S5 + z * S6)));
        if (! haveY) return x + v * (S1 + z * r);
        return x - ((z * (0.5 * y - v * r) - y) - v * S1);
    }
    double kCos (double x, double y)
    {
        constexpr double C1 = 4.16666666666666019037e-02, C2 = -1.38888888888741095749e-03, C3 = 2.48015872894767294178e-05,
                         C4 = -2.75573143513906633035e-07, C5 = 2.08757232129817482790e-09, C6 = -1.13596475577881948265e-11;
        const double ax = std::abs (x);
        if (ax < 7.450580596923828125e-9) return 1.0;
        const double z = x * x;
        const double r = z * (C1 + z * (C2 + z * (C3 + z * (C4 + z * (C5 + z * C6)))));
        if (ax < 0.3) return 1.0 - (0.5 * z - (z * r - x * y));
        double qx = 0.28125;
        if (ax <= 0.78125)
        {   // x/4 with the low word cleared
            int e = 0;
            const double m = std::frexp (ax, &e);
            qx = std::ldexp (std::floor (m * 2097152.0) / 2097152.0, e - 2);
        }
        const double hz = 0.5 * z - qx, a = 1.0 - qx;
        return a - (hz - (z * r - x * y));
    }
    double scriptSin (double x)
    {
        constexpr double quarter = 0.785398163397448278999, threeQuarter = 2.3561944901923448;
        constexpr double pio2_1 = 1.57079632673412561417e+00, pio2_1t = 6.07710050650619224932e-11,
                         pio2_2 = 6.07710050630396597660e-11, pio2_2t = 2.02226624879595063154e-21;
        if (x <= quarter) return kSin (x, 0.0, false);
        if (x < threeQuarter)
        {
            double z = x - pio2_1, y0, y1;
            if (std::abs (x - 1.5707963267948966) > 1.0e-6) { y0 = z - pio2_1t; y1 = (z - y0) - pio2_1t; }
            else { z -= pio2_2; y0 = z - pio2_2t; y1 = (z - y0) - pio2_2t; }
            return kCos (y0, y1);
        }
        double r = x - 2.0 * pio2_1, w = 2.0 * pio2_1t;
        double y0 = r - w;
        if (std::abs (y0) < 1.0e-4)
        {   // very close to pi: one more step of pi's digits
            const double t = r;
            w = 2.0 * pio2_2;
            r = t - w;
            w = 2.0 * pio2_2t - ((t - r) - w);
            y0 = r - w;
        }
        const double y1 = (r - y0) - w;
        return -kSin (y0, y1, true);
    }

    int clampMidi (double n) { return std::max (21, std::min (108, (int) std::floor (n + 0.5))); }
    int roundHalfUp (double v) { return (int) std::floor (v + 0.5); }                 // JavaScript's Math.round
    int intervalClass (int high, int low) { return ((high - low) % 12 + 12) % 12; }
    bool isConsonant (int pitch, int bass) { const int i = intervalClass (pitch, bass); return i == 0 || i == 3 || i == 4 || i == 7 || i == 8 || i == 9; }
    bool isSuspendable (int pitch, int bass) { const int i = intervalClass (pitch, bass); return i == 1 || i == 2 || i == 5 || i == 10 || i == 11; }
    bool inChord (int pitch, const int* chord, int root) { const int i = intervalClass (pitch, root); return chord[0] == i || chord[1] == i || chord[2] == i; }
    bool inMode (int pitch, int root, int mode)
    {
        const int pc = intervalClass (pitch, root);
        for (int s : kModeIntervals[mode]) if (s % 12 == pc) return true;
        return false;
    }

    // scaleStep over either kind of scale.
    int stepIn (int pitch, int dir, int root, const int* scale, int n)
    {
        for (int q = pitch + dir; q >= 21 && q <= 108; q += dir)
        {
            const int pc = ((q - root) % 12 + 12) % 12;
            for (int s = 0; s < n; ++s) if (scale[s] % 12 == pc) return q;
        }
        return pitch;
    }
    int scaleStep (int pitch, int dir, int root, int mode) { return stepIn (pitch, dir, root, kModeIntervals[mode], 12); }

    using Phrase = Composer::Phrase;

    const int* chordAt (const Phrase& bass, double beat)
    {
        const int* chord = bass.n > 0 && bass.note[0].hasChord ? bass.note[0].chord : nullptr;
        for (int i = 0; i < bass.n; ++i)
        {
            const auto& x = bass.note[i];
            if (x.start <= beat + 0.01 && ! x.fixed) chord = x.hasChord ? x.chord : nullptr;
        }
        return chord;
    }
    int findBassPitchAt (const Phrase& bass, double beat)
    {
        int current = bass.n > 0 ? bass.note[0].pitch : 38;
        for (int i = 0; i < bass.n; ++i)
        {
            if (bass.note[i].start <= beat + 0.01) current = bass.note[i].pitch;
            else break;
        }
        return current;
    }
    int soundingAt (const Phrase& notes, double beat)
    {
        int current = notes.n > 0 ? notes.note[0].pitch : 60;
        for (int i = 0; i < notes.n; ++i)
            if (notes.note[i].start <= beat + 0.01) current = notes.note[i].pitch;
        return current;
    }
    int lowestBetween (const Phrase& notes, double from, double to)
    {
        int low = soundingAt (notes, from);
        for (int i = 0; i < notes.n; ++i)
            if (notes.note[i].start > from && notes.note[i].start < to - 0.01) low = std::min (low, notes.note[i].pitch);
        return low;
    }

    void chordTones (int degree, int mode, int (&out)[3])
    {
        if (degree == 4) { out[0] = 7; out[1] = 11; out[2] = 2; return; }
        const int* sc = kNaturalScales[mode];
        out[0] = sc[degree]; out[1] = sc[(degree + 2) % 7]; out[2] = sc[(degree + 4) % 7];
        if ((out[2] - out[0] + 12) % 12 == 6) chordTones ((degree + 5) % 7, mode, out);
    }

    bool clashes (int pitch, double start, double dur, const Phrase* const* others, int count)
    {
        for (int k = 0; k < count; ++k)
            for (int i = 0; i < others[k]->n; ++i)
            {
                const auto& o = others[k]->note[i];
                const bool together = start < o.start + o.dur - 0.01 && o.start < start + dur - 0.01;
                const int apart = intervalClass (pitch, o.pitch);
                if (together && (apart == 1 || apart == 11)) return true;
            }
        return false;
    }

    void copyPhrase (const Phrase& from, Phrase& to)
    {
        to.n = from.n;
        std::copy (from.note, from.note + from.n, to.note);
    }
}

Composer::Composer() = default;

double Composer::random()
{
    engineRandomState = (engineRandomState * 48271) % 2147483647;
    return (double) (engineRandomState - 1) / 2147483646.0;
}
void Composer::seedEngine (int seed)
{
    std::int64_t value = seed % 2147483647;
    if (value <= 0) value += 2147483646;
    engineRandomState = value;
}
double Composer::randFloat (double lo, double hi) { return lo + random() * (hi - lo); }
int Composer::pickWeighted (const double* weights, int n)
{
    double total = 0.0;
    for (int i = 0; i < n; ++i) total += weights[i];
    const double r = random() * total;
    double acc = 0.0;
    for (int j = 0; j < n; ++j)
    {
        acc += weights[j];
        if (r <= acc) return j;
    }
    return n - 1;
}

void Composer::makePlan (Plan& p, int totalBeats, int feel, int hemiolaPct)
{
    const int bar = feel == 0 ? 4 : 3;
    const int body = totalBeats - bar;
    p.feel = feel; p.n = 0; p.hasHemiola = false; p.hemiola = 0.0; p.valid = true;
    auto push = [&p] (int t) { if (p.n < kMaxSlots) p.slots[p.n++] = t; };
    if (feel == 0)
    {
        const int len = body >= 24 ? 4 : 2;
        for (int t = 0; t < body; t += len) push (t);
        return;
    }
    if (body >= 9 && random() * 100 < hemiolaPct) { p.hasHemiola = true; p.hemiola = body - 6; }
    int t = 0;
    while (t < body)
    {
        if (p.hasHemiola && t == (int) p.hemiola) { push (t); push (t + 2); push (t + 4); t += 6; }
        else
        {
            push (t);
            if (body < 15) push (t + 1);
            t += 3;
        }
    }
}

double Composer::slotEnd (double beat, double bodyEnd) const
{
    for (int i = 0; i < plan.n; ++i)
        if (plan.slots[i] > beat + 0.001) return plan.slots[i];
    return bodyEnd;
}

bool Composer::evalFragmentStrong (double startBeat, bool originalIsStrong) const
{
    if (plan.feel == 0)
    {
        const double beatInBar = std::fmod (std::fmod (startBeat, 4.0) + 4.0, 4.0);
        return std::abs (beatInBar) < 0.001 || std::abs (beatInBar - 2.0) < 0.001;
    }
    if (plan.hasHemiola && startBeat >= plan.hemiola && startBeat < plan.hemiola + 6)
        return std::abs (std::fmod (startBeat - plan.hemiola, 2.0)) < 0.001;
    const double beatInTripleBar = std::fmod (std::fmod (startBeat, 3.0) + 3.0, 3.0);
    if (std::abs (beatInTripleBar) < 0.001 || std::abs (beatInTripleBar - 1.0) < 0.001) return true;
    return originalIsStrong && std::abs (beatInTripleBar - 2.0) > 0.001;
}

void Composer::tripleGrid (double totalBeats, Grid& out)
{
    struct Cell { int n; double d[4]; };
    static constexpr Cell sarabande[4] = { { 2, { 1, 2 } }, { 2, { 1, 2 } }, { 3, { 1, 1.5, 0.5 } }, { 3, { 1, 1, 1 } } };
    static constexpr Cell chaconne[4] = { { 3, { 1, 1.5, 0.5 } }, { 3, { 1, 1.5, 0.5 } }, { 3, { 1.5, 0.5, 1 } }, { 4, { 1, 1, 0.5, 0.5 } } };
    static constexpr Cell broad = { 3, { 2, 2, 2 } }, split = { 4, { 2, 1, 1, 2 } };
    const Cell* patterns = plan.feel == 1 ? sarabande : chaconne;

    out.n = 0;
    double start = 0.0;
    while (start < totalBeats - 0.001)
    {
        const bool hemiola = plan.hasHemiola && start == plan.hemiola;
        const Cell& cell = hemiola ? (random() < 0.7 ? broad : split) : patterns[(int) std::floor (random() * 4)];
        double at = 0.0;
        for (int i = 0; i < cell.n; ++i)
        {
            if (start + at >= totalBeats - 0.001) break;
            const double stepDur = std::min (cell.d[i], totalBeats - (start + at));
            const bool strong = hemiola ? std::fmod (at, 2.0) == 0.0 : (at == 0.0 || at == 1.0);
            const int vel = at == 0.0 ? 96 : (strong ? (hemiola ? 92 : 90) : 74);
            Event e;
            e.start = start + at;
            e.raw = stepDur;
            e.dur = std::max (0.15, stepDur * 0.92);
            e.velocity = clampMidi (vel + roundHalfUp (randFloat (-5, 5)));
            e.strong = strong;
            out.add (e);
            at += stepDur;
        }
        start += std::max (0.5, at);
    }
}

void Composer::buildRhythmGrid (double totalBeats, int styleIdx, Grid& out)
{
    if (plan.feel > 0) { tripleGrid (totalBeats, out); return; }
    out.n = 0;
    double cursor = 0.0;
    int stepIndex = 0;

    while (cursor < totalBeats - 0.001)
    {
        const double beatInBar = std::fmod (cursor, 4.0);
        const bool isDownbeat = std::abs (beatInBar) < 0.001;
        const bool isHalfBar = std::abs (beatInBar - 2.0) < 0.001;
        double dur = 1.0;

        if (styleIdx == 0)
        {
            if (isDownbeat && totalBeats - cursor >= 1.5 && random() < 0.55) dur = 1.5;
            else if (stepIndex % 2 == 1 && random() < 0.45) dur = 0.5;
            else
            {
                static constexpr double items[3] = { 0.5, 1.0, 1.5 }, w[3] = { 0.3, 0.5, 0.2 };
                dur = items[pickWeighted (w, 3)];
            }
        }
        else if (styleIdx == 1)
        {
            static constexpr double items[3] = { 0.5, 1.0, 2.0 }, w[3] = { 0.35, 0.5, 0.15 };
            dur = items[pickWeighted (w, 3)];
        }
        else
        {
            if (isDownbeat && random() < 0.5) dur = 2.0;
            else
            {
                static constexpr double items[4] = { 0.5, 1.0, 1.5, 2.0 }, w[4] = { 0.2, 0.4, 0.2, 0.2 };
                dur = items[pickWeighted (w, 4)];
            }
        }

        if (cursor + dur > totalBeats) dur = totalBeats - cursor;

        int vel = isDownbeat ? 98 : (isHalfBar ? 86 : 74);
        vel = clampMidi (vel + roundHalfUp (randFloat (-6, 6)));

        Event e;
        e.start = cursor;
        e.dur = std::max (0.2, dur * 0.92);
        e.raw = dur;
        e.velocity = vel;
        e.strong = isDownbeat || isHalfBar;
        out.add (e);

        cursor += dur;
        ++stepIndex;
    }
}

void Composer::splitAtChords (const Grid& in, double bodyEnd, Grid& out) const
{
    out.n = 0;
    for (int i = 0; i < in.n; ++i)
    {
        double start = in.e[i].start;
        const double end = start + in.e[i].raw;
        int fragIdx = 0;
        while (start < end - 0.001)
        {
            const double stop = std::min (end, slotEnd (start, bodyEnd));
            Event e;
            e.start = start;
            e.raw = stop - start;
            e.dur = std::max (0.2, (stop - start) * 0.92);
            e.velocity = in.e[i].velocity;
            e.strong = fragIdx == 0 ? evalFragmentStrong (start, in.e[i].strong) : evalFragmentStrong (start, false);
            out.add (e);
            start = stop;
            ++fragIdx;
        }
    }
}

void Composer::generateBassLine (const ComposeSettings& s, int totalBeats, Phrase& out)
{
    const int* scale = kModeIntervals[s.mode];
    buildRhythmGrid (totalBeats - cadence, s.style == 1 ? 2 : s.style, grid);
    out.clear();
    int degIdx = 7;

    for (int i = 0; i < grid.n; ++i)
    {
        const Event& g = grid.e[i];
        const bool isCadenceEnd = (totalBeats - cadence - (g.start + g.raw)) < 1.05;

        if (i == 0) degIdx = 0;
        else if (isCadenceEnd) degIdx = random() < 0.6 ? 4 : 0;
        else
        {
            static constexpr int items[4] = { -1, -2, 0, 1 };
            static constexpr double w[4] = { 0.52, 0.18, 0.12, 0.18 };
            const int stepChoice = items[pickWeighted (w, 4)];
            degIdx = std::max (0, std::min (11, degIdx + stepChoice));
        }

        Note x;
        x.group = i;
        x.pitch = clampMidi (s.root - 12 + scale[degIdx]);
        x.start = g.start;
        x.dur = g.dur;
        x.velocity = g.velocity;
        out.add (x);
    }

    for (int p = 1; p < out.n - 1; ++p)
    {
        const int before = out.note[p - 1].pitch;
        const int after = out.note[p + 1].pitch;
        if (before - out.note[p].pitch == 2 && after < out.note[p].pitch && random() * 100 < s.chromatic)
            out.note[p].pitch += 1;
    }
}

void Composer::generateGroundBass (const ComposeSettings& s, int groundIdx, int totalBeats, Phrase& out)
{
    const Ground& g = kGrounds[groundIdx];
    const int bodyEnd = totalBeats - cadence;
    const int count = plan.n;
    int roots[kMaxSlots];
    int chords[kMaxSlots][3];
    int last = g.high ? 12 : 0;

    for (int i = 0; i < count; ++i)
    {
        chordTones (i < 6 ? g.chords[i] : 4, s.mode, chords[i]);
        int best = g.high ? 12 : 0;
        if (i > 0 && ! g.pedal)
        {
            bool have = false;
            for (int oct = -12; oct <= 12; oct += 12)
            {
                const int c = chords[i][0] + oct;
                if (c >= -5 && c <= 14 && (! have || std::abs (c - last) < std::abs (best - last))) { best = c; have = true; }
            }
        }
        if (g.pedal) best = 0;
        last = best;
        roots[i] = s.root - 12 + best;
    }

    out.clear();
    auto add = [&] (int pitch, double start, double raw, int vel, const int* chord)
    {
        Note x;
        x.group = out.n;
        x.pitch = clampMidi (pitch);
        x.start = start;
        x.dur = raw * 0.92;
        x.velocity = clampMidi (vel);
        x.hasChord = true;
        std::copy (chord, chord + 3, x.chord);
        x.chordTone = true;
        out.add (x);
    };

    for (int k = 0; k < count; ++k)
    {
        const double start = plan.slots[k];
        const double len = slotEnd (start, bodyEnd) - start;
        const bool inHemiola = plan.feel > 0 && plan.hasHemiola && start >= plan.hemiola - 0.001 && start < plan.hemiola + 6 - 0.001;
        int vel = std::fmod (start, (double) cadence) == 0.0 ? 98 : (inHemiola ? 92 : 86);
        vel += roundHalfUp (randFloat (-5, 5));
        const int here = roots[k];
        const int next = k + 1 < count ? roots[k + 1] : s.root - 5;

        const bool split = ! inHemiola && (s.style == 2 ? (random() < 0.25) : (random() < (s.style == 0 ? 0.7 : 0.85)));
        if (! split) { add (here, start, len, vel, chords[k]); continue; }

        const double first = plan.feel > 0 ? (len == 3 ? 2 : len / 2) : (s.style == 0 ? len - 0.5 : len / 2);
        add (here, start, first, vel, chords[k]);

        int second = here;
        const int gap = next - here;
        if (std::abs (gap) == 3 || std::abs (gap) == 4) second = stepIn (here, gap > 0 ? 1 : -1, s.root, kNaturalScales[s.mode], 7);
        else if (gap == -2 && random() * 100 < s.chromatic) second = here - 1;
        add (second, start + first, len - first, vel - 12, chords[k]);
    }
}

bool Composer::findPassingPath (const Event& g, const Event& next, const Phrase& bassNotes, const Phrase* upperNotes, int root,
                                int mode, bool isUpper, const Note& prev, int& passingPitch, int& resolutionPitch) const
{
    if (! prev.plain || g.strong || g.raw > 1.5) return false;

    const double previousBeat = std::max (0.0, g.start - 0.05);
    const int previousBass = findBassPitchAt (bassNotes, previousBeat);
    const int* previousChord = chordAt (bassNotes, previousBeat);
    const bool prepared = previousChord != nullptr ? inChord (prev.pitch, previousChord, root) : isConsonant (prev.pitch, previousBass);
    if (! prepared) return false;

    const int bassNow = findBassPitchAt (bassNotes, g.start);
    const int bassNext = findBassPitchAt (bassNotes, next.start);
    const int* chordNow = chordAt (bassNotes, g.start);
    const int* chordNext = chordAt (bassNotes, next.start);
    const int lo = isUpper ? root + 7 : root - 2;
    const int hi = isUpper ? root + 24 : root + 14;
    const int ceiling = isUpper ? 108 : lowestBetween (*upperNotes, next.start, next.start + next.raw) - 1;
    const int centre = root + (isUpper ? 15 : 7);
    bool found = false;
    double bestScore = 0.0;

    for (int target = std::min (hi, ceiling); target >= lo; --target)
    {
        if (target <= bassNext + 2) continue;
        if (chordNext != nullptr) { if (! inChord (target, chordNext, root)) continue; }
        else if (! inMode (target, root, mode) || ! isConsonant (target, bassNext)) continue;

        const int move = target - prev.pitch;
        if (std::abs (move) < 3 || std::abs (move) > 4) continue;
        const int passing = scaleStep (prev.pitch, move > 0 ? 1 : -1, root, mode);
        if (passing == prev.pitch || passing == target || std::abs (passing - prev.pitch) > 2 || std::abs (target - passing) > 2) continue;
        if (passing <= bassNow + 2) continue;

        if (chordNow != nullptr ? inChord (passing, chordNow, root) : isConsonant (passing, bassNow)) continue;
        const int bassInterval = intervalClass (passing, bassNow);
        if (bassInterval == 1 || bassInterval == 11 || bassInterval == 6) continue;

        if (! isUpper && upperNotes != nullptr && upperNotes->n > 0)
        {
            const int top = soundingAt (*upperNotes, g.start);
            if (passing >= top - 1 || target >= ceiling + 1) continue;
            const int topInterval = intervalClass (top, passing);
            if (topInterval == 0 || topInterval == 1 || topInterval == 6 || topInterval == 11) continue;
        }

        const double score = std::abs (move) + std::abs (target - centre) * 0.06;
        if (! found || score < bestScore)
        {
            found = true;
            bestScore = score;
            passingPitch = passing;
            resolutionPitch = target;
        }
    }
    return found;
}

int Composer::chooseNote (const Event& g, const Phrase& bassNotes, const Phrase* upperNotes, int root, int mode, bool isUpper,
                          const Note* prev, double phraseProgress)
{
    const int bassPitch = findBassPitchAt (bassNotes, g.start);
    const int bassBefore = findBassPitchAt (bassNotes, std::max (0.0, g.start - 0.5));
    const int lo = isUpper ? root + 7 : root - 2;
    const int hi = isUpper ? root + 24 : root + 14;
    const int ceiling = isUpper ? 108 : lowestBetween (*upperNotes, g.start, g.start + g.raw) - 1;
    const double progress = std::max (0.0, std::min (1.0, phraseProgress));
    const double arch = scriptSin (3.141592653589793 * progress);
    const double centre = (isUpper ? root + 15 : root + 7) + (isUpper ? 1.6 : 0.7) * arch;
    static constexpr int kMaxItems = 128;
    int items[kMaxItems];
    double weights[kMaxItems];
    int n = 0;
    const int* chord = chordAt (bassNotes, g.start);

    for (int p = std::min (lo, ceiling - 12); p <= std::min (hi, ceiling) && n < kMaxItems; ++p)
    {
        if (! inMode (p, root, mode) || p <= bassPitch) continue;
        if (chord != nullptr ? ! inChord (p, chord, root) : ! isConsonant (p, bassPitch)) continue;

        const double move = prev == nullptr ? p - centre : (double) (p - prev->pitch);
        const double size = std::abs (move);
        double w = size == 0 ? 0.4 : (size <= 2 ? 6 : (size <= 4 ? 3 : (size <= 7 ? 1 : 0.15)));
        w *= 1 / (1 + std::abs (p - centre) / 6);
        const int iv = intervalClass (p, bassPitch);
        if (iv == 3 || iv == 4 || iv == 8 || iv == 9) w *= 2;

        if (prev != nullptr)
        {
            const int bassMove = bassPitch - bassBefore;
            if (move * bassMove < 0) w *= 2;
            if (move * bassMove > 0 && (iv == 0 || iv == 7)) w *= 0.05;

            const int priorLeap = prev->interval;
            if (std::abs (priorLeap) >= 5 && move * priorLeap > 0 && size > 2) w *= 0.08;
            if (std::abs (priorLeap) >= 5 && move * priorLeap < 0 && size <= 2) w *= 2.6;
        }

        if (! isUpper && upperNotes != nullptr && upperNotes->n > 0)
        {
            const int top = soundingAt (*upperNotes, g.start);
            const int topBefore = soundingAt (*upperNotes, std::max (0.0, g.start - 0.5));
            const int gap = intervalClass (top, p);
            if (gap == 1 || gap == 2 || gap == 6 || gap == 10 || gap == 11) w *= 0.15;
            if (prev != nullptr)
            {
                const int topMove = top - topBefore;
                if (move * topMove < 0) w *= 2.5;
                if (move * topMove > 0 && (gap == 0 || gap == 7)) w *= 0.05;
            }
        }
        items[n] = p;
        weights[n] = w;
        ++n;
    }

    if (prev != nullptr && std::abs (prev->interval) >= 5)
    {   // after a leap, take a step back if the harmony has one
        int m = 0;
        for (int r = 0; r < n; ++r)
        {
            const int recoveryMove = items[r] - prev->pitch;
            if (recoveryMove * prev->interval < 0 && std::abs (recoveryMove) <= 2)
            {
                items[m] = items[r];
                weights[m] = weights[r];
                ++m;
            }
        }
        if (m > 0) n = m;
    }

    if (n == 0 && chord != nullptr)
        for (int q = ceiling; q > bassPitch; --q)
            if (inChord (q, chord, root)) return q;
    if (n == 0) return std::min (ceiling, bassPitch + 12);
    return items[pickWeighted (weights, n)];
}

void Composer::generateUpperVoice (const ComposeSettings& s, const Phrase& bassNotes, const Phrase* upperNotes, int ornPct,
                                   int totalBeats, bool isUpper, Phrase& out)
{
    const int root = s.root, mode = s.mode;
    const int bodyBeats = std::max (3, totalBeats - cadence);
    buildRhythmGrid (bodyBeats, s.style, grid);
    const Grid* use = &grid;
    if (bassNotes.n > 0 && bassNotes.note[0].hasChord) { splitAtChords (grid, bodyBeats, splitGrid); use = &splitGrid; }
    out.clear();
    int prev = -1;                 // index of the note the next one follows
    bool resolving = false, passingPending = false;
    int resolveFrom = 0, pendingPassing = 0;

    for (int i = 0; i < use->n; ++i)
    {
        const Event& g = use->e[i];
        const int bassPitch = findBassPitchAt (bassNotes, g.start);
        int pitch = 0;
        bool isPassingTone = false;

        if (resolving)
        {
            pitch = scaleStep (resolveFrom, -1, root, mode);
            resolving = false;
        }
        else if (passingPending)
        {
            pitch = pendingPassing;
            passingPending = false;
        }
        else
        {
            const Event* next = i + 1 < use->n ? &use->e[i + 1] : nullptr;
            const int* chordNow = chordAt (bassNotes, g.start);
            const int nextBass = next != nullptr ? findBassPitchAt (bassNotes, next->start) : bassPitch;
            const Note* p = prev >= 0 ? &out.note[prev] : nullptr;
            const int resolvedPitch = p != nullptr ? scaleStep (p->pitch, -1, root, mode) : clampMidi (root + 12);
            const double previousBeat = std::max (0.0, g.start - 0.05);
            const int previousBass = findBassPitchAt (bassNotes, previousBeat);
            const int* previousChord = chordAt (bassNotes, previousBeat);
            const bool prepared = p != nullptr && (previousChord != nullptr ? inChord (p->pitch, previousChord, root)
                                                                            : isConsonant (p->pitch, previousBass));
            const int* nextChord = next != nullptr ? chordAt (bassNotes, next->start) : nullptr;
            const bool resolvesByStep = p != nullptr && resolvedPitch < p->pitch && p->pitch - resolvedPitch <= 2;

            // A prepared suspension: held over a strong beat, then resolved down by step.
            if (p != nullptr && next != nullptr && p->plain && prepared && g.strong
                && g.start < bodyBeats - 1.0
                && intervalClass (p->pitch, root) != 11
                && ! (intervalClass (p->pitch, root) == 10 && chordNow != nullptr && (chordNow[0] == 11 || chordNow[1] == 11 || chordNow[2] == 11))
                && resolvesByStep && isSuspendable (p->pitch, bassPitch)
                && (chordNow != nullptr ? (! inChord (p->pitch, chordNow, root) && nextChord != nullptr && inChord (resolvedPitch, nextChord, root))
                                        : isConsonant (resolvedPitch, nextBass))
                && resolvedPitch > nextBass
                && (isUpper || p->pitch < lowestBetween (*upperNotes, g.start, g.start + g.raw))
                && random() * 100 < s.suspensions)
            {
                Note& held = out.note[prev];
                held.dur = std::max (0.08, next->start - held.start - 0.015);
                held.plain = false;
                resolving = true;
                resolveFrom = held.pitch;
                continue;
            }

            // Passing notes are planned as a pair: the passing note, then where it lands.
            int passing = 0, resolution = 0;
            bool path = false;
            if (p != nullptr && next != nullptr && p->plain && s.passing > 0 && random() * 100 < s.passing)
                path = findPassingPath (g, *next, bassNotes, upperNotes, root, mode, isUpper, *p, passing, resolution);
            if (path)
            {
                pitch = passing;
                pendingPassing = resolution;
                passingPending = true;
                isPassingTone = true;
            }
            else
                pitch = chooseNote (g, bassNotes, upperNotes, root, mode, isUpper, p, g.start / std::max (1, bodyBeats));

            const int degree = intervalClass (pitch, root);
            if (! g.strong && chordNow == nullptr && random() * 100 < s.chromatic * 0.6)
            {
                if (degree == 8 || degree == 10) pitch += 1;
                else if (degree == 9 || degree == 11) pitch -= 1;
            }
        }

        pitch = clampMidi (pitch);
        Note head;
        head.group = out.n;
        head.plain = ! isPassingTone;
        head.pitch = pitch;
        head.start = g.start;
        head.dur = g.dur;
        head.velocity = isUpper ? clampMidi (g.velocity + 4) : clampMidi (g.velocity - 6);
        head.interval = prev < 0 ? 0 : pitch - out.note[prev].pitch;
        const int* sounding = chordAt (bassNotes, g.start);
        head.chordTone = sounding != nullptr && inChord (head.pitch, sounding, root);
        if (out.add (head) == nullptr) break;
        prev = out.n - 1;

        if (isUpper && ! isPassingTone && g.raw >= 1.0 && ornPct > 0 && random() * 100 < ornPct * 0.5)
        {
            const double ornStart = g.start + g.raw * 0.5;
            const int bassAtOrnament = findBassPitchAt (bassNotes, ornStart);
            const int direction = random() < 0.6 ? 1 : -1;
            int neighbour = scaleStep (pitch, direction, root, mode);
            int neighbourInterval = intervalClass (neighbour, bassAtOrnament);
            if (neighbour <= bassAtOrnament + 2 || neighbourInterval == 1 || neighbourInterval == 11 || neighbourInterval == 6)
            {
                neighbour = scaleStep (pitch, -direction, root, mode);
                neighbourInterval = intervalClass (neighbour, bassAtOrnament);
            }
            if (neighbour != pitch && neighbour > bassAtOrnament + 2
                && neighbourInterval != 1 && neighbourInterval != 11 && neighbourInterval != 6)
            {
                out.note[prev].dur = std::max (0.08, g.raw * 0.5 - 0.02);
                out.note[prev].plain = false;
                Note a;
                a.group = head.group;
                a.pitch = clampMidi (neighbour);
                a.start = ornStart;
                a.dur = 0.18;
                a.velocity = clampMidi (g.velocity - 12);
                out.add (a);
                Note b;
                b.group = head.group;
                b.pitch = pitch;
                b.start = ornStart + 0.2;
                b.dur = std::max (0.08, g.dur - (g.raw * 0.5 + 0.2));
                b.velocity = clampMidi (g.velocity - 8);
                out.add (b);
            }
        }
    }
}

void Composer::addCadence (int root, int totalBeats, int picardyPct)
{
    for (Phrase* phrase : { &bass, &upper, &inner })
    {
        int m = 0;
        for (int i = 0; i < phrase->n; ++i)
            if (! phrase->note[i].fixed) phrase->note[m++] = phrase->note[i];
        phrase->n = m;
    }

    const int t = totalBeats - cadence;
    const bool isPicardy = random() * 100 < picardyPct;
    const int third = isPicardy ? 4 : 3;

    auto add = [t] (Phrase& phrase, int pitch, double at, double dur, int velocity)
    {
        Note x;
        x.group = phrase.n;
        x.fixed = true;
        x.pitch = clampMidi (pitch);
        x.start = t + at;
        x.dur = dur * 0.96;
        x.velocity = velocity;
        phrase.add (x);
    };
    if (cadence == 3)
    {
        add (bass, root - 5, 0, 1, 92);   add (bass, root - 12, 1, 2, 98);
        add (upper, root + 12, 0, 0.5, 94); add (upper, root + 11, 0.5, 0.5, 84); add (upper, root + 12, 1, 2, 98);
        add (inner, root + 2, 0, 1, 80);  add (inner, root + third, 1, 2, 86);
    }
    else
    {
        add (bass, root - 5, 0, 2, 92);   add (bass, root - 12, 2, 2, 96);
        add (upper, root + 12, 0, 1, 94); add (upper, root + 11, 1, 1, 84); add (upper, root + 12, 2, 2, 96);
        add (inner, root + 2, 0, 2, 80);  add (inner, root + third, 2, 2, 84);
    }
}

void Composer::mutatePhrase (Phrase& phrase, int mutationPct, int root, int mode)
{
    if (phrase.n == 0 || mutationPct <= 0) return;
    const int first = phrase.note[0].group;
    const int last = phrase.note[phrase.n - 1].group;
    static constexpr int kGroups = 8192;
    signed char moves[kGroups];
    std::fill (moves, moves + kGroups, (signed char) 2);   // 2: not decided

    for (int i = 0; i < phrase.n; ++i)
    {
        Note& item = phrase.note[i];
        if (! item.hasHome) { item.home = item.pitch; item.hasHome = true; }
        const int g = item.group & (kGroups - 1);

        if (moves[g] == 2)
        {
            const bool chosen = ! item.fixed && item.group != first && item.group != last && random() * 100 < mutationPct;
            int dir = random() < 0.5 ? 1 : -1;
            if (chosen && std::abs (item.pitch - item.home) >= 3) dir = item.pitch > item.home ? -1 : 1;
            moves[g] = (signed char) (chosen ? dir : 0);
        }
        if (moves[g] != 0) item.pitch = scaleStep (item.pitch, moves[g], root, mode);
    }
}

// The script's tidyClashes: a note outside the mode that rubs against another voice is moved a step.
void Composer::tidyClashes (int root, int mode)
{
    Phrase* voices[3] = { &bass, &upper, &inner };
    for (int v = 0; v < 3; ++v)
    {
        const Phrase* others[2] = { voices[(v + 1) % 3], voices[(v + 2) % 3] };
        Phrase& voice = *voices[v];
        for (int i = 0; i < voice.n; ++i)
        {
            const Note& n = voice.note[i];
            if (n.fixed || n.chordTone || inMode (n.pitch, root, mode) || ! clashes (n.pitch, n.start, n.dur, others, 2)) continue;
            const int down = scaleStep (n.pitch, -1, root, mode);
            const int fixedPitch = clashes (down, n.start, n.dur, others, 2) ? scaleStep (n.pitch, 1, root, mode) : down;
            const int old = n.pitch, group = n.group;
            for (int j = 0; j < voice.n; ++j)
                if (voice.note[j].group == group && voice.note[j].pitch == old) voice.note[j].pitch = fixedPitch;
        }
    }
}

void Composer::tidyGround (int root)
{
    const Phrase* above[2] = { &upper, &inner };
    for (int i = 1; i < bass.n; ++i)
    {
        Note& n = bass.note[i];
        if (n.hasChord && ! inChord (n.pitch, n.chord, root) && clashes (n.pitch, n.start, n.dur, above, 2))
            n.pitch = bass.note[i - 1].pitch;
    }
}

void Composer::copyBody (const Phrase& from, Phrase& out)
{
    int m = 0;
    for (int i = 0; i < from.n; ++i)
        if (! from.note[i].fixed) out.note[m++] = from.note[i];
    out.n = m;
}

// head up to `at`, tail from `at` on. out must not be head or tail.
void Composer::splice (const Phrase& head, const Phrase& tail, double at, Phrase& out)
{
    out.clear();
    for (int i = 0; i < head.n; ++i)
    {
        const Note& n = head.note[i];
        if (n.fixed || ! (n.start < at - 0.001)) continue;
        if (Note* x = out.add (n)) x->dur = std::min (x->dur, at - x->start - 0.04);
    }
    for (int j = 0; j < tail.n; ++j)
    {
        const Note& n = tail.note[j];
        if (n.fixed || ! (n.start >= at - 0.001)) continue;
        if (Note* x = out.add (n)) x->group += 1000;
    }
}

// The B section opens with the theme's first bar, fitted to its own harmony.
void Composer::carryMotif (const Phrase& bassNotes, int root, int mode, double length, Phrase& out)
{
    out.clear();
    for (int i = 0; i < themeUpper.n; ++i)
    {
        const Note& n = themeUpper.note[i];
        if (! n.fixed && n.start < length - 0.001) out.add (n);
    }
    int shift = ((findBassPitchAt (bassNotes, 0) - findBassPitchAt (themeBass, 0)) % 12 + 12) % 12;
    if (shift > 6) shift -= 12;
    if (shift == 0) shift = 3;

    struct Head { int group, was, now; };
    static constexpr int kMaxHeads = 64;
    Head heads[kMaxHeads];
    int nHeads = 0;

    for (int i = 0; i < out.n; ++i)
    {
        Note& n = out.note[i];
        const int old = n.pitch;
        const Head* head = nullptr;
        for (int h = 0; h < nHeads; ++h) if (heads[h].group == n.group) head = &heads[h];
        if (head == nullptr)
        {   // fitPitch: the nearest pitch to the shifted one that the harmony allows
            const int want = old + shift;
            const int* chord = chordAt (bassNotes, n.start);
            const int low = findBassPitchAt (bassNotes, n.start);
            int fitted = want;
            bool done = false;
            for (int d = 0; d <= 7 && ! done; ++d)
                for (int t = 0; t < 2 && ! done; ++t)
                {
                    const int p = t == 0 ? want + d : want - d;
                    if (p <= low) continue;
                    if (chord != nullptr ? inChord (p, chord, root) : (inMode (p, root, mode) && isConsonant (p, low))) { fitted = p; done = true; }
                }
            n.pitch = clampMidi (fitted);
            if (nHeads < kMaxHeads) heads[nHeads++] = { n.group, old, n.pitch };
        }
        else if (old == head->was) n.pitch = head->now;
        else n.pitch = scaleStep (head->now, old > head->was ? 1 : -1, root, mode);

        const double edge = slotEnd (n.start, length);
        n.dur = std::min (n.dur, edge - n.start - 0.04);
        const int* chord = chordAt (bassNotes, n.start);
        n.chordTone = chord != nullptr && inChord (n.pitch, chord, root);
    }
}

void Composer::stop()
{
    haveSignature = false;
    composed = false;
    phraseCount = 0;
}

void Composer::coldSong()
{
    haveSignature = false;
    composed = false;
    haveLockKey = false;
    bass.clear(); inner.clear(); upper.clear();
}

// The part of the script's ProcessMIDI that notices a changed control and starts the music again.
bool Composer::prepare (const ComposeSettings& s, int seed, bool reseed)
{
    currentSeed = seed;
    if (reseed) { reseedPending = true; reseedSeed = seed; }
    if (reseedPending && reseedSeed != seed) reseedPending = false;
    if (reseed) seedEngine (seed);

    const int beatsNow = barsPerPhrase (s.phraseLength) * beatsPerBar (s.timeFeel);
    const Signature now { s.root, s.mode, beatsNow, s.style, s.wander ? 0 : 1, s.poolSize, s.form ? 1 : 0, s.timeFeel, seed };
    const bool same = haveSignature && now.root == signature.root && now.mode == signature.mode && now.beats == signature.beats
                   && now.style == signature.style && now.pool == signature.pool && now.poolSize == signature.poolSize
                   && now.form == signature.form && now.feel == signature.feel && now.seed == signature.seed;
    if (same) return false;

    if (! reseedPending) seedEngine (seed);
    signature = now;
    haveSignature = true;

    // fix h: what a lock may keep
    const int wanderNow = s.wander ? 1 : 0;
    const bool released = ! haveLockKey || lockMode != s.mode || lockBeats != beatsNow || lockFeel != s.timeFeel || lockWander != wanderNow;
    const bool holdBass = s.lockBass && ! released, holdInner = s.lockInner && ! released, holdUpper = s.lockUpper && ! released;
    if (! released && s.root != lockRoot)
    {
        const int d = s.root - lockRoot;
        const bool hold[3] = { holdBass, holdInner, holdUpper };
        Phrase* lines[3] = { &bass, &inner, &upper };
        for (int v = 0; v < 3; ++v)
            if (hold[v])
                for (int i = 0; i < lines[v]->n; ++i)
                {
                    Note& n = lines[v]->note[i];
                    n.pitch = clampMidi (n.pitch + d);
                    if (n.hasHome) n.home = clampMidi (n.home + d);
                }
    }
    haveLockKey = true;
    lockMode = s.mode; lockBeats = beatsNow; lockFeel = s.timeFeel; lockWander = wanderNow; lockRoot = s.root;

    const bool keepBass = holdBass && bass.n > 0, keepInner = holdInner && inner.n > 0, keepUpper = holdUpper && upper.n > 0;
    if (! holdBass) ground = -1;
    if (! holdBass && ! holdInner && ! holdUpper) statePlan.valid = false;
    if (! keepBass) bass.clear();
    if (! keepInner) inner.clear();
    if (! keepUpper) upper.clear();
    composed = false;
    phraseCount = 0;
    haveTheme = false;
    return true;
}

bool Composer::compose (const ComposeSettings& s, long long index)
{
    const bool forceReseed = reseedPending;
    if (composed && index == cycleIndex && ! forceReseed) return false;
    composed = true;
    cycleIndex = index;

    cadence = beatsPerBar (s.timeFeel);
    beats = barsPerPhrase (s.phraseLength) * cadence;
    wandering = s.wander;
    const bool usePool = ! s.wander;
    const int poolSize = s.poolSize == 0 ? 4 : 8;
    const int every = s.changeEvery <= 0 ? 1 : s.changeEvery == 1 ? 2 : 4;
    const bool anyLock = s.lockBass || s.lockInner || s.lockUpper;
    locked = anyLock;

    if (anyLock && statePlan.valid && bass.n > 0) plan = statePlan;
    else makePlan (plan, beats, s.timeFeel, s.hemiola);
    const bool shaped = s.form && ! anyLock;
    if (forceReseed && shaped) phraseCount = 0;
    int step = shaped ? phraseCount % 4 : -1;
    if (step > 0 && ! haveTheme) { step = 0; phraseCount = 0; }
    sectionStep = step;

    if (step == -1)
    {
        haveTheme = false;
        const bool held = anyLock && ground >= 0 && ground < poolSize;
        if (! held && (ground < 0 || ground >= poolSize || phraseCount % every == 0 || forceReseed))
        {
            int pick = (int) std::floor (random() * (poolSize - 1));
            if (ground >= 0 && pick >= ground) ++pick;
            ground = ground < 0 ? (int) std::floor (random() * poolSize) : pick % poolSize;
        }
        ++phraseCount;
        if (! s.lockBass || bass.n == 0)
        {
            if (usePool) generateGroundBass (s, ground, beats, newBass);
            else generateBassLine (s, beats, newBass);
            copyPhrase (newBass, bass);
        }
        else if (s.mutation > 0) mutatePhrase (bass, s.mutation, s.root, s.mode);

        if (! s.lockUpper || upper.n == 0)
        {
            generateUpperVoice (s, bass, nullptr, s.ornaments, beats, true, newUpper);
            copyPhrase (newUpper, upper);
        }
        else if (s.mutation > 0) mutatePhrase (upper, s.mutation, s.root, s.mode);

        if (! s.lockInner || inner.n == 0)
        {
            generateUpperVoice (s, bass, &upper, 0, beats, false, newInner);
            copyPhrase (newInner, inner);
        }
        else if (s.mutation > 0) mutatePhrase (inner, s.mutation, s.root, s.mode);
    }
    else
    {
        ++phraseCount;
        const int body = beats - cadence;
        if (step == 1 || step == 3) plan = themePlan;
        double half = 0.0;
        for (int h = 1; h < plan.n; ++h)
            if (half == 0.0 || plan.slots[h] <= body / 2.0) half = plan.slots[h];

        if (step == 0 || step == 2)
        {
            int next = (int) std::floor (random() * poolSize);
            const int avoid = step == 2 ? themeGround : ground;
            if (next == avoid) next = (next + 1) % poolSize;
            ground = next;
            if (usePool) generateGroundBass (s, next, beats, newBass);
            else generateBassLine (s, beats, newBass);
        }
        else { ground = themeGround; copyBody (themeBass, newBass); }

        if (step == 3) { copyBody (themeUpper, newUpper); copyBody (themeInner, newInner); }
        else
        {
            generateUpperVoice (s, newBass, nullptr, s.ornaments, beats, true, newUpper);
            if (step == 1) { splice (themeUpper, newUpper, half, tempA); copyPhrase (tempA, newUpper); }
            if (step == 2)
            {
                const double length = std::min ((double) cadence, half);
                carryMotif (newBass, s.root, s.mode, length, tempB);
                splice (tempB, newUpper, length, tempA);
                copyPhrase (tempA, newUpper);
            }
            generateUpperVoice (s, newBass, &newUpper, 0, beats, false, newInner);
            if (step == 1) { splice (themeInner, newInner, half, tempA); copyPhrase (tempA, newInner); }
        }
        copyPhrase (newBass, bass);
        copyPhrase (newUpper, upper);
        copyPhrase (newInner, inner);
    }

    statePlan = plan;
    addCadence (s.root, beats, s.mode >= 3 ? 100 : s.picardy);
    tidyGround (s.root);
    tidyClashes (s.root, s.mode);
    if (step == 0)
    {
        haveTheme = true;
        themeGround = ground;
        themePlan = plan;
        copyBody (bass, themeBass);
        copyBody (upper, themeUpper);
        copyBody (inner, themeInner);
    }
    reseedPending = false;
    findChordStarts (s);
    return true;
}

// Where each chord of this phrase begins: the ground's chords (or, wandering, each bass note), then the cadence's two.
void Composer::findChordStarts (const ComposeSettings&)
{
    nStarts = 0;
    auto push = [this] (double b) { if (nStarts < kMaxSlots && (nStarts == 0 || b > starts[nStarts - 1] + 0.001)) starts[nStarts++] = b; };
    const double body = beats - cadence;
    if (! wandering)
        for (int i = 0; i < plan.n && plan.slots[i] < body - 0.001; ++i) push (plan.slots[i]);
    else
        for (int i = 0; i < bass.n; ++i)
            if (! bass.note[i].fixed && bass.note[i].start < body - 0.001) push (bass.note[i].start);
    for (int i = 0; i < bass.n; ++i)
        if (bass.note[i].fixed) push (bass.note[i].start);
}
}
