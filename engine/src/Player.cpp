#include <baroque/Player.h>

#include <algorithm>
#include <cmath>

namespace baroque
{
namespace
{
    constexpr double kNoLimit = 1.0e12;
    constexpr double kEdge = 1.0e-7;   // closer than this to the cycle's right edge counts as on it

    int offsetAt (double beat, double from, double beatsPerSample, int base, int numSamples)
    {
        const double s = (double) base + std::floor ((beat - from) / beatsPerSample + 1.0e-6);
        return (int) std::max (0.0, std::min ((double) std::max (0, numSamples - 1), s));
    }
}

Player::Player() { held.reserve (512); }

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

// The first slot to play from a position: one that lies no more than the tolerance behind it, and never before bar 1.
void Player::startAt (double position)
{
    nextSlot = std::max (0LL, (long long) std::ceil ((position - kLateTolerance) * 4.0));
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
    static constexpr int order[kVoices] = { 0, 3, 1, 2, 4 };   // the script's order: bass, tenor, alto, top, singer
    Note notes[kMaxNotesPerEighth];

    while ((double) nextSlot * 0.25 < to)
    {
        const double beat = (double) nextSlot * 0.25;
        flush (beat, true, from, bps, base, numSamples, out);
        const int offset = offsetAt (beat, from, bps, base, numSamples);
        const long long eighth = nextSlot / 2;
        const double at = (nextSlot % 2) != 0 ? 0.25 : 0.0;
        ++nextSlot;
        if (s.muted) continue;

        const int count = eighthNotes ((int) (eighth % kEighths), seed, s.variation, s.rootPitch - kWrittenRoot, notes);
        for (int voice : order)
        {
            if (voice == kSinger ? ! s.singer : ! s.part[voice]) continue;
            for (int i = 0; i < count; ++i)
            {
                const Note& n = notes[i];
                if (n.voice != voice || n.at != at) continue;
                const int channel = voice + 1;
                const int pitch = std::max (0, std::min (127, n.pitch));
                for (std::size_t h = 0; h < held.size(); ++h)        // the same note still sounding: end it first
                    if (held[h].channel == channel && held[h].note == pitch) { release (h, offset, beat, out); break; }
                double off = beat + n.dur;
                if (beat < limit) off = std::min (off, limit);
                out.push_back ({ offset, true, channel, pitch, n.velocity, beat });
                held.push_back ({ channel, pitch, off });
            }
        }
    }
    flush (to, false, from, bps, base, numSamples, out);
}

void Player::process (double sampleRate, int numSamples, const HostBlock& host, const Settings& s, std::vector<Event>& out)
{
    if (sampleRate <= 0.0) sampleRate = 44100.0;

    if (s.muted) allOff (0, out);

    if (! host.playing)
    {
        allOff (0, out);
        running = false;
        shownBar = 0;
        return;
    }
    if (numSamples <= 0) return;

    // New Seed (only while playing, as in the script)
    if (s.newSeed && ! reseedLatched)
    {
        reseedLatched = true;
        reseedFrom = s.seed;
        reseedTo = deriveNextSeed (s.seed);
        reseedReady = true;
    }
    if (! s.newSeed) reseedLatched = false;
    if (reseedTo >= 0 && s.seed != reseedFrom) reseedTo = reseedFrom = -1;   // the Seed control has moved on
    const int seed = reseedTo >= 0 ? reseedTo : s.seed;

    const double hostBpm = host.bpm > 0.0 ? host.bpm : 120.0;
    const double hostBps = hostBpm / (60.0 * sampleRate);

    if (! running)
    {
        running = true;
        source = s.tempoSource;
        ownStarted = false;
        ownPos = 0.0;
        haveExpected = false;
        nextSlot = 0;
    }
    else if (s.tempoSource != source)
    {
        allOff (0, out);
        source = s.tempoSource;
        if (source == kOwnBpm)
        {   // carry on from where the piece is
            ownStarted = true;
            ownPos = std::max (0.0, haveExpected ? expected : 0.0);
            startAt (ownPos);
        }
        haveExpected = false;
    }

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
        }
        const double to = ownPos + (double) (numSamples - base) * bps;
        shownBar = (int) (((long long) std::floor (ownPos / 4.0)) % kBars) + 1;
        segment (ownPos, to, bps, base, numSamples, kNoLimit, s, seed, out);
        ownPos = to;
        return;
    }

    if (! host.havePpq) { allOff (0, out); haveExpected = false; shownBar = 0; return; }

    const double from = host.ppq;
    const double to = from + (double) numSamples * hostBps;
    if (! haveExpected || std::abs (from - expected) > kLateTolerance)
    {   // Play, or Logic jumped (a cycle, a moved playhead)
        allOff (0, out);
        startAt (from);
    }
    shownBar = from < 0.0 ? 0 : (int) (((long long) std::floor (from / 4.0)) % kBars) + 1;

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
