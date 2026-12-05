#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "../Shared/epsilon_ui/EpsilonPalette.h"
#include "../Shared/epsilon_ui/EpsilonDialFont.h"
#include "../Shared/epsilon_ui/EpsilonSignature.h"
#include "../Shared/epsilon_ui/EpsilonHeader.h"

namespace candy::ui
{
// ---- Candy colourway: the Epsilon signature controls on a deep plum body, with four candy
// family colours. Pink is Candy's "live" accent (firing, on, dragging).
namespace col
{
    inline epsilon_ui::Palette makePalette()
    {
        const auto c = [] (juce::uint32 rgb) { return juce::Colour (0xff000000u | rgb); };
        epsilon_ui::Palette p = epsilon_ui::palette (epsilon_ui::Tier::Epsilon);
        p.bg = c (0x110c16); p.surface = c (0x1a1321); p.raised = c (0x261c2f); p.line = c (0x3a2d45);
        p.ink = c (0xf8f1f9); p.inkMuted = c (0xb6a8bf); p.trim = c (0xdccbe3); p.live = c (0xff6fae); p.liveInk = c (0x1a0f18);
        p.focus = c (0xffc2de);
        return p;
    }
    inline const epsilon_ui::Palette candy = makePalette();
    // Plain colour values, NOT copies of `candy`: an inline variable can be initialised after these
    // (Apple clang does this), which left every colour transparent on macOS. Keep in sync with makePalette().
    const juce::Colour bg0    { 0xff110c16 };
    const juce::Colour bg1    { 0xff1a1321 };
    const juce::Colour bg2    { 0xff261c2f };
    const juce::Colour line   { 0xff3a2d45 };
    const juce::Colour text   { 0xfff8f1f9 };
    const juce::Colour quiet  { 0xffb6a8bf };
    const juce::Colour faint  = juce::Colour (0xffb6a8bf).interpolatedWith (juce::Colour (0xff1a1321), 0.45f);
    const juce::Colour accent { 0xffff6fae };

    // family colours: rhythm, space, pitch/speed, tone
    inline juce::Colour family (int f)
    {
        static const juce::Colour fam[] = { juce::Colour (0xffff5fa2), juce::Colour (0xff4fd2ff),
                                            juce::Colour (0xffa98bff), juce::Colour (0xffffbe5c) };
        return fam[juce::jlimit (0, 3, f)];
    }
    inline const char* familyName (int f)
    {
        static const char* n[] = { "RHYTHM", "SPACE", "PITCH + SPEED", "TONE" };
        return n[juce::jlimit (0, 3, f)];
    }
}

inline juce::Font font (float size, bool bold = false, float kerning = 0.0f)
{
    auto f = epsilon_ui::dial::font (size, bold);   // Epsilon Dial, the house typeface
    return kerning > 0.0f ? f.withExtraKerningFactor (kerning) : f;
}

class CandyLookAndFeel : public juce::LookAndFeel_V4
{
public:
    float scale = 1.0f;

    CandyLookAndFeel()
    {
        setColour (juce::ComboBox::backgroundColourId, col::bg2);
        setColour (juce::ComboBox::textColourId, col::text);
        setColour (juce::ComboBox::outlineColourId, col::line);
        setColour (juce::ComboBox::arrowColourId, col::quiet);
        setColour (juce::PopupMenu::backgroundColourId, col::bg2);
        setColour (juce::PopupMenu::textColourId, col::text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, col::accent.withAlpha (0.22f));
        setColour (juce::PopupMenu::highlightedTextColourId, col::text);
        setColour (juce::TooltipWindow::backgroundColourId, col::bg2);
        setColour (juce::TooltipWindow::textColourId, col::text);
        setColour (juce::TooltipWindow::outlineColourId, col::line);
        setColour (juce::TextButton::buttonColourId, col::bg2);
        setColour (juce::TextButton::buttonOnColourId, col::accent.withAlpha (0.18f));
        setColour (juce::TextButton::textColourOffId, col::quiet);
        setColour (juce::TextButton::textColourOnId, col::accent);
        setColour (juce::Label::textColourId, col::text);
    }

