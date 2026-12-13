#include "PluginEditor.h"
#include "Parameters.h"

#include <baroque/ColdSongData.h>

using namespace BqStyle;
using Kind = BqSegments::Kind;

namespace
{
    constexpr float kRing = 31.0f;                                  // the gold range arc's radius
    constexpr float kStripX = 140.0f, kStripW = 588.0f, kStripY = 268.0f, kStripH = 26.0f;
    constexpr float kBarW = kStripW / (float) baroque::kBars;
    constexpr float kLinesY = 626.0f;

    enum Group { kAlways, kColdOnly, kComposing };      // which modes a label belongs to
    struct KnobArt { float x, y; const char* name; Group group; };
    const std::vector<KnobArt>& knobArt()
    {
        static const std::vector<KnobArt> k {
            { 430, 130, "BPM", kAlways }, { 598, 108, "KEY", kAlways }, { 66, 262, "VARIATION", kColdOnly },
            { 643, 482, "MUTATION", kComposing }, { 76, kLinesY, "SUSPENSIONS", kComposing }, { 198, kLinesY, "CHROMATIC", kComposing },
            { 320, kLinesY, "ORNAMENTS", kComposing }, { 442, kLinesY, "PASSING", kComposing },
            { 564, kLinesY, "PICARDY 3RD", kComposing }, { 686, kLinesY, "HEMIOLA (3/4)", kComposing } };
        return k;
    }

    bool singerInBar (int bar)
    {
        for (int i = 0; i < 8; ++i)
            if (baroque::kColdSong[bar * 8 + i].singer != 0) return true;
        return false;
    }

    juce::String utf (const char* s) { return juce::String::fromUTF8 (s); }

    float groupAlpha (Group g, bool coldSong) { return (g == kColdOnly && ! coldSong) || (g == kComposing && coldSong) ? dimAlpha : 1.0f; }

    constexpr const char* kGroundNames[8] = { "LAMENT", "ROMANESCA", "LA FOLIA", "PASSAMEZZO", "CIRCLE OF FIFTHS",
                                              "RISING BASS", "PLAGAL SWAY", "PEDAL" };
}

// ================================================================================================ layout

const std::vector<BaroquePanel::Frame>& BaroquePanel::frames()
{
    static const std::vector<Frame> f {
        { 14.5f,  52.5f, 300, 152, "PIECE", false },
        { 326.5f, 52.5f, 208, 152, "TEMPO", false },
        { 546.5f, 52.5f, 199, 152, "KEY & SEED", false },
        { 14.5f, 218.5f, 731, 126, "COLD SONG", false },      // "THE PHRASE" in the other modes
        { 14.5f, 358.5f, 731, 44,  "PLAYING", false },
        { 14.5f, 416.5f, 252, 146, "GROUND", true },
        { 278.5f, 416.5f, 252, 146, "TIME & RHYTHM", true },
        { 542.5f, 416.5f, 203, 146, "LOCK", true },
        { 14.5f, 576.5f, 731, 138, "LINES", true } };
    return f;
}

std::vector<BaroquePanel::Text> BaroquePanel::fixedTexts (bool cold)
{
    std::vector<Text> t;
    t.push_back ({ "PARTICLEDOTS", 22, 29, 11, 2.5f, -1, muted() });
    for (const auto& f : frames())
    {
        const bool phrase = ! cold && juce::String (f.title) == "COLD SONG";
        t.push_back ({ phrase ? juce::String ("THE PHRASE") : utf (f.title), f.x + 17.5f, f.y + 4.0f, 11, 2.0f, -1, goldText(),
                       groupAlpha (f.composing ? kComposing : kAlways, cold) });
    }
    for (const auto& k : knobArt())
        t.push_back ({ k.name, k.x, k.y + 49.0f, 11, 1.6f, 0, text(), groupAlpha (k.group, cold) });

    t.push_back ({ "PARTS", 140, 249, 11, 1.5f, -1, goldText() });
    if (cold)
    {
        for (int b : { 1, 9, 17, 25, 36 })
            t.push_back ({ juce::String (b), kStripX + ((float) b - 0.5f) * kBarW, 308, 11, 0.0f, 0, muted() });
        t.push_back ({ "short line = the singer has notes in that bar", 728, 328, 11, 0.0f, 1, muted() });
    }

    auto composing = [&] (const char* s, float x, float y)
    { t.push_back ({ s, x, y, 11, 1.2f, -1, goldText(), groupAlpha (kComposing, cold) }); };
    auto always = [&] (const char* s, float x, float y) { t.push_back ({ s, x, y, 11, 1.2f, -1, goldText() }); };
    always ("ENDING", 28, 384);  always ("FROM BAR", 224, 384);  always ("BOW LENGTH", 344, 384);  always ("SWELL", 488, 384);
    composing ("SOURCE", 28, 446);  composing ("POOL", 28, 474);  composing ("CHANGE", 28, 502);  composing ("FORM", 28, 530);
    composing ("FEEL", 292, 446);   composing ("STYLE", 292, 474);  composing ("PHRASE", 292, 502);
    return t;
}

