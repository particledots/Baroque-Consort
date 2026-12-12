// The panel's own controls, from Anamnesis: knobs, switches (pill rows, lamp lists, option lamps) and the look of menus
// and pop-ups. Added here: pills with unequal parts, a lamp that is lit for the first choice, a number box and a
// round button with its label underneath.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <functional>
#include "Style.h"

class BqLookAndFeel : public juce::LookAndFeel_V4
{
public:
    BqLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return BqStyle::font (11.0f, false, 1.0f); }
    juce::Font getPopupMenuFont() override { return BqStyle::font (13.0f); }
    juce::Font getSliderPopupFont (juce::Slider&) override { return BqStyle::font (13.0f); }
    juce::Font getLabelFont (juce::Label&) override { return BqStyle::font (11.0f, false, 1.0f); }
};

// A knob bound to one parameter: a black skirt with a cream cap and a dark pointer line. Its gold range arc is part of
// the panel's fixed artwork. The bounds are the arc's square (62 x 62 units), so the whole ring can be grabbed.
class BqKnob : public juce::Slider
{
public:
    BqKnob (juce::AudioProcessorValueTreeState&, const char* paramId);
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// A switch bound to one parameter, drawn in one of four ways:
//   Pill:   a row of choices in a gold pill (Tempo, Ending, Pool ...); the chosen one is lit blue.
//   List:   choices stacked with a lamp each (Size mode, Scan mode, Memory dry).
//   Option: one on/off lamp with its label (the options row).
//   Round:  one on/off round button with its label (Engage, Loop, Hold to scan).
class BqSegments : public juce::Component
{
public:
    enum class Kind { Pill, List, Option, Round };
    BqSegments (juce::RangedAudioParameter&, juce::StringArray labels, Kind kind);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    int selectedIndex() const { return selected; }
    Kind getKind() const { return kind; }
    float partRoom (int i) const { return partWidth (i); }
    void setPartWidths (std::vector<float> w) { widths = std::move (w); }   // Pill: the width of each choice
    void setLitWhenFirst() { litWhenFirst = true; }                         // Option: lit for choice 0 ("On", "Off")
    bool isLit() const { return selected == (litWhenFirst ? 0 : 1); }
    const juce::StringArray& getLabels() const { return labels; }
    bool isToggle() const { return kind == Kind::Option || kind == Kind::Round; }
    // A switch can be momentary: on while held, off when let go (Loop without Latch, Hold to scan). Asked on every press.
    std::function<bool()> momentary;
    void press();                                     // what a click does (mouse down) .. and letting go (mouse up)
    void release();
    void mouseUp (const juce::MouseEvent&) override;

    // The width this switch needs for its labels (Option and Round), in panel units.
    static float naturalWidth (const juce::String& label, Kind kind);

private:
    juce::RangedAudioParameter& param;
    juce::StringArray labels;
    Kind kind;
    int selected = 0;
    bool held = false;
    std::vector<float> widths;
    bool litWhenFirst = false;
    float partStart (int i) const;
    float partWidth (int i) const;
    juce::ParameterAttachment attachment;
};

// A number in a small box (Seed, and milestone 2's Start At Bar, Bow Length, Swell Depth). Drag up or down, use the
// wheel, or double-click and type.
class BqNumberBox : public juce::Slider
{
public:
    BqNumberBox (juce::AudioProcessorValueTreeState&, const char* paramId);
    void paint (juce::Graphics&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    std::unique_ptr<juce::TextEditor> editor;
    void closeEditor (bool keep);
};

// New Seed: a round button with its label underneath. Lit while a press waits for Logic to play.
class BqRoundButton : public juce::Component
{
public:
    explicit BqRoundButton (juce::String label);
    std::function<void()> onPress;
    void setLit (bool l) { if (l != lit) { lit = l; repaint(); } }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    juce::String label;
    bool lit = false, down = false;
};

namespace BqDraw
{
    // A round button (Engage, Loop, Tap, Hold to scan, Clear) with its label, inside the area r.
    void roundButton (juce::Graphics&, juce::Rectangle<float> r, const juce::String& text, bool lit);
    inline constexpr float roundR = 13.0f;      // the button's radius
    inline constexpr float roundTextGap = 9.0f; // from the button's edge to its label
    inline constexpr float labelSize = 11.0f, labelSpacing = 1.6f;
}
