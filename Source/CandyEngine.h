#pragma once
// Epsilon Candy - ear candy engine v0.2. Header-only C++17, no JUCE, no allocation after prepare().
// The same file is compiled into the plugin, the unit tests and the WebAssembly browser lab.
//
// Every N bars, on the turnaround (the last beats before the next downbeat), the engine decides
// whether to fire a move and which one:
//   STUTTER   onset-aligned ratchet: grabs the last hit and repeats it 1/8 -> 1/16 -> 1/32
//   REVERSE   the stretch before played backwards, swelling into the downbeat, into the space
//   TAPE STOP Hermite-interpolated platter brake with wow and the tone closing as it slows
//   THROW     dotted-1/8 ping-pong: modulated fractional delay, band-limited, saturating loop
//   SWEEP     resonant ZDF high-pass rising with a stereo offset, the mix slams back on the one
//   CRUSH     sample-rate and bit-depth collapse, snapping back on the downbeat
//   FREEZE    STFT spectral freeze of the moment before: a shimmering pad that swells in
//   RISE      granular pitch riser: the audio glides up to an octave into the drop
// SMART listens to the bar (onset density, level contour, brightness) and weights the choice.
// LOCK makes every decision a function of (VARIATION, cycle number): playback and bounce match.
// Zero latency. With no move playing the dry path is bit-exact below -1 dBFS.

#include <atomic>
#include "dsp/DspCore.h"
#include "dsp/FdnReverb.h"
#include "dsp/SpectralFreeze.h"

namespace candy
{
enum Fx : int { Stutter = 0, Reverse, TapeStop, Throw, Sweep, Crush, Freeze, Rise,
                Roll, Gate, Pan, Jet, Rewind, Drop, Underwater, Radio, NumFx };
// The four families (colours on the wheel): rhythm, space, pitch/speed, tone.
enum Family : int { FamRhythm = 0, FamSpace, FamPitch, FamTone };
inline int fxFamily (int f)
{
    static const int fam[] = { FamRhythm, FamSpace, FamPitch, FamSpace, FamTone, FamTone, FamSpace, FamPitch,
                               FamRhythm, FamRhythm, FamRhythm, FamSpace, FamPitch, FamPitch, FamTone, FamTone };
    return (f >= 0 && f < NumFx) ? fam[f] : 0;
}
// Wheel order: each family's four moves together.
inline const int* wheelOrder()
{
    static const int order[] = { Stutter, Roll, Gate, Pan,  Throw, Reverse, Freeze, Jet,
                                 TapeStop, Rewind, Rise, Drop,  Sweep, Crush, Underwater, Radio };
    return order;
}
enum Sprinkle : int { SprEcho = 0, SprSpace, SprPan, SprChop, NumSprinkles };
enum Reason : int { ReasonNone = 0, ReasonBusy, ReasonSparse, ReasonTonal, ReasonManual, ReasonRandom, ReasonPlayed };

inline const char* fxName (int f)
{
    static const char* names[] = { "STUTTER", "REVERSE", "TAPE STOP", "THROW", "SWEEP", "CRUSH", "FREEZE", "RISE",
                                   "ROLL", "GATE", "PAN", "JET", "REWIND", "DROP", "UNDERWATER", "RADIO" };
    return (f >= 0 && f < NumFx) ? names[f] : "";
}
inline const char* sprinkleName (int k)
{
    static const char* names[] = { "ECHO", "SPACE", "PAN", "CHOP" };
    return (k >= 0 && k < NumSprinkles) ? names[k] : "";
}
inline const char* reasonName (int r)
{
    static const char* names[] = { "", "BUSY BAR", "SPACE COMING", "SUSTAINED", "BY HAND", "DICE", "PLAYED" };
    return (r >= 0 && r <= ReasonPlayed) ? names[r] : "";
}

struct Params
{
    float density = 0.6f;       // chance (0..1) a turnaround gets candy
    int everyBars = 2;          // 1, 2, 4, 8
    double lengthBeats = 1.0;   // 0.25 .. 2
    float mix = 1.0f;           // 0..1
    float tail = 0.3f;          // 0..1 reverb send
    float duck = 0.5f;          // 0..1 tails duck under the dry signal
    float outGain = 1.0f;       // linear
    double freeBpm = 140.0;     // clock when the host gives none
    bool smart = true;          // listen to the bar to choose the move
    bool lock = true;           // deterministic per cycle
    int variation = 1;          // 1..99 seed for LOCK
    float sprinkles = 0.25f;    // 0..1 chance of micro candy on hits inside the bar
    float amount[NumFx] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };   // per-move strength 0..1
    float combo = 0.25f;        // 0..1 chance a turnaround chains two moves
    bool enabled[NumFx] = { true, true, true, true, true, true, true, true, true, true, true, true, true, true, true, true };
};

struct Transport
{
    bool hasPosition = false;
    double ppq = 0.0;
    double bpm = 0.0;
    int beatsPerBar = 4;
};