    // ---- knobs: the Epsilon Sounds signature coin-edge knob, in the Candy colourway
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float, float, juce::Slider& s) override
    {
        epsilon_ui::controls::State st;
        st.hover = s.isMouseOverOrDragging();
        st.pressed = s.isMouseButtonDown();
        st.disabled = ! s.isEnabled();
        auto pal = col::candy;
        if (s.getProperties().contains ("hue"))
            pal.live = juce::Colour ((juce::uint32) (juce::int64) s.getProperties()["hue"]);
        epsilon_ui::controls::drawKnob (g, juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f * scale),
                                        pos, 0.0f, pal, st, true);
    }

    // ---- toggles: signature keycaps with a lume bar
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        epsilon_ui::controls::State st;
        st.hover = over; st.pressed = down; st.on = b.getToggleState(); st.disabled = ! b.isEnabled();
        const bool toggle = b.getClickingTogglesState() || b.getToggleState();
        epsilon_ui::controls::drawKeycap (g, b.getLocalBounds().toFloat().reduced (0.5f), col::candy, st, toggle);
    }
    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        g.setFont (font (11.5f * scale, true, 0.1f));
        g.setColour (b.isEnabled() ? (b.getToggleState() ? col::text : col::quiet) : col::faint);
        g.drawText (b.getButtonText(), b.getLocalBounds().withTrimmedBottom (b.getClickingTogglesState() ? 4 : 0), juce::Justification::centred);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& cb) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (col::bg2);
        g.fillRoundedRectangle (r, 7.0f * scale);
        g.setColour (cb.isMouseOver (true) ? col::accent.withAlpha (0.6f) : col::line);
        g.drawRoundedRectangle (r, 7.0f * scale, 1.0f);
        const float ax = (float) w - 16.0f * scale, ay = (float) h * 0.5f;
        juce::Path arrow;
        arrow.addTriangle (ax - 4 * scale, ay - 2 * scale, ax + 4 * scale, ay - 2 * scale, ax, ay + 3 * scale);
        g.setColour (col::quiet);
        g.fillPath (arrow);
    }
    juce::Font getComboBoxFont (juce::ComboBox& cb) override
    {
        return font ((float) cb.getProperties().getWithDefault ("fontSize", 13.0) * scale, true);
    }
    void positionComboBoxText (juce::ComboBox& cb, juce::Label& l) override
    {
        l.setBounds (cb.getLocalBounds().withTrimmedRight ((int) (24 * scale)).withTrimmedLeft ((int) (8 * scale)));
        l.setFont (getComboBoxFont (cb));
        l.setJustificationType ((bool) cb.getProperties().getWithDefault ("left", false) ? juce::Justification::centredLeft
                                                                                         : juce::Justification::centred);
    }
    juce::Font getPopupMenuFont() override { return font (14.0f * scale); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return font (11.5f * scale, true, 0.1f); }

    juce::Rectangle<int> getTooltipBounds (const juce::String& tip, juce::Point<int> pos, juce::Rectangle<int> parent) override
    {
        const auto f = font (13.0f);
        const int w = juce::jmin (320, juce::GlyphArrangement::getStringWidthInt (f, tip) + 20);
        juce::AttributedString s; s.append (tip, f);
        juce::TextLayout tl; tl.createLayout (s, (float) w - 16.0f);
        const int h = (int) tl.getHeight() + 14;
        return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 24,
                                     pos.y > parent.getCentreY() ? pos.y - (h + 12) : pos.y + 24, w, h).constrainedWithin (parent);
    }
    void drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h) override
    {
        g.setColour (col::bg2);
        g.fillRoundedRectangle (0, 0, (float) w, (float) h, 6.0f);
        g.setColour (col::line);
        g.drawRoundedRectangle (0.5f, 0.5f, (float) w - 1, (float) h - 1, 6.0f, 1.0f);
        juce::AttributedString s; s.append (text, font (13.0f), col::text);
        s.setJustification (juce::Justification::centredLeft);
        juce::TextLayout tl; tl.createLayout (s, (float) w - 16.0f);
        tl.draw (g, { 8.0f, 7.0f, (float) w - 16.0f, (float) h - 14.0f });
    }
};
} // namespace candy::ui