int BaroquePanel::value (const char* id) const { return juce::roundToInt (apvts.getRawParameterValue (id)->load()); }

bool BaroquePanel::coldSong() const { return value (BqParams::mode) == BqParams::kColdSongMode; }

// The controls that do nothing at the moment.
bool BaroquePanel::idle (const juce::String& id) const
{
    using namespace BqParams;
    const bool cold = coldSong();
    for (const char* composing : { groundSource, poolSize, changeEvery, form, timeFeel, style, phraseLength, lockBass,
                                   lockInner, lockUpper, mutation, suspensions, chromatic, ornaments, passing, picardy, hemiola })
        if (id == composing)
        {
            if (cold) return true;
            const bool wander = value (groundSource) == 1;
            const bool locked = value (lockBass) == 1 || value (lockInner) == 1 || value (lockUpper) == 1;
            const bool triple = value (timeFeel) != 0;
            if (id == poolSize) return wander;
            if (id == changeEvery) return wander || locked || value (form) == 1;   // the form picks its own grounds
            if (id == form) return locked;
            if (id == hemiola) return ! triple || value (phraseLength) == 0;
            if (id == picardy) return value (mode) >= 3;                            // Major and Mixolydian are always major
            if (id == mutation) return ! locked;
            if (id == style) return wander && triple;
            return false;
        }
    if (id == variation || id == partTenor || id == singer) return ! cold;
    if (id == seed || id == newSeed) return cold && value (variation) == 0;
    if (id == swellDepth) return value (swell) == 0;
    if (id == bpm) return value (tempoSource) == baroque::kFollowLogic;
    return false;
}