struct Status
{
    std::atomic<float> cyclePos { 0.0f };
    std::atomic<float> windowStart { 0.75f };
    std::atomic<int> activeFx { -1 };
    std::atomic<float> activeProgress { 0.0f };
    std::atomic<int> lastFx { -1 };
    std::atomic<int> reason { 0 };
    std::atomic<float> bpm { 140.0f };
    std::atomic<bool> hostClock { false };
    std::atomic<int> beatsPerBar { 4 };
    std::atomic<int> firedCount { 0 };
    std::atomic<float> busy { 0.0f }, sparse { 0.0f }, bright { 0.0f };
    std::atomic<int> onsetCount { 0 };
    std::atomic<int> sprinkle { -1 };        // micro move playing now
    std::atomic<int> sprinkleCount { 0 };
    std::atomic<int> queuedFx { -1 };        // second move of a combo
};

class Engine
{
public:
    void prepare (double sampleRate, int /*maxBlock*/)
    {
        sr = sampleRate > 0 ? sampleRate : 44100.0;
        const float fs = (float) sr;
        histL.prepare ((int) (sr * 8.0)); histR.prepare ((int) (sr * 8.0));
        dlyL.prepare ((int) (sr * 3.0)); dlyR.prepare ((int) (sr * 3.0));
        verb.prepare (sr);
        ghost.prepare (sr); ghost.setDecay (2.6f);
        ghostL.prepare ((int) (sr * 8.0)); ghostR.prepare ((int) (sr * 8.0));
        freeze.prepare (sr);
        grains.prepare (sr);
        jetL.prepare ((int) (0.03 * sr)); jetR.prepare ((int) (0.03 * sr));
        dryEnv.prepare (fs, 3.0f, 160.0f);
        onFast.prepare (fs, 0.5f, 12.0f);
        onSlow.prepare (fs, 8.0f, 90.0f);
        reset();
    }

    void reset()
    {
        histL.clear(); histR.clear(); dlyL.clear(); dlyR.clear();
        verb.clear(); ghost.clear(); ghostL.clear(); ghostR.clear(); freeze.reset();
        pendingTrigger = -1; curPpq = 0.0; radioSat[0].reset(); radioSat[1].reset(); grains.reset(); jetL.clear(); jetR.clear(); jetW = 0;
        spr = {}; queued = -1; queuedN = 0; gateSm = 1.0f; beatOnsets = 0; onsetBeat = -1;
        for (auto& f : radioF) f.reset();
        written = 0;
        ev = {};
        dlyTime = dlyTarget = 0.75f * 60.0f * (float) sr / 140.0f;
        freePpq = 0.0; lastPpq = -1.0; lastCycle = -1;
        for (auto& f : fbF) f.reset();
        for (auto& f : moveF) f.reset();
        lcState[0] = lcState[1] = 0.0f;
        fbMod = 0.0f; dcInL = dcInR = dcOutL = dcOutR = 0.0f;
        crushHold[0] = crushHold[1] = 0.0f; crushCount = 0.0f;
        gainSm = -1.0f; lastPicked = -1;
        dryEnv.env = onFast.env = onSlow.env = 0.0f; hpState = 0.0f; hfLp = 0.0f;
        lastOnset = -1000000; refractory = 0;
        for (auto& b : beats) b = {};
        curBeat = -1;
    }

    void fireNow() { pendingFire.store (true); }

    // Play a move now (MIDI note / key down), from the audio thread, sample-accurate at the next sample.
    // It lasts LENGTH unless released earlier. Works whether or not the move is switched on.
    void trigger (int fx) { if (fx >= 0 && fx < NumFx) pendingTrigger = fx; }
    // Note off: the move, if it is still the one playing, ends with a short fade.
    void release (int fx)
    {
        if (pendingTrigger == fx) pendingTrigger = -1;
        if (ev.type == fx && ev.played)
        {
            ev.N = std::min (ev.N, ev.n + (int) (0.006 * sr));
            queued = -1;
        }
    }

