#pragma once
#include "PluginProcessor.h"
#include "CandyLookAndFeel.h"

namespace candy::ui
{
// Product hue for Epsilon Candy (wave underline + turnaround window). Champagne stays "live".
inline const juce::Colour candyHue { 0xffe58fae };

// A knob with its name and value under it.
class KnobBox final : public juce::Component
{
public:
    KnobBox (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& title, const juce::String& tip);
    void paint (juce::Graphics&) override;
    void resized() override;
    float scale = 1.0f;
    juce::Slider slider;
private:
    juce::String name;
    juce::AudioProcessorValueTreeState::SliderAttachment att;
};

// One candy move: a keycap toggle that fills with champagne while the move is firing.
class CandyTile final : public juce::TextButton
{
public:
    float progress = -1.0f;   // < 0 = not firing
    void paintButton (juce::Graphics&, bool over, bool down) override;
};

// The hero: the N-bar cycle as a ring, the turnaround window, the playhead, FIRE in the middle.
class TurnaroundRing final : public juce::Component
{
public:
    TurnaroundRing();
    void paint (juce::Graphics&) override;
    void resized() override;
    float scale = 1.0f, pos = 0.0f, windowStart = 0.75f, progress = 0.0f;
    int bars = 2, beatsPerBar = 4, active = -1, last = -1, reason = 0;
    juce::TextButton fire { "FIRE" };
};
} // namespace candy::ui

class CandyEditor final : public juce::AudioProcessorEditor, public juce::Timer
{
public:
    explicit CandyEditor (CandyProcessor&);
    ~CandyEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;

private:
    juce::Rectangle<float> listenArea() const;

    CandyProcessor& proc;
    candy::ui::CandyLookAndFeel lnf;
    candy::ui::TurnaroundRing ring;
    candy::ui::CandyTile tiles[candy::NumFx];
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> tileAtt[candy::NumFx];
    juce::TextButton smart { "SMART" }, lock { "LOCK" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> smartAtt, lockAtt;
    candy::ui::KnobBox density, mix, tail, duck, output, variation, bpm;
    juce::ComboBox every, length;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> everyAtt, lengthAtt;
    juce::TooltipWindow tips { this, 600 };
    float scale = 1.0f;
    float feat[3] {};
    juce::String footerText;

    static constexpr int baseW = 940, baseH = 540, kLeftW = 320, kGridH = 116, kTimingGap = 28;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CandyEditor)
};