std::vector<BaroquePanel::Text> BaroquePanel::liveTexts() const
{
    using namespace BqParams;
    std::vector<Text> t;
    const int rootPitch = value (root);
    const bool follow = value (tempoSource) == baroque::kFollowLogic;
    const bool cold = coldSong();
    const bool once = value (ending) == 1;
    const auto shown = proc.currentPhrase();
    const int bar = proc.currentBar();
    const int bars = bar > 0 && ! cold ? shown.bars : baroque::barsPerPhrase (value (phraseLength));
    auto alphaOf = [this] (const char* id) { return idle (id) ? dimAlpha : 1.0f; };

    if (cold)
    {
        t.push_back ({ utf ("Purcell, \xe2\x80\x9cWhat Power Art Thou\xe2\x80\x9d"), 164, 124, 13, 0.0f, 0, text() });
        t.push_back ({ once ? "36 bars, played once" : "36 bars, then it repeats", 164, 144, 11, 0.0f, 0, muted() });
        t.push_back ({ "Four parts and the singer: channels 1 to 5", 164, 182, 11, 0.0f, 0, faint() });
    }
    else
    {
        t.push_back ({ "A consort that composes itself", 164, 124, 13, 0.0f, 0, text() });
        t.push_back ({ once ? juce::String ("one round of four phrases, then it stops")
                            : juce::String (bars) + "-bar phrases, composed as it plays", 164, 144, 11, 0.0f, 0, muted() });
        t.push_back ({ "Bass, inner and upper: channels 1 to 3", 164, 182, 11, 0.0f, 0, faint() });
    }

    t.push_back ({ follow ? juce::String ("follows Logic") : juce::String (value (bpm)), 430, 194, 11, 0.0f, 0, muted() });
    t.push_back ({ keyName (rootPitch, value (mode)), 598, 172, 11, 0.0f, 0, muted() });
    const int up = rootPitch - baroque::kWrittenRoot;
    t.push_back ({ cold ? keyOffset (rootPitch) : (up > 0 ? "+" : "") + juce::String (up), 598, 186, 11, 0.0f, 0, muted() });
    t.push_back ({ "SEED", 694, 82, 11, 1.5f, 0, goldText(), alphaOf (seed) });
    if (idle (seed))
        t.push_back ({ "needs Variation", 694, 193, 10, 0.0f, 0, muted() });

    t.push_back ({ juce::String (value (variation)) + "%", 66, 326, 11, 0.0f, 0, muted(), alphaOf (variation) });
    if (cold)
        t.push_back ({ bar > 0 ? "BAR " + juce::String (bar) + " OF 36" : utf ("BAR \xe2\x80\x93 OF 36"), 140, 328, 11, 1.5f, -1, text() });
    else
    {   // "BAR 2 OF 4  ·  A′  ·  LAMENT"
        juce::String line = (bar > 0 ? "BAR " + juce::String (bar) : utf ("BAR \xe2\x80\x93")) + " OF " + juce::String (bars);
        if (bar > 0)
        {
            const auto dot = utf ("  \xc2\xb7  ");
            if (shown.locked) line << dot << "LOCKED";
            else if (shown.section >= 0) line << dot << (shown.section == 1 ? utf ("A\xe2\x80\xb2") : juce::String (shown.section == 2 ? "B" : "A"));
            line << dot << (shown.ground >= 0 && shown.ground < 8 ? kGroundNames[shown.ground] : "WANDERING");
        }
        t.push_back ({ line, 140, 328, 11, 1.5f, -1, text() });
    }

    t.push_back ({ juce::String (value (mutation)) + "%", 643, 546, 11, 0.0f, 0, muted(), alphaOf (mutation) });
    const char* ids[6] = { suspensions, chromatic, ornaments, passing, picardy, hemiola };
    for (int i = 0; i < 6; ++i)
        t.push_back ({ juce::String (value (ids[i])) + "%", 76.0f + 122.0f * (float) i, kLinesY + 64.0f, 11, 0.0f, 0, muted(), alphaOf (ids[i]) });
    return t;
}

juce::Rectangle<float> BaroquePanel::boxOf (const Text& t)
{
    const float w = textWidth (t.text, t.size, false, t.spacing);
    const float x = t.just < 0 ? t.x : t.just > 0 ? t.x - w : t.x - w * 0.5f;
    return { x, t.y - t.size * 0.9f, w, t.size * 1.15f };
}

juce::Array<juce::Rectangle<int>> BaroquePanel::liveAreas()
{
    juce::Array<juce::Rectangle<int>> a;
    a.add ({ 20, 108, 290, 80 });            // the piece's lines
    a.add ({ 390, 183, 80, 16 });            // BPM value
    a.add ({ 548, 161, 100, 30 });           // key and mode
    a.add ({ 650, 71, 90, 15 });             // "SEED"
    a.add ({ 650, 183, 90, 15 });            // "needs Variation"
    a.add ({ 40, 315, 52, 16 });             // Variation value
    a.add ({ 136, 262, 596, 36 });           // the bar strip
    a.add ({ 136, 317, 596, 16 });           // "BAR n OF ..."
    a.add ({ 620, 535, 46, 16 });            // Mutation value
    a.add ({ 50, 679, 662, 16 });            // the Lines values
    return a;
}

// ================================================================================================ panel

