#include "PluginEditor.h"

using namespace candy::ui;

namespace
{
constexpr float kTwoPi = juce::MathConstants<float>::twoPi;
constexpr float kSpan = kTwoPi / (float) candy::NumFx;

juce::Point<float> polar (juce::Point<float> c, float r, float a) { return { c.x + r * std::sin (a), c.y - r * std::cos (a) }; }

// Text bent along a circle, centred on angle `mid`; flips on the bottom half so it never reads upside down.
void curvedText (juce::Graphics& g, const juce::String& text, juce::Point<float> c, float r, float mid, const juce::Font& f)
{
    const bool bottom = std::cos (mid) < -0.05f;
    juce::GlyphArrangement ga;
    float total = 0.0f;
    std::vector<float> widths;
    for (auto ch : text)
    {
        const float w = juce::GlyphArrangement::getStringWidth (f, juce::String::charToString (ch)) + f.getHeight() * 0.06f;
        widths.push_back (w);
        total += w;
    }
    float a = mid - (bottom ? -1.0f : 1.0f) * 0.5f * total / r;
    int i = 0;
    for (auto ch : text)
    {
        const float w = widths[(size_t) i++];
        const float ac = a + (bottom ? -1.0f : 1.0f) * 0.5f * w / r;
        const auto p = polar (c, r, ac);
        juce::Graphics::ScopedSaveState ss (g);
        g.addTransform (juce::AffineTransform::rotation (bottom ? ac + juce::MathConstants<float>::pi : ac).translated (p));
        g.setFont (f);
        g.drawText (juce::String::charToString (ch), juce::Rectangle<float> (-w, -f.getHeight() * 0.5f, 2 * w, f.getHeight()),
                    juce::Justification::centred);
        a += (bottom ? -1.0f : 1.0f) * w / r;
    }
}

const char* moveTip (int f)
{
    static const char* tips[] = {
        "STUTTER: grabs the last hit and ratchets it, 1/8 to 1/16 to 1/32.",
        "REVERSE: the bar plays backwards and swells into the downbeat.",
        "TAPE STOP: turntable brake with wow; the tone closes as it slows.",
        "THROW: the turnaround flies into a dotted-1/8 ping-pong echo that keeps ringing.",
        "SWEEP: a resonant high-pass climbs, then the full mix slams back on the one.",
        "CRUSH: sample rate and bits fall apart, then snap back.",
        "FREEZE: spectral freeze; the moment before becomes a shimmering pad.",
        "RISE: granular riser; the audio glides up an octave into the drop.",
        "ROLL: a stutter where every 1/16 repeat climbs a semitone.",
        "GATE: a 16-step trance gate chops the turnaround into a rhythm.",
        "PAN: the sound bounces left and right, faster and faster.",
        "JET: a jet-plane flanger whoosh.",
        "REWIND: DJ spin-back; the audio spins backwards, faster and higher.",
        "DROP: the pitch dives an octave and the top closes, like slow motion.",
        "UNDERWATER: a resonant low-pass sinks the sound, then it surfaces on the one.",
        "RADIO: squeezed into a small, driven radio speaker." };
    return (f >= 0 && f < candy::NumFx) ? tips[f] : "";
}
} // namespace

// ============================================================================ KnobBox
KnobBox::KnobBox (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& title, const juce::String& tip,
                  juce::Colour hue, bool isHero)
    : name (title), hero (isHero), att (s, id, slider)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setTooltip (tip);
    slider.getProperties().set ("hue", (juce::int64) hue.getARGB());
    slider.onValueChange = [this] { repaint (getLocalBounds().removeFromBottom ((int) ((hero ? 44 : 34) * scale))); };
    addAndMakeVisible (slider);
}

void KnobBox::resized()
{
    auto r = getLocalBounds();
    r.removeFromBottom ((int) ((hero ? 44 : 34) * scale));
    const int d = juce::jmin (r.getWidth(), r.getHeight());
    slider.setBounds (r.withSizeKeepingCentre (d, d));
}

void KnobBox::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().removeFromBottom ((int) ((hero ? 44 : 34) * scale)).toFloat();
    g.setColour (col::quiet);
    g.setFont (font ((hero ? 12.0f : 10.5f) * scale, true, 0.16f));
    g.drawText (name.toUpperCase(), r.removeFromTop ((hero ? 18.0f : 15.0f) * scale), juce::Justification::centred);
    g.setColour (col::text);
    g.setFont (font ((hero ? 17.0f : 13.0f) * scale, true));
    g.drawText (slider.getTextFromValue (slider.getValue()), r, juce::Justification::centredTop);
}

// ============================================================================ FireButton
void FireButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (3.0f * scale);
    const auto cc = r.getCentre();
    if (pulse > 0.0f)
    {
        g.setColour (col::accent.withAlpha (0.35f * pulse));
        g.drawEllipse (r.expanded (2.0f * scale * (1.0f - pulse)), 3.0f * scale);
    }
    juce::ColourGradient body (juce::Colour (0xffff8cc0).brighter (over ? 0.12f : 0.0f), cc.x, r.getY(),
                               juce::Colour (0xffc22a73).darker (down ? 0.25f : 0.0f), cc.x, r.getBottom(), false);
    g.setGradientFill (body);
    g.fillEllipse (r);
    // glossy highlight
    juce::ColourGradient gloss (juce::Colours::white.withAlpha (0.45f), cc.x, r.getY(), juce::Colours::white.withAlpha (0.0f), cc.x, cc.y, false);
    g.setGradientFill (gloss);
    g.fillEllipse (r.reduced (r.getWidth() * 0.14f, 0).withHeight (r.getHeight() * 0.5f).translated (0, r.getHeight() * 0.04f));
    g.setColour (juce::Colours::white.withAlpha (0.25f));
    g.drawEllipse (r, 1.2f * scale);
    g.setColour (juce::Colours::white);
    g.setFont (font (r.getHeight() * 0.24f, true, 0.12f));
    g.drawText ("FIRE", r.translated (0, r.getHeight() * 0.02f), juce::Justification::centred);
}