    void process (float* L, float* R, int n, const Params& p, const Transport& t)
    {
        const bool hostClock = t.hasPosition && t.bpm > 1.0;
        const double bpm = std::clamp (t.bpm > 1.0 ? t.bpm : p.freeBpm, 30.0, 300.0);
        const int bpb = std::clamp (t.beatsPerBar, 1, 16);
        const double beatsPerSample = bpm / (60.0 * sr);
        const double spb = 60.0 * sr / bpm;              // samples per beat
        const float fs = (float) sr;

        double ppq = hostClock ? t.ppq : freePpq;
        if (hostClock && lastPpq >= 0.0 && ppq + 0.01 < lastPpq)     // looped / jumped back
            lastCycle = -1;

        const double cycleBeats = (double) std::max (1, p.everyBars) * bpb;
        const double len = std::clamp (p.lengthBeats, 0.125, cycleBeats);
        const double winStart = cycleBeats - len;

        if (gainSm < 0.0f) gainSm = p.outGain;
        const float gainStep = (p.outGain - gainSm) / (float) std::max (1, n);
        dlyTarget = std::clamp ((float) (spb * 0.75), 64.0f, (float) dlyL.size() - 8.0f);
        verb.setDecay (1.2f + 2.8f * p.tail);

        for (int i = 0; i < n; ++i)
        {
            const float inL = L[i], inR = R ? R[i] : L[i];

            // ---------------- listening: onsets + per-beat features
            const bool onset = analyse (inL, inR, ppq);

            // ---------------- scheduler
            const long long cycle = (long long) std::floor (ppq / cycleBeats);
            const double pos = ppq - (double) cycle * cycleBeats;
            curPpq = ppq;
            if (pendingTrigger >= 0)
            {
                const int fx = pendingTrigger;
                pendingTrigger = -1;
                queued = -1;
                startEvent (fx, (int) std::max (256.0, len * spb), spb, ReasonPlayed);
                ev.played = true;
            }
            else if (pendingFire.exchange (false))
            {
                manualRng.next();
                startEvent (pickFx (p, manualRng, true), (int) std::max (256.0, len * spb), spb, ReasonManual);
            }
            else if (pos >= winStart && cycle != lastCycle)
            {
                lastCycle = cycle;
                if (ev.type < 0)
                {
                    dsp::Rng& r = p.lock ? lockRng : freeRng;
                    if (p.lock) r.seed (dsp::hashMix ((std::uint64_t) p.variation, (std::uint64_t) (cycle + 1000000)));
                    const bool hasAudio = cycleEnergy (ppq, cycleBeats, winStart) > 1.0e-8f;
                    if (hasAudio && r.uni() < p.density)
                    {
                        const int N = (int) std::max (256.0, (cycleBeats - pos) * spb);
                        const int first = pickFx (p, r, false);
                        const int reason = lastReason;
                        // COMBO: chain a second move into the second half (each half at least ~1/4 beat)
                        if (r.uni() < p.combo && N >= (int) (0.45 * spb))
                        {
                            const int second = pickFx (p, r, false);
                            if (second >= 0 && second != first) { queued = second; queuedN = N - N / 2; }
                            startEvent (first, queued >= 0 ? N / 2 : N, spb, reason);
                        }
                        else
                            startEvent (first, N, spb, reason);
                    }
                }
            }

            // ---------------- history
            const long long w = written;
            histL.write (w, inL); histR.write (w, inR);
            // ghost reverb: a 100 % wet FDN of the input, kept in its own history so REVERSE can play
            // the reverb of the last stretch backwards (true reverse reverb, no CPU spike at the turnaround)
            {
                float gl, gr;
                ghost.process (inL, inR, gl, gr);
                ghostL.write (w, gl); ghostR.write (w, gr);
            }
            ++written;

            // ---------------- SPRINKLES: micro candy on hits inside the bar (never during a move)
            if (onset && ev.type < 0 && spr.type < 0 && p.sprinkles > 0.0f && pos < winStart - 0.25)
            {
                const long long beat = (long long) std::floor (ppq);
                if (beat != onsetBeat) { onsetBeat = beat; beatOnsets = 0; }
                ++beatOnsets;
                dsp::Rng& r = p.lock ? sprLockRng : freeRng;
                if (p.lock) r.seed (dsp::hashMix ((std::uint64_t) p.variation * 7919u, (std::uint64_t) ((beat + 1000000) * 16 + beatOnsets)));
                if (r.uni() < 0.55f * p.sprinkles)
                {
                    spr.type = (int) (r.uni() * (float) NumSprinkles) % NumSprinkles;
                    spr.n = 0;
                    spr.N = (int) (spb * (spr.type == SprEcho ? 0.25 : 0.5));
                    spr.side = (sprSide = -sprSide);
                    gateSm = 1.0f;
                    status.sprinkle.store (spr.type);
                    status.sprinkleCount.fetch_add (1);
                }
            }

            float outL = inL, outR = inR, sendL = 0.0f, sendR = 0.0f, throwIn = 0.0f, sprSend = 0.0f;
            if (ev.type >= 0)
                renderMove (p, inL, inR, outL, outR, sendL, sendR, throwIn, spb, fs);
            else if (spr.type >= 0)
                renderSprinkle (p, inL, inR, outL, outR, throwIn, sprSend, spb, fs);

            // ---------------- THROW: modulated ping-pong, band-limited saturating loop
            dlyTime += 0.0008f * (dlyTarget - dlyTime);                       // glides like tape
            fbMod += 0.31f / fs; if (fbMod >= 1.0f) fbMod -= 1.0f;
            const float modS = 0.0015f * fs * std::sin (dsp::kTwoPi * fbMod);
            const float dL = dlyL.hermiteAt ((double) w - dlyTime - modS);
            const float dR = dlyR.hermiteAt ((double) w - dlyTime + modS);
            fbF[0].tick (dR, 2600.0f, 0.6f, fs); fbF[1].tick (dL, 2600.0f, 0.6f, fs);       // ping-pong cross
            const float fl = fbF[0].lp - 0.5f * lowCut (0, fbF[0].lp), fr = fbF[1].lp - 0.5f * lowCut (1, fbF[1].lp);
            dlyL.write (w, dsp::softSat (throwIn + 0.6f * fl));
            dlyR.write (w, dsp::softSat (0.6f * fr));
            sendL += 0.3f * dL; sendR += 0.3f * dR;

            // ---------------- space (FDN), ducked under the dry signal
            float vl = 0.0f, vr = 0.0f;
            verb.process (sendL * p.tail + sprSend * 0.7f, sendR * p.tail + sprSend * 0.7f, vl, vr);
            const float env = dryEnv.tick (0.5f * (inL + inR));
            const float duckG = 1.0f / (1.0f + p.duck * 10.0f * env);
            float retL = (p.mix * dL + vl) * duckG, retR = (p.mix * dR + vr) * duckG;
            // DC blocker on the returns
            const float yL = retL - dcInL + 0.9995f * dcOutL, yR = retR - dcInR + 0.9995f * dcOutR;
            dcInL = retL; dcInR = retR; dcOutL = yL; dcOutR = yR;
            outL += yL; outR += yR;

            gainSm += gainStep;
            L[i] = dsp::safetyLimit (outL * gainSm);
            if (R) R[i] = dsp::safetyLimit (outR * gainSm);
            ppq += beatsPerSample;
        }

        gainSm = p.outGain;
        freePpq = ppq;
        lastPpq = ppq;

        const double posNow = ppq - std::floor (ppq / cycleBeats) * cycleBeats;
        status.cyclePos.store ((float) (posNow / cycleBeats));
        status.windowStart.store ((float) (winStart / cycleBeats));
        status.activeFx.store (ev.type);
        status.activeProgress.store (ev.type >= 0 ? (float) ev.n / (float) ev.N : 0.0f);
        status.queuedFx.store (queued);
        if (spr.type < 0) status.sprinkle.store (-1);
        status.bpm.store ((float) bpm);
        status.hostClock.store (hostClock);
        status.beatsPerBar.store (bpb);
    }

