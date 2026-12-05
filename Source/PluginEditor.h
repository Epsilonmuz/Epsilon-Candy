#pragma once
#include "PluginProcessor.h"
#include "CandyLookAndFeel.h"

namespace candy::ui
{
// A knob with its name and value under it.
class KnobBox final : public juce::Component
{
public:
    KnobBox (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& title, const juce::String& tip,
             juce::Colour hue = col::accent, bool hero = false);
    void paint (juce::Graphics&) override;
    void resized() override;
    float scale = 1.0f;
    juce::Slider slider;
private:
    juce::String name;
    bool hero;
    juce::AudioProcessorValueTreeState::SliderAttachment att;
};

// Round candy FIRE button in the middle of the wheel.
class FireButton final : public juce::Button
{
public:
    FireButton() : juce::Button ("FIRE") {}
    float scale = 1.0f, pulse = 0.0f;
    void paintButton (juce::Graphics&, bool over, bool down) override;
};

// The hero: sixteen moves as a wheel in four colour families (click a slice to switch a move on/off),
// the turnaround clock inside it, FIRE in the middle. The static wheel is cached in an image and
// only rebuilt when the size, the move switches or the bar count change.
class CandyWheel final : public juce::Component, public juce::SettableTooltipClient
{
public:
    CandyWheel();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    void setEnabledMask (unsigned mask) { if (mask != enabledMask) { enabledMask = mask; cacheValid = false; repaint(); } }
    void setCycle (int newBars, int newBpb) { if (newBars != bars || newBpb != bpb) { bars = newBars; bpb = newBpb; cacheValid = false; repaint(); } }

    std::function<void (int fx)> onToggle, onSelect;
    int selected = -1;     // move shown in the MOVE panel
    FireButton fire;
    float scale = 1.0f, pos = 0.0f, windowStart = 0.75f, progress = 0.0f, sparkle = 0.0f;
    int active = -1, last = -1, reason = 0, queued = -1, sprinkle = -1, lastSprinkle = -1;

private:
    int slotAt (juce::Point<float>) const;
    juce::Path slotPath (int slot, float grow = 0.0f) const;
    void rebuildCache();
    float slotAngle (int slot) const;     // start angle (radians, clockwise from 12 o'clock)

    juce::Image cache;
    bool cacheValid = false;
    unsigned enabledMask = 0xffffu;
    int bars = 2, bpb = 4, hover = -1;
    juce::Point<float> c;
    float rOut = 100.0f, rIn = 60.0f, rClock = 50.0f;
};
} // namespace candy::ui

class CandyEditor final : public juce::AudioProcessorEditor, public juce::Timer,
                          private juce::AudioProcessorValueTreeState::Listener
{
public:
    explicit CandyEditor (CandyProcessor&);
    ~CandyEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;

private:
    void parameterChanged (const juce::String&, float) override { maskDirty = true; }
    unsigned currentMask() const;
    void refreshPresetBox();
    juce::Rectangle<float> meterArea() const;
    void selectMove (int fx);
    void rebuildPresetMenu();
    void presetChosen();
    void savePresetDialog();
    void rebuildBackground();

    CandyProcessor& proc;
    candy::ui::CandyLookAndFeel lnf;
    candy::ui::CandyWheel wheel;
    juce::ComboBox preset;
    juce::TextButton prevPreset { "<" }, nextPreset { ">" };
    juce::TextButton smart { "SMART" }, lock { "LOCK" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> smartAtt, lockAtt;
    candy::ui::KnobBox density, sprinkles, mix, tail, duck, combo, variation, output, bpm;
    // MOVE panel: the selected slice's switch, amount and MIDI note
    int selectedFx = candy::Stutter;
    juce::TextButton moveOn { "ON" };
    juce::Slider moveAmount;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> moveOnAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> moveAmountAtt;
    juce::Array<juce::File> userFiles;
    juce::String shownPresetName;
    juce::ComboBox every, length;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> everyAtt, lengthAtt;
    juce::TooltipWindow tips { this, 600 };
    juce::Image background;
    float scale = 1.0f;
    float feat[3] {};
    juce::String footerText;
    std::atomic<bool> maskDirty { true };
    int shownPreset = -1;

    static constexpr int baseW = 1120, baseH = 790;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CandyEditor)
};
