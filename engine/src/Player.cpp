#include <baroque/Player.h>

#include <algorithm>
#include <cmath>

namespace baroque
{
namespace
{
    constexpr double kNoLimit = 1.0e12;
    constexpr double kEdge = 1.0e-7;   // closer than this to the cycle's right edge counts as on it

    int controllerFor (int swell) { return swell == kSwellCc11 ? 11 : swell == kSwellCc1 ? 1 : swell == kSwellCc2 ? 2 : -1; }
    int restValue (int controller) { return controller == 1 ? 0 : 127; }

    int offsetAt (double beat, double from, double beatsPerSample, int base, int numSamples)
    {
        const double s = (double) base + std::floor ((beat - from) / beatsPerSample + 1.0e-6);
        return (int) std::max (0.0, std::min ((double) std::max (0, numSamples - 1), s));
    }
}

Player::Player() : composer (std::make_unique<Composer>()) { held.reserve (512); }

bool Player::litPart (int v, const Settings& s) const
{
    if (coldNow) return v == kSinger ? s.singer : s.part[v];
    return v < kLines && s.part[v];
}

void Player::resetGenerated (int fromBar)
{
    genStartBar = fromBar;
    composedCount = onceLimit = 0;
    genEnded = false;
}

void Player::composeSettings (const Settings& s, ComposeSettings& c) const
{
    c = s.compose;
    c.root = s.rootPitch;
    c.mode = std::max (0, std::min (kColdSongMode - 1, s.mode));
}

void Player::release (std::size_t i, int offset, double beat, std::vector<Event>& out)
{
    out.push_back ({ offset, false, held[i].channel, held[i].note, 0, beat });
    held.erase (held.begin() + (std::ptrdiff_t) i);
}

void Player::allOff (int offset, std::vector<Event>& out)
{
    while (! held.empty())
        release (0, offset, held.front().off, out);
}

void Player::allOffChannel (int channel, int offset, std::vector<Event>& out)
{
    for (std::size_t i = 0; i < held.size();)
        if (held[i].channel == channel) release (i, offset, held[i].off, out);
        else ++i;
}

bool Player::takeNewSeed (int& seed)
{
    if (! reseedReady) return false;
    reseedReady = false;
    seed = reseedTo;
    return true;
}

void Player::resendSwell()
{
    for (int& v : sentValue) v = -1;
}

void Player::restSwell (int voice, int offset, double beat, std::vector<Event>& out)
{
    if (sentCc[voice] < 0) return;
    out.push_back ({ offset, false, voice + 1, 0, restValue (sentCc[voice]), beat, sentCc[voice] });
    sentCc[voice] = sentValue[voice] = -1;
}

void Player::restAllSwells (int offset, std::vector<Event>& out)
{
    for (int v = 0; v < kVoices; ++v) restSwell (v, offset, 0.0, out);
}

double Player::endBeat() const
{
    if (! coldNow) return genEnded ? genEnd : kNoLimit;
    return endEighth == kNoEnd ? kNoLimit : (double) (endEighth - startEighth) * 0.5;
}

int Player::barAt (double position) const
{
    if (position >= endBeat()) return 0;
    return (int) ((((long long) std::floor (position / 4.0)) + startEighth / 8) % kBars) + 1;
}

// Play Once. Follow Logic: the first time through, counted from Logic's start. Own BPM: the end of the time through it
// is on when Once is first seen.
void Player::updateEnd (const Settings& s)
{
    if (! s.once) endEighth = kNoEnd;
    else if (source == kFollowLogic) endEighth = kEighths;
    else if (endEighth == kNoEnd) endEighth = ((nextSlot / 2 + startEighth) / kEighths + 1) * kEighths;
}

// The Swell's ticks up to a position: every one is looked at exactly once, however Logic cuts time into blocks.
void Player::swellUpTo (double limit, bool including, double from, double bps, int base, int numSamples,
                        const Settings& s, int seed, std::vector<Event>& out)
{
    static constexpr double tick = 1.0 / kTicksPerBeat;
    for (;;)
    {
        const double beat = (double) nextTick * tick;
        if (including ? beat > limit : beat >= limit) return;
        ++nextTick;

        const int cc = s.muted ? -1 : controllerFor (s.swell);
        bool anySent = false;
        for (int c : sentCc) anySent = anySent || c >= 0;
        if (cc < 0 && ! anySent) continue;

        flush (beat, true, from, bps, base, numSamples, out);
        const int offset = offsetAt (beat, from, bps, base, numSamples);
        if (beat >= endBeat())
        {   // the piece is over: hold the last value, then put it back once the last notes have died away
            if (beat >= endBeat() + kSwellRestAfter && held.empty())
                for (int v = 0; v < kVoices; ++v) restSwell (v, offset, beat, out);
            continue;
        }

        int value = 0;
        if (cc >= 0 && coldNow)
        {
            const double eighths = beat * 2.0 + (double) startEighth;
            const double whole = std::floor (eighths);
            value = swellValue ((int) ((long long) whole % kEighths), eighths - whole, seed, s.variation, s.swellDepth);
        }
        else if (cc >= 0)
            value = generatedSwell (beat, s);
        for (int v = 0; v < kVoices; ++v)
        {
            const int want = litPart (v, s) ? cc : -1;
            if (want >= 0 && (sentCc[v] != want || sentValue[v] != value))
            {
                out.push_back ({ offset, false, v + 1, 0, value, beat, want });
                sentCc[v] = want;
                sentValue[v] = value;
            }
        }
    }
}

// The first slot to play from a position: one that lies no more than the tolerance behind it, and never before bar 1.
void Player::startAt (double position)
{
    nextSlot = std::max (0LL, (long long) std::ceil ((position - kLateTolerance) * 4.0));
    nextTick = std::max (0LL, (long long) std::ceil ((position - kLateTolerance) * kTicksPerBeat));
    cursor = std::max (0.0, position - kLateTolerance);
}

// Sends a note and remembers when to end it.
void Player::noteOn (double beat, int offset, int channel, int pitch, int velocity, double dur, double limit,
                     const Settings& s, std::vector<Event>& out)
{
    for (std::size_t h = 0; h < held.size(); ++h)        // the same note still sounding: end it first
        if (held[h].channel == channel && held[h].note == pitch) { release (h, offset, beat, out); break; }
    double off = beat + dur * (s.bowLength / 100.0);
    if (beat < limit) off = std::min (off, limit);
    out.push_back ({ offset, true, channel, pitch, velocity, beat });
    held.push_back ({ channel, pitch, off });
}

// The Swell of a generated phrase: each chord grows from soft to full, arriving a little before the next one.
int Player::generatedSwell (double beat, const Settings& s) const
{
    const int beats = composer->phraseBeats();
    const double rel = std::max (0.0, beat + (genStartBar - 1) * composer->barLength() - (double) (composer->index() * beats));
    double starts[Composer::kMaxSlots];
    const int n = composer->chordStarts (starts);
    double from = 0.0, to = beats;
    for (int i = 0; i < n; ++i)
    {
        if (starts[i] <= rel + 1.0e-9) from = starts[i];
        else { to = starts[i]; break; }
    }
    const double len = std::max (0.25, to - from);
    const double frac = std::min (1.0, std::max (0.0, rel - from) / std::max (len - 0.5, len * 0.5));
    return (int) std::floor (127.0 - (s.swellDepth / 100.0) * 63.0 * (1.0 - frac) + 0.5);
}

void Player::generatedSegment (double from, double to, double bps, int base, int numSamples, double limit,
                               const Settings& s, int seed, std::vector<Event>& out)
{
    ComposeSettings c;
    composeSettings (s, c);
    const int barLen = beatsPerBar (c.timeFeel);
    const int beats = barsPerPhrase (c.phraseLength) * barLen;
    const double offBeats = (double) ((genStartBar - 1) * barLen);

    if (composer->prepare (c, seed, reseedNow)) composedCount = onceLimit = 0;
    reseedNow = false;
    if (! s.once) { onceLimit = 0; genEnded = false; }

    const double start = std::max (0.0, from);
    if (skipPending && to > 1.0e-9)
    {   // From Bar: what lies before is composed (the music depends on it) and not heard
        skipPending = false;
        const long long first = (long long) std::floor ((start + 1.0e-6) / beats);
        const long long target = (long long) std::floor ((start + offBeats + 1.0e-6) / beats);
        for (long long k = first; k < target; ++k)
            if (composer->compose (c, k)) ++composedCount;
    }

    double pos = cursor;
    while (! genEnded && pos < to - 1.0e-9)
    {
        const long long k = (long long) std::floor ((std::max (pos, start) + offBeats + 1.0e-6) / beats);
        const double phraseStart = (double) (k * beats) - offBeats;
        const double pieceEnd = std::max (pos + 1.0e-6, std::min (to, phraseStart + beats));
        if (! composer->has (k) && s.once && onceLimit > 0 && composedCount >= onceLimit)
        {
            genEnded = true;
            genEnd = std::max (0.0, phraseStart);
            break;
        }
        if (composer->compose (c, k)) ++composedCount;
        if (s.once && onceLimit == 0) onceLimit = ((std::max (1, composedCount) + 3) / 4) * 4;

        if (shownBar == 0)
        {
            const double rel = std::max (pos, start) + offBeats - (double) (k * beats);
            shownBar = 1 + std::max (0, std::min (beats / barLen - 1, (int) std::floor ((rel + 1.0e-6) / barLen)));
            shownBars = beats / barLen;
            shownSection = composer->section();
            shownGround = composer->groundIndex();
            shownHeld = composer->anyLock();
        }

        // this stretch's notes, earliest first; at one moment bass, then inner, then upper (the script's order)
        struct Due { double beat; int line, index; };
        Due due[kLines * Composer::kMaxNotes];
        int n = 0;
        for (int v = 0; v < kLines; ++v)
        {
            if (s.muted || ! s.part[v]) continue;
            const auto& line = composer->line (v);
            for (int i = 0; i < line.n; ++i)
            {
                const double beat = phraseStart + line.note[i].start;
                if (beat >= pos - 1.0e-9 && beat < pieceEnd - 1.0e-9) due[n++] = { beat, v, i };
            }
        }
        std::sort (due, due + n, [] (const Due& a, const Due& b)
                   { return a.beat != b.beat ? a.beat < b.beat : a.line != b.line ? a.line < b.line : a.index < b.index; });
        for (int i = 0; i < n; ++i)
        {
            const double beat = due[i].beat;
            const auto& x = composer->line (due[i].line).note[due[i].index];
            swellUpTo (beat, true, from, bps, base, numSamples, s, seed, out);
            flush (beat, true, from, bps, base, numSamples, out);
            noteOn (beat, offsetAt (beat, from, bps, base, numSamples), due[i].line + 1, std::max (0, std::min (127, x.pitch)),
                    std::max (1, std::min (127, x.velocity)), x.dur, limit, s, out);
        }
        swellUpTo (pieceEnd, false, from, bps, base, numSamples, s, seed, out);
        flush (pieceEnd, false, from, bps, base, numSamples, out);
        pos = pieceEnd;
    }
    swellUpTo (to, false, from, bps, base, numSamples, s, seed, out);
    flush (to, false, from, bps, base, numSamples, out);
    cursor = std::max (cursor, to);
    nextSlot = std::max (nextSlot, (long long) std::ceil (to * 4.0 - 1.0e-9));
}

// Ends the notes due before (or at) a position, earliest first.
void Player::flush (double upTo, bool including, double from, double bps, int base, int numSamples, std::vector<Event>& out)
{
    for (;;)
    {
        std::size_t best = held.size();
        for (std::size_t i = 0; i < held.size(); ++i)
            if ((including ? held[i].off <= upTo : held[i].off < upTo) && (best == held.size() || held[i].off < held[best].off))
                best = i;
        if (best == held.size()) return;
        release (best, offsetAt (held[best].off, from, bps, base, numSamples), held[best].off, out);
    }
}

void Player::segment (double from, double to, double bps, int base, int numSamples, double limit,
                      const Settings& s, int seed, std::vector<Event>& out)
{
    if (! coldNow) { generatedSegment (from, to, bps, base, numSamples, limit, s, seed, out); return; }

    static constexpr int order[kVoices] = { 0, 3, 1, 2, 4 };   // the script's order: bass, tenor, alto, top, singer
    Note notes[kMaxNotesPerEighth];

    while ((double) nextSlot * 0.25 < to)
    {
        const double beat = (double) nextSlot * 0.25;
        swellUpTo (beat, true, from, bps, base, numSamples, s, seed, out);   // the level is set before the note
        flush (beat, true, from, bps, base, numSamples, out);
        const int offset = offsetAt (beat, from, bps, base, numSamples);
        const long long eighth = nextSlot / 2 + startEighth;
        const double at = (nextSlot % 2) != 0 ? 0.25 : 0.0;
        ++nextSlot;
        if (s.muted || eighth >= endEighth) continue;

        const int count = eighthNotes ((int) (eighth % kEighths), seed, s.variation, s.rootPitch - kWrittenRoot, notes);
        for (int voice : order)
        {
            if (voice == kSinger ? ! s.singer : ! s.part[voice]) continue;
            for (int i = 0; i < count; ++i)
            {
                const Note& n = notes[i];
                if (n.voice != voice || n.at != at) continue;
                noteOn (beat, offset, voice + 1, std::max (0, std::min (127, n.pitch)), n.velocity, n.dur, limit, s, out);
            }
        }
    }
    swellUpTo (to, false, from, bps, base, numSamples, s, seed, out);
    flush (to, false, from, bps, base, numSamples, out);
    cursor = std::max (cursor, to);
}

void Player::process (double sampleRate, int numSamples, const HostBlock& host, const Settings& s, std::vector<Event>& out)
{
    if (sampleRate <= 0.0) sampleRate = 44100.0;

    if (s.muted) { allOff (0, out); restAllSwells (0, out); }

    if (! host.playing)
    {
        allOff (0, out);
        restAllSwells (0, out);
        running = false;
        shownBar = 0;
        return;
    }
    if (numSamples <= 0) return;

    coldNow = s.mode == kColdSongMode;

    // New Seed (only while playing, as in the script)
    reseedNow = false;
    if (s.newSeed && ! reseedLatched)
    {
        reseedLatched = true;
        reseedFrom = s.seed;
        reseedTo = deriveNextSeed (s.seed);
        reseedReady = true;
        reseedNow = true;
    }
    if (! s.newSeed) reseedLatched = false;
    if (reseedTo >= 0 && s.seed != reseedFrom) reseedTo = reseedFrom = -1;   // the Seed control has moved on
    const int seed = reseedTo >= 0 ? reseedTo : s.seed;

    const double hostBpm = host.bpm > 0.0 ? host.bpm : 120.0;
    const double hostBps = hostBpm / (60.0 * sampleRate);
    const int fromBar = std::max (1, std::min ((int) kBars, s.startBar));

    // Swell switched off, moved to another controller, or a part unlit: what was moved goes back at once
    for (int v = 0; v < kVoices; ++v)
    {
        if (sentCc[v] != (litPart (v, s) ? controllerFor (s.swell) : -1)) restSwell (v, 0, 0.0, out);
    }

    if (! running)
    {
        running = true;
        source = s.tempoSource;
        ownStarted = false;
        ownPos = 0.0;
        haveExpected = false;
        nextSlot = 0;
        nextTick = 0;
        startEighth = (fromBar - 1) * 8;     // Own BPM keeps this until the next Play
        endEighth = kNoEnd;
        composer->stop();                    // every Play starts fresh (approved fix e)
        resetGenerated (fromBar);
        skipPending = true;
        cursor = 0.0;
    }
    else if (s.tempoSource != source)
    {
        allOff (0, out);
        source = s.tempoSource;
        startEighth = (fromBar - 1) * 8;
        endEighth = kNoEnd;
        resetGenerated (fromBar);
        if (source == kOwnBpm)
        {   // carry on from where the piece is
            ownStarted = true;
            ownPos = std::max (0.0, haveExpected ? expected : 0.0);
            startAt (ownPos);
        }
        haveExpected = false;
    }

    if (coldNow)
    {   // Cold Song overwrites what the other modes composed: going back starts them at A
        composer->coldSong();
        resetGenerated (genStartBar);
        skipPending = false;
    }
    else
        endEighth = kNoEnd;

    if (source == kOwnBpm)
    {
        const double bps = (double) std::max (1, s.bpm) / (60.0 * sampleRate);
        int base = 0;
        if (! ownStarted)
        {
            if (host.havePpq && host.ppq < -kLateTolerance)
            {   // a count-in: wait for bar 1
                const double wait = std::floor (-host.ppq / hostBps + 0.5);
                if (wait >= (double) numSamples) { shownBar = 0; return; }
                base = (int) wait;
            }
            ownStarted = true;
            ownPos = 0.0;
            nextSlot = 0;
            nextTick = 0;
            cursor = 0.0;
        }
        const double to = ownPos + (double) (numSamples - base) * bps;
        if (coldNow) updateEnd (s);
        shownBar = coldNow ? barAt (ownPos) : 0;
        segment (ownPos, to, bps, base, numSamples, kNoLimit, s, seed, out);
        ownPos = to;
        return;
    }

    if (! host.havePpq) { allOff (0, out); restAllSwells (0, out); haveExpected = false; shownBar = 0; return; }

    startEighth = (fromBar - 1) * 8;
    if (coldNow) updateEnd (s);

    const double from = host.ppq;
    const double to = from + (double) numSamples * hostBps;
    if (! haveExpected || std::abs (from - expected) > kLateTolerance)
    {   // Play, or Logic jumped (a cycle, a moved playhead)
        allOff (0, out);
        startAt (from);
    }
    shownBar = from < 0.0 || ! coldNow ? 0 : barAt (from);

    const bool cycle = host.looping && host.loopEnd > host.loopStart;
    const double limit = cycle ? host.loopEnd - kCycleGap : kNoLimit;
    haveExpected = true;

    if (cycle && from < host.loopEnd + kEdge && to > host.loopEnd - kEdge)
    {   // the cycle's right edge falls inside this block (or on one of its ends): the note that would start ON the
        // edge belongs to the next lap, so it is not played here
        segment (from, host.loopEnd - kEdge, hostBps, 0, numSamples, limit, s, seed, out);
        expected = to;
        if (to > host.loopEnd + kEdge)
        {
            const int base = offsetAt (host.loopEnd, from, hostBps, 0, numSamples);
            allOff (base, out);
            const double left = host.loopStart, right = left + std::max (0.0, to - host.loopEnd);
            startAt (left);
            segment (left, right, hostBps, base, numSamples, limit, s, seed, out);
            expected = right;
        }
        return;
    }

    segment (from, to, hostBps, 0, numSamples, limit, s, seed, out);
    expected = to;
}
}