// ============================================================================ CandyWheel
CandyWheel::CandyWheel()
{
    fire.setTooltip ("Fire a move now (picked from the slices that are on).");
    addAndMakeVisible (fire);
    setRepaintsOnMouseActivity (false);
}

float CandyWheel::slotAngle (int slot) const { return (float) slot * kSpan; }

void CandyWheel::resized()
{
    const auto b = getLocalBounds().toFloat();
    c = b.getCentre();
    const float D = juce::jmin (b.getWidth(), b.getHeight());
    rOut = D * 0.455f;
    rIn = D * 0.285f;
    rClock = rIn - 16.0f * scale;
    const float fd = rIn * 0.78f;
    fire.scale = scale;
    fire.setBounds (juce::Rectangle<float> (fd, fd).withCentre ({ c.x, c.y + rIn * 0.2f }).toNearestInt());
    cacheValid = false;
}

juce::Path CandyWheel::slotPath (int slot, float grow) const
{
    const float gap = 0.022f;
    const float a0 = slotAngle (slot) + gap * 0.5f, a1 = slotAngle (slot) + kSpan - gap * 0.5f;
    juce::Path p;
    p.addCentredArc (c.x, c.y, rOut + grow, rOut + grow, 0.0f, a0, a1, true);
    p.addCentredArc (c.x, c.y, rIn - grow, rIn - grow, 0.0f, a1, a0, false);
    p.closeSubPath();
    return p;
}

int CandyWheel::slotAt (juce::Point<float> p) const
{
    const float d = p.getDistanceFrom (c);
    if (d < rIn || d > rOut) return -1;
    float a = std::atan2 (p.x - c.x, c.y - p.y);
    if (a < 0) a += kTwoPi;
    return juce::jlimit (0, candy::NumFx - 1, (int) (a / kSpan));
}

