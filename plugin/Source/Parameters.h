// Every control of Baroque Consort, as Logic sees it.
//
// IMPORTANT: these ids, their order, ranges and menu lists were fixed in the first build (0.1.0) and must never
// change. Saved projects and automation refer to them. Controls for later milestones are already here (they are
// stored, and shown dimmed on the panel) so nothing has to be added in between.
// If something must be added one day, add it at the END with ParameterID version 2.
//
// The first 23 are the Scripter script's controls, in its order, with its names, ranges and menus. Two defaults differ
// (approved): Root Pitch starts at 48 (the written key) and Harmonic Mode at Cold Song.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <baroque/Player.h>

namespace BqParams
{
    // The script's controls
    inline constexpr const char* root         = "root";
    inline constexpr const char* seed         = "seed";
    inline constexpr const char* mode         = "mode";
    inline constexpr const char* phraseLength = "phraseLength";
    inline constexpr const char* style        = "style";
    inline constexpr const char* suspensions  = "suspensions";
    inline constexpr const char* chromatic    = "chromatic";
    inline constexpr const char* ornaments    = "ornaments";
    inline constexpr const char* lockBass     = "lockBass";
    inline constexpr const char* lockInner    = "lockInner";
    inline constexpr const char* lockUpper    = "lockUpper";
    inline constexpr const char* mutation     = "mutation";
    inline constexpr const char* newSeed      = "newSeed";
    inline constexpr const char* picardy      = "picardy";
    inline constexpr const char* groundSource = "groundSource";
    inline constexpr const char* poolSize     = "poolSize";
    inline constexpr const char* changeEvery  = "changeEvery";
    inline constexpr const char* form         = "form";
    inline constexpr const char* timeFeel     = "timeFeel";
    inline constexpr const char* hemiola      = "hemiola";
    inline constexpr const char* passing      = "passing";
    inline constexpr const char* variation    = "variation";
    inline constexpr const char* singer       = "singer";        // On, Off
    // The plugin's own
    inline constexpr const char* tempoSource  = "tempoSource";   // Own BPM, Follow Logic
    inline constexpr const char* bpm          = "bpm";
    inline constexpr const char* partBass     = "partBass";
    inline constexpr const char* partAlto     = "partAlto";
    inline constexpr const char* partTop      = "partTop";
    inline constexpr const char* partTenor    = "partTenor";
    // Milestone 2
    inline constexpr const char* ending       = "ending";        // Repeat, Play Once
    inline constexpr const char* startBar     = "startBar";
    inline constexpr const char* bowLength    = "bowLength";
    inline constexpr const char* swell        = "swell";         // Off, CC 11, CC 1, CC 2
    inline constexpr const char* swellDepth   = "swellDepth";

    extern const juce::StringArray modeNames;       // the six harmonic modes, Cold Song last (index kColdSongMode)
    inline constexpr int kColdSongMode = 5;

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // "C minor, as written", "D minor, +2" for a Root Pitch.
    juce::String keyName (int rootPitch);
    juce::String keyOffset (int rootPitch);
    juce::String keyText (int rootPitch);
    juce::String keyName (int rootPitch, int modeIndex);     // "D Dorian", "D harmonic minor" ...; Cold Song: "D minor"

    // The current values, for the player.
    baroque::Settings read (const juce::AudioProcessorValueTreeState&);
}
