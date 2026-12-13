// BaroqueConsortCheck: runs the plugin layer without a host. The build workflow runs it on every push and fails if any
// check fails. (The notes themselves are held against the Scripter script by the engine test.)
//
//   1. The control list is exactly what 0.1.0 shipped (ids, order, ranges, defaults, menu lists): golden file
//      golden/layout-<version>.txt.
//   2. A project saved by any earlier version (golden saved state, every control away from its default) loads unchanged.
//   3. It is a MIDI effect: no audio buses, MIDI in and out, no latency, no tail.
//   4. It plays on first load; what it sends is what the engine makes; other MIDI passes through unchanged; Stop, reset,
//      bypass and All Notes Off end every note.
//      Swell: nothing is sent while it is off; what it moves goes back to rest.
//   5. Automation: moving every control through its values, stopped or playing, leaves no stray or stuck note.
//   6. New Seed: the Seed control takes the new value and the button lets go.
//   7. Stuck-note fuzz through the real plugin.
//   8. The panel: opens at every zoom, the title stays inside its ornaments (also in the drawn pixels), no text or
//      control overlaps another or crosses a frame, every menu entry and switch label fits, and redrawing is cheap.
//      --snapshot <folder> writes pictures of it.
//
// --write-golden <folder> writes this version's control list and saved state (once, when a version first ships).

#include "PluginEditor.h"
#include "Parameters.h"
#include "PluginProcessor.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <random>
#include <set>
#include <vector>

static int checks = 0, failures = 0;

#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        ++checks;                                                          \
        if (! (cond)) {                                                    \
            if (++failures <= 40) {                                        \
                std::printf ("FAIL line %d: %s   ", __LINE__, #cond);      \
                std::printf (__VA_ARGS__);                                 \
                std::printf ("\n");                                        \
            }                                                              \
        }                                                                  \
    } while (0)

static const char* const kVersions[] = { "0.1.0", "0.2.0", "0.3.0" };   // every version that shipped a golden list and state

static std::vector<juce::RangedAudioParameter*> allParams (BaroqueAudioProcessor& proc)
{
    std::vector<juce::RangedAudioParameter*> v;
    for (auto* base : proc.getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (base)) v.push_back (p);
    return v;
}
static juce::RangedAudioParameter* param (BaroqueAudioProcessor& p, const char* id)
{
    return dynamic_cast<juce::RangedAudioParameter*> (p.getValueTreeState().getParameter (id));
}
static int steps (juce::RangedAudioParameter* p)
{
    const auto& r = p->getNormalisableRange();
    return juce::roundToInt ((r.end - r.start) / juce::jmax (1.0f, r.interval)) + 1;
}
static void setIndex (juce::RangedAudioParameter* p, int i)
{
    p->setValueNotifyingHost (p->convertTo0to1 (p->getNormalisableRange().start + (float) i));
}
static void set (BaroqueAudioProcessor& p, const char* id, int value)
{
    auto* q = param (p, id);
    q->setValueNotifyingHost (q->convertTo0to1 ((float) value));
}
static int get (BaroqueAudioProcessor& p, const char* id)
{
    auto* q = param (p, id);
    return juce::roundToInt (q->convertFrom0to1 (q->getValue()));
}

// A play head we can drive.
struct FakePlayHead final : juce::AudioPlayHead
{
    bool playing = false, looping = false;
    double ppq = 0.0, bpm = 120.0, loopStart = 0.0, loopEnd = 0.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setIsPlaying (playing);
        info.setPpqPosition (ppq);
        info.setBpm (bpm);
        info.setIsLooping (looping);
        info.setLoopPoints (LoopPoints { loopStart, loopEnd });
        return info;
    }
    void advance (int n, double rate = 48000.0)
    {
        if (! playing) return;
        ppq += n * bpm / (60.0 * rate);
        if (looping && loopEnd > loopStart && ppq >= loopEnd) ppq = loopStart + (ppq - loopEnd);
    }
};

struct Out { int pos; juce::MidiMessage m; };

static std::vector<Out> run (BaroqueAudioProcessor& proc, juce::MidiBuffer midi, int numSamples, bool bypassed = false)
{
    juce::AudioBuffer<float> audio (0, numSamples);
    if (bypassed) proc.processBlockBypassed (audio, midi);
    else          proc.processBlock (audio, midi);
    std::vector<Out> v;
    for (const auto meta : midi) v.push_back ({ meta.samplePosition, meta.getMessage() });
    return v;
}
static void prepare (BaroqueAudioProcessor& proc)
{
    proc.setRateAndBufferSizeDetails (48000.0, 512);
    proc.prepareToPlay (48000.0, 512);
}

// What an instrument on the other end hears.
struct Instrument
{
    std::map<int, int> on;
    std::map<std::pair<int, int>, int> cc;     // the Swell's controllers: channel and number -> where it was left
    long ons = 0, offs = 0, errors = 0, strayOffs = 0, controls = 0;
    int moved() const { int n = 0; for (const auto& c : cc) n += c.second != (c.first.second == 1 ? 0 : 127) ? 1 : 0; return n; }
    void take (const std::vector<Out>& v, int numSamples)
    {
        int last = 0;
        for (const auto& o : v)
        {
            if (o.pos < last || o.pos >= juce::jmax (1, numSamples)) ++errors;
            last = o.pos;
            const int key = o.m.getChannel() * 128 + o.m.getNoteNumber();
            if (o.m.isNoteOn())       { if (on.count (key)) ++errors; on[key] = 1; ++ons; }
            else if (o.m.isNoteOff()) { if (! on.count (key)) ++strayOffs; on.erase (key); ++offs; }
            else if (o.m.isController() && o.m.getControllerNumber() < 120)
            { cc[{ o.m.getChannel(), o.m.getControllerNumber() }] = o.m.getControllerValue(); ++controls; }
        }
    }
};