void CandyWheel::rebuildCache()
{
    const float ds = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr
                         ? (float) juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->scale : 1.0f;
    const float pxScale = juce::jlimit (1.0f, 2.0f, ds);
    cache = juce::Image (juce::Image::ARGB, juce::jmax (1, (int) ((float) getWidth() * pxScale)), juce::jmax (1, (int) ((float) getHeight() * pxScale)), true,
                         juce::SoftwareImageType());
    juce::Graphics g (cache);
    g.addTransform (juce::AffineTransform::scale (pxScale));
    const auto* order = candy::wheelOrder();

    // soft shadow + base disc
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (juce::Rectangle<float> (2 * (rOut + 10 * scale), 2 * (rOut + 10 * scale)).withCentre (c.translated (0, 6 * scale)));
    g.setColour (col::bg1.darker (0.2f));
    g.fillEllipse (juce::Rectangle<float> (2 * (rOut + 6 * scale), 2 * (rOut + 6 * scale)).withCentre (c));
    g.setColour (col::line);
    g.drawEllipse (juce::Rectangle<float> (2 * (rOut + 6 * scale), 2 * (rOut + 6 * scale)).withCentre (c), 1.0f);

    for (int slot = 0; slot < candy::NumFx; ++slot)
    {
        const int fx = order[slot];
        const bool on = (enabledMask >> fx) & 1u;
        const auto hue = col::family (candy::fxFamily (fx));
        auto path = slotPath (slot);
        if (on)
        {
            const float am = slotAngle (slot) + kSpan * 0.5f;
            const auto po = polar (c, rOut, am), pi = polar (c, rIn, am);
            juce::ColourGradient grad (hue.brighter (0.15f), po.x, po.y, hue.darker (0.55f), pi.x, pi.y, false);
            g.setGradientFill (grad);
            g.fillPath (path);
            // gloss band on the outer edge
            juce::Path band;
            band.addCentredArc (c.x, c.y, rOut - 2 * scale, rOut - 2 * scale, 0.0f, slotAngle (slot) + 0.03f, slotAngle (slot) + kSpan - 0.03f, true);
            g.setColour (juce::Colours::white.withAlpha (0.28f));
            g.strokePath (band, juce::PathStrokeType (2.0f * scale, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        else
        {
            g.setColour (hue.withAlpha (0.10f).overlaidWith (col::bg2.withAlpha (0.0f)));
            g.fillPath (path);
            g.setColour (hue.withAlpha (0.28f));
            g.strokePath (path, juce::PathStrokeType (1.0f));
        }

        // label along the slice
        const float am = slotAngle (slot) + kSpan * 0.5f, rMid = 0.5f * (rIn + rOut);
        const auto p = polar (c, rMid, am);
        const bool bottom = std::cos (am) < -0.05f;
        const float maxW = (rOut - rIn) * 0.92f;
        // labels run outward along the radius, so long names fit
        juce::String label (candy::fxName (fx));
        float fs = 12.5f * scale;
        auto f = font (fs, true, 0.06f);
        while (juce::GlyphArrangement::getStringWidth (f, label) > maxW && fs > 7.0f) { fs -= 0.5f; f = font (fs, true, 0.06f); }
        juce::Graphics::ScopedSaveState ss (g);
        const float rot = am - juce::MathConstants<float>::halfPi + (std::sin (am) < 0.0f ? juce::MathConstants<float>::pi : 0.0f);
        g.addTransform (juce::AffineTransform::rotation (rot).translated (p));
        g.setFont (f);
        g.setColour (on ? juce::Colour (0xff1a0f1d).withAlpha (0.92f) : hue.withAlpha (0.55f));
        g.drawText (label, juce::Rectangle<float> (-maxW * 0.5f, -fs * 0.7f, maxW, fs * 1.4f), juce::Justification::centred);
        juce::ignoreUnused (bottom);
    }

    // family names around the rim
    for (int fam = 0; fam < 4; ++fam)
    {
        g.setColour (col::family (fam).withAlpha (0.9f));
        curvedText (g, col::familyName (fam), c, rOut + 15.0f * scale, ((float) fam * 4.0f + 2.0f) * kSpan, font (10.0f * scale, true, 0.2f));
    }

    // inner disc + turnaround clock track and beat ticks
    g.setColour (col::bg0);
    g.fillEllipse (juce::Rectangle<float> (2 * (rIn - 5 * scale), 2 * (rIn - 5 * scale)).withCentre (c));
    juce::Path track;
    track.addCentredArc (c.x, c.y, rClock, rClock, 0, 0, kTwoPi, true);
    g.setColour (col::bg2);
    g.strokePath (track, juce::PathStrokeType (6.0f * scale));
    const int beats = juce::jmax (1, bars * bpb);
    for (int i = 0; i < beats; ++i)
    {
        const bool barTick = i % bpb == 0;
        if (! barTick && beats > 32) continue;
        const float a = kTwoPi * (float) i / (float) beats;
        g.setColour (barTick ? col::text.withAlpha (0.8f) : col::quiet.withAlpha (0.4f));
        g.drawLine ({ polar (c, rClock - (barTick ? 8.0f : 5.0f) * scale, a), polar (c, rClock + (barTick ? 8.0f : 4.0f) * scale, a) },
                    (barTick ? 1.6f : 1.0f) * scale);
    }
    cacheValid = true;
}

void CandyWheel::paint (juce::Graphics& g)
{
    if (! cacheValid || cache.isNull()) rebuildCache();
    g.drawImage (cache, getLocalBounds().toFloat());
    const auto* order = candy::wheelOrder();

    // selected slice: a white ring (the MOVE panel shows it)
    for (int slot = 0; slot < candy::NumFx; ++slot)
        if (order[slot] == selected)
        {
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            g.strokePath (slotPath (slot, 2.0f * scale), juce::PathStrokeType (2.5f * scale));
        }

    // hover outline
    if (hover >= 0)
    {
        g.setColour (juce::Colours::white.withAlpha (0.45f));
        g.strokePath (slotPath (hover), juce::PathStrokeType (1.6f * scale));
    }

    // firing slice: glow, bright fill, progress along the rim
    for (int slot = 0; slot < candy::NumFx; ++slot)
    {
        const int fx = order[slot];
        if (fx != active && fx != queued) continue;
        const auto hue = col::family (candy::fxFamily (fx));
        if (fx == active)
        {
            auto p = slotPath (slot, 3.0f * scale);
            for (int k = 3; k >= 1; --k)
            {
                g.setColour (hue.withAlpha (0.12f * (float) (4 - k)));
                g.strokePath (p, juce::PathStrokeType ((float) k * 5.0f * scale, juce::PathStrokeType::curved));
            }
            g.setColour (hue.brighter (0.35f));
            g.fillPath (p);
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            g.strokePath (p, juce::PathStrokeType (1.5f * scale));
            juce::Path prog;
            const float a0 = slotAngle (slot) + 0.02f;
            prog.addCentredArc (c.x, c.y, rOut + 9 * scale, rOut + 9 * scale, 0, a0, a0 + (kSpan - 0.04f) * juce::jlimit (0.0f, 1.0f, progress), true);
            g.strokePath (prog, juce::PathStrokeType (3.0f * scale, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            // label on top
            const float am = slotAngle (slot) + kSpan * 0.5f, rMid = 0.5f * (rIn + rOut);
            const auto pt = polar (c, rMid, am);
            const float maxW = (rOut - rIn) * 0.92f;
            float fs = 12.5f * scale;
            auto f = font (fs, true, 0.06f);
            while (juce::GlyphArrangement::getStringWidth (f, candy::fxName (fx)) > maxW && fs > 7.0f) { fs -= 0.5f; f = font (fs, true, 0.06f); }
            juce::Graphics::ScopedSaveState ss (g);
            const float rot = am - juce::MathConstants<float>::halfPi + (std::sin (am) < 0.0f ? juce::MathConstants<float>::pi : 0.0f);
            g.addTransform (juce::AffineTransform::rotation (rot).translated (pt));
            g.setFont (f);
            g.setColour (juce::Colour (0xff1a0f1d));
            g.drawText (candy::fxName (fx), juce::Rectangle<float> (-maxW * 0.5f, -fs * 0.7f, maxW, fs * 1.4f), juce::Justification::centred);
        }
        else
        {
            const float dashes[] = { 4.0f * scale, 4.0f * scale };
            juce::Path dashed;
            juce::PathStrokeType (2.0f * scale).createDashedStroke (dashed, slotPath (slot, 2.0f * scale), dashes, 2);
            g.setColour (hue.brighter (0.3f));
            g.fillPath (dashed);
        }
    }

    // turnaround window + playhead on the clock
    juce::Path win;
    win.addCentredArc (c.x, c.y, rClock, rClock, 0, windowStart * kTwoPi, kTwoPi, true);
    g.setColour (col::accent.withAlpha (active >= 0 ? 1.0f : 0.6f));
    g.strokePath (win, juce::PathStrokeType (6.0f * scale, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
    const auto tip = polar (c, rClock, pos * kTwoPi);
    const float tr = 6.0f * scale;
    g.setColour (juce::Colours::white);
    g.fillEllipse (tip.x - tr, tip.y - tr, 2 * tr, 2 * tr);
    g.setColour (col::accent);
    g.drawEllipse (tip.x - tr, tip.y - tr, 2 * tr, 2 * tr, 1.5f * scale);

    // centre readout
    auto txt = juce::Rectangle<float> (c.x - rIn * 0.75f, c.y - rIn * 0.62f, rIn * 1.5f, 24.0f * scale);
    g.setFont (font (17.0f * scale, true, 0.12f));
    if (active >= 0)
    {
        g.setColour (col::family (candy::fxFamily (active)).brighter (0.2f));
        g.drawText (candy::fxName (active), txt, juce::Justification::centred);
        g.setColour (col::quiet);
        g.setFont (font (10.0f * scale, true, 0.16f));
        juce::String sub (candy::reasonName (reason));
        if (queued >= 0) sub << "  +  " << candy::fxName (queued);
        g.drawText (sub, txt.translated (0, 22.0f * scale).withHeight (14.0f * scale), juce::Justification::centred);
    }
    else
    {
        g.setColour (col::quiet);
        g.drawText (last >= 0 ? juce::String (candy::fxName (last)) : juce::String ("READY"), txt, juce::Justification::centred);
        g.setColour (col::faint);
        g.setFont (font (10.0f * scale, true, 0.16f));
        g.drawText (juce::String (bars) + (bars == 1 ? " BAR CYCLE" : " BAR CYCLE"), txt.translated (0, 22.0f * scale).withHeight (14.0f * scale),
                    juce::Justification::centred);
    }

    // sprinkles: a burst of sugar dots around the clock when one lands on a hit
    if (sparkle > 0.01f)
    {
        for (int i = 0; i < 10; ++i)
        {
            const float a = kTwoPi * (float) i / 10.0f + (float) lastSprinkle;
            const auto pp = polar (c, rClock + (10.0f + 10.0f * (1.0f - sparkle)) * scale, a);
            const float d = 3.2f * scale * sparkle;
            g.setColour (col::family (i % 4).withAlpha (sparkle));
            g.fillEllipse (pp.x - d, pp.y - d, 2 * d, 2 * d);
        }
        g.setColour (col::family (3).withAlpha (sparkle));
        g.setFont (font (10.0f * scale, true, 0.16f));
        g.drawText (juce::String ("SPRINKLE: ") + candy::sprinkleName (lastSprinkle),
                    juce::Rectangle<float> (c.x - rIn, c.y + rIn * 0.66f, 2 * rIn, 14.0f * scale), juce::Justification::centred);
    }
}

void CandyWheel::mouseMove (const juce::MouseEvent& e)
{
    const int s = slotAt (e.position);
    if (s != hover)
    {
        hover = s;
        setTooltip (s >= 0 ? juce::String (moveTip (candy::wheelOrder()[s])) + "  (click: edit, double-click: on/off)" : juce::String());
        setMouseCursor (s >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}
void CandyWheel::mouseExit (const juce::MouseEvent&) { if (hover >= 0) { hover = -1; repaint(); } }
void CandyWheel::mouseDown (const juce::MouseEvent& e)
{
    const int s = slotAt (e.position);
    if (s >= 0 && onSelect) onSelect (candy::wheelOrder()[s]);
}
void CandyWheel::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int s = slotAt (e.position);
    if (s >= 0 && onToggle) onToggle (candy::wheelOrder()[s]);
}

// ============================================================================ Editor
// Layout is designed at 1120 x 790 and scales with the window (fixed aspect).
namespace
{
constexpr float kCardX = 644.0f, kCardY = 82.0f, kCardW = 460.0f, kCardH = 660.0f, kIn = 664.0f, kInW = 420.0f;
constexpr int kSaveId = 1001, kDeleteId = 1002, kFolderId = 1003, kUserBase = 101;
}

CandyEditor::CandyEditor (CandyProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      density (p.apvts, "density", "Density", "How often a turnaround gets candy. 100% = every time.", col::accent, true),
      sprinkles (p.apvts, "sprinkles", "Sprinkles", "Micro candy on the hits inside the bar: echo flicks, space blooms, pan hops and chops.",
                 col::family (3), true),
      mix (p.apvts, "mix", "Mix", "Master strength of every move. Each move also has its own AMOUNT (click its slice)."),
      tail (p.apvts, "tail", "Tail", "Space after each move (8-line FDN reverb). Longer and bigger as you turn it up."),
      duck (p.apvts, "duck", "Duck", "Echoes and space duck under your dry audio so the next bar stays clean."),
      combo (p.apvts, "combo", "Combo", "Chance a turnaround chains two moves: first half one move, second half another."),
      variation (p.apvts, "variation", "Variation", "With LOCK on, each number is a different fixed pattern of moves. Same number = same result every playback and bounce."),
      output (p.apvts, "output", "Output", "Output level."),
      bpm (p.apvts, "bpm", "Free BPM", "Tempo used when the host is stopped or gives no tempo (standalone).")
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (wheel);
    wheel.fire.onClick = [this] { proc.engine.fireNow(); wheel.fire.pulse = 1.0f; };
    wheel.onSelect = [this] (int fx) { selectMove (fx); };
    wheel.onToggle = [this] (int fx)
    {
        selectMove (fx);
        if (auto* prm = proc.apvts.getParameter (CandyProcessor::fxIds[fx]))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->getValue() > 0.5f ? 0.0f : 1.0f);
            prm->endChangeGesture();
        }
    };
    for (int f = 0; f < candy::NumFx; ++f)
        proc.apvts.addParameterListener (CandyProcessor::fxIds[f], this);

    // presets: factory list, your presets, save / delete / folder
    preset.getProperties().set ("fontSize", 15.0);
    preset.setTooltip ("Factory presets and your own. Save your sound with \"Save preset...\".");
    preset.onChange = [this] { presetChosen(); };
    int n = 0;
    candy::presets (n);
    prevPreset.setTooltip ("Previous factory preset");
    nextPreset.setTooltip ("Next factory preset");
    prevPreset.onClick = [this, n] { proc.setCurrentProgram ((proc.getCurrentProgram() + n - 1) % n); refreshPresetBox(); };
    nextPreset.onClick = [this, n] { proc.setCurrentProgram ((proc.getCurrentProgram() + 1) % n); refreshPresetBox(); };
    for (auto* c : { (juce::Component*) &preset, (juce::Component*) &prevPreset, (juce::Component*) &nextPreset }) addAndMakeVisible (c);

    // MOVE panel
    moveOn.setClickingTogglesState (true);
    moveOn.setTooltip ("Switch this move on or off (or double-click its slice). Playing it from MIDI works either way.");
    moveAmount.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    moveAmount.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    moveAmount.setTooltip ("How hard this move hits, on top of MIX.");
    moveAmount.onValueChange = [this] { repaint (juce::Rectangle<float> (980.0f * scale, 540.0f * scale, 104.0f * scale, 28.0f * scale).toNearestInt()); };
    addAndMakeVisible (moveOn);
    addAndMakeVisible (moveAmount);

    smart.setTooltip ("SMART listens to the bar (hits, level, brightness) and picks moves that fit: busy bars get rhythm moves, space coming gets space moves, sustained parts get pitch moves.");
    lock.setTooltip ("LOCK makes every decision depend only on VARIATION and the bar number, so playback and bounce give exactly the same candy.");
    for (auto* b : { &smart, &lock }) { b->setClickingTogglesState (true); addAndMakeVisible (b); }
    smartAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "smart", smart);
    lockAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "lock", lock);

    for (auto* k : { &density, &sprinkles, &mix, &tail, &duck, &combo, &variation, &output, &bpm })
        addAndMakeVisible (k);

    every.addItemList ({ "Every bar", "Every 2 bars", "Every 4 bars", "Every 8 bars" }, 1);
    length.addItemList ({ "1/4 beat", "1/2 beat", "1 beat", "2 beats" }, 1);
    every.setTooltip ("Which turnarounds can get candy.");
    length.setTooltip ("How long each move lasts, ending right on the downbeat. MIDI-played moves last this long unless you let go sooner.");
    for (auto* cb : { &every, &length }) addAndMakeVisible (cb);
    everyAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "every", every);
    lengthAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "length", length);

    setResizable (true, true);
    setResizeLimits (baseW * 3 / 5, baseH * 3 / 5, baseW * 2, baseH * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseW / baseH);
    setSize (baseW * 9 / 10, baseH * 9 / 10);
    selectMove (candy::Stutter);
    refreshPresetBox();
    startTimerHz (30);
}

CandyEditor::~CandyEditor()
{
    stopTimer();
    for (int f = 0; f < candy::NumFx; ++f)
        proc.apvts.removeParameterListener (CandyProcessor::fxIds[f], this);
    moveOnAtt.reset();
    moveAmountAtt.reset();
    setLookAndFeel (nullptr);
}

void CandyEditor::selectMove (int fx)
{
    selectedFx = juce::jlimit (0, candy::NumFx - 1, fx);
    wheel.selected = selectedFx;
    moveOnAtt.reset();
    moveAmountAtt.reset();
    moveOnAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, CandyProcessor::fxIds[selectedFx], moveOn);
    moveAmountAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, CandyProcessor::amountId (selectedFx), moveAmount);
    moveAmount.getProperties().set ("hue", (juce::int64) col::family (candy::fxFamily (selectedFx)).getARGB());
    moveAmount.repaint();
    wheel.repaint();
    repaint (juce::Rectangle<float> (kIn * scale, 454.0f * scale, kInW * scale, 118.0f * scale).toNearestInt());
}

