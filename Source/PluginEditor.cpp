#include "PluginEditor.h"

using namespace candy::ui;

// ============================================================================ KnobBox
KnobBox::KnobBox (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& title, const juce::String& tip)
    : name (title), att (s, id, slider)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setTooltip (tip);
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);
}

void KnobBox::resized()
{
    auto r = getLocalBounds();
    r.removeFromBottom ((int) (34 * scale));
    const int d = juce::jmin (r.getWidth(), r.getHeight());
    slider.setBounds (r.withSizeKeepingCentre (d, d));
}

void KnobBox::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().removeFromBottom ((int) (34 * scale)).toFloat();
    g.setColour (col::quiet);
    g.setFont (font (10.5f * scale, true, 0.14f));
    g.drawText (name.toUpperCase(), r.removeFromTop (15 * scale), juce::Justification::centred);
    g.setColour (col::text);
    g.setFont (font (13.0f * scale, true));
    g.drawText (slider.getTextFromValue (slider.getValue()), r, juce::Justification::centredTop);
}

// ============================================================================ CandyTile
void CandyTile::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto& lf = getLookAndFeel();
    lf.drawButtonBackground (g, *this, findColour (buttonColourId), over, down);
    const auto pal = epsilon_ui::palette (epsilon_ui::Tier::Epsilon);
    auto r = getLocalBounds().toFloat().reduced (1.5f);
    if (progress >= 0.0f)
    {
        // firing: champagne glow + a progress bar across the cap
        g.setColour (pal.live.withAlpha (0.14f));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (pal.live);
        g.drawRoundedRectangle (r, 6.0f, 1.6f);
        auto bar = r.reduced (8.0f, 0).removeFromTop (3.0f).translated (0, 5.0f);
        g.setColour (pal.live.withAlpha (0.25f));
        g.fillRoundedRectangle (bar, 1.5f);
        g.setColour (pal.live);
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, progress)), 1.5f);
    }
    lf.drawButtonText (g, *this, over, down);
}

// ============================================================================ TurnaroundRing
TurnaroundRing::TurnaroundRing()
{
    fire.setTooltip ("Fire a random candy move right now (from the moves that are switched on).");
    fire.getProperties().set ("toggle", false);
    addAndMakeVisible (fire);
}

void TurnaroundRing::resized()
{
    const auto c = getLocalBounds().getCentre();
    const int w = (int) (84 * scale), h = (int) (40 * scale);
    fire.setBounds (c.x - w / 2, c.y - h / 2 + (int) (14 * scale), w, h);
}

