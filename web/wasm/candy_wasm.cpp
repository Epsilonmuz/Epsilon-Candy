// Epsilon Candy - C API around the plugin's own engine (Source/CandyEngine.h) for the browser lab.
// Built to WebAssembly with clang + the WASI sysroot (see web/build-wasm.sh); runs inside an AudioWorklet.
#include "CandyEngine.h"
#include "Presets.h"
#include <cstdio>
#include <new>

#define EXPORT(name) extern "C" __attribute__ ((export_name (#name)))

namespace
{
struct Instance
{
    candy::Engine engine;
    candy::Params params;
    candy::Transport transport;
    float L[4096] {}, R[4096] {};
    float status[16] {};
};
}

EXPORT (candy_create) Instance* candy_create (double sampleRate)
{
    auto* x = new Instance();
    x->engine.prepare (sampleRate, 4096);
    return x;
}
EXPORT (candy_destroy) void candy_destroy (Instance* x) { delete x; }
EXPORT (candy_left) float* candy_left (Instance* x) { return x->L; }
EXPORT (candy_right) float* candy_right (Instance* x) { return x->R; }
EXPORT (candy_reset) void candy_reset (Instance* x) { x->engine.reset(); }
EXPORT (candy_fire) void candy_fire (Instance* x) { x->engine.fireNow(); }
EXPORT (candy_trigger) void candy_trigger (Instance* x, int fx) { x->engine.trigger (fx); }
EXPORT (candy_release) void candy_release (Instance* x, int fx) { x->engine.release (fx); }

// id: 0 density 1 everyBars 2 lengthBeats 3 mix 4 tail 5 duck 6 outGain(dB) 7 freeBpm
//     8 smart 9 lock 10 variation 11 sprinkles 12 combo 20..35 move enabled 40..55 move amount (0..1)
EXPORT (candy_set) void candy_set (Instance* x, int id, double v)
{
    auto& p = x->params;
    switch (id)
    {
        case 0: p.density = (float) v; break;
        case 1: p.everyBars = (int) v; break;
        case 2: p.lengthBeats = v; break;
        case 3: p.mix = (float) v; break;
        case 4: p.tail = (float) v; break;
        case 5: p.duck = (float) v; break;
        case 6: p.outGain = (float) std::pow (10.0, v / 20.0); break;
        case 7: p.freeBpm = v; break;
        case 8: p.smart = v > 0.5; break;
        case 9: p.lock = v > 0.5; break;
        case 10: p.variation = (int) v; break;
        case 11: p.sprinkles = (float) v; break;
        case 12: p.combo = (float) v; break;
        default:
            if (id >= 20 && id < 20 + candy::NumFx) p.enabled[id - 20] = v > 0.5;
            if (id >= 40 && id < 40 + candy::NumFx) p.amount[id - 40] = (float) v;
            break;
    }
}

// Processes n (<= 4096) samples in place in candy_left / candy_right.
EXPORT (candy_process) void candy_process (Instance* x, int n, int playing, double ppq, double bpm, int beatsPerBar)
{
    x->transport.hasPosition = playing != 0;
    x->transport.ppq = ppq;
    x->transport.bpm = bpm;
    x->transport.beatsPerBar = beatsPerBar;
    x->engine.process (x->L, x->R, n < 4096 ? n : 4096, x->params, x->transport);
}

// [cyclePos, windowStart, activeFx, progress, lastFx, reason, fired, busy, sparse, bright, onsets, queued, sprinkle, sprinkleCount]
EXPORT (candy_status) float* candy_status (Instance* x)
{
    auto& s = x->engine.status;
    float* o = x->status;
    o[0] = s.cyclePos.load(); o[1] = s.windowStart.load(); o[2] = (float) s.activeFx.load();
    o[3] = s.activeProgress.load(); o[4] = (float) s.lastFx.load(); o[5] = (float) s.reason.load();
    o[6] = (float) s.firedCount.load(); o[7] = s.busy.load(); o[8] = s.sparse.load(); o[9] = s.bright.load();
    o[10] = (float) s.onsetCount.load();
    o[11] = (float) s.queuedFx.load(); o[12] = (float) s.sprinkle.load(); o[13] = (float) s.sprinkleCount.load();
    return o;
}

// Factory presets, moves and families as JSON (one source of truth: Source/Presets.h, CandyEngine.h).
EXPORT (candy_info_json) const char* candy_info_json()
{
    static char buf[8192];
    int n = 0, pc = 0;
    const auto* table = candy::presets (pc);
    n += std::snprintf (buf + n, sizeof (buf) - (size_t) n, "{\"moves\":[");
    for (int f = 0; f < candy::NumFx; ++f)
        n += std::snprintf (buf + n, sizeof (buf) - (size_t) n, "%s{\"name\":\"%s\",\"family\":%d}", f ? "," : "", candy::fxName (f), candy::fxFamily (f));
    n += std::snprintf (buf + n, sizeof (buf) - (size_t) n, "],\"wheel\":[");
    for (int i = 0; i < candy::NumFx; ++i)
        n += std::snprintf (buf + n, sizeof (buf) - (size_t) n, "%s%d", i ? "," : "", candy::wheelOrder()[i]);
    n += std::snprintf (buf + n, sizeof (buf) - (size_t) n, "],\"presets\":[");
    for (int i = 0; i < pc; ++i)
    {
        const auto& p = table[i];
        n += std::snprintf (buf + n, sizeof (buf) - (size_t) n,
            "%s{\"name\":\"%s\",\"blurb\":\"%s\",\"density\":%g,\"mix\":%g,\"tail\":%g,\"duck\":%g,\"sprinkles\":%g,\"combo\":%g,"
            "\"every\":%d,\"length\":%g,\"smart\":%s,\"variation\":%d,\"moves\":%u}",
            i ? "," : "", p.name, p.blurb, (double) p.density, (double) p.mix, (double) p.tail, (double) p.duck, (double) p.sprinkles,
            (double) p.combo, p.everyBars, p.lengthBeats, p.smart ? "true" : "false", p.variation, p.moves);
    }
    std::snprintf (buf + n, sizeof (buf) - (size_t) n, "]}");
    return buf;
}
