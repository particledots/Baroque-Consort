#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Parameters.h"

BaroqueAudioProcessor::BaroqueAudioProcessor()
    : AudioProcessor (BusesProperties()),   // a MIDI effect: no audio buses
      apvts (*this, nullptr, "BaroqueConsort", BqParams::createLayout())
{
    events.reserve (4096);
    startTimerHz (15);
}

BaroqueAudioProcessor::~BaroqueAudioProcessor() { stopTimer(); }

bool BaroqueAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet().isDisabled() && layouts.getMainInputChannelSet().isDisabled();
}

// Logic may call these when it stops, resets or rebuilds the plugin. A MIDI effect cannot send MIDI from here, so
// the next block starts by switching off every note the plugin has sent.
void BaroqueAudioProcessor::prepareToPlay (double sampleRate, int)
{
    rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    pendingAllOff = true;
    out.ensureSize (16384);
}
void BaroqueAudioProcessor::releaseResources() { pendingAllOff = true; }
void BaroqueAudioProcessor::reset()            { pendingAllOff = true; }

void BaroqueAudioProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)          { process (m, b.getNumSamples(), false); }
void BaroqueAudioProcessor::processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer& m)         { process (m, b.getNumSamples(), false); }
void BaroqueAudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)  { process (m, b.getNumSamples(), true); }
void BaroqueAudioProcessor::processBlockBypassed (juce::AudioBuffer<double>& b, juce::MidiBuffer& m) { process (m, b.getNumSamples(), true); }

baroque::HostBlock BaroqueAudioProcessor::readHost()
{
    baroque::HostBlock h;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            h.playing = pos->getIsPlaying();
            if (auto ppq = pos->getPpqPosition()) { h.havePpq = true; h.ppq = *ppq; }
            if (auto bpm = pos->getBpm()) h.bpm = *bpm;
            h.looping = pos->getIsLooping();
            if (auto loop = pos->getLoopPoints()) { h.loopStart = loop->ppqStart; h.loopEnd = loop->ppqEnd; }
        }
    return h;
}

// The whole MIDI path. Everything that comes in passes on unchanged; the player's notes are added at their sample
// positions. All Notes Off / All Sound Off also ends every note the plugin has sent.
void BaroqueAudioProcessor::process (juce::MidiBuffer& midi, int numSamples, bool bypassed)
{
    const int last = juce::jmax (0, numSamples - 1);
    events.clear();

    if (pendingAllOff.exchange (false))
    {
        player.allOff (0, events);
        player.resendSwell();       // the instrument may have been reset too
    }
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isAllNotesOff() || m.isAllSoundOff()) { player.allOff (0, events); player.resendSwell(); break; }
    }

    auto s = BqParams::read (apvts);
    s.muted = bypassed;
    player.process (rate, numSamples, readHost(), s, events);
    shownPhrase = player.phraseBars() | ((player.section() + 1) << 4) | ((player.ground() + 1) << 8) | ((player.locked() ? 1 : 0) << 12);
    shownBar = player.bar();
    int seed = 0;
    if (player.takeNewSeed (seed)) pendingSeed = seed;

    out.clear();
    for (const auto& e : events)
    {
        const auto m = e.controller >= 0 ? juce::MidiMessage::controllerEvent (e.channel, e.controller, e.velocity)
                     : e.on              ? juce::MidiMessage::noteOn (e.channel, e.note, (juce::uint8) e.velocity)
                                         : juce::MidiMessage::noteOff (e.channel, e.note);
        out.addEvent (m, juce::jlimit (0, last, e.offset));
    }
    for (const auto meta : midi)
        out.addEvent (meta.getMessage(), juce::jlimit (0, last, meta.samplePosition));
    midi.swapWith (out);
}

void BaroqueAudioProcessor::applyPendingSeed()
{
    const int seed = pendingSeed.exchange (-1);
    if (seed < 0) return;
    auto set = [this] (const char* id, float value)
    {
        if (auto* p = apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (value));
            p->endChangeGesture();
        }
    };
    set (BqParams::seed, (float) seed);
    set (BqParams::newSeed, 0.0f);
}

void BaroqueAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("zoom", zoom.load(), nullptr);
    if (auto xml = state.createXml())
    {
        xml->setAttribute ("pluginVersion", JucePlugin_VersionString);
        copyXmlToBinary (*xml, destData);
    }
}

void BaroqueAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            if (tree.hasProperty ("zoom")) setZoom ((int) tree["zoom"]);
            apvts.replaceState (tree);
        }
}

juce::AudioProcessorEditor* BaroqueAudioProcessor::createEditor() { return new BaroqueAudioProcessorEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BaroqueAudioProcessor(); }