BaroquePanel::BaroquePanel (BaroqueAudioProcessor& p) : proc (p), apvts (p.getValueTreeState())
{
    using namespace BqParams;
    setLookAndFeel (&lnf);

    backdrop.setBounds (0, 0, W, H);
    backdrop.setInterceptsMouseClicks (false, false);
    backdrop.setBufferedToImage (true);
    addAndMakeVisible (backdrop);

    for (int i = 0; i < BaroqueAudioProcessor::kNumZooms; ++i)
        zoomMenu.addItem ("ZOOM " + juce::String (juce::roundToInt (BaroqueAudioProcessor::kZooms[i] * 100.0f)) + "%", i + 1);
    zoomMenu.setSelectedId (proc.getZoom() + 1, juce::dontSendNotification);
    zoomMenu.setBounds (650, 14, 94, 22);
    zoomMenu.setName ("Zoom");
    zoomMenu.onChange = [this]
    {
        const int z = zoomMenu.getSelectedId() - 1;
        if (z >= 0 && onZoomChosen) onZoomChosen (z);
    };
    addAndMakeVisible (zoomMenu);

    combo (modeBox, mode, { 32, 74, 264, 22 });

    segs (tempoSource, { "OWN BPM", "FOLLOW LOGIC" }, { 340, 70, 180, 22 }, Kind::Pill).setPartWidths ({ 80.0f, 100.0f });
    knob (bpm, 430, 130);
    knob (root, 598, 108);

    seedBox = std::make_unique<BqNumberBox> (apvts, seed);
    seedBox->setBounds (664, 90, 62, 22);
    seedBox->setName ("Seed");
    addAndMakeVisible (*seedBox);
    newSeedButton.setBounds (652, 125, 84, 56);
    newSeedButton.setName ("New Seed");
    newSeedButton.onPress = [this]
    {
        if (auto* prm = apvts.getParameter (newSeed))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (1.0f);
            prm->endChangeGesture();
        }
    };
    addAndMakeVisible (newSeedButton);

    knob (variation, 66, 262);
    {
        const char* ids[5] = { partBass, partAlto, partTop, partTenor, singer };
        const char* shown[5] = { "BASS \xc2\xb7 CH 1", "ALTO \xc2\xb7 CH 2", "TOP \xc2\xb7 CH 3", "TENOR \xc2\xb7 CH 4",
                                 "SINGER \xc2\xb7 CH 5" };
        const int at[5] = { 208, 312, 416, 520, 628 };
        for (int i = 0; i < 5; ++i)
        {
            auto& s = segs (ids[i], { utf (shown[i]) }, { at[i] - 8, 234, 100, 22 }, Kind::Option);
            s.setSize (juce::roundToInt (std::ceil (BqSegments::naturalWidth (utf (shown[i]), Kind::Option))), 22);
            if (i == 4) s.setLitWhenFirst();                                            // the menu reads On, Off
        }
    }

    // Playing
    segs (ending, { "REPEAT", "ONCE" }, { 80, 369, 130, 22 }, Kind::Pill);
    auto box = [this] (std::unique_ptr<BqNumberBox>& b, const char* id, juce::Rectangle<int> r)
    {
        b = std::make_unique<BqNumberBox> (apvts, id);
        b->setBounds (r);
        b->setName (id);
        addAndMakeVisible (*b);
    };
    box (startBarBox, startBar,   { 291, 369, 40, 22 });
    box (bowBox,      bowLength,  { 428, 369, 50, 22 });
    combo (swellBox, swell, { 532, 369, 144, 22 });
    box (depthBox,    swellDepth, { 682, 369, 54, 22 });

    // The composing controls (the five generated modes)
    segs (groundSource, { "POOL", "WANDER" },     { 90, 431, 164, 22 }, Kind::Pill);
    segs (poolSize,     { "4", "8 GROUNDS" },     { 90, 459, 164, 22 }, Kind::Pill).setPartWidths ({ 50.0f, 114.0f });
    segs (changeEvery,  { "1", "2", "4 PHR" },    { 90, 487, 164, 22 }, Kind::Pill);
    segs (form,         { "OFF", utf ("A A\xe2\x80\xb2 B A") }, { 90, 515, 164, 22 }, Kind::Pill);
    combo (feelBox,  timeFeel, { 354, 431, 164, 22 });
    combo (styleBox, style,    { 354, 459, 164, 22 });
    segs (phraseLength, { "2", "4", "8 BARS" },   { 354, 487, 164, 22 }, Kind::Pill);
    {
        const char* ids[3] = { lockBass, lockInner, lockUpper };
        const char* shown[3] = { "BASS", "INNER", "UPPER" };
        const int at[3] = { 552, 612, 678 };
        for (int i = 0; i < 3; ++i)
        {
            auto& s = segs (ids[i], { shown[i] }, { at[i], 429, 60, 22 }, Kind::Option);
            s.setSize (juce::roundToInt (BqSegments::naturalWidth (shown[i], Kind::Option)), 22);
        }
    }
    knob (mutation, 643, 482);
    const char* lineIds[6] = { suspensions, chromatic, ornaments, passing, picardy, hemiola };
    for (int i = 0; i < 6; ++i) knob (lineIds[i], 76 + 122 * i, (int) kLinesY);

    // A control that can be dimmed is kept as a stored picture: fading it then costs almost nothing when other parts
    // are redrawn.
    for (auto* c : getChildren())
        if (c != &backdrop && c != &zoomMenu)
            c->setBufferedToImage (true);

    shownCold = coldSong();
    updateControls();
    shownState = stateString();
    startTimerHz (30);
}

