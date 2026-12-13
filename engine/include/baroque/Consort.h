// The five generated harmonic modes (Dorian, Harmonic Minor, Phrygian, Major, Mixolydian), exactly as the Scripter
// script (v8.1) composes them: the ground or wandering bass, the two upper voices that listen to it and to each other,
// the A A' B A form, locks and mutation, the cadence and the tidying. Plain C++, no plugin code.
//
// A function here has the name of the script's function it copies. The order in which random numbers are drawn is part
// of the music, so conditions are written in the script's order.
//
// Approved differences from the script (2026-12-12), each held by compare.js:
//   e. every Play starts fresh: the same settings give the same music
//   f. nothing is composed before bar 1
//   g. Cold Song Variation does not restart these modes
//   h. a locked part moves with the Key; a change of Mode, Phrase Length, Time Feel or Ground Source lets it go
//
// No memory is allocated after construction: everything lives inside the object, so it can run on the audio thread.
#pragma once

#include <cstdint>

namespace baroque
{
    inline constexpr int kColdSongMode = 5;              // modes 0 to 4 are the generated ones
    inline constexpr int kLines = 3;                     // bass, inner, upper
    enum Line { kBass = 0, kInner = 1, kUpper = 2 };

    // The script's controls, as the menus' positions.
    struct ComposeSettings
    {
        int root = 48;                                   // 36 to 64
        int mode = 0;                                    // 0 to 4
        int phraseLength = 1;                            // 2, 4, 8 bars
        int style = 0;                                   // Dotted, Flowing, Passacaglia
        int suspensions = 65, chromatic = 35, ornaments = 40, passing = 30, picardy = 50, hemiola = 50;
        bool lockBass = false, lockInner = false, lockUpper = false;
        int mutation = 0;                                // 0 to 50
        bool wander = false;                             // Ground Source: Wandering
        int poolSize = 1;                                // 4, 8 grounds
        int changeEvery = 1;                             // 1, 2, 4 phrases
        bool form = true;                                // A A' B A
        int timeFeel = 0;                                // 4/4, Sarabande, Chaconne
    };

    inline int beatsPerBar (int timeFeel) { return timeFeel == 0 ? 4 : 3; }
    inline int barsPerPhrase (int phraseLength) { return phraseLength <= 0 ? 2 : phraseLength == 1 ? 4 : 8; }

    class Composer
    {
    public:
        static constexpr int kMaxNotes = 320;            // per line per phrase; 8 bars need under 200
        static constexpr int kMaxSlots = 48;

        struct Note
        {
            int group = 0, pitch = 60, home = 60, velocity = 80, interval = 0;
            double start = 0.0, dur = 0.0;
            int chord[3] = { 0, 0, 0 };
            bool hasChord = false, hasHome = false, fixed = false, plain = false, chordTone = false;
        };
        struct Phrase
        {
            int n = 0;
            Note note[kMaxNotes];
            void clear() { n = 0; }
            Note* add (const Note& x) { if (n >= kMaxNotes) return nullptr; note[n] = x; return &note[n++]; }
        };

        Composer();

        // The script's stop: the next compose() starts a fresh piece (fix e). Locked parts are remembered.
        void stop();
        // Cold Song has been playing: it overwrites the script's phrases, so nothing locked survives it.
        void coldSong();

        // Call once for each stretch of time, before compose(). True if a control has restarted the music.
        // reseed: New Seed was pressed and `seed` is already the new one.
        bool prepare (const ComposeSettings&, int seed, bool reseed);

        // Makes sure the phrase with this number (0 = the one that starts at beat 0) is the current one. True if it
        // had to be composed.
        bool compose (const ComposeSettings&, long long index);

        bool has (long long index) const { return composed && index == cycleIndex; }
        long long index() const { return cycleIndex; }

