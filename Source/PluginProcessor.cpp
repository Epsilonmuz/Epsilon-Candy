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
    for (int f = 0; f < candy::NumFx; ++f)
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { amountId (f), 1 }, String (names[f]) + " Amount",
                                                      NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, pct));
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
    {
        pFx[f] = apvts.getRawParameterValue (fxIds[f]);
        pAmt[f] = apvts.getRawParameterValue (amountId (f));
    }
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

void CandyProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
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
    {
        p.enabled[f] = pFx[f]->load() > 0.5f;
        p.amount[f] = pAmt[f]->load() * 0.01f;
    }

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

    // Sample-accurate MIDI: run the engine up to each note, then play / release the move it maps to.
    float* L = buffer.getWritePointer (0);
    float* R = chans > 1 ? buffer.getWritePointer (1) : nullptr;
    const double bpmNow = t.bpm > 1.0 ? t.bpm : (double) p.freeBpm;
    int done = 0;
    auto runTo = [&] (int end)
    {
        if (end <= done) return;
        candy::Transport seg = t;
        seg.ppq = t.ppq + (double) done * bpmNow / (60.0 * getSampleRate());
        engine.process (L + done, R != nullptr ? R + done : nullptr, end - done, p, seg);
        done = end;
    };
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        runTo (juce::jlimit (0, n, meta.samplePosition));
        const int note = msg.getNoteNumber();
        const int slot = note - kFirstMoveNote;
        if (msg.isNoteOn())
        {
            if (note == kFireNote) engine.fireNow();
            else if (slot >= 0 && slot < candy::NumFx) engine.trigger (candy::wheelOrder()[slot]);
        }
        else if (msg.isNoteOff() && slot >= 0 && slot < candy::NumFx)
            engine.release (candy::wheelOrder()[slot]);
    }
    runTo (n);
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
    {
        set (fxIds[f], ((pr.moves >> f) & 1u) ? 1.0f : 0.0f);
        set (amountId (f).toRawUTF8(), 100.0f);
    }
    currentPresetName = pr.name;
    userPresetActive = false;
}

juce::File CandyProcessor::userPresetFolder()
{
    const auto env = juce::SystemStats::getEnvironmentVariable ("EPSILON_CANDY_PRESET_DIR", {});
    if (env.isNotEmpty()) return juce::File (env);
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Epsilon Sounds").getChildFile ("Candy Presets");
}

juce::Array<juce::File> CandyProcessor::userPresets() const
{
    auto files = userPresetFolder().findChildFiles (juce::File::findFiles, false, "*.candypreset");
    files.sort();
    return files;
}

bool CandyProcessor::saveUserPreset (const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim()).substring (0, 60);
    if (clean.isEmpty()) return false;
    auto folder = userPresetFolder();
    if (! folder.createDirectory()) return false;
    auto state = apvts.copyState();
    state.setProperty ("presetName", clean, nullptr);
    auto xml = state.createXml();
    if (xml == nullptr || ! xml->writeTo (folder.getChildFile (clean + ".candypreset"))) return false;
    currentPresetName = clean;
    userPresetActive = true;
    return true;
}

bool CandyProcessor::loadUserPreset (const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return false;
    auto tree = juce::ValueTree::fromXml (*xml);
    // set every parameter through the host so automation and undo see it
    for (auto* prm : getParameters())
        if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (prm))
        {
            const auto child = tree.getChildWithProperty ("id", withId->paramID);
            if (child.isValid())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
                    rp->setValueNotifyingHost (rp->convertTo0to1 ((float) (double) child.getProperty ("value")));
        }
    currentPresetName = tree.getProperty ("presetName", file.getFileNameWithoutExtension()).toString();
    userPresetActive = true;
    return true;
}

bool CandyProcessor::deleteUserPreset (const juce::File& file)
{
    return file.hasFileExtension (".candypreset") && file.isAChildOf (userPresetFolder()) && file.deleteFile();
}

juce::AudioProcessorEditor* CandyProcessor::createEditor() { return new CandyEditor (*this); }

void CandyProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", currentPreset, nullptr);
    state.setProperty ("presetName", currentPresetName, nullptr);
    state.setProperty ("userPreset", userPresetActive, nullptr);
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
            currentPresetName = apvts.state.getProperty ("presetName", getProgramName (currentPreset)).toString();
            userPresetActive = (bool) apvts.state.getProperty ("userPreset", false);
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CandyProcessor(); }
