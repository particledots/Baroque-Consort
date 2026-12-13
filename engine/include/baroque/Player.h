// The player: what Logic says (playing, position, tempo, cycle) goes in, the notes to start and stop come out, each
// with its sample position in the block. Plain C++, no plugin code.
//
// All times are in quarter notes of the PIECE: 0 is the start of bar 1. A new note can only start on a "slot", every
// sixteenth (0.25). The player keeps the number of the next slot to play, so every slot is played exactly once,
// however Logic cuts time into blocks (approved fix d), including the first one after Play or a cycle (approved fix a).
//
// Own BPM: the player has its own clock. Play starts the piece from the beginning, Stop ends it, and Logic's cycle and
// playhead moves are ignored. Follow Logic: the piece position is Logic's song position.
// Before bar 1 (a count-in) nothing sounds (approved fix b).
//
// The five generated modes (milestone 3) are composed by Composer (Consort.h) and played from the same clock. Their
// notes sit anywhere, not only on sixteenths, so the player also keeps the position it has played up to; every note is
// played exactly once however Logic cuts time into blocks. Channels 1 to 3: bass, inner, upper.
//   From Bar:   how far into the music Play comes in (the bars before are composed and not heard). Taken at Play.
//   Ending:     Play Once stops after a round of four phrases.
//   Swell:      each chord grows from soft to full.
//
// Milestone 2. All four leave the notes exactly as they were when at their defaults.
//   From Bar:   which bar of the piece the position above starts in. Timing is not moved, only what is played there.
//               Own BPM takes it at Play; Follow Logic takes it at once (Logic's bar 1 plays that bar).
//   Ending:     Play Once stops after bar 36. Own BPM finishes the time through it is on; Follow Logic plays only the
//               first time through from Logic's start.
//   Bow Length: every note's length, 25 to 200 %.
//   Swell:      a controller (CC 11, 1 or 2) on each lit part's channel, updated every 32nd of a quarter note when it
//               changes. Whatever was sent is put back to rest when it is no longer wanted: CC 11 and 2 to 127, CC 1
//               to 0. With Swell off nothing is ever sent.
#pragma once

#include <baroque/ColdSong.h>
#include <baroque/Consort.h>

#include <memory>
#include <vector>

namespace baroque
{
    enum TempoSource { kOwnBpm = 0, kFollowLogic = 1 };
    enum SwellTo { kSwellOff = 0, kSwellCc11 = 1, kSwellCc1 = 2, kSwellCc2 = 3 };

    // What Logic says at the start of an audio block.
    struct HostBlock
    {
        bool playing = false;
        bool havePpq = false;
        double ppq = 0.0;                  // song position in quarter notes (bar 1 beat 1 = 0)
        double bpm = 120.0;                // <= 0: unknown, 120 is used
        bool looping = false;              // Logic's cycle
        double loopStart = 0.0, loopEnd = 0.0;
    };

    struct Settings
    {
        int rootPitch = kWrittenRoot;      // 36 to 64
        int seed = 2468;
        int variation = 0;                 // 0 to 100
        bool singer = true;
        bool part[4] = { true, true, true, true };   // bass, alto, top, tenor
        int tempoSource = kOwnBpm;
        int bpm = 40;                      // used with Own BPM
        bool newSeed = false;              // New Seed pressed and not yet taken in by the wrapper
        bool muted = false;                // bypassed: the clock runs on, nothing sounds
        bool once = false;                 // Ending: Play Once
        int startBar = 1;                  // 1 to 36
        int bowLength = 100;               // percent, 25 to 200
        int swell = kSwellOff;
        int swellDepth = 100;              // 0 to 100
        int mode = kColdSongMode;          // Harmonic Mode: 0 to 4 generated, 5 Cold Song
        ComposeSettings compose;           // the generated modes' controls (its root and mode are not used)
    };

    struct Event
    {
        int offset = 0;                    // sample position in the block
        bool on = false;
        int channel = 1;                   // 1 to 5
        int note = 60;
        int velocity = 0;
        double beat = 0.0;                 // position since bar 1 of Logic or of the own clock, for the tests
        int controller = -1;               // 0 or more: a control change, not a note; its value is in velocity
    };