void TurnaroundRing::paint (juce::Graphics& g)
{
    const auto pal = epsilon_ui::palette (epsilon_ui::Tier::Epsilon);
    auto area = getLocalBounds().toFloat().reduced (10.0f * scale);
    const float d = juce::jmin (area.getWidth(), area.getHeight());
    auto sq = area.withSizeKeepingCentre (d, d);
    const auto c = sq.getCentre();
    const float R = d * 0.5f - 6.0f * scale, thick = 10.0f * scale;
    const float twoPi = juce::MathConstants<float>::twoPi;

    // dial face
    g.setColour (pal.surface);
    g.fillEllipse (sq.reduced (2.0f * scale));
    g.setColour (pal.line);
    g.drawEllipse (sq.reduced (2.0f * scale), 1.0f);

    // track
    juce::Path track;
    track.addCentredArc (c.x, c.y, R - thick, R - thick, 0, 0, twoPi, true);
    g.setColour (pal.raised);
    g.strokePath (track, juce::PathStrokeType (thick));

    // turnaround window
    juce::Path win;
    win.addCentredArc (c.x, c.y, R - thick, R - thick, 0, windowStart * twoPi, twoPi, true);
    g.setColour (candyHue.withAlpha (active >= 0 ? 0.95f : 0.55f));
    g.strokePath (win, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::butt));

    // bar + beat ticks
    const int beats = juce::jmax (1, bars * beatsPerBar);
    const bool showBeats = beats <= 32;
    for (int i = 0; i < beats; ++i)
    {
        const bool barTick = i % beatsPerBar == 0;
        if (! barTick && ! showBeats) continue;
        const float a = twoPi * (float) i / (float) beats;
        const float r0 = R - thick * (barTick ? 2.3f : 1.8f), r1 = R + (barTick ? 2.0f : -thick * 0.2f) * scale;
        g.setColour (barTick ? pal.ink.withAlpha (0.8f) : pal.inkMuted.withAlpha (0.45f));
        g.drawLine ({ epsilon_ui::controls::polar (c, r0, a), epsilon_ui::controls::polar (c, r1, a) }, barTick ? 1.6f * scale : 1.0f * scale);
    }

    // playhead: watch-hand + lume tip
    const float a = pos * twoPi;
    g.setColour (pal.inkMuted.withAlpha (0.5f));
    g.drawLine ({ epsilon_ui::controls::polar (c, R * 0.42f, a), epsilon_ui::controls::polar (c, R - thick * 1.6f, a) }, 1.4f * scale);
    const auto tip = epsilon_ui::controls::polar (c, R - thick, a);
    const float tr = 5.0f * scale;
    g.setColour (active >= 0 ? pal.live : pal.ink);
    g.fillEllipse (tip.x - tr, tip.y - tr, 2 * tr, 2 * tr);

    // centre readout
    auto txt = juce::Rectangle<float> (c.x - R * 0.6f, c.y - 44.0f * scale, R * 1.2f, 20.0f * scale);
    g.setFont (font (14.0f * scale, true, 0.16f));
    if (active >= 0)
    {
        g.setColour (pal.live);
        g.drawText (candy::fxName (active), txt, juce::Justification::centred);
        g.setColour (candyHue);
        g.setFont (font (9.5f * scale, true, 0.16f));
        g.drawText (candy::reasonName (reason), txt.translated (0, 17.0f * scale), juce::Justification::centred);
    }
    else
    {
        g.setColour (col::quiet);
        g.drawText (last >= 0 ? juce::String ("LAST: ") + candy::fxName (last) : juce::String ("WAITING"), txt, juce::Justification::centred);
    }
    g.setColour (col::faint);
    g.setFont (font (10.0f * scale, true, 0.14f));
    g.drawText (juce::String (bars) + " BAR CYCLE", txt.translated (0, 76.0f * scale), juce::Justification::centred);
}