    Status status;

private:
    struct Event
    {
        int type = -1, n = 0, N = 1, slice = 1000;
        long long anchor = 0, src = 0;
        double readPos = 0.0;
        float speedPhase = 0.0f;
        unsigned pattern = 0xffff;
        bool played = false;
    };
    struct SprinkleState { int type = -1, n = 0, N = 1; float side = 1.0f; };

    struct BeatStat { long long beat = -1; float energy = 0.0f, hf = 0.0f; int onsets = 0, samples = 0; };

    // ---------------------------------------------------------------- listening
    bool analyse (float l, float r, double ppq)
    {
        bool hit = false;
        const float m = 0.5f * (l + r);
        // crude 1-pole split at ~3 kHz for brightness and onset detection
        hfLp += 0.35f * (m - hfLp);
        const float hf = m - hfLp;
        const float f = onFast.tick (hf), s = onSlow.tick (hf);
        if (refractory > 0) --refractory;
        else if (f > 2.0f * s + 0.002f && f > 0.01f)
        {
            lastOnset = written;
            refractory = (int) (0.06 * sr);
            status.onsetCount.fetch_add (1);
            beatStat (ppq).onsets++;
            hit = true;
        }
        auto& b = beatStat (ppq);
        b.energy += m * m; b.hf += hf * hf; b.samples++;
        return hit;
    }

    BeatStat& beatStat (double ppq)
    {
        const long long beat = (long long) std::floor (ppq);
        auto& b = beats[(size_t) (((beat % 64) + 64) % 64)];
        if (b.beat != beat) b = BeatStat { beat };
        return b;
    }

    float cycleEnergy (double ppq, double cycleBeats, double winStart)
    {
        const long long c0 = (long long) (std::floor (ppq / cycleBeats) * cycleBeats);
        const long long w0 = c0 + (long long) std::floor (winStart);
        float e = 0.0f, hf = 0.0f, recent = 0.0f; int on = 0, cnt = 0, samples = 0, rs = 0;
        for (long long b = std::max (c0, w0 - 8); b <= w0; ++b)
        {
            const auto& s = beats[(size_t) (((b % 64) + 64) % 64)];
            if (s.beat != b || s.samples == 0) continue;
            e += s.energy; hf += s.hf; on += s.onsets; samples += s.samples; ++cnt;
            if (b >= w0 - 1) { recent += s.energy; rs += s.samples; }
        }
        if (samples == 0) { feat = {}; return 0.0f; }
        const float meanE = e / (float) samples, recentE = rs > 0 ? recent / (float) rs : meanE;
        feat.busy = dsp::clampf ((float) on / (float) std::max (1, cnt) / 2.5f, 0.0f, 1.0f);
        feat.sparse = dsp::clampf (1.0f - recentE / (meanE + 1e-12f), 0.0f, 1.0f);
        feat.bright = dsp::clampf (4.0f * hf / (e + 1e-12f), 0.0f, 1.0f);
        status.busy.store (feat.busy); status.sparse.store (feat.sparse); status.bright.store (feat.bright);
        return meanE;
    }