        const Phrase& line (int which) const { return which == kBass ? bass : which == kInner ? inner : upper; }
        int phraseBeats() const { return beats; }
        int barLength() const { return cadence; }        // quarter notes: 4 or 3
        int section() const { return sectionStep; }      // 0 A, 1 A', 2 B, 3 A; -1 with the form off or a lock on
        int groundIndex() const { return wandering ? -1 : ground; }
        bool anyLock() const { return locked; }

        // Where the chords of the current phrase start, in quarter notes from its start (for the Swell). Returns how
        // many; the last chord ends at phraseBeats().
        int chordStarts (double (&out)[kMaxSlots]) const { for (int i = 0; i < nStarts; ++i) out[i] = starts[i]; return nStarts; }

    private:
        struct Plan { int feel = 0, n = 0; double slots[kMaxSlots] = {}; bool hasHemiola = false; double hemiola = 0.0; bool valid = false; };
        struct Event { double start = 0, raw = 0, dur = 0; int velocity = 0; bool strong = false; };
        struct Grid { static constexpr int kMax = 160; int n = 0; Event e[kMax]; void add (const Event& x) { if (n < kMax) e[n++] = x; } };
        struct Signature { int root, mode, beats, style, pool, poolSize, form, feel, seed; };

        // ---- the script's state ----
        std::int64_t engineRandomState = 2468;
        bool haveSignature = false;
        Signature signature {};
        bool composed = false;
        long long cycleIndex = 0;
        int ground = -1, phraseCount = 0;
        bool haveTheme = false;
        int themeGround = 0;
        Plan plan, statePlan, themePlan;
        Phrase bass, inner, upper, themeBass, themeInner, themeUpper;
        bool haveLockKey = false;
        int lockMode = 0, lockBeats = 0, lockFeel = 0, lockWander = 0, lockRoot = 48;
        int reseedSeed = 0;
        bool reseedPending = false;
        int currentSeed = 2468;

        // ---- this phrase ----
        int cadence = 4, beats = 16, sectionStep = -1;
        bool wandering = false, locked = false;
        int nStarts = 0;
        double starts[kMaxSlots] = {};

        // scratch, kept here so nothing large sits on the audio thread's stack
        Phrase newBass, newUpper, newInner, tempA, tempB;
        Grid grid, splitGrid;

        double random();
        void seedEngine (int);
        double randFloat (double, double);
        int pickWeighted (const double* weights, int n);

        void makePlan (Plan&, int totalBeats, int feel, int hemiolaPct);
        double slotEnd (double beat, double bodyEnd) const;
        bool evalFragmentStrong (double startBeat, bool originalIsStrong) const;
        void tripleGrid (double totalBeats, Grid&);
        void buildRhythmGrid (double totalBeats, int styleIdx, Grid&);
        void splitAtChords (const Grid& in, double bodyEnd, Grid& out) const;
        void generateBassLine (const ComposeSettings&, int totalBeats, Phrase& out);
        void generateGroundBass (const ComposeSettings&, int groundIdx, int totalBeats, Phrase& out);
        bool findPassingPath (const Event& g, const Event& next, const Phrase& bassNotes, const Phrase* upperNotes, int root,
                              int mode, bool isUpper, const Note& prev, int& passingPitch, int& resolutionPitch) const;
        int chooseNote (const Event& g, const Phrase& bassNotes, const Phrase* upperNotes, int root, int mode, bool isUpper,
                        const Note* prev, double phraseProgress);
        void generateUpperVoice (const ComposeSettings&, const Phrase& bassNotes, const Phrase* upperNotes, int ornPct,
                                 int totalBeats, bool isUpper, Phrase& out);
        void addCadence (int root, int totalBeats, int picardyPct);
        void mutatePhrase (Phrase&, int mutationPct, int root, int mode);
        void tidyClashes (int root, int mode);
        void tidyGround (int root);
        static void copyBody (const Phrase& from, Phrase& out);
        void splice (const Phrase& head, const Phrase& tail, double at, Phrase& out);
        void carryMotif (const Phrase& bassNotes, int root, int mode, double length, Phrase& out);
        void findChordStarts (const ComposeSettings&);
    };
}