// ============================================================================ Editor
CandyEditor::CandyEditor (CandyProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      density (p.apvts, "density", "Density", "How often a turnaround gets candy. 100% = every time."),
      mix (p.apvts, "mix", "Mix", "How hard each move hits. Lower it to blend the move with the dry audio."),
      tail (p.apvts, "tail", "Tail", "Space after each move (8-line FDN reverb). Longer and bigger as you turn it up."),
      duck (p.apvts, "duck", "Duck", "Echoes and space duck under your dry audio so the next bar stays clean."),
      output (p.apvts, "output", "Output", "Output level."),
      variation (p.apvts, "variation", "Variation", "With LOCK on, each number is a different fixed pattern of moves. Same number = same result every playback and bounce."),
      bpm (p.apvts, "bpm", "Free BPM", "Tempo used when the host is stopped or gives no tempo (standalone).")
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (ring);
    ring.fire.onClick = [this] { proc.engine.fireNow(); };

    const char* labels[] = { "STUTTER", "REVERSE", "TAPE STOP", "THROW", "SWEEP", "CRUSH", "FREEZE", "RISE" };
    const char* tipsText[] = {
        "Grabs the last hit and ratchets it: 1/8, 1/16, then 1/32 repeats.",
        "Plays the bar backwards, swelling into the downbeat.",
        "Turntable brake with wow, the tone closing as it slows.",
        "Throws the turnaround into a dotted-1/8 ping-pong echo that keeps ringing.",
        "A resonant high-pass climbs, then the full mix slams back on the one.",
        "Sample rate and bits fall apart, then snap back.",
        "Spectral freeze: the moment before becomes a shimmering pad that swells in.",
        "Granular riser: the audio glides up an octave into the drop." };
    for (int f = 0; f < candy::NumFx; ++f)
    {
        auto& t = tiles[f];
        t.setButtonText (labels[f]);
        t.setClickingTogglesState (true);
        t.setTooltip (tipsText[f]);
        addAndMakeVisible (t);
        tileAtt[f] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, CandyProcessor::fxIds[f], t);
    }

    smart.setTooltip ("SMART listens to the bar (hits, level, brightness) and picks moves that fit: busy bars get stutters and sweeps, space coming gets throws and reverses, sustained parts get freezes, risers and tape stops.");
    lock.setTooltip ("LOCK makes every decision depend only on VARIATION and the bar number, so playback and bounce give exactly the same candy.");
    for (auto* b : { &smart, &lock }) { b->setClickingTogglesState (true); addAndMakeVisible (b); }
    smartAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "smart", smart);
    lockAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "lock", lock);

    for (auto* k : { &density, &mix, &tail, &duck, &output, &variation, &bpm })
        addAndMakeVisible (k);

    every.addItemList ({ "1 bar", "2 bars", "4 bars", "8 bars" }, 1);
    length.addItemList ({ "1/4 beat", "1/2 beat", "1 beat", "2 beats" }, 1);
    every.setTooltip ("Which turnarounds can get candy: every bar, every 2 bars...");
    length.setTooltip ("How long each move lasts, ending right on the downbeat.");
    for (auto* cb : { &every, &length }) addAndMakeVisible (cb);
    everyAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "every", every);
    lengthAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "length", length);

    setResizable (true, true);
    setResizeLimits (baseW * 3 / 4, baseH * 3 / 4, baseW * 2, baseH * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseW / baseH);
    setSize (baseW, baseH);
    startTimerHz (30);
}

CandyEditor::~CandyEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

juce::Rectangle<float> CandyEditor::listenArea() const
{
    const float s = scale;
    auto left = getLocalBounds().toFloat().withTrimmedTop (72.0f * s).withTrimmedBottom (32.0f * s).reduced (20.0f * s, 0)
                    .removeFromLeft ((float) kLeftW * s);
    return left.removeFromBottom (110.0f * s).reduced (18.0f * s, 12.0f * s);
}

void CandyEditor::timerCallback()
{
    auto& st = proc.engine.status;
    const float pos = st.cyclePos.load(), win = st.windowStart.load(), prog = st.activeProgress.load();
    const int active = st.activeFx.load(), last = st.lastFx.load(), bpb = st.beatsPerBar.load(), reason = st.reason.load();
    const int barCount = 1 << juce::jlimit (0, 3, every.getSelectedItemIndex());

    if (std::abs (pos - ring.pos) > 0.0005f || win != ring.windowStart || active != ring.active || last != ring.last
        || bpb != ring.beatsPerBar || barCount != ring.bars || reason != ring.reason || (active >= 0 && prog != ring.progress))
    {
        ring.pos = pos; ring.windowStart = win; ring.active = active; ring.last = last; ring.progress = prog;
        ring.beatsPerBar = bpb; ring.bars = barCount; ring.reason = reason;
        ring.repaint();
    }

    for (int f = 0; f < candy::NumFx; ++f)
    {
        const float want = (f == active) ? prog : -1.0f;
        if (tiles[f].progress != want) { tiles[f].progress = want; tiles[f].repaint(); }
    }

    const float nf[3] = { st.busy.load(), st.sparse.load(), st.bright.load() };
    if (std::abs (nf[0] - feat[0]) + std::abs (nf[1] - feat[1]) + std::abs (nf[2] - feat[2]) > 0.002f)
    {
        std::copy (nf, nf + 3, feat);
        repaint (listenArea().toNearestInt().expanded (2));
    }

    const auto dot = juce::String::fromUTF8 ("  \xc2\xb7  ");
    const bool host = st.hostClock.load();
    juce::String text = juce::String (host ? "HOST TEMPO " : "FREE CLOCK ") + juce::String (st.bpm.load(), 1) + " BPM" + dot
                        + juce::String (bpb) + " BEATS / BAR" + dot + "LATENCY 0 SMP" + dot
                        + juce::String (st.firedCount.load()) + " MOVES";
   #if JUCE_DEBUG && ! defined (__OPTIMIZE__)
    text << dot << "SLOW UNOPTIMISED BUILD";
   #endif
    if (text != footerText) { footerText = text; repaint (getLocalBounds().removeFromBottom ((int) (30 * scale))); }
}

