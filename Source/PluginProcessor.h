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
    bool acceptsMidi() const override { return false; }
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

    juce::AudioProcessorValueTreeState apvts;
    candy::Engine engine;

    static constexpr const char* fxIds[candy::NumFx] = { "stutter", "reverse", "tapestop", "throw", "sweep", "crush", "freeze", "rise",
                                                                    "roll", "gate", "pan", "jet", "rewind", "drop", "underwater", "radio" };

private:
    std::atomic<float>* pDensity = nullptr; std::atomic<float>* pEvery = nullptr; std::atomic<float>* pLength = nullptr;
    std::atomic<float>* pMix = nullptr; std::atomic<float>* pTail = nullptr; std::atomic<float>* pOut = nullptr;
    std::atomic<float>* pBpm = nullptr; std::atomic<float>* pDuck = nullptr; std::atomic<float>* pSmart = nullptr;
    std::atomic<float>* pLock = nullptr; std::atomic<float>* pVar = nullptr;
    std::atomic<float>* pSprinkles = nullptr; std::atomic<float>* pCombo = nullptr;
    int currentPreset = 0; std::atomic<float>* pFx[candy::NumFx] {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CandyProcessor)
};
