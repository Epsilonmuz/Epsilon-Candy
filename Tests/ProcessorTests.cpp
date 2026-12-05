// Epsilon Candy processor tests (JUCE, headless): a fake host playhead at 140 BPM, every bus
// layout, state round trip, parameter IDs that must never change, editor open + snapshot,
// and a UI redraw benchmark. Usage: EpsilonCandyProcessorTests [snapshot.png]
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cstdio>
#include <cstdlib>

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("  FAIL: " __VA_ARGS__); std::printf ("\n"); } } while (0)

struct FakeHost final : juce::AudioPlayHead
{
    double ppq = 0.0, bpm = 140.0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (playing);
        p.setTimeSignature (TimeSignature { 4, 4 });
        return p;
    }
};

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    // the UI palette must be real colours on every compiler (Apple clang once left them transparent)
    for (auto c : { candy::ui::col::bg0, candy::ui::col::bg1, candy::ui::col::bg2, candy::ui::col::line, candy::ui::col::text, candy::ui::col::quiet, candy::ui::col::faint, candy::ui::col::accent })
        CHECK (c.getAlpha() == 255 && (c.getARGB() & 0xffffffu) != 0u, "UI palette colour not initialised (%08x)", (unsigned) c.getARGB());
    std::printf ("Epsilon Candy processor tests\n");

    std::unique_ptr<juce::AudioProcessor> base (createPluginFilter());
    auto* proc = dynamic_cast<CandyProcessor*> (base.get());
    CHECK (proc != nullptr, "createPluginFilter did not return a CandyProcessor");
    if (proc == nullptr) return 1;

    // parameter IDs are permanent (saved sessions)
    for (auto* id : { "density", "every", "length", "mix", "tail", "output", "bpm", "duck", "smart", "lock", "variation",
                      "stutter", "reverse", "tapestop", "throw", "sweep", "crush", "freeze", "rise",
                      "sprinkles", "combo", "amt_stutter", "amt_radio", "roll", "gate", "pan", "jet", "rewind", "drop", "underwater", "radio" })
        CHECK (proc->apvts.getParameter (id) != nullptr, "missing parameter %s", id);

    // layouts
    juce::AudioProcessor::BusesLayout mono, stereo, bad;
    mono.inputBuses.add (juce::AudioChannelSet::mono()); mono.outputBuses.add (juce::AudioChannelSet::mono());
    stereo.inputBuses.add (juce::AudioChannelSet::stereo()); stereo.outputBuses.add (juce::AudioChannelSet::stereo());
    bad.inputBuses.add (juce::AudioChannelSet::mono()); bad.outputBuses.add (juce::AudioChannelSet::stereo());
    CHECK (proc->checkBusesLayoutSupported (mono), "mono not supported");
    CHECK (proc->checkBusesLayoutSupported (stereo), "stereo not supported");
    CHECK (! proc->checkBusesLayoutSupported (bad), "mono->stereo should be rejected");
    CHECK (proc->getLatencySamples() == 0, "latency must be 0");

    FakeHost host;
    proc->setPlayHead (&host);
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        proc->setPlayConfigDetails (2, 2, sr, 512);
        proc->prepareToPlay (sr, 512);
        proc->apvts.getParameter ("density")->setValueNotifyingHost (1.0f);
        proc->apvts.getParameter ("every")->setValueNotifyingHost (0.0f);
        juce::AudioBuffer<float> b (2, 512);
        juce::MidiBuffer m;
        double ph = 0.0; float peak = 0.0f; bool finite = true;
        host.ppq = 0.0;
        const int before = proc->engine.status.firedCount.load();
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const int blocks = (int) (sr * 12.0 / 512.0);
        for (int k = 0; k < blocks; ++k)
        {
            for (int i = 0; i < 512; ++i)
            {
                const float v = 0.4f * (float) std::sin (ph) * (0.6f + 0.4f * (float) std::sin (ph * 0.0021));
                ph += 2.0 * juce::MathConstants<double>::pi * 220.0 / sr;
                b.setSample (0, i, v); b.setSample (1, i, v);
            }
            proc->processBlock (b, m);
            host.ppq += 512.0 * host.bpm / (60.0 * sr);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 512; ++i)
                {
                    const float v = b.getSample (c, i);
                    finite = finite && std::isfinite (v);
                    peak = juce::jmax (peak, std::abs (v));
                }
        }
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        const int fired = proc->engine.status.firedCount.load() - before;
        std::printf ("%6.0f Hz: fired %d, peak %.3f, %.2f%% of real time\n", sr, fired, peak, 100.0 * ms / 12000.0);
        CHECK (finite, "non-finite output at %.0f", sr);
        CHECK (peak <= 1.0f, "peak %.3f over 0 dBFS", peak);
        CHECK (fired >= 5, "only %d moves in 12 s at %.0f", fired, sr);
        proc->releaseResources();
    }

    // factory presets: every one applies, Drill Glitch sets 1 bar / 1/2 beat and only its moves
    CHECK (proc->getNumPrograms() >= 8, "expected the factory presets, got %d", proc->getNumPrograms());
    for (int i = 0; i < proc->getNumPrograms(); ++i)
    {
        proc->setCurrentProgram (i);
        CHECK (proc->getCurrentProgram() == i && proc->getProgramName (i).isNotEmpty(), "preset %d did not apply", i);
    }
    proc->setCurrentProgram (2);
    CHECK (proc->getProgramName (2) == "Drill Glitch", "preset 2 is %s", proc->getProgramName (2).toRawUTF8());
    CHECK ((int) proc->apvts.getRawParameterValue ("every")->load() == 0, "Drill Glitch should be every bar");
    CHECK ((int) proc->apvts.getRawParameterValue ("length")->load() == 1, "Drill Glitch should be 1/2 beat");
    CHECK (proc->apvts.getRawParameterValue ("gate")->load() > 0.5f && proc->apvts.getRawParameterValue ("freeze")->load() < 0.5f,
           "Drill Glitch move set wrong");
    proc->setCurrentProgram (0);

    // amounts exist and presets reset them to 100 %
    for (int f = 0; f < candy::NumFx; ++f)
        CHECK (proc->apvts.getParameter (CandyProcessor::amountId (f)) != nullptr, "missing amount for %s", candy::fxName (f));
    proc->apvts.getParameter ("amt_jet")->setValueNotifyingHost (0.2f);
    proc->setCurrentProgram (1);
    CHECK (proc->apvts.getRawParameterValue ("amt_jet")->load() > 99.0f, "preset did not reset JET amount");
    proc->setCurrentProgram (0);

    // MIDI: C3 + slot plays that slice, note-off ends it, B2 fires
    CHECK (proc->acceptsMidi(), "plugin must accept MIDI");
    {
        proc->setPlayConfigDetails (2, 2, 48000.0, 512);
        proc->prepareToPlay (48000.0, 512);
        juce::AudioBuffer<float> b (2, 512);
        juce::MidiBuffer m;
        auto block = [&] (juce::MidiBuffer& mb)
        {
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) b.setSample (c, i, 0.3f * (float) std::sin (0.03 * i));
            proc->processBlock (b, mb);
            host.ppq += 512.0 * host.bpm / (60.0 * 48000.0);
        };
        proc->apvts.getParameter ("density")->setValueNotifyingHost (0.0f);
        block (m);
        for (int slot : { 0, 5, 10, 15 })
        {
            const int fx = candy::wheelOrder()[slot];
            juce::MidiBuffer on; on.addEvent (juce::MidiMessage::noteOn (1, CandyProcessor::kFirstMoveNote + slot, (juce::uint8) 100), 100);
            block (on);
            CHECK (proc->engine.status.activeFx.load() == fx, "note %d should play %s (got %d)", CandyProcessor::kFirstMoveNote + slot,
                   candy::fxName (fx), proc->engine.status.activeFx.load());
            juce::MidiBuffer off; off.addEvent (juce::MidiMessage::noteOff (1, CandyProcessor::kFirstMoveNote + slot), 10);
            block (off); block (m);
            CHECK (proc->engine.status.activeFx.load() == -1, "note-off did not end %s", candy::fxName (fx));
        }
        const int before = proc->engine.status.firedCount.load();
        juce::MidiBuffer fire; fire.addEvent (juce::MidiMessage::noteOn (1, CandyProcessor::kFireNote, (juce::uint8) 100), 0);
        block (fire);
        CHECK (proc->engine.status.firedCount.load() == before + 1, "B2 did not FIRE");
        std::printf ("MIDI: notes play their slices, note-off ends them, B2 fires\n");
        proc->releaseResources();
        proc->setCurrentProgram (0);
    }

    // user presets: save, list, load, delete (in a temp folder)
    {
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("candy-preset-test-" + juce::String (juce::Random().nextInt (1000000)));
       #if JUCE_WINDOWS
        _putenv_s ("EPSILON_CANDY_PRESET_DIR", dir.getFullPathName().toRawUTF8());
       #else
        setenv ("EPSILON_CANDY_PRESET_DIR", dir.getFullPathName().toRawUTF8(), 1);
       #endif
        proc->apvts.getParameter ("tail")->setValueNotifyingHost (proc->apvts.getParameter ("tail")->convertTo0to1 (77.0f));
        CHECK (proc->saveUserPreset ("My Test / Candy"), "saveUserPreset failed");
        const auto files = proc->userPresets();
        CHECK (files.size() == 1, "expected 1 user preset, found %d", files.size());
        proc->setCurrentProgram (0);
        CHECK (std::abs (proc->apvts.getRawParameterValue ("tail")->load() - 77.0f) > 1.0f, "factory preset should have changed tail");
        if (files.size() == 1)
        {
            CHECK (proc->loadUserPreset (files[0]), "loadUserPreset failed");
            CHECK (std::abs (proc->apvts.getRawParameterValue ("tail")->load() - 77.0f) < 0.6f, "user preset did not restore tail");
            CHECK (proc->userPresetActive && proc->currentPresetName.contains ("My Test"), "user preset name not shown");
            CHECK (proc->deleteUserPreset (files[0]) && proc->userPresets().isEmpty(), "deleteUserPreset failed");
        }
        dir.deleteRecursively();
        std::printf ("user presets: save, load, delete ok\n");
        proc->setCurrentProgram (0);
    }

    // state round trip
    proc->apvts.getParameter ("variation")->setValueNotifyingHost (0.5f);
    proc->apvts.getParameter ("freeze")->setValueNotifyingHost (0.0f);
    juce::MemoryBlock state;
    proc->getStateInformation (state);
    proc->apvts.getParameter ("variation")->setValueNotifyingHost (0.0f);
    proc->apvts.getParameter ("freeze")->setValueNotifyingHost (1.0f);
    proc->setStateInformation (state.getData(), (int) state.getSize());
    CHECK (std::abs (proc->apvts.getParameter ("variation")->getValue() - 0.5f) < 0.02f, "variation not restored");
    CHECK (proc->apvts.getParameter ("freeze")->getValue() < 0.5f, "freeze toggle not restored");

    // editor: open, run its timer while a move is firing, snapshot, benchmark redraw
    proc->setCurrentProgram (0);
    proc->prepareToPlay (48000.0, 512);
    proc->engine.fireNow();
    juce::AudioBuffer<float> b (2, 512);
    juce::MidiBuffer m;
    for (int k = 0; k < 30; ++k)
    {
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) b.setSample (c, i, 0.3f * (float) std::sin (0.05 * (k * 512 + i)));
        proc->processBlock (b, m);
        host.ppq += 512.0 * host.bpm / (60.0 * 48000.0);
    }
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc->createEditor());
        CHECK (ed != nullptr, "no editor");
        if (auto* t = dynamic_cast<juce::Timer*> (ed.get())) t->timerCallback();
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        if (argc > 1)
        {
            juce::File f (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
            f.deleteFile();
            juce::FileOutputStream os (f);
            juce::PNGImageFormat().writeImageToStream (img, os);
            std::printf ("snapshot: %s\n", f.getFullPathName().toRawUTF8());
        }
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < 30; ++i) ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        const double frame = (juce::Time::getMillisecondCounterHiRes() - t0) / 30.0;
        std::printf ("full editor redraw: %.2f ms\n", frame);
        CHECK (frame < 25.0, "editor redraw %.1f ms too slow", frame);
    }
    proc->setPlayHead (nullptr);
    proc->releaseResources();

    std::printf (failures == 0 ? "ALL PASSED\n" : "%d FAILURE(S)\n", failures);
    return failures == 0 ? 0 : 1;
}
