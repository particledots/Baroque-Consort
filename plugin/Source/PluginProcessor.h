// The Baroque Consort plugin: an AU MIDI effect (type aumi) for Logic's MIDI FX slot. No audio.
// It plays by itself while Logic plays: the wrapper hands the player Logic's position and the control values, and the
// player hands notes back.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <baroque/Player.h>
#include <atomic>
#include <vector>

class BaroqueAudioProcessor final : public juce::AudioProcessor, private juce::Timer
{
public:
    BaroqueAudioProcessor();
    ~BaroqueAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Baroque Consort"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getValueTreeState() { return apvts; }

    // What the panel shows: the bar being played (Cold Song: 1 to 36 of the piece; the other modes: of the phrase),
    // or 0; and, of a composed phrase, how long it is, its section (0 A, 1 A', 2 B, 3 A; -1 none), its ground (0 to 7;
    // -1 wandering) and whether a part is locked.
    int currentBar() const { return shownBar.load(); }
    struct PhraseShown { int bars, section, ground; bool locked; };
    PhraseShown currentPhrase() const
    {
        const int v = shownPhrase.load();
        return { v & 15, ((v >> 4) & 15) - 1, ((v >> 8) & 15) - 1, ((v >> 12) & 1) != 0 };
    }

    // New Seed: the audio thread takes the press; this writes the new Seed and lets the button go (message thread).
    void applyPendingSeed();

    // The panel's zoom (saved with the project). Index into kZooms.
    static constexpr int kNumZooms = 5, kDefaultZoom = 1;
    static constexpr float kZooms[kNumZooms] = { 0.75f, 1.0f, 1.25f, 1.5f, 2.0f };
    int getZoom() const { return zoom.load(); }
    void setZoom (int z) { zoom = juce::jlimit (0, kNumZooms - 1, z); }

private:
    juce::AudioProcessorValueTreeState apvts;
    baroque::Player player;                    // used by the audio thread only
    std::vector<baroque::Event> events;
    juce::MidiBuffer out;
    double rate = 48000.0;
    std::atomic<bool> pendingAllOff { false };
    std::atomic<int> shownBar { 0 }, pendingSeed { -1 };
    std::atomic<int> shownPhrase { 4 };
    std::atomic<int> zoom { kDefaultZoom };

    void process (juce::MidiBuffer& midi, int numSamples, bool bypassed);
    baroque::HostBlock readHost();
    void timerCallback() override { applyPendingSeed(); }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BaroqueAudioProcessor)
};
