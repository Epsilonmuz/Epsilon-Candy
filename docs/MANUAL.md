# Epsilon Candy: manual (v1.0)

**Ear candy on every turnaround.** Candy sits on a mixer insert. Every few bars, just before the next downbeat, it drops a short move onto whatever plays through it (a stutter, a reverse, a tape stop, an echo throw, and so on). Then it gets out of the way for the drop. Zero latency, so you can record through it.

## Quick start (FL Studio)

1. Install with the Mac installer or the Windows `Install Epsilon Candy.bat`, then in FL: *Options > Manage plugins > Find installed plugins*.
2. Put **Epsilon Candy** on the mixer insert of a beat, a vocal or a whole mix bus.
3. Press play. With the **Candy Shop** preset, Candy fires a move on about two of every three 2-bar turnarounds.
4. Step through presets with **<** and **>**. Each one is a different style.
5. Too much? Lower **DENSITY**. Too little? Raise it, or set **EVERY** to *Every bar*.

## The screen

### The Candy Wheel (left)
Sixteen moves in four colour families:

* **RHYTHM (pink):** STUTTER, ROLL, GATE, PAN
* **SPACE (blue):** THROW, REVERSE, FREEZE, JET
* **PITCH + SPEED (purple):** TAPE STOP, REWIND, RISE, DROP
* **TONE (yellow):** SWEEP, CRUSH, UNDERWATER, RADIO

* **Click** a slice to select it. The MOVE panel on the right shows it.
* **Double-click** a slice to switch it on or off. Bright slices are on, dark ones are off.
* The ring inside is the **turnaround clock**. The white dot is the playhead. The pink arc is the turnaround window where moves happen.
* **FIRE** in the middle plays a random move (from the slices that are on) right now.
* While a move plays, its slice glows and a white bar shows its progress. In a combo, the second move gets a dashed outline.
* When a **sprinkle** lands, coloured sugar dots burst around the clock.

### Controls (right)

| Control | What it does | Tip |
|---|---|---|
| **PRESET** | factory presets and your own | *Save preset...* in the menu saves your sound |
| **DENSITY** | chance a turnaround gets a move | 100% = every turnaround |
| **SPRINKLES** | micro candy on the hits *inside* the bar: ECHO flicks, SPACE blooms, PAN hops, CHOPs | 20-40% sounds produced, 70%+ sounds glitchy |
| **MIX** | master strength of all moves | |
| **TAIL** | reverb space the moves bloom into | longer and bigger as you turn it up |
| **DUCK** | echoes and reverb duck under your dry audio | keeps the next bar clean |
| **COMBO** | chance a turnaround chains two moves (first half / second half) | |
| **MOVE panel** | the selected slice: ON switch, **AMOUNT** (its own strength), its MIDI note | turn AMOUNT down on moves that hit too hard for this sound |
| **EVERY** | 1, 2, 4 or 8 bars between turnarounds | |
| **LENGTH** | how long a move lasts: 1/4 beat to 2 beats; it always ends on the downbeat | longer for vocals and drops, shorter for drill |
| **SMART** | listens to the bar and picks moves that fit (see below) | |
| **LOCK** + **VARIATION** | same VARIATION = exactly the same candy every playback and bounce | change VARIATION until bar 8 sounds right |
| **OUTPUT** | output level | |
| **FREE BPM** | tempo when FL is stopped or in the standalone app | |

The meters under SMART show what it hears: **BUSY** (hits per beat), **SPACE** (the bar is getting quieter, so a gap is coming) and **BRIGHT** (high-frequency content).

## SMART

SMART weights the families by what it hears in the bar:

* busy bars get **RHYTHM** moves (stutters, rolls, gates),
* a gap coming gets **SPACE** moves (throws, reverses),
* sustained, tonal parts get **PITCH** moves (tape stops, risers, drops, freezes).

The wheel shows the reason under the move name: BUSY BAR, SPACE COMING or SUSTAINED. With SMART off, the moves that are on are picked at random (DICE).

## Play it

Candy is also an instrument for transitions. Moves you play last LENGTH, or until you let go.

* **MIDI:** route a MIDI keyboard or a piano-roll pattern to Candy. **C3 to D#4** play the 16 slices in wheel order, starting with C3 = STUTTER. **B2** = FIRE. In FL Studio: set the MIDI Out channel in Candy's wrapper settings and send notes from a MIDI Out channel or your keyboard. In the piano roll, draw a note on the turnaround and that move happens there, every time.
* **Browser lab:** keys **Q W E R T Y U I** and **A S D F G H J K** play the slices. **Space** = FIRE.
* Playing a move works even when its slice is switched off, so you can keep a move for hand-placed moments only.

## Presets

| Preset | For |
|---|---|
| Candy Shop | a bit of everything; SMART picks |
| Trap Turnarounds | stutters, rolls, tape stops, spin-backs every 2 bars |
| Drill Glitch | short and choppy every bar: gates, rolls, pans, crush |
| Dembow Fills | bouncy fills: stutters, pans, throws, radio cuts |
| Vocal Sparkle | long airy moves for vocals: reverses, throws, freezes, risers |
| Lo-Fi Tape | tape stops, spin-backs, pitch drops, crush, radio |
| Cinematic Drops | big transitions into the drop every 8 bars |
| Sprinkles Only | no turnaround moves, only micro candy on the hits |
| Sugar Rush | everything, every bar, chained: chaos on purpose |

Your presets are saved in **Documents / Epsilon Sounds / Candy Presets** (*Show presets folder* in the menu). Copy them to another computer and they show up there.

## Producer tips

* **On the master or a bus:** keep DENSITY low (30-50%), EVERY 4 or 8 bars, DUCK high. The moves then become real transitions instead of constant decoration.
* **Vocals:** start from *Vocal Sparkle*. REVERSE + THROW with TAIL around 50% is the classic reverse-reverb into the next line.
* **Drums only:** RHYTHM and TONE moves hit hardest. Turn REVERSE and FREEZE AMOUNT down a little.
* **Bounce = playback:** leave LOCK on. If you don't like one turnaround, try another VARIATION number instead of bouncing again and hoping.
* **Hand-placed drops:** switch DENSITY to 0 and play moves from the piano roll (C3 and up) exactly where you want them.

## Under the hood

Onset-detecting, grid-locked ratchet stutters · Hermite (4-point) resampling for tape stop, rewind and roll · true reverse reverb (a 100%-wet 8-line FDN of the input, kept in its own history and read backwards) · STFT spectral freeze with phase-vocoder resynthesis · two-grain pitch shifting for rise and drop · zero-delay-feedback (TPT) filters · ADAA anti-aliased saturation (no oversampling, no latency) · modulated, band-limited, saturating ping-pong delay · 8-line Hadamard FDN reverb with sidechain ducking · sample-accurate MIDI · zero latency, and a bit-exact dry path when nothing is playing.
