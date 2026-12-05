# EPSILON CANDY

**Ear candy on every turnaround.** Put it on a beat, a vocal or a whole mix. Every 1, 2, 4 or 8 bars, right before the next downbeat, Candy listens to the bar and drops in a move from a wheel of **16**. It can chain two moves (**COMBO**) and scatter micro candy on the hits inside the bar (**SPRINKLES**). It's also **playable**: MIDI notes, or your computer keyboard in the lab, fire any move exactly where you want it. Then it gets out of the way for the drop.

**[Read the manual](docs/MANUAL.md)**

![Epsilon Candy](docs/images/plugin.png)

| | |
|---|---|
| **Try it in your browser** | **https://epsilonmuz.github.io/Epsilon-Candy/** (same C++ engine as the plugin, compiled to WebAssembly) |
| **Mac installer** | [Epsilon-Candy-macOS-Installer.pkg](https://github.com/Epsilonmuz/Epsilon-Candy/releases/latest/download/Epsilon-Candy-macOS-Installer.pkg): VST3 + AU + app, put in the right folders |
| **Windows** | [Epsilon-Candy-Windows.zip](https://github.com/Epsilonmuz/Epsilon-Candy/releases/latest/download/Epsilon-Candy-Windows.zip): double-click `Install Epsilon Candy.bat` |
| **Projucer project** | [Epsilon-Candy-Projucer.zip](https://github.com/Epsilonmuz/Epsilon-Candy/releases/latest/download/Epsilon-Candy-Projucer.zip): unzip, double-click `EpsilonCandy.jucer` (JUCE 9.0.5 inside) |

## The Candy Wheel: 16 moves in 4 families

Click a slice to select it: the MOVE panel shows its own **ON** switch, **AMOUNT** (its strength) and MIDI note. Double-click toggles it. The slice lights up while its move plays, and the next move in a combo gets a dashed outline.

| Family | Move | What you hear | Under the hood |
|---|---|---|---|
| **RHYTHM** | STUTTER | the last hit repeats and speeds up, 1/8 to 1/16 to 1/32 | grid-locked slices (snaps to a detected hit within 25 ms of the grid), 1.5 ms edge fades |
| | ROLL | a stutter that climbs a semitone every repeat | Hermite-resampled slices, pitch steps of 2^(1/12) |
| | GATE | the turnaround chopped into a 16-step trance gate | seeded 16-step pattern (downbeats always open), 1.5 ms smoothing |
| | PAN | the sound bounces L/R, faster and faster | equal-power auto-pan, 1/8 to 1/16 to 1/32 |
| **SPACE** | THROW | flies into a ping-pong echo that keeps ringing | modulated fractional delay, dotted 1/8 at host tempo, band-limited saturating loop |
| | REVERSE | the bar plays backwards with its own reverb, swelling into the one | true reverse reverb: a 100%-wet FDN of the input kept in its own history and read backwards |
| | FREEZE | the moment before becomes a shimmering pad | STFT spectral freeze: Hann-windowed FFT, phase-vocoder resynthesis with phase drift |
| | JET | jet-plane flanger whoosh | 0.2 to 7 ms swept delay with 0.72 feedback, stereo offset |
| **PITCH + SPEED** | TAPE STOP | turntable brake | 4-point Hermite resampling, wow, low-pass closing with the platter |
| | REWIND | DJ spin-back | backwards read, accelerating to 3x, thinned like a spun record |
| | RISE | glides up an octave into the drop | two-grain delay-line pitch shifter with Hermite reads |
| | DROP | pitch dives an octave, slow-motion | grain shifter at 0.5x with a closing low-pass |
| **TONE** | SWEEP | a high-pass climbs, then the mix slams back | zero-delay-feedback (TPT) state-variable filter, rising resonance, stereo offset |
| | CRUSH | falls apart, then snaps back | sample-rate reduction to about 1 kHz, bit depth to about 2.5 bits |
| | UNDERWATER | sinks under a resonant low-pass, surfaces on the one | TPT low-pass 18 kHz to 220 Hz with rising Q |
| | RADIO | squeezed into a small, driven speaker | band-pass 450 Hz to 3 kHz plus ADAA anti-aliased saturation (no oversampling, no latency) |

Behind every move: an **8-line FDN reverb** (Hadamard mixing, modulated lines, damping) for TAIL, and **DUCK**, which pulls the echoes and space down while your dry audio plays.

## SPRINKLES and COMBO: more candy

* **SPRINKLES** puts micro candy on hits *inside* the bar, not only at the turnaround. A snare flicks into the echo (ECHO), a hit blooms into the space (SPACE), a hat hops left or right (PAN), or a stab gets cut short (CHOP). The onset detector finds the hits.
* **COMBO** is the chance that a turnaround chains two moves: the first half gets one, the second half another (for example REVERSE + STUTTER).

## Play it

* **MIDI:** C3 to D#4 play the 16 slices in wheel order (C3 = STUTTER), and B2 = FIRE. Hold a note to let the move run its LENGTH; let go to cut it. Sample-accurate. In FL Studio, draw notes in the piano roll on a MIDI Out channel pointed at Candy.
* **Lab:** keys Q W E R T Y U I / A S D F G H J K play the slices. Space = FIRE.
* Playing works even when a slice is switched off, so a move can be kept for hand-placed moments only.

## Presets

Candy Shop · Trap Turnarounds · Drill Glitch · Dembow Fills · Vocal Sparkle · Lo-Fi Tape · Cinematic Drops · Sprinkles Only · Sugar Rush. They also show as host programs in your DAW.

**Your presets:** *Save preset...* in the preset menu saves to `Documents/Epsilon Sounds/Candy Presets`. They appear under *Your presets*, and *Delete* and *Show presets folder* are in the same menu.

## SMART and LOCK

**SMART** listens to each bar: hits per beat, the level contour (is there space coming?) and brightness. It then weights the families: busy bars get RHYTHM moves, space coming gets SPACE moves, sustained parts get PITCH moves. The wheel shows why it chose each move (BUSY BAR, SPACE COMING, SUSTAINED).

**LOCK** makes every decision, sprinkles included, depend only on **VARIATION** and the bar number, so playback and bounce give exactly the same candy. Don't like bar 8? Try another VARIATION number.

## Controls

| Control | |
|---|---|
| FIRE | fire a move by hand, now |
| PRESET | factory starting points (arrows step through them) |
| DENSITY | the chance a turnaround gets a move (100% = every time) |
| SPRINKLES | how much micro candy lands on the hits inside the bar |
| MIX / TAIL / DUCK | how hard moves hit / how much space they bloom into / how much the echoes and space duck under the dry audio |
| COMBO | the chance a turnaround chains two moves |
| MOVE panel | the selected slice: ON, AMOUNT (its own strength), MIDI note |
| EVERY / LENGTH | 1, 2, 4 or 8 bars / 1/4 beat to 2 beats (moves always end on the downbeat) |
| VARIATION / OUTPUT / FREE BPM | the LOCK pattern / output level / the tempo when the DAW is stopped or in the standalone app |

**Zero latency**, so you can record through it. With nothing playing, the dry signal passes bit-exact (below -1 dBFS).

## Browser lab

![Candy Lab](docs/images/lab.png)

Same wheel, presets and controls as the plugin. Play the demo beat, drums or pad, drop in your own loop, or use the mic. A/B with BYPASS, watch SMART's meters and the move log, and **RENDER 8 BARS** to a WAV file. The lab runs `Source/CandyEngine.h`, the plugin's own engine, compiled to WebAssembly (`web/build-wasm.sh`), inside an AudioWorklet.

## Building

* **Projucer:** open `EpsilonCandy.jucer`, then Xcode > Build/Run. Every configuration, Debug included, is `-O3` (CI checks), so Run stays real-time on an Intel Mac.
* **CMake:** put JUCE 9.0.5 in `JUCE/`, then `cmake -B build -DEPSILON_CANDY_BUILD_TESTS=ON && cmake --build build --config Release && ctest --test-dir build -C Release`.
* Plugin codes `Epsi` / `Ecdy` and the parameter IDs are permanent, so saved sessions keep loading.

## Tests (CI on every push)

* `Tests/EngineTests.cpp`: all 16 moves at 44.1, 48 and 96 kHz on drums and pads (fires, changes the audio, finite, under 0 dBFS, CPU budget). Also bit-exact null with no moves, LOCK determinism (with sprinkles and combos on), SMART choosing the rhythm family on drums and the pitch family on pads, sprinkles, combos, per-move AMOUNT (0% = bit-exact), note-on/note-off playing, mono, silence, loop re-arm and FREEZE level.
* `Tests/ProcessorTests.cpp`: fake host at 140 BPM, bus layouts, zero latency, permanent parameter IDs, every factory preset, MIDI notes playing their slices, user preset save/load/delete, state round trip, editor snapshot and redraw benchmark.
* pluginval strictness 5 (macOS and Windows). Engine CPU is measured on an Intel Mac and on Apple Silicon.
* Lab: headless Chrome plays the demo, checks moves fire, plays a move from the keyboard, uploads a WAV, then renders 8 bars twice and checks the renders are sample-identical.

## Layout

```
Source/CandyEngine.h        the engine (plain C++17, no JUCE): scheduler, SMART, LOCK, 16 moves, sprinkles, combos
Source/Presets.h            factory presets (shared with the lab)
Source/dsp/                 DspCore (Hermite, TPT SVF, FFT, RNG), FdnReverb, SpectralFreeze + GrainShifter
Source/Plugin*.{h,cpp}      JUCE processor and editor (Epsilon Brand Kit v3 header, signature knobs and keycaps)
Shared/epsilon_ui/          Epsilon Sounds signature controls, palette, brand art and the Epsilon Dial typeface
web/                        browser lab: index.html, lab.js, worklet.js, demo.js, candy.wasm
Tests/                      engine and processor tests
.github/                    build + installer + latest release, lab -> GitHub Pages
```

© Epsilon Sounds