// ------------------------------------------------------------------------------------------------ 1, 2. controls and state

static juce::StringArray dumpLayout (BaroqueAudioProcessor& proc)
{
    juce::StringArray lines;
    int i = 0;
    for (auto* p : allParams (proc))
    {
        const auto& r = p->getNormalisableRange();
        juce::String line;
        line << i++ << " " << p->paramID << " v" << p->getVersionHint() << " | " << p->getName (100)
             << " | range " << juce::String (r.start, 4) << ".." << juce::String (r.end, 4) << " step " << juce::String (r.interval, 4)
             << " | default " << juce::String (p->convertFrom0to1 (p->getDefaultValue()), 4)
             << (p->isAutomatable() ? "" : " | not automatable");
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p)) line << " | choices " << c->choices.joinIntoString (";");
        if (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr) line << " | switch";
        lines.add (line);
    }
    return lines;
}

// The value every control gets in a golden project: away from its default.
static int goldenIndex (juce::RangedAudioParameter* p, int i)
{
    const int n = steps (p), def = juce::roundToInt (p->convertFrom0to1 (p->getDefaultValue()) - p->getNormalisableRange().start);
    const int v = (def + 1 + (i * 7) % juce::jmax (1, n - 1)) % n;
    return v;
}

static void writeGolden (const juce::File& dir)
{
    dir.createDirectory();
    BaroqueAudioProcessor proc;
    dir.getChildFile ("layout-" JucePlugin_VersionString ".txt").replaceWithText (dumpLayout (proc).joinIntoString ("\n") + "\n", false, false, "\n");
    int i = 0;
    for (auto* p : allParams (proc)) { setIndex (p, goldenIndex (p, i)); ++i; }
    proc.setZoom (3);
    juce::MemoryBlock data;
    proc.getStateInformation (data);
    if (auto xml = juce::AudioProcessor::getXmlFromBinary (data.getData(), (int) data.getSize()))
        dir.getChildFile ("state-" JucePlugin_VersionString ".xml").replaceWithText (xml->toString(), false, false, "\n");
    std::printf ("wrote golden files for %s\n", JucePlugin_VersionString);
}

static void testControls()
{
    const juce::File dir (BAROQUE_GOLDEN_DIR);
    {
        BaroqueAudioProcessor proc;
        const auto now = dumpLayout (proc);
        for (const char* version : kVersions)
        {
            juce::StringArray then;
            then.addLines (dir.getChildFile ("layout-" + juce::String (version) + ".txt").loadFileAsString());
            then.removeEmptyStrings();
            CHECK (! then.isEmpty(), "golden list %s is there", version);
            CHECK (now.size() >= then.size(), "%s: %d controls now, %d then", version, now.size(), then.size());
            for (int i = 0; i < then.size() && i < now.size(); ++i)
                CHECK (now[i] == then[i], "%s control %d changed:\n  was %s\n  now %s", version, i, then[i].toRawUTF8(), now[i].toRawUTF8());
        }
        std::printf ("control list: %d controls\n", now.size());
    }
    for (const char* version : kVersions)
    {
        auto xml = juce::XmlDocument::parse (dir.getChildFile ("state-" + juce::String (version) + ".xml"));
        CHECK (xml != nullptr, "golden state %s is there", version);
        if (xml == nullptr) continue;
        juce::MemoryBlock data;
        juce::AudioProcessor::copyXmlToBinary (*xml, data);
        BaroqueAudioProcessor proc;
        proc.setStateInformation (data.getData(), (int) data.getSize());
        int i = 0, wrong = 0;
        for (auto* p : allParams (proc))
        {
            const int got = juce::roundToInt (p->convertFrom0to1 (p->getValue()) - p->getNormalisableRange().start);
            if (got != goldenIndex (p, i)) { ++wrong; std::printf ("  %s: %d, saved %d\n", p->paramID.toRawUTF8(), got, goldenIndex (p, i)); }
            ++i;
        }
        CHECK (wrong == 0, "state %s: %d controls differ", version, wrong);
        CHECK (proc.getZoom() == 3, "state %s: zoom %d", version, proc.getZoom());
    }
    {   // round trip, and foreign data is ignored
        BaroqueAudioProcessor a, b;
        std::mt19937 rng (5);
        for (auto* p : allParams (a)) setIndex (p, (int) (rng() % (unsigned) steps (p)));
        a.setZoom (4);
        juce::MemoryBlock data;
        a.getStateInformation (data);
        b.setStateInformation (data.getData(), (int) data.getSize());
        const auto pa = allParams (a), pb = allParams (b);
        for (size_t i = 0; i < pa.size(); ++i)
            CHECK (std::abs (pa[i]->getValue() - pb[i]->getValue()) < 1.0e-6f, "round trip %s", pa[i]->paramID.toRawUTF8());
        CHECK (b.getZoom() == 4, "zoom saved");
        const char junk[] = "not a saved state";
        b.setStateInformation (junk, (int) sizeof (junk));
        CHECK (b.getZoom() == 4, "junk ignored");
    }
    {   // every value's text reads back as itself
        BaroqueAudioProcessor proc;
        for (auto* p : allParams (proc))
        {
            const int n = steps (p), stride = juce::jmax (1, n / 400);
            int wrong = 0;
            for (int i = 0; i < n; i += stride)
            {
                const float v = p->convertTo0to1 (p->getNormalisableRange().start + (float) i);
                const float back = p->getValueForText (p->getText (v, 64));
                if (std::abs (p->convertFrom0to1 (back) - p->convertFrom0to1 (v)) > 0.5f) ++wrong;
            }
            CHECK (wrong == 0, "%s: %d values do not read back from their text", p->paramID.toRawUTF8(), wrong);
        }
        CHECK (BqParams::keyText (48) == "C minor, as written", "%s", BqParams::keyText (48).toRawUTF8());
        CHECK (BqParams::keyText (50) == "D minor, +2", "%s", BqParams::keyText (50).toRawUTF8());
        CHECK (BqParams::keyText (36) == "C minor, -12", "%s", BqParams::keyText (36).toRawUTF8());
    }
}