unsigned CandyEditor::currentMask() const
{
    unsigned m = 0;
    for (int f = 0; f < candy::NumFx; ++f)
        if (auto* v = proc.apvts.getRawParameterValue (CandyProcessor::fxIds[f]); v != nullptr && v->load() > 0.5f)
            m |= 1u << f;
    return m;
}

void CandyEditor::rebuildPresetMenu()
{
    preset.clear (juce::dontSendNotification);
    int n = 0;
    const auto* table = candy::presets (n);
    preset.addSectionHeading ("Factory");
    for (int i = 0; i < n; ++i) preset.addItem (table[i].name, i + 1);
    userFiles = proc.userPresets();
    if (! userFiles.isEmpty())
    {
        preset.addSectionHeading ("Your presets");
        for (int i = 0; i < userFiles.size(); ++i) preset.addItem (userFiles[i].getFileNameWithoutExtension(), kUserBase + i);
    }
    preset.addSeparator();
    preset.addItem ("Save preset...", kSaveId);
    if (proc.userPresetActive) preset.addItem ("Delete \"" + proc.currentPresetName + "\"", kDeleteId);
    preset.addItem ("Show presets folder", kFolderId);
}

void CandyEditor::refreshPresetBox()
{
    rebuildPresetMenu();
    shownPreset = proc.getCurrentProgram();
    shownPresetName = proc.currentPresetName;
    preset.setText (shownPresetName, juce::dontSendNotification);
}