BaroquePanel::~BaroquePanel()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

BqKnob& BaroquePanel::knob (const char* id, int cx, int cy)
{
    knobs.push_back (std::make_unique<BqKnob> (apvts, id));
    auto& k = *knobs.back();
    k.setBounds (cx - (int) kRing, cy - (int) kRing, 62, 62);
    k.setName (id);
    k.setComponentID (id);
    addAndMakeVisible (k);
    return k;
}

BqSegments& BaroquePanel::segs (const char* id, juce::StringArray labels, juce::Rectangle<int> r, Kind kind)
{
    auto* prm = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id));
    jassert (prm != nullptr);
    segments.push_back (std::make_unique<BqSegments> (*prm, std::move (labels), kind));
    auto& s = *segments.back();
    s.setBounds (r);
    s.setName (id);
    s.setComponentID (id);
    addAndMakeVisible (s);
    return s;
}

void BaroquePanel::combo (juce::ComboBox& b, const char* id, juce::Rectangle<int> r)
{
    if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (id)))
    {
        int i = 1;
        for (const auto& item : c->choices) b.addItem (item.toUpperCase(), i++);
    }
    b.setBounds (r);
    b.setName (id);
    b.setComponentID (id);
    addAndMakeVisible (b);
    comboAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, id, b));
}

// Controls that do nothing at the moment are dimmed. They still take a click: the value is kept for when they count.
void BaroquePanel::updateControls()
{
    for (auto* c : getChildren())
        if (c->getComponentID().isNotEmpty())
            c->setAlpha (idle (c->getComponentID()) ? dimAlpha : 1.0f);
    seedBox->setAlpha (idle (BqParams::seed) ? dimAlpha : 1.0f);
    newSeedButton.setAlpha (idle (BqParams::newSeed) ? dimAlpha : 1.0f);
    depthBox->setAlpha (idle (BqParams::swellDepth) ? dimAlpha : 1.0f);
    newSeedButton.setLit (value (BqParams::newSeed) != 0);
}

juce::String BaroquePanel::stateString() const
{
    juce::String s;
    for (const auto& t : liveTexts()) s << t.text << "|" << t.alpha << "|";
    const auto phrase = proc.currentPhrase();
    s << proc.currentBar() << "|" << phrase.bars << "|" << phrase.section << "|" << phrase.ground << "|" << (int) phrase.locked;
    for (const char* id : { BqParams::newSeed, BqParams::tempoSource, BqParams::swell, BqParams::mode, BqParams::variation,
                            BqParams::groundSource, BqParams::form, BqParams::timeFeel, BqParams::phraseLength,
                            BqParams::lockBass, BqParams::lockInner, BqParams::lockUpper })
        s << "|" << value (id);
    return s;
}

void BaroquePanel::timerCallback()
{
    const auto now = stateString();
    if (now == shownState) return;
    shownState = now;
    updateControls();
    if (coldSong() != shownCold)
    {   // the titles and labels change with the mode: draw the stored picture again
        shownCold = coldSong();
        backdrop.repaint();
        repaint();
        return;
    }
    for (const auto& r : liveAreas()) repaint (r);
}

// ------------------------------------------------------------------------------------------------ fixed artwork

