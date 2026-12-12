#include "Controls.h"
#include <BqFontData.h>

using namespace BqStyle;

// ------------------------------------------------------------------------------------------------ fonts

namespace
{
    juce::Typeface::Ptr load (const char* data, int size)
    {
        return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
    }
    struct Faces
    {
        juce::Typeface::Ptr regular = load (BqFontData::SpaceGroteskRegular_ttf, BqFontData::SpaceGroteskRegular_ttfSize);
        juce::Typeface::Ptr medium  = load (BqFontData::SpaceGroteskMedium_ttf, BqFontData::SpaceGroteskMedium_ttfSize);
        juce::Typeface::Ptr title   = load (BqFontData::MarcellusRegular_ttf, BqFontData::MarcellusRegular_ttfSize);
    };
    Faces& faces() { static Faces f; return f; }

    juce::Font make (juce::Typeface::Ptr face, float size, float spacing)
    {
        // If a font could not be read for any reason, fall back to the system font rather than draw nothing.
        juce::FontOptions o = face != nullptr ? juce::FontOptions (face) : juce::FontOptions();
        juce::Font f (o.withPointHeight (size));
        if (spacing > 0.0f)
            f = f.withExtraKerningFactor (spacing / f.getHeight());
        return f;
    }
}

juce::Font BqStyle::font (float size, bool medium, float spacing)
{
    return make (medium ? faces().medium : faces().regular, size, spacing);
}

juce::Font BqStyle::titleFont()
{
    return make (faces().title, titleSize, titleSpacing);
}

// ------------------------------------------------------------------------------------------------ look

BqLookAndFeel::BqLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, menu());
    setColour (juce::PopupMenu::textColourId, text());
    setColour (juce::PopupMenu::highlightedBackgroundColourId, lampFill());
    setColour (juce::PopupMenu::highlightedTextColourId, text());
    setColour (juce::ComboBox::textColourId, text());
    setColour (juce::ComboBox::backgroundColourId, panel());
    setColour (juce::ComboBox::outlineColourId, gold());
    setColour (juce::ComboBox::arrowColourId, gold());
    setColour (juce::BubbleComponent::backgroundColourId, menu());
    setColour (juce::BubbleComponent::outlineColourId, gold());
    setColour (juce::TooltipWindow::textColourId, text());
    setColour (juce::Label::textColourId, text());
}

void BqLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end,
                                       juce::Slider&)
{
    const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float u = juce::jmin (r.getWidth(), r.getHeight()) / 62.0f;     // one panel unit
    const auto c = r.getCentre();
    auto disc = [&] (float radius, juce::Colour fill, juce::Colour line, float lw)
    {
        g.setColour (fill);
        g.fillEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f);
        g.setColour (line);
        g.drawEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f, lw);
    };
    disc (22.0f * u, skirt(), skirtLine(), 1.2f * u);
    disc (16.0f * u, cap(), capLine(), 0.8f * u);

    const float a = start + pos * (end - start);
    const float sx = std::sin (a), sy = -std::cos (a);
    juce::Path p;
    p.startNewSubPath (c.x + 5.0f * u * sx, c.y + 5.0f * u * sy);
    p.lineTo (c.x + 15.0f * u * sx, c.y + 15.0f * u * sy);
    g.setColour (pointer());
    g.strokePath (p, juce::PathStrokeType (2.0f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void BqLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&)
{
    const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
    g.setColour (gold());
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 0.8f);
    juce::Path chevron;
    const float cx = (float) w - 13.0f, cy = (float) h * 0.5f;
    chevron.startNewSubPath (cx - 4.0f, cy - 2.5f);
    chevron.lineTo (cx, cy + 2.5f);
    chevron.lineTo (cx + 4.0f, cy - 2.5f);
    g.strokePath (chevron, juce::PathStrokeType (0.9f));
}

void BqLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBorderSize (juce::BorderSize<int> (0));
    label.setBounds (0, 0, box.getWidth() - 14, box.getHeight());
    label.setJustificationType (juce::Justification::centred);
    label.setFont (font (11.0f, false, 1.0f));
}

// ------------------------------------------------------------------------------------------------ knob

BqKnob::BqKnob (juce::AudioProcessorValueTreeState& state, const char* paramId)
    : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox)
{
    setRotaryParameters (juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
    setPopupDisplayEnabled (true, true, nullptr);
    setVelocityModeParameters (0.6, 1, 0.0, true, juce::ModifierKeys::shiftModifier);   // hold Shift for fine moves
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, *this);
    if (auto* p = state.getParameter (paramId))
        setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));   // double-click: back to default
}

