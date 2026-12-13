#include "Parameters.h"

namespace BqParams
{
const juce::StringArray modeNames { "Dorian (minor mode)", "Harmonic Minor", "Phrygian Shade", "Major", "Mixolydian",
                                    "Cold Song (Chromatic Minor)" };

juce::String keyName (int rootPitch)
{
    static const char* const names[12] = { "C", "C\xe2\x99\xaf", "D", "E\xe2\x99\xad", "E", "F", "F\xe2\x99\xaf", "G",
                                           "G\xe2\x99\xaf", "A", "B\xe2\x99\xad", "B" };
    return juce::String::fromUTF8 (names[((rootPitch % 12) + 12) % 12]) + " minor";
}

juce::String keyOffset (int rootPitch)
{
    const int t = rootPitch - baroque::kWrittenRoot;
    return t == 0 ? juce::String ("as written") : (t > 0 ? "+" : "") + juce::String (t);
}

juce::String keyText (int rootPitch) { return keyName (rootPitch) + ", " + keyOffset (rootPitch); }

juce::String keyName (int rootPitch, int modeIndex)
{
    static const char* const modes[kColdSongMode] = { " Dorian", " harmonic minor", " Phrygian", " major", " Mixolydian" };
    const auto minor = keyName (rootPitch);
    if (modeIndex < 0 || modeIndex >= kColdSongMode) return minor;
    return minor.upToLastOccurrenceOf (" minor", false, false) + modes[modeIndex];
}

namespace
{
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

    void addChoice (Layout& l, const char* id, const char* name, const juce::StringArray& items, int def, bool automatable = true)
    {
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def,
                                                             juce::AudioParameterChoiceAttributes().withAutomatable (automatable)));
    }
    void addBool (Layout& l, const char* id, const char* name, bool def)
    {
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
    }
    void addInt (Layout& l, const char* id, const char* name, int lo, int hi, int def, const char* unit, bool automatable = true)
    {
        const juce::String u (unit);
        l.add (std::make_unique<juce::AudioParameterInt> (
            juce::ParameterID { id, 1 }, name, lo, hi, def,
            juce::AudioParameterIntAttributes()
                .withAutomatable (automatable)
                .withStringFromValueFunction ([u] (int v, int) { return juce::String (v) + u; })
                .withValueFromStringFunction ([] (const juce::String& s) { return s.getIntValue(); })));
    }
}

