// The notes of Cold Song, exactly as the Scripter script (v8.1) makes them. Plain C++, no plugin code.
#pragma once

#include <baroque/ColdSongData.h>
#include <cstdint>

namespace baroque
{
    inline constexpr int kBars = kEighths / 8;           // 36
    inline constexpr int kVoices = 5;                    // bass, alto, top, tenor, singer (MIDI channels 1 to 5)
    inline constexpr int kSinger = 4;
    inline constexpr int kWrittenRoot = 48;              // the script's Root Pitch for the written key (C minor)

    // One note of one eighth. at = 0, or 0.25 quarter notes after the eighth (the second bow of a "shiver").
    struct Note { int voice; int pitch; double at; double dur; int velocity; };
    inline constexpr int kMaxNotesPerEighth = 2 * (3 + kMaxTenor) + 1;

    // The script's rand(seed, a, b): 0 to just under 1.
    double scriptRand (int seed, int a, int b);

    // The script's eighthNotes(). index is 0 to kEighths - 1; variation 0 to 100. Returns how many notes were written.
    int eighthNotes (int index, int seed, int variation, int transpose, Note (&out)[kMaxNotesPerEighth]);

    // Milestone 2's Swell: the rise and fall the script gives the notes' loudness, as a controller value. index is the
    // eighth (0 to kEighths - 1), within how far into it (0 to under 1). The top is always 127; depth 0 to 100 sets
    // how far it dips (100: down to 64).
    int swellValue (int index, double within, int seed, int variation, int depth);

    // The script's deriveNextSeed(), used by New Seed.
    int deriveNextSeed (int seed);
}