// ------------------------------------------------------------------------------------------------ 3, 4. the MIDI path

static void testMidi()
{
    {
        BaroqueAudioProcessor proc;
        CHECK (proc.getTotalNumInputChannels() == 0 && proc.getTotalNumOutputChannels() == 0, "no audio");
        CHECK (proc.isMidiEffect() && proc.acceptsMidi() && proc.producesMidi(), "MIDI effect");
        CHECK (proc.getLatencySamples() == 0 && proc.getTailLengthSeconds() <= 0.0, "no latency, no tail");
    }
    FakePlayHead ph;
    BaroqueAudioProcessor proc;
    proc.setPlayHead (&ph);
    prepare (proc);
    Instrument in;

    CHECK (run (proc, {}, 512).empty(), "stopped: silent");
    ph.playing = true;
    const auto first = run (proc, {}, 512);
    in.take (first, 512);
    CHECK (first.size() == 4, "first load, Play: %d events", (int) first.size());
    for (int i = 0; i < 4 && i < (int) first.size(); ++i)
        CHECK (first[(size_t) i].m.isNoteOn() && first[(size_t) i].pos == 0, "four notes at once on beat 1");
    std::set<int> channels;
    for (const auto& o : first) channels.insert (o.m.getChannel());
    CHECK ((channels == std::set<int> { 1, 2, 3, 4 }), "channels 1 to 4 (the singer comes in at bar 9)");
    CHECK (proc.currentBar() == 1, "bar %d", proc.currentBar());

    // other MIDI passes through, unchanged and at its place
    juce::MidiBuffer thru;
    const juce::MidiMessage msgs[] = { juce::MidiMessage::noteOn (7, 60, (juce::uint8) 99), juce::MidiMessage::controllerEvent (1, 1, 64),
                                       juce::MidiMessage::pitchWheel (2, 5000), juce::MidiMessage::programChange (3, 4),
                                       juce::MidiMessage::noteOff (7, 60) };
    for (int i = 0; i < 5; ++i) thru.addEvent (msgs[i], 10 + i * 20);
    ph.advance (512);
    const auto passed = run (proc, thru, 512);
    int found = 0;
    for (const auto& o : passed)
        for (int i = 0; i < 5; ++i)
            if (o.pos == 10 + i * 20 && o.m.getRawDataSize() == msgs[i].getRawDataSize()
                && std::memcmp (o.m.getRawData(), msgs[i].getRawData(), (size_t) msgs[i].getRawDataSize()) == 0) ++found;
    CHECK (found == 5, "%d of 5 passed through", found);

    // All Notes Off: every sent note ends, and it passes on
    juce::MidiBuffer panic;
    panic.addEvent (juce::MidiMessage::allNotesOff (1), 0);
    ph.advance (512);
    auto v = run (proc, panic, 512);
    in.take (v, 512);
    CHECK (in.on.empty(), "All Notes Off: %d still sounding", (int) in.on.size());
    bool cc = false;
    for (const auto& o : v) cc = cc || o.m.isAllNotesOff();
    CHECK (cc, "and passes on");

    // Stop, reset, releaseResources, prepareToPlay, bypass: nothing stays on
    auto playSome = [&] { for (int i = 0; i < 80; ++i) { ph.advance (512); in.take (run (proc, {}, 512), 512); if (! in.on.empty()) break; } };
    playSome();
    CHECK (! in.on.empty(), "a note is sounding");
    ph.playing = false;
    in.take (run (proc, {}, 512), 512);
    CHECK (in.on.empty() && proc.currentBar() == 0, "Stop");
    for (int which = 0; which < 4; ++which)
    {
        ph.playing = true; ph.ppq = 0.0;
        playSome();
        CHECK (! in.on.empty(), "a note is sounding");
        if (which == 0) proc.reset();
        if (which == 1) { proc.releaseResources(); }
        if (which == 2) { proc.releaseResources(); prepare (proc); }
        const auto w = run (proc, {}, 1, which == 3);
        in.take (w, 1);
        if (which == 3) CHECK (in.on.empty(), "bypass ends the notes");
        ph.playing = false;
        in.take (run (proc, {}, 512), 512);
        CHECK (in.on.empty(), "case %d: %d left", which, (int) in.on.size());
    }
    CHECK (in.errors == 0 && in.strayOffs == 0, "%ld errors, %ld stray offs", in.errors, in.strayOffs);
    proc.setPlayHead (nullptr);
}

