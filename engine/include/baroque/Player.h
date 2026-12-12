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
#pragma once

#include <baroque/ColdSong.h>

#include <vector>

namespace baroque
{
    enum TempoSource { kOwnBpm = 0, kFollowLogic = 1 };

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
    };

    struct Event
    {
        int offset = 0;                    // sample position in the block
        bool on = false;
        int channel = 1;                   // 1 to 5
        int note = 60;
        int velocity = 0;
        double beat = 0.0;                 // piece position, for the tests
    };

    inline constexpr double kLateTolerance = 0.02;   // quarter notes: a slot this far behind Logic's position still plays
    inline constexpr double kCycleGap = 0.001;       // the script ends notes this far before the cycle's right edge

    class Player
    {
    public:
        Player();

        // One audio block. Events are APPENDED to out, in the order they are to be sent (offsets never go backwards).
        void process (double sampleRate, int numSamples, const HostBlock&, const Settings&, std::vector<Event>& out);

        void allOff (int offset, std::vector<Event>& out);                       // end every note that was started
        void allOffChannel (int channel, int offset, std::vector<Event>& out);   // the same, one channel

        // True once after New Seed was taken: the wrapper then writes the new Seed and lets the button go.
        bool takeNewSeed (int& seed);

        int heldCount() const { return (int) held.size(); }
        int bar() const { return shownBar; }             // 1 to 36, or 0 when nothing is running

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

        void startAt (double position);
        void segment (double from, double to, double beatsPerSample, int base, int numSamples, double limit,
                      const Settings&, int seed, std::vector<Event>& out);
        void flush (double upTo, bool including, double from, double beatsPerSample, int base, int numSamples, std::vector<Event>& out);
        void release (std::size_t index, int offset, double beat, std::vector<Event>& out);
    };
}
