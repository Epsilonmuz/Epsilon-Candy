// Epsilon Candy engine tests: no JUCE, deterministic, run by CI (ctest) and locally.
#include "CandyEngine.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("  FAIL: " __VA_ARGS__); std::printf ("\n"); } } while (0)

namespace
{
// Test material: a drum-ish loop (kick + hats) or a sustained chord pad.
struct Source
{
    double sr; bool drums; double t = 0.0; std::uint64_t s = 12345;
    float noise() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (float) ((s >> 11) & 0xffff) / 32768.0f - 1.0f; }
    void fill (float* L, float* R, int n, double bpm)
    {
        const double spb = 60.0 * sr / bpm;
        for (int i = 0; i < n; ++i, t += 1.0)
        {
            float v;
            if (drums)
            {
                const double b = std::fmod (t / spb, 1.0), h = std::fmod (t / (spb / 4.0), 1.0);
                const double tb = b * spb / sr, th = h * spb / 4.0 / sr;
                v = 0.6f * (float) (std::sin (6.2831853 * 55.0 * tb * (1.0 + 2.0 * std::exp (-tb * 40.0))) * std::exp (-tb * 9.0))
                  + 0.15f * noise() * (float) std::exp (-th * 60.0);
            }
            else
            {
                const double x = t / sr;
                v = 0.15f * (float) (std::sin (6.2831853 * 220.0 * x) + std::sin (6.2831853 * 277.18 * x) + std::sin (6.2831853 * 329.63 * x));
            }
            L[i] = v; if (R) R[i] = v * 0.97f;
        }
    }
};

struct RunResult { int fired = 0; float peak = 0.0f; bool finite = true; double diffRms = 0.0; int counts[candy::NumFx] {}; double cpu = 0.0; };

RunResult run (double sr, candy::Params p, bool drums, double seconds, std::vector<float>* capture = nullptr, bool mono = false)
{
    candy::Engine e; e.prepare (sr, 512);
    Source src { sr, drums };
    candy::Transport t; t.hasPosition = true; t.bpm = 140.0; t.ppq = 0.0;
    std::vector<float> L (512), R (512), dryL (512);
    RunResult r;
    double diff = 0.0; long long n = 0;
    int lastFx = -1;
    const auto t0 = std::chrono::steady_clock::now();
    for (long long done = 0; done < (long long) (seconds * sr); done += 512)
    {
        src.fill (L.data(), mono ? nullptr : R.data(), 512, t.bpm);
        dryL = L;
        e.process (L.data(), mono ? nullptr : R.data(), 512, p, t);
        t.ppq += 512.0 * t.bpm / (60.0 * sr);
        const int a = e.status.activeFx.load();
        if (a >= 0 && a != lastFx) r.counts[a]++;
        lastFx = a;
        for (int i = 0; i < 512; ++i)
        {
            if (! std::isfinite (L[i]) || (! mono && ! std::isfinite (R[i]))) r.finite = false;
            r.peak = std::max (r.peak, std::fabs (L[i]));
            if (! mono) r.peak = std::max (r.peak, std::fabs (R[i]));
            diff += (double) (L[i] - dryL[i]) * (L[i] - dryL[i]); ++n;
            if (capture) capture->push_back (L[i]);
        }
    }
    r.cpu = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / seconds;
    r.fired = e.status.firedCount.load();
    r.diffRms = std::sqrt (diff / (double) std::max (1LL, n));
    return r;
}

candy::Params only (int fx)
{
    candy::Params p; p.density = 1.0f; p.everyBars = 1; p.smart = false; p.sprinkles = 0.0f; p.combo = 0.0f;
    for (int f = 0; f < candy::NumFx; ++f) p.enabled[f] = f == fx;
    return p;
}
} // namespace