// The plugin sends exactly what the engine makes, in both tempo settings and round a cycle.
static void testAgainstEngine()
{
    for (int run_ = 0; run_ < 14; ++run_)
    {
        const int tempo = run_ % 2;
        const bool extras = run_ == 2 || run_ == 3 || run_ >= 9;
        const int harmonic = run_ < 4 ? BqParams::kColdSongMode : (run_ - 4) % 5;
        FakePlayHead ph;
        BaroqueAudioProcessor proc;
        proc.setPlayHead (&ph);
        prepare (proc);
        set (proc, BqParams::tempoSource, tempo);
        set (proc, BqParams::variation, 60);
        set (proc, BqParams::root, 53);
        set (proc, BqParams::bpm, 173);
        if (extras)
        {
            set (proc, BqParams::ending, tempo);          // Play Once with Follow Logic, Repeat with Own BPM
            set (proc, BqParams::startBar, 30);
            set (proc, BqParams::bowLength, 170);
            set (proc, BqParams::swell, 1 + tempo);
            set (proc, BqParams::swellDepth, 80);
        }
        set (proc, BqParams::mode, harmonic);
        baroque::Player player;
        baroque::Settings s;
        s.tempoSource = tempo; s.variation = 60; s.rootPitch = 53; s.bpm = 173; s.mode = harmonic;
        if (harmonic != BqParams::kColdSongMode)
        {   // every composing control away from its default, differently in each run
            auto& c = s.compose;
            c.phraseLength = run_ % 3; c.style = (run_ / 2) % 3; c.suspensions = 90; c.chromatic = 80; c.ornaments = 70;
            c.passing = 60; c.picardy = 20; c.hemiola = 75; c.lockBass = run_ == 6 || run_ == 11; c.lockInner = run_ == 7;
            c.lockUpper = run_ == 8 || run_ == 11; c.mutation = 30; c.wander = run_ == 5 || run_ == 12; c.poolSize = run_ % 2;
            c.changeEvery = run_ % 3; c.form = run_ != 10; c.timeFeel = (run_ / 3) % 3;
            const std::pair<const char*, int> all[] = {
                { BqParams::phraseLength, c.phraseLength }, { BqParams::style, c.style }, { BqParams::suspensions, c.suspensions },
                { BqParams::chromatic, c.chromatic }, { BqParams::ornaments, c.ornaments }, { BqParams::passing, c.passing },
                { BqParams::picardy, c.picardy }, { BqParams::hemiola, c.hemiola }, { BqParams::lockBass, c.lockBass },
                { BqParams::lockInner, c.lockInner }, { BqParams::lockUpper, c.lockUpper }, { BqParams::mutation, c.mutation },
                { BqParams::groundSource, c.wander }, { BqParams::poolSize, c.poolSize }, { BqParams::changeEvery, c.changeEvery },
                { BqParams::form, c.form }, { BqParams::timeFeel, c.timeFeel } };
            for (const auto& [id, value] : all) set (proc, id, value);
        }
        ph.playing = true; ph.ppq = -2.0; ph.bpm = 97.0; ph.looping = true; ph.loopStart = 0.0; ph.loopEnd = 48.0;
        if (extras) { s.once = tempo == 1; s.startBar = 30; s.bowLength = 170; s.swell = 1 + tempo; s.swellDepth = 80; }
        std::mt19937 rng (9);
        int different = 0, total = 0;
        for (int i = 0; i < 4000; ++i)
        {
            const int n = 1 + (int) (rng() % 2048);
            baroque::HostBlock h;
            h.playing = true; h.havePpq = true; h.ppq = ph.ppq; h.bpm = ph.bpm; h.looping = true; h.loopStart = 0.0; h.loopEnd = 48.0;
            std::vector<baroque::Event> want;
            player.process (48000.0, n, h, s, want);
            const auto got = run (proc, {}, n);
            total += (int) got.size();
            if (got.size() != want.size()) ++different;
            else
                for (size_t k = 0; k < got.size(); ++k)
                {
                    const auto& g = got[k].m;
                    const auto& w = want[k];
                    bool same = got[k].pos == w.offset && g.getChannel() == w.channel;
                    if (w.controller >= 0)
                        same = same && g.isController() && g.getControllerNumber() == w.controller && g.getControllerValue() == w.velocity;
                    else
                        same = same && g.isNoteOn() == w.on && g.isNoteOff() != w.on && g.getNoteNumber() == w.note
                               && (! w.on || g.getVelocity() == w.velocity);
                    if (! same) ++different;
                }
            ph.advance (n);
        }
        CHECK (different == 0 && total > 500, "mode %d, tempo setting %d, extras %d: %d differences in %d events",
               harmonic, tempo, extras, different, total);
        proc.setPlayHead (nullptr);
    }
}

// ------------------------------------------------------------------------------------------------ 5, 6, 7

static void testAutomation()
{
    for (int playing = 0; playing < 2; ++playing)
    {
        FakePlayHead ph;
        BaroqueAudioProcessor proc;
        proc.setPlayHead (&ph);
        prepare (proc);
        ph.playing = playing != 0;
        Instrument in;
        long sent = 0;
        for (auto* p : allParams (proc))
        {
            const int n = steps (p), stride = juce::jmax (1, n / 120);
            for (int i = 0; i < n; i += stride)
            {
                setIndex (p, i);
                const auto v = run (proc, {}, 256);
                in.take (v, 256);
                sent += (long) v.size();
                ph.advance (256);
                proc.applyPendingSeed();
            }
            p->setValueNotifyingHost (p->getDefaultValue());
        }
        if (! playing) CHECK (sent == 0, "stopped: moving controls sent %ld events", sent);
        ph.playing = false;
        in.take (run (proc, {}, 256), 256);
        CHECK (in.on.empty() && in.errors == 0 && in.strayOffs == 0, "playing %d: %d left, %ld errors, %ld stray", playing, (int) in.on.size(), in.errors, in.strayOffs);
        CHECK (in.moved() == 0, "playing %d: %d controllers left moved", playing, in.moved());
        proc.setPlayHead (nullptr);
    }
}

