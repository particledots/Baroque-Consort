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

    struct KnobArt { float x, y; const char* name; bool later; };
    const std::vector<KnobArt>& knobArt()
    {
        static const std::vector<KnobArt> k {
            { 430, 130, "BPM", false }, { 598, 108, "KEY", false }, { 66, 262, "VARIATION", false }, { 643, 482, "MUTATION", true },
            { 76, kLinesY, "SUSPENSIONS", true }, { 198, kLinesY, "CHROMATIC", true }, { 320, kLinesY, "ORNAMENTS", true },
            { 442, kLinesY, "PASSING", true }, { 564, kLinesY, "PICARDY 3RD", true }, { 686, kLinesY, "HEMIOLA (3/4)", true } };
        return k;
    }

    bool singerInBar (int bar)
    {
        for (int i = 0; i < 8; ++i)
            if (baroque::kColdSong[bar * 8 + i].singer != 0) return true;
        return false;
    }

    juce::String utf (const char* s) { return juce::String::fromUTF8 (s); }
}

// ================================================================================================ layout

const std::vector<BaroquePanel::Frame>& BaroquePanel::frames()
{
    static const std::vector<Frame> f {
        { 14.5f,  52.5f, 300, 152, "PIECE", false },
        { 326.5f, 52.5f, 208, 152, "TEMPO", false },
        { 546.5f, 52.5f, 199, 152, "KEY & SEED", false },
        { 14.5f, 218.5f, 731, 126, "COLD SONG", false },
        { 14.5f, 358.5f, 731, 44,  "PLAYING", false },
        { 14.5f, 416.5f, 252, 146, "GROUND  \xc2\xb7  MILESTONE 3", true },
        { 278.5f, 416.5f, 252, 146, "TIME & RHYTHM  \xc2\xb7  MILESTONE 3", true },
        { 542.5f, 416.5f, 203, 146, "LOCK  \xc2\xb7  MILESTONE 3", true },
        { 14.5f, 576.5f, 731, 138, "LINES  \xc2\xb7  MILESTONE 3", true } };
    return f;
}

std::vector<BaroquePanel::Text> BaroquePanel::fixedTexts()
{
    std::vector<Text> t;
    t.push_back ({ "PARTICLEDOTS", 22, 29, 11, 2.5f, -1, muted() });
    for (const auto& f : frames())
        t.push_back ({ utf (f.title), f.x + 17.5f, f.y + 4.0f, 11, 2.0f, -1, goldText(), f.later ? dimAlpha : 1.0f });
    for (const auto& k : knobArt())
        t.push_back ({ k.name, k.x, k.y + 49.0f, 11, 1.6f, 0, text(), k.later ? dimAlpha : 1.0f });

    t.push_back ({ "PARTS", 140, 249, 11, 1.5f, -1, goldText() });
    for (int b : { 1, 9, 17, 25, 36 })
        t.push_back ({ juce::String (b), kStripX + ((float) b - 0.5f) * kBarW, 308, 11, 0.0f, 0, muted() });
    t.push_back ({ "short line = the singer has notes in that bar", 728, 328, 11, 0.0f, 1, muted() });

    auto later = [&] (const char* s, float x, float y) { t.push_back ({ s, x, y, 11, 1.2f, -1, goldText(), dimAlpha }); };
    auto now = [&] (const char* s, float x, float y) { t.push_back ({ s, x, y, 11, 1.2f, -1, goldText() }); };
    now ("ENDING", 28, 384);  now ("FROM BAR", 224, 384);  now ("BOW LENGTH", 344, 384);  now ("SWELL", 488, 384);
    later ("SOURCE", 28, 446);  later ("POOL", 28, 474);  later ("CHANGE", 28, 502);  later ("FORM", 28, 530);
    later ("FEEL", 292, 446);   later ("STYLE", 292, 474);  later ("PHRASE", 292, 502);
    return t;
}

int BaroquePanel::value (const char* id) const { return juce::roundToInt (apvts.getRawParameterValue (id)->load()); }