void BaroquePanel::paintBackdrop (juce::Graphics& g)
{
    g.setColour (panel());
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 12.0f);

    textIn (g, "BAROQUE CONSORT", titleFont(), titleCentre, titleBaseline, goldText(), juce::Justification::centred);
    g.setColour (gold());
    g.fillRect (ornamentLeftStart, 24.6f, ornamentLeftEnd - ornamentLeftStart, 0.8f);
    g.fillRect (ornamentRightStart, 24.6f, ornamentRightEnd - ornamentRightStart, 0.8f);
    g.fillEllipse (ornamentLeftStart - 1.8f, 23.2f, 3.6f, 3.6f);
    g.fillEllipse (ornamentRightEnd - 1.8f, 23.2f, 3.6f, 3.6f);

    const bool cold = coldSong();
    for (const auto& f : frames())
    {
        g.setColour (gold().withMultipliedAlpha (groupAlpha (f.composing ? kComposing : kAlways, cold)));
        g.drawRoundedRectangle (f.x, f.y, f.w, f.h, 10.0f, 0.9f);
        const float tw = textWidth (! cold && juce::String (f.title) == "COLD SONG" ? juce::String ("THE PHRASE") : utf (f.title),
                                    11.0f, false, 2.0f);
        g.setColour (panel());
        g.fillRect (f.x + 12.0f, f.y - 5.0f, tw + 12.0f, 10.0f);
    }

    for (const auto& k : knobArt())
    {
        const auto c = gold().withMultipliedAlpha (groupAlpha (k.group, cold));
        juce::Path arc;
        arc.addCentredArc (k.x, k.y, kRing, kRing, 0.0f, juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
        g.setColour (c);
        g.strokePath (arc, juce::PathStrokeType (0.9f));
        const float d = kRing * 0.70710678f;
        g.fillEllipse (k.x - d - 1.8f, k.y + d - 1.8f, 3.6f, 3.6f);
        g.fillEllipse (k.x + d - 1.8f, k.y + d - 1.8f, 3.6f, 3.6f);
    }

    for (const auto& t : fixedTexts (cold))
        textAt (g, t.text, t.x, t.y, t.colour.withMultipliedAlpha (t.alpha), t.size,
                t.just < 0 ? juce::Justification::centredLeft : t.just > 0 ? juce::Justification::centredRight : juce::Justification::centred,
                false, t.spacing);
}

// ------------------------------------------------------------------------------------------------ live drawing

// Cold Song: the 36 bars of the piece. The other modes: the 2, 4 or 8 bars of the phrase.
void BaroquePanel::paintStrip (juce::Graphics& g)
{
    const bool cold = coldSong();
    const int current = proc.currentBar() - 1;
    const int bars = cold ? baroque::kBars
                          : current >= 0 ? proc.currentPhrase().bars : baroque::barsPerPhrase (value (BqParams::phraseLength));
    const float barW = kStripW / (float) juce::jmax (1, bars);
    for (int b = 0; b < bars; ++b)
    {
        const float x = kStripX + (float) b * barW;
        const juce::Rectangle<float> cell (x + 1.0f, kStripY, barW - 2.0f, kStripH);
        if (b == current)
        {
            g.setColour (lampFill());
            g.fillRoundedRectangle (cell, 3.0f);
        }
        g.setColour (gold());
        g.drawRoundedRectangle (cell, 3.0f, 0.6f);
        if (cold && singerInBar (b))
        {
            g.setColour (text().withAlpha (b == current ? 0.9f : 0.4f));
            g.fillRect (x + 4.0f, kStripY + 18.0f, barW - 8.0f, 2.0f);
        }
        if (b == current) drawLamp (g, x + barW * 0.5f, kStripY + 8.0f, true);
    }
}

void BaroquePanel::paintOverChildren (juce::Graphics& g)
{
    paintStrip (g);
    for (const auto& t : liveTexts())
        textAt (g, t.text, t.x, t.y, t.colour.withMultipliedAlpha (t.alpha), t.size,
                t.just < 0 ? juce::Justification::centredLeft : t.just > 0 ? juce::Justification::centredRight : juce::Justification::centred,
                false, t.spacing);
}

// ================================================================================================ editor

BaroqueAudioProcessorEditor::BaroqueAudioProcessorEditor (BaroqueAudioProcessor& p)
    : juce::AudioProcessorEditor (p), proc (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, BaroquePanel::W, BaroquePanel::H);
    panel.onZoomChosen = [this] (int z) { applyZoom (z); };
    setResizable (false, false);
    applyZoom (proc.getZoom());
}

void BaroqueAudioProcessorEditor::applyZoom (int z)
{
    proc.setZoom (z);
    const float s = BaroqueAudioProcessor::kZooms[proc.getZoom()];
    setSize (juce::roundToInt ((float) BaroquePanel::W * s), juce::roundToInt ((float) BaroquePanel::H * s));
}

void BaroqueAudioProcessorEditor::paint (juce::Graphics& g) { g.fillAll (window()); }

void BaroqueAudioProcessorEditor::resized()
{
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) BaroquePanel::W));
}