// ------------------------------------------------------------------------------------------------ round button

void BqDraw::roundButton (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& label, bool lit)
{
    const float cx = r.getX() + 20.0f, cy = r.getCentreY();
    if (lit)
    {
        g.setColour (lamp().withAlpha (0.18f));
        g.fillEllipse (cx - 19.0f, cy - 19.0f, 38.0f, 38.0f);
        g.setColour (lampFill());
        g.fillEllipse (cx - roundR, cy - roundR, roundR * 2.0f, roundR * 2.0f);
        g.setColour (lamp());
        g.drawEllipse (cx - roundR, cy - roundR, roundR * 2.0f, roundR * 2.0f, 1.4f);
    }
    else
    {
        g.setColour (skirt());
        g.fillEllipse (cx - roundR, cy - roundR, roundR * 2.0f, roundR * 2.0f);
        g.setColour (gold());
        g.drawEllipse (cx - roundR, cy - roundR, roundR * 2.0f, roundR * 2.0f, 1.1f);
    }
    const auto f = font (labelSize, false, labelSpacing);
    textIn (g, label, f, cx + roundR + roundTextGap, cy + 4.0f, text(), juce::Justification::centredLeft);
}

// ------------------------------------------------------------------------------------------------ switches

BqSegments::BqSegments (juce::RangedAudioParameter& p, juce::StringArray l, Kind k)
    : param (p), labels (std::move (l)), kind (k),
      attachment (p, [this] (float v) { selected = juce::roundToInt (v); repaint(); }, nullptr)
{
    attachment.sendInitialUpdate();
}

float BqSegments::partWidth (int i) const
{
    return (int) widths.size() == labels.size() ? widths[(size_t) i] : (float) getWidth() / (float) labels.size();
}
float BqSegments::partStart (int i) const
{
    float x = 0.0f;
    for (int k = 0; k < i; ++k) x += partWidth (k);
    return x;
}

float BqSegments::naturalWidth (const juce::String& label, Kind k)
{
    const float t = textWidth (label, BqDraw::labelSize, false, BqDraw::labelSpacing);
    if (k == Kind::Round) return 20.0f + BqDraw::roundR + BqDraw::roundTextGap + t + 4.0f;
    return 17.0f + t + 4.0f;                                           // Option: lamp, gap, label
}

void BqSegments::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const int n = labels.size();
    const auto f = font (11.0f, false, 1.2f);

    switch (kind)
    {
        case Kind::Round:
            BqDraw::roundButton (g, b, labels[0], selected == 1 || held);
            return;

        case Kind::Option:
        {
            const bool on = isLit();
            drawLamp (g, b.getX() + 8.0f, b.getCentreY(), on, on ? 3.2f : 3.0f);
            textIn (g, labels[0], font (BqDraw::labelSize, false, 1.3f), b.getX() + 17.0f, b.getCentreY() + 4.0f,
                    on ? text() : soft(), juce::Justification::centredLeft);
            return;
        }

        case Kind::List:
        {
            const float rowH = b.getHeight() / (float) n;
            for (int i = 0; i < n; ++i)
            {
                const float cy = b.getY() + rowH * ((float) i + 0.5f);
                const bool on = selected == i;
                drawLamp (g, b.getX() + 9.0f, cy, on, on ? 3.2f : 3.0f);
                textIn (g, labels[i], f, b.getX() + 18.0f, cy + 4.0f, on ? text() : muted(), juce::Justification::centredLeft);
            }
            return;
        }

        case Kind::Pill:
        {   // as in the approved picture: the chosen part is a lit pill inside the gold one
            const auto r = b.reduced (0.5f);
            g.setColour (gold());
            g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 0.7f);
            const auto pf = font (11.0f, false, 1.0f);
            for (int i = 0; i < n; ++i)
            {
                const bool on = selected == i;
                const juce::Rectangle<float> part (partStart (i) + 2.5f, 2.5f, partWidth (i) - 4.0f, (float) getHeight() - 4.0f);
                if (on)
                {
                    g.setColour (lampFill());
                    g.fillRoundedRectangle (part, part.getHeight() * 0.5f);
                    g.setColour (lamp());
                    g.drawRoundedRectangle (part, part.getHeight() * 0.5f, 1.0f);
                }
                textIn (g, labels[i], pf, partStart (i) + partWidth (i) * 0.5f, b.getCentreY() + 4.0f, on ? text() : muted(),
                        juce::Justification::centred);
            }
            return;
        }
    }
}