std::vector<BaroquePanel::Text> BaroquePanel::liveTexts() const
{
    using namespace BqParams;
    std::vector<Text> t;
    const int rootPitch = value (root);
    const bool follow = value (tempoSource) == baroque::kFollowLogic;
    const bool noSeed = value (variation) == 0;

    t.push_back ({ utf ("Purcell, \xe2\x80\x9cWhat Power Art Thou\xe2\x80\x9d"), 164, 124, 13, 0.0f, 0, text() });
    t.push_back ({ value (ending) == 1 ? "36 bars, played once" : "36 bars, then it repeats", 164, 144, 11, 0.0f, 0, muted() });
    if (value (mode) == kColdSongMode)
        t.push_back ({ "The other five modes arrive in milestone 3", 164, 182, 11, 0.0f, 0, faint() });
    else
        t.push_back ({ "Not built yet: Cold Song is playing", 164, 182, 11, 0.0f, 0, lampText() });

    t.push_back ({ follow ? juce::String ("follows Logic") : juce::String (value (bpm)), 430, 194, 11, 0.0f, 0, muted() });
    t.push_back ({ keyName (rootPitch), 598, 172, 11, 0.0f, 0, muted() });
    t.push_back ({ keyOffset (rootPitch), 598, 186, 11, 0.0f, 0, muted() });
    t.push_back ({ "SEED", 694, 82, 11, 1.5f, 0, goldText(), noSeed ? dimAlpha : 1.0f });
    if (noSeed)
        t.push_back ({ "needs Variation", 694, 193, 10, 0.0f, 0, muted() });

    t.push_back ({ juce::String (value (variation)) + "%", 66, 326, 11, 0.0f, 0, muted() });
    const int bar = proc.currentBar();
    t.push_back ({ bar > 0 ? "BAR " + juce::String (bar) + " OF 36" : utf ("BAR \xe2\x80\x93 OF 36"), 140, 328, 11, 1.5f, -1, text() });

    t.push_back ({ juce::String (value (mutation)) + "%", 643, 546, 11, 0.0f, 0, muted(), dimAlpha });
    const char* ids[6] = { suspensions, chromatic, ornaments, passing, picardy, hemiola };
    for (int i = 0; i < 6; ++i)
        t.push_back ({ juce::String (value (ids[i])) + "%", 76.0f + 122.0f * (float) i, kLinesY + 64.0f, 11, 0.0f, 0, muted(), dimAlpha });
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
    a.add ({ 558, 161, 80, 30 });            // key
    a.add ({ 650, 71, 90, 15 });             // "SEED"
    a.add ({ 650, 183, 90, 15 });            // "needs Variation"
    a.add ({ 40, 315, 52, 16 });             // Variation value
    a.add ({ 136, 262, 596, 36 });           // the bar strip
    a.add ({ 136, 317, 120, 16 });           // "BAR n OF 36"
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

    combo (modeBox, mode, { 32, 74, 264, 22 }, false);
    for (int i = 0; i < kColdSongMode; ++i) modeBox.setItemEnabled (i + 1, false);      // milestone 3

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
    combo (swellBox, swell, { 532, 369, 144, 22 }, false);
    box (depthBox,    swellDepth, { 682, 369, 54, 22 });

    // Milestone 3
    segs (groundSource, { "POOL", "WANDER" },     { 90, 431, 164, 22 }, Kind::Pill, true);
    segs (poolSize,     { "4", "8 GROUNDS" },     { 90, 459, 164, 22 }, Kind::Pill, true).setPartWidths ({ 50.0f, 114.0f });
    segs (changeEvery,  { "1", "2", "4 PHR" },    { 90, 487, 164, 22 }, Kind::Pill, true);
    segs (form,         { "OFF", utf ("A A\xe2\x80\xb2 B A") }, { 90, 515, 164, 22 }, Kind::Pill, true);
    combo (feelBox,  timeFeel, { 354, 431, 164, 22 }, true);
    combo (styleBox, style,    { 354, 459, 164, 22 }, true);
    segs (phraseLength, { "2", "4", "8 BARS" },   { 354, 487, 164, 22 }, Kind::Pill, true);
    {
        const char* ids[3] = { lockBass, lockInner, lockUpper };
        const char* shown[3] = { "BASS", "INNER", "UPPER" };
        const int at[3] = { 552, 612, 678 };
        for (int i = 0; i < 3; ++i)
        {
            auto& s = segs (ids[i], { shown[i] }, { at[i], 429, 60, 22 }, Kind::Option, true);
            s.setSize (juce::roundToInt (BqSegments::naturalWidth (shown[i], Kind::Option)), 22);
        }
    }
    knob (mutation, 643, 482, true);
    const char* lineIds[6] = { suspensions, chromatic, ornaments, passing, picardy, hemiola };
    for (int i = 0; i < 6; ++i) knob (lineIds[i], 76 + 122 * i, (int) kLinesY, true);

    for (auto* c : std::initializer_list<juce::Component*> { seedBox.get(), &newSeedButton, depthBox.get() })
        c->setBufferedToImage (true);                                   // dimmed at times
    for (auto& k : knobs)
        if (k->getName() == bpm) k->setBufferedToImage (true);

    updateControls();
    shownState = stateString();
    startTimerHz (30);
}

BaroquePanel::~BaroquePanel()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

// A dimmed control is kept as a stored picture: fading it then costs almost nothing when other parts are redrawn.
void BaroquePanel::markLater (juce::Component& c)
{
    c.setEnabled (false);
    c.setBufferedToImage (true);
    c.setAlpha (dimAlpha);
}