    int pickFx (const Params& p, dsp::Rng& r, bool manual)
    {
        float wgt[NumFx] {};
        float total = 0.0f;
        const float busy = feat.busy, sparse = feat.sparse, tonal = 1.0f - feat.busy, bright = feat.bright;
        for (int f = 0; f < NumFx; ++f)
        {
            if (! p.enabled[f]) continue;
            float wv = 1.0f;
            if (p.smart && ! manual)
            {
                switch (f)
                {
                    case Stutter:  wv = 0.25f + 1.4f * busy; break;
                    case Crush:    wv = 0.15f + 0.9f * busy * (0.4f + bright); break;
                    case Sweep:    wv = 0.25f + 0.8f * busy + 0.3f * bright; break;
                    case Throw:    wv = 0.25f + 1.4f * sparse; break;
                    case Reverse:  wv = 0.25f + 0.8f * sparse + 0.5f * tonal; break;
                    case TapeStop: wv = 0.25f + 0.9f * tonal; break;
                    case Freeze:   wv = 0.15f + 0.9f * tonal * (0.5f + sparse); break;
                    case Rise:     wv = 0.2f + 0.8f * tonal; break;
                    case Roll:     wv = 0.2f + 1.1f * busy; break;
                    case Gate:     wv = 0.2f + 1.0f * busy * (0.5f + tonal); break;
                    case Pan:      wv = 0.3f + 0.6f * busy + 0.3f * sparse; break;
                    case Jet:      wv = 0.25f + 0.5f * bright + 0.4f * tonal; break;
                    case Rewind:   wv = 0.3f + 0.6f * busy; break;
                    case Drop:     wv = 0.2f + 0.8f * tonal; break;
                    case Underwater: wv = 0.25f + 0.6f * tonal + 0.3f * sparse; break;
                    case Radio:    wv = 0.2f + 0.6f * bright + 0.2f * busy; break;
                    default: break;
                }
            }
            if (f == lastPicked) wv *= 0.25f;                 // avoid the same move twice in a row
            wgt[f] = wv; total += wv;
        }
        if (total <= 0.0f) return -1;
        float x = r.uni() * total;
        int pick = -1;
        for (int f = 0; f < NumFx; ++f) { if (wgt[f] <= 0.0f) continue; pick = f; x -= wgt[f]; if (x < 0.0f) break; }
        lastPicked = pick;
        if (manual) lastReason = ReasonManual;
        else if (! p.smart) lastReason = ReasonRandom;
        else lastReason = (sparse > 0.45f && sparse >= busy) ? ReasonSparse : (busy > 0.5f ? ReasonBusy : ReasonTonal);
        return pick;
    }

    // ---------------------------------------------------------------- moves
    void startEvent (int f, int N, double spb, int reason)
    {
        if (f < 0) return;
        ev = {};
        ev.type = f;
        ev.N = std::clamp (N, 256, (int) (histL.size() / 3));
        ev.anchor = written;
        ev.readPos = (double) written - 2.0;
        // STUTTER source: the most recent onset in the last beat, so the repeat starts on a hit
        const long long base = std::max<long long> (64, (long long) (spb * (ev.N >= (int) (2.0 * spb) ? 0.5 : 0.25)));
        ev.slice = (int) base;
        // STUTTER / ROLL source, locked to the grid: the last 1/16 line before now. If a detected hit
        // sits within 25 ms of a grid line in the last beat, use the hit itself (catches early/late playing).
        {
            const double s16 = spb / 4.0;
            const double frac = curPpq * 4.0 - std::floor (curPpq * 4.0);
            const long long grid = written - (long long) std::llround (frac * s16);       // last 1/16 line
            const long long tol = (long long) (0.025 * sr);
            const bool onsetRecent = lastOnset > written - (long long) spb && lastOnset < written - 64;
            const double fo = (double) (written - lastOnset) / s16;
            const bool onGrid = onsetRecent && std::fabs ((fo - std::round (fo)) * s16 - (double) (written - grid)) < (double) tol;
            ev.src = onGrid ? lastOnset : grid - base;
            if (ev.src + 64 > written) ev.src = written - base;
        }
        for (auto& m : moveF) m.reset();
        if (f == Crush) crushCount = 1e9f;
        if (f == Freeze) freeze.capture (histL, histR, written, dsp::hashMix ((std::uint64_t) written, 7));
        if (f == Rise || f == Drop) grains.reset();
        if (f == Gate)
        {
            dsp::Rng pr; pr.seed (dsp::hashMix ((std::uint64_t) written, 99));
            unsigned pat = 0;
            for (int b = 0; b < 16; ++b) if (b % 4 == 0 || pr.uni() < 0.4f) pat |= 1u << b;    // downbeats always open, ~55 % closed
            ev.pattern = pat;
            gateSm = 1.0f;
        }
        if (f == Radio) { for (auto& r : radioF) r.reset(); radioSat[0].reset(); radioSat[1].reset(); }
        if (f == Jet) { jetL.clear(); jetR.clear(); }
        status.firedCount.fetch_add (1);
        status.reason.store (reason);
    }

