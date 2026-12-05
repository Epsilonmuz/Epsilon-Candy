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
enum Fx : int { Stutter = 0, Reverse, TapeStop, Throw, Sweep, Crush, Freeze, Rise, NumFx };
enum Reason : int { ReasonNone = 0, ReasonBusy, ReasonSparse, ReasonTonal, ReasonManual, ReasonRandom };

inline const char* fxName (int f)
{
    static const char* names[] = { "STUTTER", "REVERSE", "TAPE STOP", "THROW", "SWEEP", "CRUSH", "FREEZE", "RISE" };
    return (f >= 0 && f < NumFx) ? names[f] : "";
}
inline const char* reasonName (int r)
{
    static const char* names[] = { "", "BUSY BAR", "SPACE COMING", "SUSTAINED", "BY HAND", "DICE" };
    return (r >= 0 && r <= ReasonRandom) ? names[r] : "";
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
    bool enabled[NumFx] = { true, true, true, true, true, true, true, true };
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
        freeze.prepare (sr);
        grains.prepare (sr);
        dryEnv.prepare (fs, 3.0f, 160.0f);
        onFast.prepare (fs, 0.5f, 12.0f);
        onSlow.prepare (fs, 8.0f, 90.0f);
        reset();
    }

    void reset()
    {
        histL.clear(); histR.clear(); dlyL.clear(); dlyR.clear();
        verb.clear(); freeze.reset(); grains.reset();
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
            analyse (inL, inR, ppq);

            // ---------------- scheduler
            const long long cycle = (long long) std::floor (ppq / cycleBeats);
            const double pos = ppq - (double) cycle * cycleBeats;
            if (pendingFire.exchange (false))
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
                        startEvent (pickFx (p, r, false), (int) std::max (256.0, (cycleBeats - pos) * spb), spb, lastReason);
                }
            }

            // ---------------- history
            const long long w = written;
            histL.write (w, inL); histR.write (w, inR);
            ++written;

            float outL = inL, outR = inR, sendL = 0.0f, sendR = 0.0f, throwIn = 0.0f;
            if (ev.type >= 0)
                renderMove (p, inL, inR, outL, outR, sendL, sendR, throwIn, spb, fs);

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
            verb.process (sendL * p.tail, sendR * p.tail, vl, vr);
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
    };

    struct BeatStat { long long beat = -1; float energy = 0.0f, hf = 0.0f; int onsets = 0, samples = 0; };

    // ---------------------------------------------------------------- listening
    void analyse (float l, float r, double ppq)
    {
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
        }
        auto& b = beatStat (ppq);
        b.energy += m * m; b.hf += hf * hf; b.samples++;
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
        ev.src = (lastOnset > written - (long long) spb && lastOnset < written - 64) ? lastOnset : written - base;
        for (auto& m : moveF) m.reset();
        if (f == Crush) crushCount = 1e9f;
        if (f == Freeze) freeze.capture (histL, histR, written, dsp::hashMix ((std::uint64_t) written, 7));
        if (f == Rise) grains.reset();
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
        const float g = p.mix * std::min (fin, fout);
        float wl = inL, wr = inR;
        auto replace = [&] (float send) { outL = inL + g * (wl - inL); outR = inR + g * (wr - inR); sendL = wl * send; sendR = wr * send; };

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
                const long long idx = ev.anchor - 1 - k;
                const float swell = prog * prog * (3.0f - 2.0f * prog) * fout;     // smoothstep into the one
                wl = histL.at (idx) * swell * 1.1f; wr = histR.at (idx) * swell * 1.1f;
                outL = inL + p.mix * wl; outR = inR + p.mix * wr;
                sendL = wl * 1.2f; sendR = wr * 1.2f;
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
                throwIn = 0.5f * (inL + inR) * std::min (fin, fout);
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
                const float swell = std::sqrt (prog) * fout * 1.3f;
                wl = a * swell; wr = b * swell;
                outL = inL * (1.0f - 0.35f * g * prog) + p.mix * wl;               // the pad takes the floor
                outR = inR * (1.0f - 0.35f * g * prog) + p.mix * wr;
                sendL = wl * 0.8f; sendR = wr * 0.8f;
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
            default: break;
        }

        if (++ev.n >= ev.N)
        {
            status.lastFx.store (ev.type);
            ev.type = -1;
        }
        (void) spb;
    }

    float lowCut (int c, float x) { lcState[c] += 0.012f * (x - lcState[c]); return lcState[c]; }

    struct Features { float busy = 0.0f, sparse = 0.0f, bright = 0.0f; };

    double sr = 44100.0;
    dsp::Ring histL, histR, dlyL, dlyR;
    dsp::FdnReverb verb;
    dsp::SpectralFreeze freeze;
    dsp::GrainShifter grains;
    dsp::Svf fbF[2], moveF[2];
    dsp::Envelope dryEnv, onFast, onSlow;
    dsp::Rng lockRng, freeRng, manualRng;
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