void CandyEditor::presetChosen()
{
    const int id = preset.getSelectedId();
    if (id >= 1 && id < kUserBase) proc.setCurrentProgram (id - 1);
    else if (id >= kUserBase && id < kUserBase + userFiles.size()) proc.loadUserPreset (userFiles[id - kUserBase]);
    else if (id == kSaveId) { savePresetDialog(); return; }
    else if (id == kDeleteId)
    {
        for (auto& f : userFiles)
            if (f.getFileNameWithoutExtension() == proc.currentPresetName) proc.deleteUserPreset (f);
        proc.userPresetActive = false;
        proc.currentPresetName = "Unsaved";
    }
    else if (id == kFolderId)
    {
        CandyProcessor::userPresetFolder().createDirectory();
        CandyProcessor::userPresetFolder().revealToUser();
    }
    refreshPresetBox();
}

void CandyEditor::savePresetDialog()
{
    auto* w = new juce::AlertWindow ("Save preset", "Name your preset:", juce::MessageBoxIconType::NoIcon, this);
    w->setLookAndFeel (&lnf);
    w->addTextEditor ("name", proc.userPresetActive ? proc.currentPresetName : juce::String ("My Candy"));
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<CandyEditor> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result)
    {
        if (safe == nullptr) return;
        if (result == 1) safe->proc.saveUserPreset (w->getTextEditorContents ("name"));
        safe->refreshPresetBox();
    }), true);
}