    void renderMove (const Params& p, float inL, float inR, float& outL, float& outR,
                     float& sendL, float& sendR, float& throwIn, double spb, float fs)
    {
        const int k = ev.n, N = ev.N;
        const float prog = (float) k / (float) N;
        const float fin = std::min (1.0f, (float) k / (0.003f * fs));
        const float fout = std::min (1.0f, (float) (N - k) / (0.004f * fs));
        const float amt = dsp::clampf (p.amount[ev.type], 0.0f, 1.0f);
        const float g = p.mix * amt * std::min (fin, fout);
        float wl = inL, wr = inR;
        auto replace = [&] (float send) { outL = inL + g * (wl - inL); outR = inR + g * (wr - inR); sendL = wl * send * amt; sendR = wr * send * amt; };

        switch (ev.type)
        {
            case Stutter:
            {
                // ratchet: 1/8 (or 1/16) for half, then halve, then halve again
                int slice = ev.slice;
                if (prog >= 0.5f) slice /= 2;
                if (prog >= 0.8f) slice /= 2;
                slice = std::max (48, slice);
                const long long start = std::min (ev.src, ev.anchor - slice);
                const int phase = (int) ((k) % slice);
                const int edge = std::min (slice / 4, (int) (0.0015f * fs));
                float env = 1.0f;
                if (edge > 0) env = std::min ({ 1.0f, (float) phase / (float) edge, (float) (slice - phase) / (float) edge });
                wl = histL.at (start + phase) * env; wr = histR.at (start + phase) * env;
                replace (0.3f);
                break;
            }
            case Reverse:
            {
                // the stretch before, backwards, plus its own reverb backwards: the reverse-reverb whoosh
                const long long idx = ev.anchor - 1 - k;
                const float swell = prog * prog * (3.0f - 2.0f * prog) * fout;     // smoothstep into the one
                wl = (histL.at (idx) * 0.8f + ghostL.at (idx) * 1.6f) * swell;
                wr = (histR.at (idx) * 0.8f + ghostR.at (idx) * 1.6f) * swell;
                outL = inL + p.mix * amt * wl; outR = inR + p.mix * amt * wr;
                sendL = wl * 0.6f * amt; sendR = wr * 0.6f * amt;
                break;
            }
            case TapeStop:
            {
                ev.speedPhase += 0.9f / fs;
                const float wow = 1.0f + 0.006f * std::sin (dsp::kTwoPi * ev.speedPhase);
                const float speed = std::pow (1.0f - prog, 1.8f) * wow;
                ev.readPos += speed;
                const float fc = 250.0f + 17000.0f * speed * speed;
                moveF[0].tick (histL.hermiteAt (ev.readPos), fc, 0.7f, fs);
                moveF[1].tick (histR.hermiteAt (ev.readPos), fc, 0.7f, fs);
                const float lvl = 0.6f + 0.4f * speed;
                wl = moveF[0].lp * lvl; wr = moveF[1].lp * lvl;
                replace (0.2f);
                break;
            }
            case Throw:
                throwIn = 0.5f * (inL + inR) * std::min (fin, fout) * amt;
                break;
            case Sweep:
            {
                const float fc = 40.0f * std::pow (110.0f, prog * prog);      // 40 Hz -> 4.4 kHz, accelerating
                const float q = 0.9f + 2.6f * prog;
                moveF[0].tick (inL, fc, q, fs);
                moveF[1].tick (inR, fc * 1.12f, q, fs);
                wl = moveF[0].hp; wr = moveF[1].hp;
                replace (0.35f);
                break;
            }
            case Crush:
            {
                const float shape = std::pow (prog, 0.6f);
                const float factor = (1.0f + 40.0f * shape) * fs / 44100.0f;        // down to ~1 kHz at any rate
                const float steps = std::pow (2.0f, 11.0f - 8.5f * shape);          // 11 bits -> ~2.5 bits
                crushCount += 1.0f;
                if (crushCount >= factor) { crushCount = crushCount > 1.0e8f ? 0.0f : crushCount - factor; crushHold[0] = inL; crushHold[1] = inR; }
                wl = std::round (crushHold[0] * steps) / steps;
                wr = std::round (crushHold[1] * steps) / steps;
                replace (0.15f);
                break;
            }
            case Freeze:
            {
                float a, b;
                freeze.next (a, b, 0.18f);
                const float swell = std::sqrt (prog) * fout * 1.6f;
                wl = a * swell; wr = b * swell;
                outL = inL * (1.0f - 0.7f * g * prog) + p.mix * amt * wl;          // the pad takes the floor
                outR = inR * (1.0f - 0.7f * g * prog) + p.mix * amt * wr;
                sendL = wl * 0.8f * amt; sendR = wr * 0.8f * amt;
                break;
            }
            case Rise:
            {
                const float semis = 12.0f * prog * prog;
                grains.next (histL, histR, written, std::pow (2.0f, semis / 12.0f), wl, wr);
                moveF[0].tick (wl, 120.0f + 900.0f * prog, 0.7f, fs);              // thins out as it climbs
                moveF[1].tick (wr, 120.0f + 900.0f * prog, 0.7f, fs);
                wl = moveF[0].hp; wr = moveF[1].hp;
                replace (0.35f);
                break;
            }
            case Roll:
            {
                // pitch-stepping stutter: every 1/16 repeat climbs a semitone
                const int slice = std::max (64, (int) (spb / 4.0));
                const int rep = std::min (12, k / slice);
                const int phase = k % slice;
                const double ratio = std::pow (2.0, rep / 12.0);
                const long long start = (ev.src + 2LL * slice <= ev.anchor) ? ev.src : ev.anchor - 2LL * slice;
                const int edge = std::min (slice / 4, (int) (0.0015f * fs));
                const float env = edge > 0 ? std::min ({ 1.0f, (float) phase / (float) edge, (float) (slice - phase) / (float) edge }) : 1.0f;
                const double pos = (double) start + (double) phase * ratio;
                wl = histL.hermiteAt (pos) * env; wr = histR.hermiteAt (pos) * env;
                replace (0.3f);
                break;
            }
            case Gate:
            {
                const int step = std::max (32, (int) (spb / 4.0));
                const int idx = (k / step) & 15;
                const float target = ((ev.pattern >> idx) & 1u) ? 1.0f : 0.0f;
                gateSm += (1.0f - std::exp (-1.0f / (0.0015f * fs))) * (target - gateSm);
                wl = inL * gateSm; wr = inR * gateSm;
                replace (0.1f);
                break;
            }
            case Pan:
            {
                // auto-pan that speeds up: 1/8, 1/16, then 1/32 swings, equal-power
                const double period = spb * (prog < 0.5f ? 1.0 : (prog < 0.8f ? 0.5 : 0.25));
                ev.speedPhase += (float) (1.0 / period);
                const float pan = std::sin (dsp::kPi * ev.speedPhase);
                const float th = (pan + 1.0f) * 0.25f * dsp::kPi;
                wl = inL * 1.41421356f * std::cos (th); wr = inR * 1.41421356f * std::sin (th);
                replace (0.15f);
                break;
            }
            case Jet:
            {
                // through-zero-style jet flanger: 0.2 - 7 ms sweep with feedback
                const float lfo = 0.5f - 0.5f * std::cos (dsp::kTwoPi * prog);
                const double d = (0.0002 + 0.0068 * (1.0 - lfo)) * fs;
                const float yl = jetL.hermiteAt ((double) jetW - d), yr = jetR.hermiteAt ((double) jetW - d * 1.07);
                jetL.write (jetW, inL + 0.72f * yl); jetR.write (jetW, inR + 0.72f * yr);
                ++jetW;
                wl = 0.5f * (inL + yl); wr = 0.5f * (inR + yr);
                replace (0.2f);
                break;
            }
            case Rewind:
            {
                // DJ spin-back: reads backwards, accelerating, pitch climbing
                const double speed = 0.3 + 2.7 * std::pow ((double) prog, 1.3);
                ev.readPos = std::max (ev.readPos - speed, (double) (written - histL.size() + 8));
                moveF[0].tick (histL.hermiteAt (ev.readPos), 300.0f + 2000.0f * prog, 0.6f, fs);
                moveF[1].tick (histR.hermiteAt (ev.readPos), 300.0f + 2000.0f * prog, 0.6f, fs);
                wl = histL.hermiteAt (ev.readPos) - 0.4f * moveF[0].lp;          // a little thinner, like a spun record
                wr = histR.hermiteAt (ev.readPos) - 0.4f * moveF[1].lp;
                replace (0.25f);
                break;
            }
            case Drop:
            {
                // the opposite of RISE: pitch dives an octave and the top closes
                const float semis = -12.0f * std::pow (prog, 0.8f);
                grains.next (histL, histR, written, std::pow (2.0f, semis / 12.0f), wl, wr);
                const float fc = 18000.0f * std::pow (1500.0f / 18000.0f, prog);
                moveF[0].tick (wl, fc, 0.8f, fs); moveF[1].tick (wr, fc, 0.8f, fs);
                wl = moveF[0].lp * 1.1f; wr = moveF[1].lp * 1.1f;
                replace (0.3f);
                break;
            }
            case Underwater:
            {
                const float fc = 18000.0f * std::pow (220.0f / 18000.0f, std::pow (prog, 0.45f));
                const float q = 1.1f + 3.2f * prog;
                moveF[0].tick (inL, fc, q, fs); moveF[1].tick (inR, fc * 0.94f, q, fs);
                wl = moveF[0].lp; wr = moveF[1].lp;
                replace (0.35f);
                break;
            }
            case Radio:
            {
                const float narrow = std::min (1.0f, prog * 3.0f);
                moveF[0].tick (inL, 120.0f + 330.0f * narrow, 0.7f, fs);
                moveF[1].tick (inR, 120.0f + 330.0f * narrow, 0.7f, fs);
                const float lpf = 16000.0f - 13000.0f * narrow;
                radioF[0].tick (moveF[0].hp, lpf, 1.2f, fs); radioF[1].tick (moveF[1].hp, lpf, 1.2f, fs);
                const float drive = 1.0f + 5.0f * narrow;
                wl = radioSat[0].process (radioF[0].lp * drive) / std::sqrt (drive);   // anti-aliased (ADAA)
                wr = radioSat[1].process (radioF[1].lp * drive) / std::sqrt (drive);
                replace (0.2f);
                break;
            }
            default: break;
        }

        if (++ev.n >= ev.N)
        {
            status.lastFx.store (ev.type);
            ev.type = -1;
            if (queued >= 0)
            {
                const int q = queued, qn = queuedN;
                queued = -1;
                startEvent (q, qn, spb, status.reason.load());
                status.firedCount.fetch_sub (1);   // a combo counts as one turnaround
            }
        }
    }

