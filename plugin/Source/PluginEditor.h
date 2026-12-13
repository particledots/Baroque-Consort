// The Baroque Consort panel, in the gold "sections" look of Anamnesis (approved picture, 2026-12-12). Laid out at
// 760 x 726 units and scaled as a whole by the Zoom menu. It is the whole window from the first build: nothing is moved
// or added. Controls that do nothing at the moment are dimmed: in Cold Song the composing controls, in the other five
// modes Variation, Tenor and Singer (and others, see updateControls).
//
// Drawing is split in two so the panel stays light to draw:
//   - the fixed artwork (frames, titles, labels, knob arcs) is a child component drawn once into a stored picture,
//     and again only when the mode goes between Cold Song and the others;
//   - the live parts (values, the bar strip) are drawn over it, and only when something has changed.

#pragma once

#include "Controls.h"
#include "PluginProcessor.h"
#include <juce_gui_basics/juce_gui_basics.h>

class BaroquePanel final : public juce::Component, private juce::Timer
{
public:
    static constexpr int W = BqStyle::panelW, H = BqStyle::panelH;
    explicit BaroquePanel (BaroqueAudioProcessor&);
    ~BaroquePanel() override;
    void paintOverChildren (juce::Graphics&) override;

    std::function<void (int)> onZoomChosen;

    // One piece of text: x is its left end, centre or right end (just = -1, 0, 1), y its baseline.
    struct Text
    {
        juce::String text;
        float x, y, size, spacing;
        int just;
        juce::Colour colour;
        float alpha = 1.0f;
    };
    struct Frame { float x, y, w, h; const char* title; bool composing; };   // composing: for the generated modes

    // For the check program.
    static const std::vector<Frame>& frames();
    static std::vector<Text> fixedTexts (bool coldSong);   // drawn into the stored picture
    std::vector<Text> liveTexts() const;             // drawn over it
    static juce::Rectangle<float> boxOf (const Text&);
    static juce::Array<juce::Rectangle<int>> liveAreas();
    juce::Component& getBackdrop() { return backdrop; }
    void refresh() { timerCallback(); }              // what the timer does

private:
    struct Backdrop : public juce::Component
    {
        explicit Backdrop (BaroquePanel& p) : owner (p) {}
        void paint (juce::Graphics& g) override { owner.paintBackdrop (g); }
        BaroquePanel& owner;
    };

    BaroqueAudioProcessor& proc;
    juce::AudioProcessorValueTreeState& apvts;
    BqLookAndFeel lnf;
    Backdrop backdrop { *this };

    juce::ComboBox zoomMenu, modeBox, feelBox, styleBox, swellBox;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> comboAtts;
    std::vector<std::unique_ptr<BqSegments>> segments;
    std::vector<std::unique_ptr<BqKnob>> knobs;
    std::unique_ptr<BqNumberBox> seedBox, startBarBox, bowBox, depthBox;
    BqRoundButton newSeedButton { "NEW SEED" };
    juce::String shownState;
    bool shownCold = true;                           // what the stored picture was drawn for

    void timerCallback() override;
    void paintBackdrop (juce::Graphics&);
    void paintStrip (juce::Graphics&);
    int value (const char* id) const;
    juce::String stateString() const;
    void updateControls();
    bool coldSong() const;
    bool idle (const juce::String& id) const;        // a control that does nothing just now
    BqSegments& segs (const char* id, juce::StringArray labels, juce::Rectangle<int> r, BqSegments::Kind kind);
    BqKnob& knob (const char* id, int cx, int cy);
    void combo (juce::ComboBox&, const char* id, juce::Rectangle<int>);
};

class BaroqueAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit BaroqueAudioProcessorEditor (BaroqueAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void applyZoom (int zoomIndex);
    BaroquePanel& getPanel() { return panel; }
private:
    BaroqueAudioProcessor& proc;
    BaroquePanel panel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BaroqueAudioProcessorEditor)
};