static void testNewSeed()
{
    FakePlayHead ph;
    BaroqueAudioProcessor proc;
    proc.setPlayHead (&ph);
    prepare (proc);
    set (proc, BqParams::newSeed, 1);
    run (proc, {}, 512);
    proc.applyPendingSeed();
    CHECK (get (proc, BqParams::seed) == 2468 && get (proc, BqParams::newSeed) == 1, "waits for Play, as the script does");
    ph.playing = true;
    run (proc, {}, 512);
    proc.applyPendingSeed();
    CHECK (get (proc, BqParams::seed) == 9828 && get (proc, BqParams::newSeed) == 0, "seed %d, button %d", get (proc, BqParams::seed), get (proc, BqParams::newSeed));
    run (proc, {}, 512);
    proc.applyPendingSeed();
    CHECK (get (proc, BqParams::seed) == 9828, "once per press");
    proc.setPlayHead (nullptr);
}

static void testFuzz()
{
    FakePlayHead ph;
    BaroqueAudioProcessor proc;
    proc.setPlayHead (&ph);
    prepare (proc);
    const auto params = allParams (proc);
    Instrument in;
    std::mt19937 rng (77);
    const int blocks = 60000;
    for (int i = 0; i < blocks; ++i)
    {
        const int n = rng() % 20 == 0 ? (int) (rng() % 2) : 16 + (int) (rng() % 4096);
        if (rng() % 7 == 0) { auto* p = params[rng() % params.size()]; setIndex (p, (int) (rng() % (unsigned) steps (p))); }
        if (rng() % 60 == 0) ph.playing = ! ph.playing;
        if (rng() % 90 == 0) ph.ppq = (double) (rng() % 40000) / 100.0 - 4.0;
        if (rng() % 300 == 0) { ph.looping = rng() % 2 != 0; ph.loopStart = 4.0 * (double) (rng() % 8); ph.loopEnd = ph.loopStart + 1.0 + (double) (rng() % 16); ph.ppq = ph.loopStart; }
        if (rng() % 500 == 0) ph.bpm = 20.0 + (double) (rng() % 280);
        if (rng() % 700 == 0) proc.reset();
        juce::MidiBuffer midi;
        if (rng() % 400 == 0) midi.addEvent (juce::MidiMessage::allNotesOff (1 + (int) (rng() % 16)), 0);
        in.take (run (proc, midi, n, rng() % 50 == 0), n);
        ph.advance (n);
        if (rng() % 16 == 0) proc.applyPendingSeed();
    }
    ph.playing = false;
    in.take (run (proc, {}, 512), 512);
    CHECK (in.on.empty(), "%d notes left sounding", (int) in.on.size());
    CHECK (in.moved() == 0 && in.controls > 1000, "%d controllers left moved (%ld sent)", in.moved(), in.controls);
    CHECK (in.errors == 0 && in.strayOffs == 0 && in.ons == in.offs, "%ld errors, %ld stray offs, %ld on, %ld off", in.errors, in.strayOffs, in.ons, in.offs);
    std::printf ("stuck-note fuzz through the plugin: %d blocks, %ld note-ons, %ld note-offs, %ld controller messages\n",
                 blocks, in.ons, in.offs, in.controls);
    proc.setPlayHead (nullptr);
}

// Swell through the real plugin.
static void testSwell()
{
    FakePlayHead ph;
    BaroqueAudioProcessor proc;
    proc.setPlayHead (&ph);
    prepare (proc);
    Instrument in;
    auto step = [&] (juce::MidiBuffer midi = {}, bool bypassed = false)
    {
        const auto v = run (proc, midi, 4096, bypassed);
        in.take (v, 4096);
        ph.advance (4096);
        return v;
    };
    ph.playing = true;
    for (int i = 0; i < 400; ++i) step();
    CHECK (in.controls == 0, "a new plugin sends no controller: %ld", in.controls);

    set (proc, BqParams::swell, 1);
    step();
    CHECK (in.cc.size() >= 4, "CC 11 on each sounding part: %d", (int) in.cc.size());
    for (const auto& c : in.cc) CHECK (c.first.second == 11 && c.second >= 64, "CC %d value %d", c.first.second, c.second);

    // All Notes Off (or a reset): the level is sent again, the instrument may have forgotten it
    juce::MidiBuffer panic;
    panic.addEvent (juce::MidiMessage::allNotesOff (1), 0);
    const long before = in.controls;
    step (panic);
    CHECK (in.controls >= before + 4, "sent again after All Notes Off");

    for (int how = 0; how < 3; ++how)
        for (int kind = 1; kind <= 3; ++kind)
        {
            ph.playing = true;
            set (proc, BqParams::swell, kind);
            for (int i = 0; i < 7; ++i) step();
            if (how == 0) { ph.playing = false; step(); }
            if (how == 1) step ({}, true);
            if (how == 2) { set (proc, BqParams::swell, 0); step(); }
            CHECK (in.moved() == 0, "way %d, controller %d: %d left moved", how, kind, in.moved());
        }
    proc.setPlayHead (nullptr);
}

// ------------------------------------------------------------------------------------------------ 8. the panel