    void renderSprinkle (const Params& p, float inL, float inR, float& outL, float& outR,
                         float& throwIn, float& sprSend, double spb, float fs)
    {
        const int k = spr.n, N = spr.N;
        const float fin = std::min (1.0f, (float) k / (0.002f * fs));
        const float fout = std::min (1.0f, (float) (N - k) / (0.004f * fs));
        const float env = std::min (fin, fout);
        const float g = p.mix * env;
        switch (spr.type)
        {
            case SprEcho:  throwIn = 0.5f * (inL + inR) * env * 0.8f; break;              // the hit flies into the echo
            case SprSpace: sprSend = 0.5f * (inL + inR) * env * 1.4f; break;              // the hit blooms into the space
            case SprPan:
            {
                const float th = (spr.side * 0.85f + 1.0f) * 0.25f * dsp::kPi;
                const float wl = inL * 1.41421356f * std::cos (th), wr = inR * 1.41421356f * std::sin (th);
                outL = inL + g * (wl - inL); outR = inR + g * (wr - inR);
                break;
            }
            case SprChop:
            {
                // staccato: the hit is cut after a 1/32
                const int open = (int) (spb / 8.0);
                const float target = k < open ? 1.0f : 0.0f;
                gateSm += (1.0f - std::exp (-1.0f / (0.0015f * fs))) * (target - gateSm);
                outL = inL + g * (inL * gateSm - inL); outR = inR + g * (inR * gateSm - inR);
                break;
            }
            default: break;
        }
        if (++spr.n >= spr.N) { spr.type = -1; gateSm = 1.0f; }
    }