void BqSegments::press()
{
    if (! isEnabled() || ! isToggle()) return;
    if (momentary && momentary())
    {
        held = true;
        attachment.beginGesture();
        attachment.setValueAsPartOfGesture (1.0f);
        repaint();
        return;
    }
    attachment.setValueAsCompleteGesture (selected == 1 ? 0.0f : 1.0f);
}

void BqSegments::release()
{
    if (! held) return;
    held = false;
    attachment.setValueAsPartOfGesture (0.0f);
    attachment.endGesture();
    repaint();
}

void BqSegments::mouseUp (const juce::MouseEvent&) { release(); }

void BqSegments::mouseDown (const juce::MouseEvent& e)
{
    if (! isEnabled()) return;
    if (isToggle())
    {
        press();
        return;
    }
    const int n = labels.size();
    int i = 0;
    if (kind == Kind::List) i = juce::jlimit (0, n - 1, (int) ((float) e.y / (float) getHeight() * (float) n));
    else                    while (i < n - 1 && (float) e.x >= partStart (i + 1)) ++i;
    attachment.setValueAsCompleteGesture ((float) i);
}

// ------------------------------------------------------------------------------------------------ number box

BqNumberBox::BqNumberBox (juce::AudioProcessorValueTreeState& state, const char* paramId)
    : juce::Slider (juce::Slider::RotaryVerticalDrag, juce::Slider::NoTextBox)
{
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, *this);
    setMouseDragSensitivity (1500);
}

void BqNumberBox::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (gold());
    g.drawRoundedRectangle (r, 6.0f, 0.8f);
    if (editor == nullptr)
        textIn (g, getTextFromValue (getValue()), font (12.0f, false, 0.5f), r.getCentreX(), r.getCentreY() + 4.0f, text(),
                juce::Justification::centred);
}

void BqNumberBox::mouseDoubleClick (const juce::MouseEvent&)
{
    if (! isEnabled()) return;
    editor = std::make_unique<juce::TextEditor>();
    editor->setBounds (getLocalBounds().reduced (2));
    editor->setInputRestrictions (4, "0123456789");
    editor->setJustification (juce::Justification::centred);
    editor->setFont (font (12.0f));
    editor->setColour (juce::TextEditor::backgroundColourId, menu());
    editor->setColour (juce::TextEditor::textColourId, text());
    editor->setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    editor->setColour (juce::TextEditor::focusedOutlineColourId, lamp());
    editor->setText (juce::String (juce::roundToInt (getValue())), false);
    editor->onReturnKey = [this] { closeEditor (true); };
    editor->onEscapeKey = [this] { closeEditor (false); };
    editor->onFocusLost = [this] { closeEditor (true); };
    addAndMakeVisible (*editor);
    editor->selectAll();
    editor->grabKeyboardFocus();
    repaint();
}

void BqNumberBox::closeEditor (bool keep)
{
    if (editor == nullptr) return;
    auto old = std::move (editor);
    old->onFocusLost = nullptr;
    const auto typed = old->getText();
    if (keep && typed.isNotEmpty()) setValue (typed.getDoubleValue(), juce::sendNotificationSync);
    // the editor may be in the middle of calling us: delete it after that returns
    juce::MessageManager::callAsync ([e = std::shared_ptr<juce::TextEditor> (std::move (old))] {});
    repaint();
}

// ------------------------------------------------------------------------------------------------ round button

BqRoundButton::BqRoundButton (juce::String l) : label (std::move (l)) {}

void BqRoundButton::paint (juce::Graphics& g)
{
    const float cx = (float) getWidth() * 0.5f, cy = 19.0f, r = 15.0f;
    const bool on = lit || down;
    if (on)
    {
        g.setColour (lamp().withAlpha (0.18f));
        g.fillEllipse (cx - 19.0f, cy - 19.0f, 38.0f, 38.0f);
    }
    g.setColour (on ? lampFill() : skirt());
    g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);
    g.setColour (on ? lamp() : gold());
    g.drawEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f, on ? 1.4f : 1.1f);
    textIn (g, label, font (11.0f, false, 1.2f), cx, 51.0f, text(), juce::Justification::centred);
}

void BqRoundButton::mouseDown (const juce::MouseEvent&)
{
    if (! isEnabled()) return;
    down = true;
    repaint();
    if (onPress) onPress();
}

void BqRoundButton::mouseUp (const juce::MouseEvent&)
{
    down = false;
    repaint();
}