int main()
{
    std::printf ("Epsilon Candy engine tests\n");

    // 1. null: no moves -> dry path bit-exact (zero latency, no colouring)
    {
        candy::Params p; p.density = 0.0f; p.sprinkles = 0.0f;
        for (int f = 0; f < candy::NumFx; ++f) p.enabled[f] = true;
        const auto r = run (48000.0, p, true, 6.0);
        std::printf ("null test: fired %d, diff rms %.3g\n", r.fired, r.diffRms);
        CHECK (r.fired == 0, "density 0 fired %d moves", r.fired);
        CHECK (r.diffRms == 0.0, "dry path not bit-exact (rms diff %g)", r.diffRms);
    }

    // 2. every move at every common rate: fires, changes the audio, stays finite and under 0 dBFS
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (int fx = 0; fx < candy::NumFx; ++fx)
            for (bool drums : { true, false })
            {
                const auto r = run (sr, only (fx), drums, 8.0);
                std::printf ("%6.0f Hz %-9s %-6s fired %2d peak %.3f diff %.4f cpu %.2f%%\n", sr, candy::fxName (fx), drums ? "drums" : "pad",
                             r.fired, r.peak, r.diffRms, 100.0 * r.cpu);
                CHECK (r.finite, "%s produced NaN/Inf at %.0f", candy::fxName (fx), sr);
                CHECK (r.peak <= 1.0f, "%s peak %.3f > 1", candy::fxName (fx), r.peak);
                CHECK (r.fired >= 3, "%s fired only %d times", candy::fxName (fx), r.fired);
                CHECK (r.diffRms > 0.002, "%s did not audibly change the audio (%g)", candy::fxName (fx), r.diffRms);
                CHECK (r.cpu < 0.05, "%s too slow: %.2f%% of real time", candy::fxName (fx), 100.0 * r.cpu);
            }

    // 3. LOCK: same variation -> identical render; different variation -> different moves
    {
        candy::Params p; p.density = 0.7f; p.everyBars = 1; p.lock = true; p.variation = 7; p.sprinkles = 0.6f; p.combo = 0.6f;
        std::vector<float> a, b, c;
        run (48000.0, p, true, 12.0, &a);
        run (48000.0, p, true, 12.0, &b);
        p.variation = 8;
        run (48000.0, p, true, 12.0, &c);
        CHECK (a == b, "LOCK renders differ");
        CHECK (a != c, "VARIATION change made no difference");
        std::printf ("lock: identical renders %s, variation changes render %s\n", a == b ? "yes" : "NO", a != c ? "yes" : "NO");
    }

    // 4. SMART: busy drums lean to rhythmic moves, a sustained pad leans to tonal moves
    {
        candy::Params p; p.density = 1.0f; p.everyBars = 1; p.smart = true; p.lock = true; p.combo = 0.0f; p.sprinkles = 0.0f;
        int rhythmic = 0, tonal = 0, rhythmicPad = 0, tonalPad = 0;
        for (int v = 1; v <= 6; ++v)
        {
            p.variation = v;
            const auto d = run (48000.0, p, true, 14.0);
            const auto s = run (48000.0, p, false, 14.0);
            for (int f = 0; f < candy::NumFx; ++f)
            {
                if (candy::fxFamily (f) == candy::FamRhythm) { rhythmic += d.counts[f]; rhythmicPad += s.counts[f]; }
                if (candy::fxFamily (f) == candy::FamPitch) { tonal += d.counts[f]; tonalPad += s.counts[f]; }
            }
        }
        std::printf ("smart: drums rhythmic %d / tonal %d, pad rhythmic %d / tonal %d\n", rhythmic, tonal, rhythmicPad, tonalPad);
        CHECK (rhythmic > tonal, "SMART did not favour rhythmic moves on drums");
        CHECK (tonalPad > rhythmicPad, "SMART did not favour tonal moves on a pad");
    }

    // 5. mono, silence (no candy on silence), transport loop re-arms
    {
        const auto r = run (44100.0, only (candy::Stutter), true, 5.0, nullptr, true);
        CHECK (r.finite && r.fired >= 2, "mono run failed (fired %d)", r.fired);

        candy::Engine e; e.prepare (48000.0, 256);
        candy::Params p; p.density = 1.0f; p.everyBars = 1; p.combo = 0.0f;
        candy::Transport t; t.hasPosition = true; t.bpm = 120.0;
        std::vector<float> L (256, 0.0f), R (256, 0.0f);
        for (int b = 0; b < 48000 * 4 / 256; ++b) { e.process (L.data(), R.data(), 256, p, t); t.ppq += 256.0 * 120.0 / (60.0 * 48000.0); }
        CHECK (e.status.firedCount.load() == 0, "fired on silence");

        // loop: 1 bar loop played twice must fire twice
        candy::Engine e2; e2.prepare (48000.0, 256);
        Source src { 48000.0, true };
        int fired = 0;
        for (int loop = 0; loop < 2; ++loop)
        {
            t.ppq = 0.0;
            for (int b = 0; b < 48000 * 2 / 256; ++b) { src.fill (L.data(), R.data(), 256, 120.0); e2.process (L.data(), R.data(), 256, p, t); t.ppq += 256.0 * 120.0 / (60.0 * 48000.0); }
            fired = e2.status.firedCount.load();
        }
        CHECK (fired == 2, "loop re-arm: expected 2 moves, got %d", fired);
    }

    // 5b. SPRINKLES fire on hits inside the bar, COMBO chains two moves
    {
        candy::Engine e; e.prepare (48000.0, 512);
        candy::Params p; p.density = 1.0f; p.everyBars = 1; p.sprinkles = 1.0f; p.combo = 1.0f;
        candy::Transport t; t.hasPosition = true; t.bpm = 120.0;
        Source src { 48000.0, true };
        std::vector<float> L (512), R (512);
        int queuedSeen = 0, distinct = 0, lastFx = -1;
        for (int b = 0; b < 48000 * 16 / 512; ++b)
        {
            src.fill (L.data(), R.data(), 512, 120.0);
            e.process (L.data(), R.data(), 512, p, t); t.ppq += 512.0 * 120.0 / (60.0 * 48000.0);
            if (e.status.queuedFx.load() >= 0) ++queuedSeen;
            const int a = e.status.activeFx.load();
            if (a >= 0 && a != lastFx) ++distinct;
            lastFx = a;
        }
        const int spr = e.status.sprinkleCount.load(), fired = e.status.firedCount.load();
        std::printf ("sprinkles: %d micro moves, combo: %d turnarounds, %d move starts\n", spr, fired, distinct);
        CHECK (spr >= 6, "sprinkles fired only %d times in 16 s of drums", spr);
        CHECK (queuedSeen > 0 && distinct > fired, "combo never chained a second move");
    }

    // 5c. AMOUNT: a move at amount 0 leaves the audio bit-exact; trigger / release play a chosen move
    {
        for (int fx : { candy::Stutter, candy::Reverse, candy::Throw, candy::Freeze, candy::Radio })
        {
            candy::Params p = only (fx);
            p.amount[fx] = 0.0f;
            const auto r = run (48000.0, p, false, 5.0);
            CHECK (r.fired >= 2 && r.diffRms == 0.0, "%s at amount 0 changed the audio (%g)", candy::fxName (fx), r.diffRms);
        }
        candy::Params half = only (candy::Underwater), full = only (candy::Underwater);
        half.amount[candy::Underwater] = 0.5f;
        const double dh = run (48000.0, half, false, 6.0).diffRms, df = run (48000.0, full, false, 6.0).diffRms;
        std::printf ("amount: UNDERWATER 50%% diff %.4f vs 100%% %.4f\n", dh, df);
        CHECK (dh > 0.3 * df && dh < 0.7 * df, "amount 50%% should land about half way (%g vs %g)", dh, df);

        candy::Engine e; e.prepare (48000.0, 256);
        candy::Params p; p.density = 0.0f; p.sprinkles = 0.0f; p.lengthBeats = 2.0;
        for (auto& en : p.enabled) en = false;                       // playing works even with every slice off
        candy::Transport t; t.hasPosition = true; t.bpm = 120.0;
        Source src { 48000.0, false };
        std::vector<float> L (256), R (256);
        auto block = [&] { src.fill (L.data(), R.data(), 256, 120.0); e.process (L.data(), R.data(), 256, p, t); t.ppq += 256.0 / 48000.0 * 2.0; };
        block();
        e.trigger (candy::Rise);
        block();
        CHECK (e.status.activeFx.load() == candy::Rise && e.status.reason.load() == candy::ReasonPlayed, "trigger did not start RISE");
        for (int i = 0; i < 20; ++i) block();                         // ~107 ms of a 1 s move
        e.release (candy::Rise);
        block(); block();
        CHECK (e.status.activeFx.load() == -1, "release did not end the move (active %d)", e.status.activeFx.load());
        std::printf ("trigger/release: RISE started by note-on, ended by note-off\n");
    }

    // 6. FREEZE pad level: within 0.25x..3x of the source level
    {
        candy::Engine e; e.prepare (48000.0, 512);
        candy::Params p = only (candy::Freeze); p.mix = 1.0f; p.tail = 0.0f; p.duck = 0.0f;
        candy::Transport t; t.hasPosition = true; t.bpm = 120.0;
        Source src { 48000.0, false };
        std::vector<float> L (512), R (512), dry (512);
        double padE = 0.0, dryE = 0.0; long long cnt = 0;
        for (int b = 0; b < 48000 * 4 / 512; ++b)
        {
            src.fill (L.data(), R.data(), 512, 120.0); dry = L;
            e.process (L.data(), R.data(), 512, p, t); t.ppq += 512.0 * 120.0 / (60.0 * 48000.0);
            const float prog = e.status.activeProgress.load();
            if (e.status.activeFx.load() == candy::Freeze && prog > 0.6f && prog < 0.9f)
                for (int i = 0; i < 512; ++i) { const float pad = L[i] - dry[i] * (1.0f - 0.35f * prog); padE += pad * pad; dryE += dry[i] * dry[i]; ++cnt; }
        }
        const double ratio = cnt > 0 ? std::sqrt (padE / (dryE + 1e-12)) : 0.0;
        std::printf ("freeze pad / source level: %.2f\n", ratio);
        CHECK (ratio > 0.25 && ratio < 3.0, "freeze level ratio %.2f out of range", ratio);
    }

    std::printf (failures == 0 ? "ALL PASSED\n" : "%d FAILURE(S)\n", failures);
    return failures == 0 ? 0 : 1;
}