juce::Rectangle<float> CandyEditor::meterArea() const
{
    const float s = scale;
    return { kIn * s, 682.0f * s, 190.0f * s, 57.0f * s };
}

void CandyEditor::timerCallback()
{
    auto& st = proc.engine.status;
    if (maskDirty.exchange (false)) wheel.setEnabledMask (currentMask());
    wheel.setCycle (1 << juce::jlimit (0, 3, every.getSelectedItemIndex()), st.beatsPerBar.load());
    if (proc.getCurrentProgram() != shownPreset || proc.currentPresetName != shownPresetName) refreshPresetBox();

    const float pos = st.cyclePos.load(), win = st.windowStart.load(), prog = st.activeProgress.load();
    const int active = st.activeFx.load(), last = st.lastFx.load(), reason = st.reason.load(), queued = st.queuedFx.load();
    const int spr = st.sprinkle.load();
    bool dirty = std::abs (pos - wheel.pos) > 0.0005f || win != wheel.windowStart || active != wheel.active || last != wheel.last
                 || reason != wheel.reason || queued != wheel.queued || (active >= 0 && prog != wheel.progress);
    if (spr >= 0 && spr != wheel.sprinkle) { wheel.sparkle = 1.0f; wheel.lastSprinkle = spr; }
    wheel.sprinkle = spr;
    if (wheel.sparkle > 0.0f) { wheel.sparkle = juce::jmax (0.0f, wheel.sparkle - 0.06f); dirty = true; }
    if (dirty)
    {
        wheel.pos = pos; wheel.windowStart = win; wheel.active = active; wheel.last = last; wheel.progress = prog;
        wheel.reason = reason; wheel.queued = queued;
        wheel.repaint();
    }
    if (wheel.fire.pulse > 0.0f) { wheel.fire.pulse = juce::jmax (0.0f, wheel.fire.pulse - 0.07f); wheel.fire.repaint(); }

    const float nf[3] = { st.busy.load(), st.sparse.load(), st.bright.load() };
    if (std::abs (nf[0] - feat[0]) + std::abs (nf[1] - feat[1]) + std::abs (nf[2] - feat[2]) > 0.002f)
    {
        std::copy (nf, nf + 3, feat);
        repaint (meterArea().toNearestInt().expanded (2));
    }

    const auto dot = juce::String::fromUTF8 ("  \xc2\xb7  ");
    const bool host = st.hostClock.load();
    juce::String text = juce::String (host ? "HOST TEMPO " : "FREE CLOCK ") + juce::String (st.bpm.load(), 1) + " BPM" + dot
                        + juce::String (st.beatsPerBar.load()) + " BEATS / BAR" + dot + "LATENCY 0" + dot
                        + juce::String (st.firedCount.load()) + " MOVES" + dot + juce::String (st.sprinkleCount.load()) + " SPRINKLES";
   #if JUCE_DEBUG && ! defined (__OPTIMIZE__)
    text << dot << "SLOW UNOPTIMISED BUILD";
   #endif
    if (text != footerText) { footerText = text; repaint (getLocalBounds().removeFromBottom ((int) (38 * scale))); }
}