    inline constexpr double kLateTolerance = 0.02;   // quarter notes: a slot this far behind Logic's position still plays
    inline constexpr double kCycleGap = 0.001;       // the script ends notes this far before the cycle's right edge
    inline constexpr int kTicksPerBeat = 32;         // how often the Swell is looked at
    inline constexpr double kSwellRestAfter = 2.0;   // quarter notes after Play Once ends, so no tail jumps in level

    class Player
    {
    public:
        Player();

        // One audio block. Events are APPENDED to out, in the order they are to be sent (offsets never go backwards).
        void process (double sampleRate, int numSamples, const HostBlock&, const Settings&, std::vector<Event>& out);

        void allOff (int offset, std::vector<Event>& out);                       // end every note that was started
        void allOffChannel (int channel, int offset, std::vector<Event>& out);   // the same, one channel
        void resendSwell();                  // send the Swell's value again even if it has not changed

        // True once after New Seed was taken: the wrapper then writes the new Seed and lets the button go.
        bool takeNewSeed (int& seed);

        int heldCount() const { return (int) held.size(); }
        int bar() const { return shownBar; }             // Cold Song: 1 to 36 of the piece; else the bar of the phrase; 0: none
        // What the panel shows of a generated phrase (only while bar() is not 0 and Cold Song is not playing).
        int phraseBars() const { return shownBars; }
        int section() const { return shownSection; }     // 0 A, 1 A', 2 B, 3 A, -1 none
        int ground() const { return shownGround; }       // 0 to 7, -1 wandering
        bool locked() const { return shownHeld; }        // a lock is on

    private:
        struct Held { int channel, note; double off; };
        std::vector<Held> held;

        bool running = false;
        int source = kOwnBpm;
        bool ownStarted = false;             // Own BPM: false while waiting for bar 1
        double ownPos = 0.0;
        bool haveExpected = false;           // Follow Logic
        double expected = 0.0;
        long long nextSlot = 0;
        int shownBar = 0;

        bool reseedLatched = false;
        int reseedFrom = -1, reseedTo = -1;  // until the Seed control shows the new value
        bool reseedReady = false;

        // ---- the generated modes ----
        std::unique_ptr<Composer> composer;  // made once; large
        bool coldNow = true;                 // the mode of the block being played
        double cursor = 0.0;                 // notes before this position have been played
        int genStartBar = 1;
        bool skipPending = false;            // From Bar: compose what lies before, at Play
        int composedCount = 0, onceLimit = 0;
        bool genEnded = false;
        double genEnd = 0.0;
        bool reseedNow = false;
        int shownBars = 4, shownSection = -1, shownGround = 0;
        bool shownHeld = false;

        bool litPart (int voice, const Settings&) const;
        void resetGenerated (int fromBar);
        void composeSettings (const Settings&, ComposeSettings&) const;
        void noteOn (double beat, int offset, int channel, int pitch, int velocity, double dur, double limit,
                     const Settings&, std::vector<Event>& out);
        void generatedSegment (double from, double to, double beatsPerSample, int base, int numSamples, double limit,
                               const Settings&, int seed, std::vector<Event>& out);
        int generatedSwell (double beat, const Settings&) const;

        static constexpr long long kNoEnd = 1LL << 60;
        int startEighth = 0;                 // From Bar, as eighths of the piece
        long long endEighth = kNoEnd;        // Play Once: the eighth of the piece (counting repeats) where it ends
        long long nextTick = 0;              // the next Swell tick
        int sentCc[kVoices] = { -1, -1, -1, -1, -1 };     // per part: the controller we have moved, or -1
        int sentValue[kVoices] = { -1, -1, -1, -1, -1 };

        double endBeat() const;              // the position where Play Once ends
        int barAt (double position) const;
        void updateEnd (const Settings&);
        void restSwell (int voice, int offset, double beat, std::vector<Event>& out);
        void restAllSwells (int offset, std::vector<Event>& out);
        void swellUpTo (double limit, bool including, double from, double beatsPerSample, int base, int numSamples,
                        const Settings&, int seed, std::vector<Event>& out);

        void startAt (double position);
        void segment (double from, double to, double beatsPerSample, int base, int numSamples, double limit,
                      const Settings&, int seed, std::vector<Event>& out);
        void flush (double upTo, bool including, double from, double beatsPerSample, int base, int numSamples, std::vector<Event>& out);
        void release (std::size_t index, int offset, double beat, std::vector<Event>& out);
    };
}