void CandyEditor::paint (juce::Graphics& g)
{
    const float s = scale;
    const auto pal = epsilon_ui::palette (epsilon_ui::Tier::Epsilon);
    g.fillAll (pal.bg);

    // ---- Header (Brand Kit v3): EPSILON wordmark with wave underline, product name, tagline
    auto header = getLocalBounds().toFloat().reduced (24.0f * s, 0).removeFromTop (64.0f * s);
    g.setColour (pal.ink);
    g.setFont (font (21.0f * s, true, 0.28f));
    auto word = header.removeFromLeft (136.0f * s);
    g.drawText ("EPSILON", word.withTrimmedBottom (14.0f * s), juce::Justification::bottomLeft);
    juce::Path wave;
    const float wy = word.getBottom() - 15.0f * s;
    wave.startNewSubPath (word.getX(), wy);
    for (int i = 1; i <= 48; ++i)
    {
        const float t = (float) i / 48.0f;
        wave.lineTo (word.getX() + t * 114.0f * s, wy + std::sin (t * juce::MathConstants<float>::twoPi * 2.0f) * 2.2f * s * (1.0f - t * 0.6f));
    }
    g.setColour (candyHue);
    g.strokePath (wave, juce::PathStrokeType (1.4f * s));
    g.setColour (pal.inkMuted);
    g.setFont (font (21.0f * s, false, 0.18f));
    g.drawText ("CANDY", header.removeFromLeft (120.0f * s).withTrimmedBottom (14.0f * s), juce::Justification::bottomLeft);
    g.setColour (epsilon_ui::faint (pal));
    g.setFont (font (10.0f * s, true, 0.18f));
    g.drawText ("EAR CANDY ON EVERY TURNAROUND", header.withTrimmedBottom (16.0f * s), juce::Justification::bottomRight);

    // ---- Panels
    auto body = getLocalBounds().toFloat().withTrimmedTop (72.0f * s).withTrimmedBottom (32.0f * s).reduced (20.0f * s, 0);
    auto left = body.removeFromLeft ((float) kLeftW * s);
    body.removeFromLeft (14.0f * s);
    for (auto r : { left, body })
    {
        g.setColour (pal.surface);
        g.fillRoundedRectangle (r, 10.0f * s);
        g.setColour (pal.line);
        g.drawRoundedRectangle (r.reduced (0.5f), 10.0f * s, 1.0f);
    }

    // ---- Listening meters (what SMART hears)
    {
        auto la = listenArea();
        g.setColour (pal.line);
        g.drawHorizontalLine ((int) la.getY() - (int) (6 * s), la.getX(), la.getRight());
        auto meters = la.withTrimmedTop (40.0f * s);
        const char* names[] = { "BUSY", "SPACE", "BRIGHT" };
        const float mw = (meters.getWidth() - 2 * 10.0f * s) / 3.0f;
        const bool on = smart.getToggleState();
        for (int i = 0; i < 3; ++i)
        {
            auto m = meters.withX (meters.getX() + (float) i * (mw + 10.0f * s)).withWidth (mw);
            g.setColour (on ? pal.inkMuted : epsilon_ui::faint (pal));
            g.setFont (font (9.5f * s, true, 0.16f));
            g.drawText (names[i], m.removeFromTop (14.0f * s), juce::Justification::centredLeft);
            auto bar = m.removeFromTop (6.0f * s);
            g.setColour (pal.raised);
            g.fillRoundedRectangle (bar, 3.0f * s);
            g.setColour (on ? candyHue : epsilon_ui::faint (pal));
            g.fillRoundedRectangle (bar.withWidth (juce::jmax (bar.getHeight(), bar.getWidth() * juce::jlimit (0.0f, 1.0f, feat[i]))), 3.0f * s);
        }
    }

    g.setColour (pal.inkMuted);
    g.setFont (font (10.5f * s, true, 0.16f));
    g.drawText ("MOVES", body.reduced (18.0f * s, 12.0f * s).removeFromTop (14.0f * s), juce::Justification::topLeft);
    auto lower = body.reduced (18.0f * s, 12.0f * s);
    lower.removeFromTop ((20.0f + (float) kGridH + 0.5f * (float) kTimingGap) * s);
    g.setColour (pal.line);
    g.drawHorizontalLine ((int) lower.getY(), lower.getX(), lower.getRight());
    auto strip = lower.withTrimmedTop (0.5f * (float) kTimingGap * s).removeFromTop (30.0f * s);
    const float half = (strip.getWidth() - 10.0f * s) * 0.5f;
    g.setColour (pal.inkMuted);
    g.drawText ("EVERY", strip.withWidth (60.0f * s), juce::Justification::centredLeft);
    g.drawText ("LENGTH", strip.withTrimmedLeft (half + 10.0f * s).withWidth (68.0f * s), juce::Justification::centredLeft);

    // ---- Footer
    auto foot = getLocalBounds().toFloat().removeFromBottom (28.0f * s).reduced (24.0f * s, 0);
    g.setColour (footerText.contains ("UNOPTIMISED") ? pal.meterHot : epsilon_ui::faint (pal));
    g.setFont (font (10.0f * s, true, 0.12f));
    g.drawText (footerText, foot, juce::Justification::centredLeft);
    g.setColour (epsilon_ui::faint (pal));
    g.drawText ("v" JucePlugin_VersionString, foot, juce::Justification::centredRight);
}

