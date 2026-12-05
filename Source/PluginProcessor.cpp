#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
const juce::StringArray everyChoices { "1 bar", "2 bars", "4 bars", "8 bars" };
const juce::StringArray lengthChoices { "1/4 beat", "1/2 beat", "1 beat", "2 beats" };
constexpr int everyBars[] = { 1, 2, 4, 8 };
constexpr double lengthBeats[] = { 0.25, 0.5, 1.0, 2.0 };
}

juce::AudioProcessorValueTreeState::ParameterLayout CandyProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; });
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "density", 1 }, "Density", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 60.0f, pct));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "every", 1 }, "Every", everyChoices, 1));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "length", 1 }, "Length", lengthChoices, 2));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, pct));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "tail", 1 }, "Tail", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 30.0f, pct));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-18.0f, 6.0f, 0.1f), 0.0f,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; })));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "bpm", 1 }, "Free BPM", NormalisableRange<float> (60.0f, 200.0f, 0.5f), 140.0f,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " BPM"; })));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "duck", 1 }, "Duck", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 50.0f, pct));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "smart", 1 }, "Smart", true));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "lock", 1 }, "Lock", true));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "variation", 1 }, "Variation", 1, 99, 1));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "sprinkles", 1 }, "Sprinkles", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 25.0f, pct));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "combo", 1 }, "Combo", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 25.0f, pct));
    const char* names[] = { "Stutter", "Reverse", "Tape Stop", "Throw", "Sweep", "Crush", "Freeze", "Rise",
                            "Roll", "Gate", "Pan", "Jet", "Rewind", "Drop", "Underwater", "Radio" };
    for (int f = 0; f < candy::NumFx; ++f)
        l.add (std::make_unique<AudioParameterBool> (ParameterID { fxIds[f], 1 }, names[f], true));
    return l;
}

CandyProcessor::CandyProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "EpsilonCandy", createLayout())
{
    pDensity = apvts.getRawParameterValue ("density");
    pEvery = apvts.getRawParameterValue ("every");
    pLength = apvts.getRawParameterValue ("length");
    pMix = apvts.getRawParameterValue ("mix");
    pTail = apvts.getRawParameterValue ("tail");
    pOut = apvts.getRawParameterValue ("output");
    pBpm = apvts.getRawParameterValue ("bpm");
    pDuck = apvts.getRawParameterValue ("duck");
    pSprinkles = apvts.getRawParameterValue ("sprinkles");
    pCombo = apvts.getRawParameterValue ("combo");
    pSmart = apvts.getRawParameterValue ("smart");
    pLock = apvts.getRawParameterValue ("lock");
    pVar = apvts.getRawParameterValue ("variation");
    for (int f = 0; f < candy::NumFx; ++f)
        pFx[f] = apvts.getRawParameterValue (fxIds[f]);
}

bool CandyProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void CandyProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (0);
}

void CandyProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int chans = juce::jmin (buffer.getNumChannels(), 2);
    for (int c = getTotalNumInputChannels(); c < buffer.getNumChannels(); ++c)
        buffer.clear (c, 0, n);
    if (chans == 0 || n == 0) return;

    candy::Params p;
    p.density = pDensity->load() * 0.01f;
    p.everyBars = everyBars[juce::jlimit (0, 3, (int) pEvery->load())];
    p.lengthBeats = lengthBeats[juce::jlimit (0, 3, (int) pLength->load())];
    p.mix = pMix->load() * 0.01f;
    p.tail = pTail->load() * 0.01f;
    p.outGain = juce::Decibels::decibelsToGain (pOut->load());
    p.freeBpm = pBpm->load();
    p.duck = pDuck->load() * 0.01f;
    p.sprinkles = pSprinkles->load() * 0.01f;
    p.combo = pCombo->load() * 0.01f;
    p.smart = pSmart->load() > 0.5f;
    p.lock = pLock->load() > 0.5f;
    p.variation = juce::roundToInt (pVar->load());
    for (int f = 0; f < candy::NumFx; ++f)
        p.enabled[f] = pFx[f]->load() > 0.5f;

    candy::Transport t;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm()) t.bpm = *bpm;
            if (auto sig = pos->getTimeSignature())
                t.beatsPerBar = juce::jmax (1, (int) std::round (sig->numerator * 4.0 / juce::jmax (1, sig->denominator)));
            if (auto ppq = pos->getPpqPosition(); ppq && pos->getIsPlaying())
            {
                t.hasPosition = true;
                t.ppq = *ppq;
            }
        }
    }

    engine.process (buffer.getWritePointer (0), chans > 1 ? buffer.getWritePointer (1) : nullptr, n, p, t);
}

int CandyProcessor::getNumPrograms()
{
    int n = 0;
    candy::presets (n);
    return n;
}

const juce::String CandyProcessor::getProgramName (int index)
{
    int n = 0;
    const auto* table = candy::presets (n);
    return juce::isPositiveAndBelow (index, n) ? juce::String (table[index].name) : juce::String();
}

void CandyProcessor::setCurrentProgram (int index)
{
    int n = 0;
    const auto* table = candy::presets (n);
    if (! juce::isPositiveAndBelow (index, n)) return;
    currentPreset = index;
    const auto& pr = table[index];
    auto set = [this] (const char* id, float plainValue)
    {
        if (auto* prm = apvts.getParameter (id))
            prm->setValueNotifyingHost (prm->convertTo0to1 (plainValue));
    };
    const int everyIdx = pr.everyBars >= 8 ? 3 : pr.everyBars >= 4 ? 2 : pr.everyBars >= 2 ? 1 : 0;
    const int lenIdx = pr.lengthBeats >= 2.0 ? 3 : pr.lengthBeats >= 1.0 ? 2 : pr.lengthBeats >= 0.5 ? 1 : 0;
    set ("density", pr.density * 100.0f); set ("mix", pr.mix * 100.0f); set ("tail", pr.tail * 100.0f);
    set ("duck", pr.duck * 100.0f); set ("sprinkles", pr.sprinkles * 100.0f); set ("combo", pr.combo * 100.0f);
    set ("every", (float) everyIdx); set ("length", (float) lenIdx);
    set ("smart", pr.smart ? 1.0f : 0.0f); set ("variation", (float) pr.variation);
    for (int f = 0; f < candy::NumFx; ++f)
        set (fxIds[f], ((pr.moves >> f) & 1u) ? 1.0f : 0.0f);
}

juce::AudioProcessorEditor* CandyProcessor::createEditor() { return new CandyEditor (*this); }

void CandyProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", currentPreset, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void CandyProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            currentPreset = (int) apvts.state.getProperty ("preset", 0);
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CandyProcessor(); }