static BaroqueAudioProcessorEditor* asEditor (juce::AudioProcessorEditor* e) { return dynamic_cast<BaroqueAudioProcessorEditor*> (e); }

struct Box { juce::String name; juce::Rectangle<float> r; bool title; };

static std::vector<Box> layoutBoxes (BaroquePanel& panel, bool coldSong)
{
    std::vector<Box> boxes;
    std::set<juce::String> frameTitles;
    for (const auto& f : BaroquePanel::frames()) frameTitles.insert (juce::String::fromUTF8 (f.title));
    frameTitles.insert ("THE PHRASE");
    for (const auto& t : BaroquePanel::fixedTexts (coldSong))
        boxes.push_back ({ "text " + t.text, BaroquePanel::boxOf (t), frameTitles.count (t.text) > 0 });
    for (const auto& t : panel.liveTexts())
        boxes.push_back ({ "value " + t.text, BaroquePanel::boxOf (t), false });
    for (auto* c : panel.getChildren())
        if (c != &panel.getBackdrop())
            boxes.push_back ({ "control " + c->getName(), c->getBounds().toFloat(), false });
    return boxes;
}

static int checkLayout (BaroquePanel& panel, const char* state, bool coldSong = true)
{
    const auto boxes = layoutBoxes (panel, coldSong);
    int bad = 0;
    // whatever changes while playing lies inside the areas that are redrawn
    for (const auto& t : panel.liveTexts())
    {
        juce::RectangleList<float> areas;
        for (const auto& a : BaroquePanel::liveAreas()) areas.add (a.toFloat());
        if (! areas.containsRectangle (BaroquePanel::boxOf (t).reduced (1.0f)))
        { ++bad; std::printf ("  [%s] outside the redrawn areas: %s\n", state, t.text.toRawUTF8()); }
    }
    for (size_t i = 0; i < boxes.size(); ++i)
    {
        const auto& a = boxes[i];
        if (! juce::Rectangle<float> (0, 0, (float) BaroquePanel::W, (float) BaroquePanel::H).contains (a.r))
        { ++bad; std::printf ("  [%s] off the panel: %s\n", state, a.name.toRawUTF8()); }
        for (size_t j = i + 1; j < boxes.size(); ++j)
            if (a.r.reduced (0.5f).intersects (boxes[j].r.reduced (0.5f)))
            { ++bad; std::printf ("  [%s] overlap: %s / %s\n", state, a.name.toRawUTF8(), boxes[j].name.toRawUTF8()); }
        if (a.title) continue;
        for (const auto& f : BaroquePanel::frames())
        {
            const juce::Rectangle<float> fr (f.x, f.y, f.w, f.h);
            if (fr.intersects (a.r) && ! fr.contains (a.r))
            { ++bad; std::printf ("  [%s] crosses the frame %s: %s\n", state, f.title, a.name.toRawUTF8()); }
        }
    }
    // switches and menus: every label inside its part
    for (auto* c : panel.getChildren())
    {
        if (auto* s = dynamic_cast<BqSegments*> (c))
        {
            for (int i = 0; i < s->getLabels().size(); ++i)
            {
                const bool pill = s->getKind() == BqSegments::Kind::Pill;
                const float w = BqStyle::textWidth (s->getLabels()[i], 11.0f, false, pill ? 1.0f : 1.3f) + (pill ? 8.0f : 17.0f);
                const float room = pill ? s->partRoom (i) : (float) s->getWidth();
                if (w > room) { ++bad; std::printf ("  [%s] label too wide: %s %.1f > %.1f\n", state, s->getLabels()[i].toRawUTF8(), w, room); }
            }
        }
        if (auto* m = dynamic_cast<juce::ComboBox*> (c))
            for (int i = 0; i < m->getNumItems(); ++i)
            {
                const float w = BqStyle::textWidth (m->getItemText (i), 11.0f, false, 1.0f);
                if (w > (float) m->getWidth() - 18.0f)
                { ++bad; std::printf ("  [%s] menu entry too wide: %s %.1f > %d\n", state, m->getItemText (i).toRawUTF8(), w, m->getWidth() - 18); }
            }
    }
    return bad;
}