void CandyEditor::resized()
{
    scale = (float) getWidth() / (float) baseW;
    const float s = scale;
    lnf.scale = s;
    auto px = [s] (float v) { return juce::roundToInt (v * s); };

    auto body = getLocalBounds().withTrimmedTop (px (72)).withTrimmedBottom (px (32)).reduced (px (20), 0);
    auto left = body.removeFromLeft (px (kLeftW));
    body.removeFromLeft (px (14));

    auto la = listenArea().toNearestInt();
    auto keys = la.removeFromTop (px (30));
    const int kgap = px (10);
    smart.setBounds (keys.removeFromLeft ((keys.getWidth() - kgap) / 2));
    keys.removeFromLeft (kgap);
    lock.setBounds (keys);

    ring.scale = s;
    ring.setBounds (left.withTrimmedBottom (px (110)).reduced (px (6)));

    auto right = body.reduced (px (18), px (12));
    right.removeFromTop (px (14) + px (6));
    auto grid = right.removeFromTop (px (kGridH));
    const int gap = px (10);
    const int tw = (grid.getWidth() - 3 * gap) / 4, th = (grid.getHeight() - gap) / 2;
    for (int f = 0; f < candy::NumFx; ++f)
        tiles[f].setBounds (grid.getX() + (f % 4) * (tw + gap), grid.getY() + (f / 4) * (th + gap), tw, th);

    right.removeFromTop (px (kTimingGap));
    auto strip = right.removeFromTop (px (30));
    const int half = (strip.getWidth() - gap) / 2;
    auto a = strip.removeFromLeft (half); strip.removeFromLeft (gap);
    every.setBounds (a.withTrimmedLeft (px (62)));
    length.setBounds (strip.withTrimmedLeft (px (70)));

    // knobs: Density biggest (the one you reach for), then the rest
    right.removeFromTop (px (16));
    density.scale = s;
    density.setBounds (right.removeFromLeft (right.getWidth() * 20 / 100));
    const int kw = right.getWidth() / 6;
    for (auto* k : { &mix, &tail, &duck, &output, &variation, &bpm })
    {
        k->scale = s;
        k->setBounds (right.removeFromLeft (kw).withTrimmedTop (px (26)));
    }
}
