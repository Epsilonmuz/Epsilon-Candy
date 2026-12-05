#pragma once
// Epsilon Candy factory presets. One table, used by the plugin (host programs + preset menu)
// and by the browser lab (exported from the WebAssembly build as JSON).
#include "CandyEngine.h"

namespace candy
{
struct Preset
{
    const char* name;
    const char* blurb;
    float density, mix, tail, duck, sprinkles, combo;   // 0..1
    int everyBars;                                      // 1, 2, 4, 8
    double lengthBeats;                                 // 0.25, 0.5, 1, 2
    bool smart;
    int variation;
    unsigned moves;                                     // bit f = move f on
};

constexpr unsigned bit (int f) { return 1u << f; }
constexpr unsigned kAllMoves = (1u << NumFx) - 1u;

inline const Preset* presets (int& count)
{
    static const Preset table[] = {
        { "Candy Shop", "A bit of everything, Smart picks what fits",
          0.65f, 1.0f, 0.30f, 0.50f, 0.25f, 0.25f, 2, 1.0, true, 1, kAllMoves },
        { "Trap Turnarounds", "Stutters, rolls, tape stops and spin-backs every 2 bars",
          0.80f, 1.0f, 0.25f, 0.55f, 0.30f, 0.30f, 2, 1.0, true, 3,
          bit (Stutter) | bit (Roll) | bit (TapeStop) | bit (Rewind) | bit (Throw) | bit (Reverse) | bit (Sweep) | bit (Gate) },
        { "Drill Glitch", "Short, choppy and every bar: gates, rolls, pans and crush",
          0.70f, 1.0f, 0.15f, 0.60f, 0.45f, 0.40f, 1, 0.5, true, 5,
          bit (Gate) | bit (Stutter) | bit (Roll) | bit (Pan) | bit (Crush) | bit (Rewind) | bit (Radio) },
        { "Dembow Fills", "Bouncy fills: stutters, pans, throws and radio cuts",
          0.75f, 1.0f, 0.25f, 0.50f, 0.35f, 0.25f, 2, 1.0, true, 7,
          bit (Stutter) | bit (Roll) | bit (Pan) | bit (Throw) | bit (Sweep) | bit (Radio) | bit (Gate) },
        { "Vocal Sparkle", "Long, airy moves for vocals: reverses, throws, freezes, risers",
          0.70f, 0.85f, 0.60f, 0.65f, 0.20f, 0.20f, 4, 2.0, true, 2,
          bit (Reverse) | bit (Throw) | bit (Freeze) | bit (Rise) | bit (Jet) | bit (Underwater) },
        { "Lo-Fi Tape", "Tape stops, spin-backs, pitch drops, crush and radio",
          0.70f, 1.0f, 0.40f, 0.50f, 0.20f, 0.30f, 4, 2.0, true, 9,
          bit (TapeStop) | bit (Rewind) | bit (Drop) | bit (Crush) | bit (Underwater) | bit (Radio) },
        { "Cinematic Drops", "Big transitions into the drop every 8 bars",
          0.90f, 1.0f, 0.70f, 0.70f, 0.10f, 0.35f, 8, 2.0, true, 4,
          bit (Freeze) | bit (Rise) | bit (Reverse) | bit (Sweep) | bit (Drop) | bit (Jet) | bit (Underwater) },
        { "Sprinkles Only", "No turnaround moves, just micro candy on the hits",
          0.0f, 1.0f, 0.35f, 0.55f, 0.70f, 0.0f, 2, 1.0, true, 1, kAllMoves },
        { "Sugar Rush", "Everything, every bar, chained. Chaos on purpose",
          1.0f, 1.0f, 0.35f, 0.50f, 0.55f, 0.60f, 1, 1.0, false, 11, kAllMoves },
    };
    count = (int) (sizeof (table) / sizeof (table[0]));
    return table;
}

inline void applyPreset (const Preset& pr, Params& p)
{
    p.density = pr.density; p.mix = pr.mix; p.tail = pr.tail; p.duck = pr.duck;
    p.sprinkles = pr.sprinkles; p.combo = pr.combo; p.everyBars = pr.everyBars; p.lengthBeats = pr.lengthBeats;
    p.smart = pr.smart; p.variation = pr.variation;
    for (int f = 0; f < NumFx; ++f) p.enabled[f] = (pr.moves >> f) & 1u;
}
} // namespace candy