// The panel in the five generated modes: the longest lines, and which controls are dimmed.
static void testComposingPanel()
{
    FakePlayHead ph;
    BaroqueAudioProcessor proc;
    proc.setPlayHead (&ph);
    prepare (proc);
    set (proc, BqParams::mode, 1);
    set (proc, BqParams::root, 39);          // "E flat harmonic minor"
    set (proc, BqParams::tempoSource, 1);
    set (proc, BqParams::phraseLength, 2);
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditorAndMakeActive());
    auto& panel = asEditor (ed.get())->getPanel();
    ph.playing = true;
    auto alpha = [&] (const char* id) -> float
    {
        for (auto* c : panel.getChildren())
            if (c->getName() == id) return c->getAlpha();
        return -1.0f;
    };
    auto look = [&] (const char* state, std::initializer_list<const char*> dim, std::initializer_list<const char*> bright)
    {
        run (proc, {}, 512);
        panel.refresh();
        CHECK (checkLayout (panel, state, false) == 0, "layout: %s", state);
        for (auto id : dim)    CHECK (alpha (id) < 0.99f && alpha (id) > 0.0f, "%s: %s is dimmed", state, id);
        for (auto id : bright) CHECK (alpha (id) > 0.99f, "%s: %s is live", state, id);
    };
    using namespace BqParams;
    look ("composing", { variation, partTenor, singer, mutation, changeEvery, hemiola },
          { "Seed", "New Seed", groundSource, poolSize, form, timeFeel, style, phraseLength, lockBass, suspensions, picardy, partBass });
    // every ground's name, with the longest section and bar numbers
    set (proc, form, 0);
    std::set<int> grounds;
    for (int i = 0; i < 200 && grounds.size() < 8; ++i)
    {
        ph.ppq = 32.0 * i;
        look ("each ground", {}, { changeEvery });
        grounds.insert (proc.currentPhrase().ground);
    }
    CHECK (grounds.size() == 8, "all eight grounds were looked at (%d)", (int) grounds.size());
    set (proc, lockBass, 1);
    set (proc, mutation, 50);
    look ("locked", { form, changeEvery }, { mutation, lockBass });
    set (proc, groundSource, 1);
    set (proc, timeFeel, 1);
    look ("wandering in three", { poolSize, changeEvery, style }, { hemiola, groundSource });
    CHECK (proc.currentPhrase().ground == -1, "wandering has no ground");
    set (proc, mode, 3);
    look ("major", { picardy }, { suspensions });
    set (proc, mode, kColdSongMode);
    run (proc, {}, 512);
    panel.refresh();
    CHECK (checkLayout (panel, "back to Cold Song") == 0, "layout");
    for (auto id : { groundSource, poolSize, changeEvery, form, timeFeel, style, phraseLength, lockBass, lockInner, lockUpper,
                     mutation, suspensions, chromatic, ornaments, passing, picardy, hemiola })
        CHECK (alpha (id) < 0.99f, "%s is dimmed in Cold Song", id);
    proc.editorBeingDeleted (ed.get());
    proc.setPlayHead (nullptr);
}

static void testPanel()
{
    using namespace BqStyle;
    {
        BaroqueAudioProcessor proc;
        prepare (proc);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditorAndMakeActive());
        CHECK (ed != nullptr && ed->getWidth() == BaroquePanel::W && ed->getHeight() == BaroquePanel::H, "opens at its design size");
        auto& panel = asEditor (ed.get())->getPanel();
        CHECK (checkLayout (panel, "default") == 0, "layout");
        // the widest of everything the live texts can show
        set (proc, BqParams::variation, 100);
        set (proc, BqParams::root, 39);      // "E flat minor", "-9"
        set (proc, BqParams::tempoSource, 1);
        set (proc, BqParams::bpm, 200);
        set (proc, BqParams::mutation, 50);
        for (auto id : { BqParams::suspensions, BqParams::chromatic, BqParams::ornaments, BqParams::passing, BqParams::picardy, BqParams::hemiola, BqParams::swellDepth })
            set (proc, id, 100);
        set (proc, BqParams::bowLength, 200);
        set (proc, BqParams::startBar, 36);
        set (proc, BqParams::ending, 1);     // "36 bars, played once"
        set (proc, BqParams::swell, 1);      // the longest menu entry, Depth lit
        panel.refresh();
        CHECK (checkLayout (panel, "widest") == 0, "layout with the widest values");
        for (auto* child : panel.getChildren())
        {
            const auto n = child->getName();
            if (n == BqParams::ending || n == BqParams::startBar || n == BqParams::bowLength || n == BqParams::swell || n == BqParams::swellDepth)
                CHECK (child->isEnabled() && child->getAlpha() > 0.99f, "%s is live", n.toRawUTF8());
        }
        set (proc, BqParams::swell, 0);
        panel.refresh();
        for (auto* child : panel.getChildren())
            if (child->getName() == BqParams::swellDepth)
                CHECK (child->getAlpha() < 0.99f, "Depth is dimmed while Swell is off");
        int lit = 0;
        for (auto* c : panel.getChildren())
            if (auto* s = dynamic_cast<BqSegments*> (c))
                if (s->getName() == BqParams::singer) lit = s->isLit() ? 1 : 2;
        CHECK (lit == 1, "the singer lamp is lit when the singer is On");
        proc.editorBeingDeleted (ed.get());
    }

    testComposingPanel();
    const float tw = titleWidth();
    CHECK (tw > 100.0f && titleCentre - tw * 0.5f >= titleLeft && titleCentre + tw * 0.5f <= titleRight, "title width %.1f", tw);
    std::printf ("title: %.1f of %.0f panel units\n", tw, titleRight - titleLeft);
    for (int z = 0; z < BaroqueAudioProcessor::kNumZooms; ++z)
    {
        BaroqueAudioProcessor p;
        prepare (p);
        p.setZoom (z);
        std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditorAndMakeActive());
        const float s = BaroqueAudioProcessor::kZooms[z];
        CHECK (e->getWidth() == juce::roundToInt (BaroquePanel::W * s) && e->getHeight() == juce::roundToInt (BaroquePanel::H * s), "zoom %d", z);
        const auto img = e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f);
        const float sx = (float) e->getWidth() / (float) BaroquePanel::W;
        int spill = 0, inside = 0;
        for (int y = (int) (10 * sx); y < (int) (40 * sx); ++y)
        {
            for (int x = (int) std::ceil (titleLeft * sx); x < (int) (titleRight * sx); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++inside;
            for (int x = (int) std::ceil ((ornamentLeftEnd + 1.5f) * sx); x < (int) ((titleLeft - 0.5f) * sx); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
            for (int x = (int) std::ceil ((titleRight + 0.5f) * sx); x < (int) ((ornamentRightStart - 1.5f) * sx); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
        }
        CHECK (inside > 60 && spill == 0, "zoom %.0f%%: title inside its area (%d lit pixels inside, %d outside)", s * 100.0f, inside, spill);
        p.editorBeingDeleted (e.get());
    }

    for (auto [z, harmonic] : { std::pair<int, int> { 1, 5 }, { 4, 5 }, { 1, 0 }, { 4, 0 } })
    {
        FakePlayHead ph;
        BaroqueAudioProcessor p;
        p.setPlayHead (&ph);
        prepare (p);
        p.setZoom (z);
        set (p, BqParams::mode, harmonic);
        ph.playing = true;
        run (p, {}, 512);
        std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditorAndMakeActive());
        auto& panel = asEditor (e.get())->getPanel();
        const float s = BaroqueAudioProcessor::kZooms[z];
        juce::Image img (juce::Image::ARGB, e->getWidth(), e->getHeight(), true);
        juce::RectangleList<int> live;
        for (const auto& a : BaroquePanel::liveAreas())
            live.add (a.toFloat().transformedBy (juce::AffineTransform::scale (s)).getSmallestIntegerContainer());
        auto timeIt = [&] (bool liveOnly, int n)
        {
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < n; ++i)
            {
                juce::Graphics g (img);
                if (liveOnly) g.reduceClipRegion (live);
                e->paintEntireComponent (g, true);
            }
            return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() / n;
        };
        panel.getBackdrop().setBufferedToImage (false);
        timeIt (false, 3);
        const double whole = timeIt (false, 20);
        panel.getBackdrop().setBufferedToImage (true);
        timeIt (true, 3);
        const double tick = timeIt (true, 60);
        std::printf ("drawing at zoom %.0f%%: live update %.2f ms, whole panel every time %.2f ms\n", s * 100.0f, tick, whole);
        CHECK (tick < 0.8 * whole, "zoom %.0f%%: live update %.2f ms against %.2f ms", s * 100.0f, tick, whole);
        CHECK (tick < 8.0, "zoom %.0f%%: live update %.2f ms (limit 8 ms)", s * 100.0f, tick);
        p.editorBeingDeleted (e.get());
        p.setPlayHead (nullptr);
    }
}