    float lowCut (int c, float x) { lcState[c] += 0.012f * (x - lcState[c]); return lcState[c]; }

    struct Features { float busy = 0.0f, sparse = 0.0f, bright = 0.0f; };

    double sr = 44100.0;
    dsp::Ring histL, histR, dlyL, dlyR;
    dsp::FdnReverb verb;
    dsp::SpectralFreeze freeze;
    dsp::GrainShifter grains;
    dsp::Svf fbF[2], moveF[2], radioF[2];
    dsp::AdaaSat radioSat[2];
    dsp::FdnReverb ghost;
    dsp::Ring ghostL, ghostR;
    int pendingTrigger = -1;
    double curPpq = 0.0;
    dsp::Ring jetL, jetR;
    long long jetW = 0;
    SprinkleState spr;
    int queued = -1, queuedN = 0, beatOnsets = 0;
    long long onsetBeat = -1;
    float gateSm = 1.0f, sprSide = 1.0f;
    dsp::Envelope dryEnv, onFast, onSlow;
    dsp::Rng lockRng, freeRng, manualRng, sprLockRng;
    long long written = 0, lastOnset = -1000000;
    int refractory = 0;
    Event ev;
    BeatStat beats[64];
    long long curBeat = -1;
    Features feat;
    int lastReason = ReasonNone, lastPicked = -1;
    float dlyTime = 10000.0f, dlyTarget = 10000.0f, fbMod = 0.0f, lcState[2] {};
    float dcInL = 0, dcInR = 0, dcOutL = 0, dcOutR = 0;
    float crushHold[2] {}, crushCount = 0.0f, gainSm = -1.0f, hpState = 0.0f, hfLp = 0.0f;
    double freePpq = 0.0, lastPpq = -1.0;
    long long lastCycle = -1;
    std::atomic<bool> pendingFire { false };
};
} // namespace candy