Layout createLayout()
{
    Layout l;
    const juce::StringArray lock { "Unlocked", "Locked" };

    l.add (std::make_unique<juce::AudioParameterInt> (
        juce::ParameterID { root, 1 }, "Root Pitch", 36, 64, baroque::kWrittenRoot,
        juce::AudioParameterIntAttributes()
            .withStringFromValueFunction ([] (int v, int) { return keyText (v); })
            .withValueFromStringFunction ([] (const juce::String& s) {
                if (s.containsIgnoreCase ("as written")) return baroque::kWrittenRoot;
                if (s.containsChar (',')) return baroque::kWrittenRoot + s.fromLastOccurrenceOf (",", false, false).trim().getIntValue();
                return s.getIntValue(); })));
    addInt    (l, seed,         "Seed", 1000, 9999, 2468, "", false);
    addChoice (l, mode,         "Harmonic Mode", modeNames, kColdSongMode);
    addChoice (l, phraseLength, "Phrase Length", { "2 Bars", "4 Bars", "8 Bars" }, 1);
    addChoice (l, style,        "Rhythmic Style", { "Dotted Baroque", "Consort Flowing", "Lament Passacaglia" }, 0);
    addInt    (l, suspensions,  "Suspensions", 0, 100, 65, "%");
    addInt    (l, chromatic,    "Cross-Relation / Chromatic", 0, 100, 35, "%");
    addInt    (l, ornaments,    "Ornaments", 0, 100, 40, "%");
    addChoice (l, lockBass,     "Lock Ground Bass", lock, 0);
    addChoice (l, lockInner,    "Lock Inner Voice", lock, 0);
    addChoice (l, lockUpper,    "Lock Upper Voice", lock, 0);
    addInt    (l, mutation,     "Mutation % (Locked)", 0, 50, 0, "%");
    addChoice (l, newSeed,      "Force New Seed", { "Normal", "Reseed Next Process Block" }, 0, false);
    addInt    (l, picardy,      "Picardy Third %", 0, 100, 50, "%");
    addChoice (l, groundSource, "Ground Source", { "Chord Pool", "Wandering" }, 0);
    addChoice (l, poolSize,     "Pool Size", { "4 Grounds", "8 Grounds" }, 1);
    addChoice (l, changeEvery,  "Change Ground Every", { "Phrase", "2 Phrases", "4 Phrases" }, 1);
    addChoice (l, form,         "Form", { "Off", "A A' B A" }, 1);
    addChoice (l, timeFeel,     "Time Feel", { "Common Time (4/4)", "Sarabande (3/4)", "Chaconne (3/4)" }, 0);
    addInt    (l, hemiola,      "Hemiola % (3/4 only)", 0, 100, 50, "%");
    addInt    (l, passing,      "Passing Notes", 0, 100, 30, "%");
    addInt    (l, variation,    "Cold Song Variation", 0, 100, 0, "%");
    addChoice (l, singer,       "Singer (Ch 5)", { "On", "Off" }, 0);
    // The plugin's own controls
    addChoice (l, tempoSource,  "Tempo", { "Own BPM", "Follow Logic" }, 0);
    addInt    (l, bpm,          "BPM", 20, 200, 40, "");
    addBool   (l, partBass,     "Bass (Ch 1)", true);
    addBool   (l, partAlto,     "Alto (Ch 2)", true);
    addBool   (l, partTop,      "Top (Ch 3)", true);
    addBool   (l, partTenor,    "Tenor (Ch 4)", true);
    // Milestone 2
    addChoice (l, ending,       "Ending", { "Repeat", "Play Once" }, 0);
    addInt    (l, startBar,     "Start At Bar", 1, 36, 1, "");
    addInt    (l, bowLength,    "Bow Length", 25, 200, 100, "%");
    addChoice (l, swell,        "Swell", { "Off", "CC 11 Expression", "CC 1 Mod Wheel", "CC 2 Breath" }, 0);
    addInt    (l, swellDepth,   "Swell Depth", 0, 100, 100, "%");
    return l;
}

baroque::Settings read (const juce::AudioProcessorValueTreeState& apvts)
{
    auto v = [&] (const char* id) { return juce::roundToInt (apvts.getRawParameterValue (id)->load()); };
    baroque::Settings s;
    s.rootPitch   = v (root);
    s.seed        = v (seed);
    s.variation   = v (variation);
    s.singer      = v (singer) == 0;
    s.part[0]     = v (partBass) != 0;
    s.part[1]     = v (partAlto) != 0;
    s.part[2]     = v (partTop) != 0;
    s.part[3]     = v (partTenor) != 0;
    s.tempoSource = v (tempoSource);
    s.bpm         = v (bpm);
    s.newSeed     = v (newSeed) != 0;
    s.once        = v (ending) == 1;
    s.startBar    = v (startBar);
    s.bowLength   = v (bowLength);
    s.swell       = v (swell);
    s.swellDepth  = v (swellDepth);
    s.mode        = v (mode);
    auto& c = s.compose;
    c.phraseLength = v (phraseLength);
    c.style       = v (style);
    c.suspensions = v (suspensions);
    c.chromatic   = v (chromatic);
    c.ornaments   = v (ornaments);
    c.passing     = v (passing);
    c.picardy     = v (picardy);
    c.hemiola     = v (hemiola);
    c.lockBass    = v (lockBass) == 1;
    c.lockInner   = v (lockInner) == 1;
    c.lockUpper   = v (lockUpper) == 1;
    c.mutation    = v (mutation);
    c.wander      = v (groundSource) == 1;
    c.poolSize    = v (poolSize);
    c.changeEvery = v (changeEvery);
    c.form        = v (form) == 1;
    c.timeFeel    = v (timeFeel);
    return s;
}
}