BqKnob& BaroquePanel::knob (const char* id, int cx, int cy, bool later)
{
    knobs.push_back (std::make_unique<BqKnob> (apvts, id));
    auto& k = *knobs.back();
    k.setBounds (cx - (int) kRing, cy - (int) kRing, 62, 62);
    k.setName (id);
    k.setComponentID (id);
    if (later) markLater (k);
    addAndMakeVisible (k);
    return k;
}

BqSegments& BaroquePanel::segs (const char* id, juce::StringArray labels, juce::Rectangle<int> r, Kind kind, bool later)
{
    auto* prm = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id));
    jassert (prm != nullptr);
    segments.push_back (std::make_unique<BqSegments> (*prm, std::move (labels), kind));
    auto& s = *segments.back();
    s.setBounds (r);
    s.setName (id);
    s.setComponentID (id);
    if (later) markLater (s);
    addAndMakeVisible (s);
    return s;
}

void BaroquePanel::combo (juce::ComboBox& b, const char* id, juce::Rectangle<int> r, bool later)
{
    if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (id)))
    {
        int i = 1;
        for (const auto& item : c->choices) b.addItem (item.toUpperCase(), i++);
    }
    b.setBounds (r);
    b.setName (id);
    b.setComponentID (id);
    if (later) markLater (b);
    addAndMakeVisible (b);
    comboAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, id, b));
}

// Controls that do nothing at the moment are dimmed.
void BaroquePanel::updateControls()
{
    const bool noSeed = value (BqParams::variation) == 0;
    seedBox->setAlpha (noSeed ? dimAlpha : 1.0f);
    newSeedButton.setAlpha (noSeed ? dimAlpha : 1.0f);
    newSeedButton.setLit (value (BqParams::newSeed) != 0);
    depthBox->setAlpha (value (BqParams::swell) == 0 ? dimAlpha : 1.0f);
    const bool follow = value (BqParams::tempoSource) == baroque::kFollowLogic;
    for (auto& k : knobs)
        if (k->getName() == BqParams::bpm) k->setAlpha (follow ? dimAlpha : 1.0f);
}

juce::String BaroquePanel::stateString() const
{
    juce::String s;
    for (const auto& t : liveTexts()) s << t.text << "|" << t.alpha << "|";
    s << proc.currentBar() << "|" << value (BqParams::newSeed) << "|" << value (BqParams::tempoSource) << "|" << value (BqParams::swell);
    return s;
}

void BaroquePanel::timerCallback()
{
    const auto now = stateString();
    if (now == shownState) return;
    shownState = now;
    updateControls();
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

    for (const auto& f : frames())
    {
        g.setColour (gold().withMultipliedAlpha (f.later ? dimAlpha : 1.0f));
        g.drawRoundedRectangle (f.x, f.y, f.w, f.h, 10.0f, 0.9f);
        const float tw = textWidth (utf (f.title), 11.0f, false, 2.0f);
        g.setColour (panel());
        g.fillRect (f.x + 12.0f, f.y - 5.0f, tw + 12.0f, 10.0f);
    }

    for (const auto& k : knobArt())
    {
        const auto c = gold().withMultipliedAlpha (k.later ? dimAlpha : 1.0f);
        juce::Path arc;
        arc.addCentredArc (k.x, k.y, kRing, kRing, 0.0f, juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
        g.setColour (c);
        g.strokePath (arc, juce::PathStrokeType (0.9f));
        const float d = kRing * 0.70710678f;
        g.fillEllipse (k.x - d - 1.8f, k.y + d - 1.8f, 3.6f, 3.6f);
        g.fillEllipse (k.x + d - 1.8f, k.y + d - 1.8f, 3.6f, 3.6f);
    }

    for (const auto& t : fixedTexts())
        textAt (g, t.text, t.x, t.y, t.colour.withMultipliedAlpha (t.alpha), t.size,
                t.just < 0 ? juce::Justification::centredLeft : t.just > 0 ? juce::Justification::centredRight : juce::Justification::centred,
                false, t.spacing);
}

// ------------------------------------------------------------------------------------------------ live drawing

void BaroquePanel::paintStrip (juce::Graphics& g)
{
    const int current = proc.currentBar() - 1;
    for (int b = 0; b < baroque::kBars; ++b)
    {
        const float x = kStripX + (float) b * kBarW;
        const juce::Rectangle<float> cell (x + 1.0f, kStripY, kBarW - 2.0f, kStripH);
        if (b == current)
        {
            g.setColour (lampFill());
            g.fillRoundedRectangle (cell, 3.0f);
        }
        g.setColour (gold());
        g.drawRoundedRectangle (cell, 3.0f, 0.6f);
        if (singerInBar (b))
        {
            g.setColour (text().withAlpha (b == current ? 0.9f : 0.4f));
            g.fillRect (x + 4.0f, kStripY + 18.0f, kBarW - 8.0f, 2.0f);
        }
        if (b == current) drawLamp (g, x + kBarW * 0.5f, kStripY + 8.0f, true);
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