static void writeSnapshots (const juce::File& dir)
{
    dir.createDirectory();
    auto shoot = [&] (const char* name, std::function<void (BaroqueAudioProcessor&, FakePlayHead&)> setup, int zoom = 1)
    {
        FakePlayHead ph;
        BaroqueAudioProcessor proc;
        proc.setPlayHead (&ph);
        prepare (proc);
        proc.setZoom (zoom);
        setup (proc, ph);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditorAndMakeActive());
        asEditor (ed.get())->getPanel().refresh();
        const auto image = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        juce::FileOutputStream os (dir.getChildFile (name));
        os.setPosition (0); os.truncate();
        png.writeImageToStream (image, os);
        proc.editorBeingDeleted (ed.get());
        proc.setPlayHead (nullptr);
        std::printf ("wrote %s\n", dir.getChildFile (name).getFullPathName().toRawUTF8());
    };
    auto playTo = [] (BaroqueAudioProcessor& p, FakePlayHead& ph, double beats)
    {
        ph.playing = true;
        while (ph.ppq < beats) { run (p, {}, 4096); ph.advance (4096); }
    };
    shoot ("panel-1-first-open.png", [] (BaroqueAudioProcessor&, FakePlayHead&) {});
    shoot ("panel-2-playing-bar-12.png", [&] (BaroqueAudioProcessor& p, FakePlayHead& ph) {
        set (p, BqParams::tempoSource, 1); playTo (p, ph, 45.0); }, 3);
    shoot ("panel-3-variation-follow-D.png", [&] (BaroqueAudioProcessor& p, FakePlayHead& ph) {
        set (p, BqParams::variation, 40); set (p, BqParams::root, 50); set (p, BqParams::tempoSource, 1);
        set (p, BqParams::partTenor, 0); set (p, BqParams::singer, 1); playTo (p, ph, 2.0); });
    shoot ("panel-4-once-from-9-swell.png", [&] (BaroqueAudioProcessor& p, FakePlayHead& ph) {
        set (p, BqParams::ending, 1); set (p, BqParams::startBar, 9); set (p, BqParams::bowLength, 150);
        set (p, BqParams::swell, 1); set (p, BqParams::swellDepth, 75); playTo (p, ph, 3.0); }, 3);
    shoot ("panel-5-dorian-playing.png", [&] (BaroqueAudioProcessor& p, FakePlayHead& ph) {
        set (p, BqParams::mode, 0); set (p, BqParams::root, 50); set (p, BqParams::tempoSource, 1); playTo (p, ph, 21.0); }, 3);
    shoot ("panel-6-mixolydian-locked-sarabande.png", [&] (BaroqueAudioProcessor& p, FakePlayHead& ph) {
        set (p, BqParams::mode, 4); set (p, BqParams::timeFeel, 1); set (p, BqParams::phraseLength, 2);
        set (p, BqParams::lockBass, 1); set (p, BqParams::mutation, 20); set (p, BqParams::tempoSource, 1); playTo (p, ph, 14.0); }, 3);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc > 2 && juce::String (argv[1]) == "--write-golden")
    {
        writeGolden (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]));
        return 0;
    }
    if (argc > 2 && juce::String (argv[1]) == "--snapshot")
    {
        writeSnapshots (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]));
        return 0;
    }
    testControls();
    testMidi();
    testAgainstEngine();
    testAutomation();
    testNewSeed();
    testFuzz();
    testSwell();
    testPanel();
    std::printf ("plugin checks: %d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