void CandyEditor::rebuildBackground()
{
    const float s = scale;
    background = juce::Image (juce::Image::RGB, juce::jmax (1, getWidth()), juce::jmax (1, getHeight()), false, juce::SoftwareImageType());
    juce::Graphics g (background);
    g.fillAll (col::bg0);
    const auto wc = wheel.getBounds().toFloat().getCentre();
    juce::ColourGradient glow (juce::Colour (0xff3a1d44), wc.x, wc.y, col::bg0, wc.x + 460.0f * s, wc.y, true);
    g.setGradientFill (glow);
    g.fillRect (getLocalBounds());

    // ---- header: EPSILON wordmark (Brand Kit v3, wave underline) + CANDY in the four family colours
    auto header = getLocalBounds().toFloat().reduced (26.0f * s, 0).removeFromTop (70.0f * s);
    g.setColour (col::text);
    g.setFont (font (20.0f * s, true, 0.28f));
    auto word = header.removeFromLeft (132.0f * s);
    g.drawText ("EPSILON", word.withTrimmedBottom (18.0f * s), juce::Justification::bottomLeft);
    juce::Path wave;
    const float wy = word.getBottom() - 18.0f * s;
    wave.startNewSubPath (word.getX(), wy);
    for (int i = 1; i <= 48; ++i)
    {
        const float t = (float) i / 48.0f;
        wave.lineTo (word.getX() + t * 110.0f * s, wy + std::sin (t * kTwoPi * 2.0f) * 2.2f * s * (1.0f - t * 0.6f));
    }
    g.setColour (col::accent);
    g.strokePath (wave, juce::PathStrokeType (1.4f * s));
    auto candyArea = header.removeFromLeft (190.0f * s).withTrimmedBottom (12.0f * s);
    juce::ColourGradient cg (col::family (0), candyArea.getX(), 0, col::family (3), candyArea.getX() + 150.0f * s, 0, false);
    cg.addColour (0.36, col::family (2));
    cg.addColour (0.68, col::family (1));
    g.setGradientFill (cg);
    g.setFont (font (34.0f * s, true, 0.14f));
    g.drawText ("CANDY", candyArea, juce::Justification::bottomLeft);
    g.setColour (col::faint);
    g.setFont (font (10.0f * s, true, 0.18f));
    g.drawText (juce::String::fromUTF8 ("16 MOVES  \xc2\xb7  SPRINKLES  \xc2\xb7  SMART  \xc2\xb7  PLAYABLE"), header.withTrimmedBottom (34.0f * s),
                juce::Justification::bottomRight);
    g.setColour (col::quiet);
    g.setFont (font (11.0f * s, true, 0.18f));
    g.drawText ("EAR CANDY ON EVERY TURNAROUND", header.withTrimmedBottom (18.0f * s), juce::Justification::bottomRight);

    // MIDI hint under the wheel
    g.setColour (col::faint);
    g.setFont (font (10.0f * s, true, 0.14f));
    g.drawText (juce::String::fromUTF8 ("CLICK A SLICE TO EDIT  \xc2\xb7  DOUBLE-CLICK = ON/OFF  \xc2\xb7  MIDI C3 TO D#4 PLAYS THE SLICES, B2 = FIRE"),
                juce::Rectangle<float> (14.0f * s, 722.0f * s, 616.0f * s, 16.0f * s), juce::Justification::centred);

    // ---- right control card
    auto card = juce::Rectangle<float> (kCardX * s, kCardY * s, kCardW * s, kCardH * s);
    g.setColour (col::bg1.withAlpha (0.92f));
    g.fillRoundedRectangle (card, 14.0f * s);
    g.setColour (col::line);
    g.drawRoundedRectangle (card.reduced (0.5f), 14.0f * s, 1.0f);
    g.setColour (col::quiet);
    g.setFont (font (10.5f * s, true, 0.18f));
    g.drawText ("PRESET", juce::Rectangle<float> (kIn * s, 92.0f * s, 200.0f * s, 14.0f * s), juce::Justification::left);
    g.setColour (col::line);
    for (float y : { 326.0f, 448.0f, 574.0f, 628.0f })
        g.drawHorizontalLine ((int) (y * s), kIn * s, (kIn + kInW) * s);
}

