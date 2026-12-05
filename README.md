# EPSILON CANDY

**Ear candy on every turnaround.** Put it on a beat, a vocal or a whole mix. Every 1, 2, 4 or 8 bars, right before the next downbeat, Candy listens to the bar and drops in one move: a stutter, a reverse swell, a tape stop, a delay throw, a filter sweep, a crush, a spectral freeze or a pitch riser. Then it gets out of the way for the drop.

![Epsilon Candy](docs/images/plugin.png)

| | |
|---|---|
| **Try it in your browser** | **https://epsilonmuz.github.io/Epsilon-Candy/** (same C++ engine as the plugin, compiled to WebAssembly) |
| **Mac installer** | [Epsilon-Candy-macOS-Installer.pkg](https://github.com/Epsilonmuz/Epsilon-Candy/releases/latest/download/Epsilon-Candy-macOS-Installer.pkg): VST3 + AU + app, put in the right folders |
| **Windows** | [Epsilon-Candy-Windows.zip](https://github.com/Epsilonmuz/Epsilon-Candy/releases/latest/download/Epsilon-Candy-Windows.zip): double-click `Install Epsilon Candy.bat` |
| **Projucer project** | [Epsilon-Candy-Projucer.zip](https://github.com/Epsilonmuz/Epsilon-Candy/releases/latest/download/Epsilon-Candy-Projucer.zip): unzip, double-click `EpsilonCandy.jucer` (JUCE 9.0.5 inside) |

## The eight moves

| Move | What you hear | Under the hood |
|---|---|---|
| **STUTTER** | the last hit repeats and speeds up, 1/8 to 1/16 to 1/32 | onset detector finds the hit; ratchet slices with 1.5 ms edge fades |
| **REVERSE** | the bar plays backwards and swells into the one | reversed history with a smoothstep swell, sent into the space |
| **TAPE STOP** | a turntable brake | 4-point Hermite resampling, wow, a low-pass that closes as the platter slows |
| **THROW** | the turnaround flies into a ping-pong echo that keeps ringing | modulated fractional delay, dotted 1/8 at host tempo, band-limited saturating loop |
| **SWEEP** | a high-pass climbs, then the full mix slams back | zero-delay-feedback (TPT) state-variable filter, rising resonance, stereo offset |
| **CRUSH** | the sound falls apart, then snaps back | sample-rate reduction to about 1 kHz and bit depth to about 2.5 bits |
| **FREEZE** | the moment before becomes a shimmering pad | STFT spectral freeze: Hann-windowed FFT, phase-vocoder resynthesis with phase drift |
| **RISE** | the audio glides up an octave into the drop | two-grain delay-line pitch shifter with Hermite reads |

Behind every move: an **8-line FDN reverb** (Hadamard mixing, modulated lines, damping) for TAIL, and **DUCK**, which pulls the echoes and space down while your dry audio plays.

## SMART and LOCK

**SMART** listens to each bar: hits per beat, the level contour (is there space coming?) and brightness. It then weights the moves. Busy bars get stutters, sweeps and crushes. Space coming gets throws and reverses. Sustained parts get freezes, risers and tape stops. The ring shows why it chose each move (BUSY BAR, SPACE COMING, SUSTAINED).

**LOCK** makes each decision depend only on **VARIATION** and the bar number, so playback and bounce give exactly the same candy. Don't like bar 8? Try another VARIATION number.

## Controls

| Control | |
|---|---|
| FIRE | fire a move by hand, now |
| EVERY | which turnarounds can get candy: 1, 2, 4 or 8 bars |
| LENGTH | how long each move lasts (1/4 beat to 2 beats); it always ends on the downbeat |
| DENSITY | the chance a turnaround gets a move (100% = every time) |
| MIX | how hard each move hits |
| TAIL | how much space each move blooms into |
| DUCK | how much echoes and space duck under the dry audio |
| OUTPUT | output level |
| VARIATION | the LOCK pattern number (1 to 99) |
| FREE BPM | the tempo when the DAW is stopped or in the standalone app |

**Zero latency**, so you can record through it. With no move playing, the dry signal passes bit-exact (below -1 dBFS). Follows the host tempo and time signature.

## Browser lab

![Candy Lab](docs/images/lab.png)

Play the demo beat, drums or pad, drop in your own loop, or use the mic. A/B with BYPASS, watch SMART's meters and the move log, and **RENDER 8 BARS** to a WAV file. The lab runs `Source/CandyEngine.h`, the plugin's own engine, compiled to WebAssembly (`web/build-wasm.sh`), inside an AudioWorklet.

## Building

* **Projucer:** open `EpsilonCandy.jucer`, then Xcode > Build/Run. Every configuration, Debug included, is `-O3` (CI checks), so Run stays real-time on an Intel Mac.
* **CMake:** put JUCE 9.0.5 in `JUCE/`, then `cmake -B build -DEPSILON_CANDY_BUILD_TESTS=ON && cmake --build build --config Release && ctest --test-dir build -C Release`.
* Plugin codes `Epsi` / `Ecdy` and the parameter IDs are permanent, so saved sessions keep loading.

## Tests (CI on every push)

* `Tests/EngineTests.cpp`: every move at 44.1, 48 and 96 kHz on drums and pads (fires, changes the audio, finite, under 0 dBFS, CPU budget). Also bit-exact null with no moves, LOCK determinism, SMART choosing rhythmic moves on drums and tonal moves on pads, mono, silence, loop re-arm and FREEZE level.
* `Tests/ProcessorTests.cpp`: fake host at 140 BPM, bus layouts, zero latency, permanent parameter IDs, state round trip, editor snapshot and redraw benchmark.
* pluginval strictness 5 (macOS and Windows). Engine CPU is measured on an Intel Mac and on Apple Silicon.
* Lab: headless Chrome plays the demo, checks moves fire, then renders 8 bars twice and checks the renders are sample-identical.

## Layout

```
Source/CandyEngine.h        the engine (plain C++17, no JUCE): scheduler, SMART, LOCK, the eight moves
Source/dsp/                 DspCore (Hermite, TPT SVF, FFT, RNG), FdnReverb, SpectralFreeze + GrainShifter
Source/Plugin*.{h,cpp}      JUCE processor and editor (Epsilon Brand Kit v3 header, signature knobs and keycaps)
Shared/epsilon_ui/          Epsilon Sounds signature controls, palette, brand art and the Epsilon Dial typeface
web/                        browser lab: index.html, lab.js, worklet.js, demo.js, candy.wasm
Tests/                      engine and processor tests
.github/                    build + installer + latest release, lab -> GitHub Pages
```

© Epsilon Sounds
