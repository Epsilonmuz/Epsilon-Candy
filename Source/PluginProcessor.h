#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "CandyEngine.h"
#include "Presets.h"

class CandyProcessor final : public juce::AudioProcessor
{
public:
    CandyProcessor();
    ~CandyProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }   // notes play moves
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 6.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static juce::String amountId (int fx) { return juce::String ("amt_") + fxIds[fx]; }

    // MIDI: C3 (note 60) upward plays the wheel's 16 slices in order; B2 (59) is FIRE.
    static constexpr int kFirstMoveNote = 60, kFireNote = 59;
    static int noteForMove (int fx)
    {
        for (int s = 0; s < candy::NumFx; ++s) if (candy::wheelOrder()[s] == fx) return kFirstMoveNote + s;
        return -1;
    }
    static juce::String noteName (int note) { return juce::MidiMessage::getMidiNoteName (note, true, true, 3); }

    juce::AudioProcessorValueTreeState apvts;

    // ---- user presets (~/Documents/Epsilon Sounds/Candy Presets/*.candypreset), message thread only
    juce::String currentPresetName { "Candy Shop" };
    bool userPresetActive = false;
    static juce::File userPresetFolder();
    juce::Array<juce::File> userPresets() const;
    bool saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::File& file);
    bool deleteUserPreset (const juce::File& file);
    candy::Engine engine;

    static constexpr const char* fxIds[candy::NumFx] = { "stutter", "reverse", "tapestop", "throw", "sweep", "crush", "freeze", "rise",
                                                                    "roll", "gate", "pan", "jet", "rewind", "drop", "underwater", "radio" };

private:
    std::atomic<float>* pDensity = nullptr; std::atomic<float>* pEvery = nullptr; std::atomic<float>* pLength = nullptr;
    std::atomic<float>* pMix = nullptr; std::atomic<float>* pTail = nullptr; std::atomic<float>* pOut = nullptr;
    std::atomic<float>* pBpm = nullptr; std::atomic<float>* pDuck = nullptr; std::atomic<float>* pSmart = nullptr;
    std::atomic<float>* pLock = nullptr; std::atomic<float>* pVar = nullptr;
    std::atomic<float>* pAmt[candy::NumFx] {};
    std::atomic<float>* pSprinkles = nullptr; std::atomic<float>* pCombo = nullptr;
    int currentPreset = 0; std::atomic<float>* pFx[candy::NumFx] {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CandyProcessor)
};