void CandyEditor::paint (juce::Graphics& g)
{
    if (background.getWidth() != getWidth() || background.getHeight() != getHeight()) rebuildBackground();
    g.drawImageAt (background, 0, 0);
    const float s = scale;

    // MOVE panel text
    {
        const auto hue = col::family (candy::fxFamily (selectedFx));
        auto r = juce::Rectangle<float> (kIn * s, 456.0f * s, 300.0f * s, 26.0f * s);
        g.setColour (hue);
        g.setFont (font (20.0f * s, true, 0.1f));
        g.drawText (candy::fxName (selectedFx), r, juce::Justification::centredLeft);
        g.setColour (hue.withAlpha (0.75f));
        g.setFont (font (9.5f * s, true, 0.18f));
        g.drawText (col::familyName (candy::fxFamily (selectedFx)), r.withTrimmedLeft (juce::GlyphArrangement::getStringWidth (font (20.0f * s, true, 0.1f), candy::fxName (selectedFx)) + 12.0f * s),
                    juce::Justification::centredLeft);
        juce::String tip (moveTip (selectedFx));
        tip = tip.fromFirstOccurrenceOf (": ", false, false);
        tip = tip.substring (0, 1).toUpperCase() + tip.substring (1);
        g.setColour (col::quiet);
        g.setFont (font (12.0f * s));
        g.drawFittedText (tip, juce::Rectangle<float> (kIn * s, 484.0f * s, 300.0f * s, 38.0f * s).toNearestInt(), juce::Justification::topLeft, 2);
        g.setColour (col::text);
        g.setFont (font (11.0f * s, true, 0.12f));
        g.drawText ("MIDI  " + CandyProcessor::noteName (CandyProcessor::noteForMove (selectedFx)),
                    juce::Rectangle<float> (746.0f * s, 530.0f * s, 200.0f * s, 28.0f * s), juce::Justification::centredLeft);
        g.setColour (col::quiet);
        g.setFont (font (10.5f * s, true, 0.16f));
        auto ar = juce::Rectangle<float> (980.0f * s, 540.0f * s, 104.0f * s, 28.0f * s);
        g.drawText ("AMOUNT", ar.removeFromTop (13.0f * s), juce::Justification::centred);
        g.setColour (col::text);
        g.setFont (font (13.0f * s, true));
        g.drawText (juce::String (juce::roundToInt (moveAmount.getValue())) + " %", ar, juce::Justification::centred);
    }

    // listening meters (what SMART hears)
    {
        auto m = meterArea();
        const char* names[] = { "BUSY", "SPACE", "BRIGHT" };
        const bool on = smart.getToggleState();
        for (int i = 0; i < 3; ++i)
        {
            auto row = m.removeFromTop (19.0f * s);
            g.setColour (on ? col::quiet : col::faint);
            g.setFont (font (9.5f * s, true, 0.16f));
            g.drawText (names[i], row.removeFromLeft (52.0f * s), juce::Justification::centredLeft);
            auto bar = row.withSizeKeepingCentre (row.getWidth(), 6.0f * s);
            g.setColour (col::bg2);
            g.fillRoundedRectangle (bar, 3.0f * s);
            g.setColour (on ? col::family (i == 0 ? 0 : (i == 1 ? 1 : 3)) : col::faint);
            g.fillRoundedRectangle (bar.withWidth (juce::jmax (bar.getHeight(), bar.getWidth() * juce::jlimit (0.0f, 1.0f, feat[i]))), 3.0f * s);
        }
    }

    // footer
    auto foot = getLocalBounds().toFloat().removeFromBottom (38.0f * s).reduced (26.0f * s, 0);
    g.setColour (footerText.contains ("UNOPTIMISED") ? col::candy.meterHot : col::faint);
    g.setFont (font (10.0f * s, true, 0.12f));
    g.drawText (footerText, foot, juce::Justification::centredLeft);
    g.drawText (juce::String::fromUTF8 ("EPSILON SOUNDS  \xc2\xb7  v") + JucePlugin_VersionString, foot, juce::Justification::centredRight);
}

void CandyEditor::resized()
{
    scale = (float) getWidth() / (float) baseW;
    const float s = scale;
    lnf.scale = s;
    auto R = [s] (float x, float y, float w, float h) { return juce::Rectangle<float> (x * s, y * s, w * s, h * s).toNearestInt(); };

    wheel.scale = s;
    wheel.setBounds (R (14, 76, 616, 644));

    prevPreset.setBounds (R (kIn, 110, 40, 38));
    preset.setBounds (R (kIn + 48, 110, kInW - 96, 38));
    nextPreset.setBounds (R (kIn + kInW - 40, 110, 40, 38));

    for (auto* k : { &density, &sprinkles, &mix, &tail, &duck, &combo, &variation, &output, &bpm }) k->scale = s;
    density.setBounds (R (kIn + 10, 158, 190, 162));
    sprinkles.setBounds (R (kIn + 220, 158, 190, 162));
    mix.setBounds (R (kIn, 334, 105, 108));
    tail.setBounds (R (kIn + 105, 334, 105, 108));
    duck.setBounds (R (kIn + 210, 334, 105, 108));
    combo.setBounds (R (kIn + 315, 334, 105, 108));

    moveOn.setBounds (R (kIn, 530, 72, 30));
    moveAmount.setBounds (R (996, 456, 72, 84));

    every.setBounds (R (kIn, 586, 205, 34));
    length.setBounds (R (kIn + 215, 586, 205, 34));

    smart.setBounds (R (kIn, 640, 88, 32));
    lock.setBounds (R (kIn + 98, 640, 88, 32));
    variation.setBounds (R (874, 636, 70, 102));
    output.setBounds (R (944, 636, 70, 102));
    bpm.setBounds (R (1014, 636, 70, 102));
    background = {};
}
