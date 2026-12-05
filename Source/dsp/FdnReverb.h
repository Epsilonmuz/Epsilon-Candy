#pragma once
// 8-line feedback delay network reverb: input diffusion (4 allpasses), Hadamard mixing,
// per-line damping, two modulated lines against metallic ringing, RT60-derived feedback gains.
#include "DspCore.h"

namespace candy::dsp
{
class FdnReverb
{
public:
    void prepare (double fs)
    {
        sr = (float) fs;
        const float k = sr / 48000.0f;
        static const int base[8] = { 1433, 1601, 1867, 2053, 2251, 2399, 2687, 2903 };   // ~30-60 ms, coprime
        for (int i = 0; i < 8; ++i)
        {
            len[i] = (int) ((float) base[i] * k);
            line[i].assign ((size_t) (len[i] + 64), 0.0f);
        }
        static const int ap[4] = { 142, 107, 379, 277 };
        for (int i = 0; i < 4; ++i) { apLen[i] = std::max (8, (int) ((float) ap[i] * k)); apBuf[i].assign ((size_t) apLen[i], 0.0f); }
        preLen = (int) (0.018f * sr);
        pre.assign ((size_t) preLen + 1, 0.0f);
        setDecay (2.4f);
        clear();
    }

    void setDecay (float rt60Seconds)
    {
        for (int i = 0; i < 8; ++i)
            g[i] = std::pow (10.0f, -3.0f * (float) len[i] / (std::max (0.2f, rt60Seconds) * sr));
    }

    void clear()
    {
        for (auto& l : line) std::fill (l.begin(), l.end(), 0.0f);
        for (auto& a : apBuf) std::fill (a.begin(), a.end(), 0.0f);
        std::fill (pre.begin(), pre.end(), 0.0f);
        for (int i = 0; i < 8; ++i) { w[i] = 0; lp[i] = 0.0f; }
        for (int i = 0; i < 4; ++i) apI[i] = 0;
        preI = 0; lfo = 0.0f;
    }

    void process (float inL, float inR, float& outL, float& outR)
    {
        // pre-delay, then diffusion
        float x = pre[(size_t) preI];
        pre[(size_t) preI] = 0.5f * (inL + inR);
        if (++preI > preLen) preI = 0;
        for (int i = 0; i < 4; ++i)
        {
            auto& b = apBuf[i];
            const float d = b[(size_t) apI[i]];
            const float v = x + 0.62f * d;
            b[(size_t) apI[i]] = v;
            x = d - 0.62f * v;
            if (++apI[i] >= apLen[i]) apI[i] = 0;
        }

        lfo += 0.6f / sr;
        if (lfo >= 1.0f) lfo -= 1.0f;
        const float m0 = 6.0f * std::sin (kTwoPi * lfo), m1 = 6.0f * std::cos (kTwoPi * lfo * 1.37f);

        float y[8];
        for (int i = 0; i < 8; ++i)
        {
            const float mod = i == 1 ? m0 : (i == 6 ? m1 : 0.0f);
            const float pos = (float) w[i] - (float) len[i] + mod;
            const int sz = (int) line[i].size();
            float p = pos; while (p < 0) p += (float) sz;
            const int i0 = (int) p; const float f = p - (float) i0;
            const float a = line[i][(size_t) (i0 % sz)], b = line[i][(size_t) ((i0 + 1) % sz)];
            const float v = a + f * (b - a);
            lp[i] += 0.55f * (v - lp[i]);                 // damping
            y[i] = lp[i] * g[i];
        }
        // fast Walsh-Hadamard (orthogonal / sqrt(8))
        for (int h = 1; h < 8; h <<= 1)
            for (int i = 0; i < 8; i += h << 1)
                for (int j = i; j < i + h; ++j) { const float a = y[j], b = y[j + h]; y[j] = a + b; y[j + h] = a - b; }
        constexpr float norm = 0.35355339f;
        const float inS[2] = { inL - inR, inR - inL };
        for (int i = 0; i < 8; ++i)
        {
            const int sz = (int) line[i].size();
            line[i][(size_t) w[i]] = y[i] * norm + x * 0.5f + inS[i & 1] * 0.08f;
            if (++w[i] >= sz) w[i] = 0;
        }
        outL = 0.5f * (lp[0] - lp[2] + lp[4] - lp[6] + lp[1]);
        outR = 0.5f * (lp[1] - lp[3] + lp[5] - lp[7] + lp[2]);
    }

private:
    float sr = 48000.0f;
    std::vector<float> line[8], apBuf[4], pre;
    int len[8] {}, w[8] {}, apLen[4] {}, apI[4] {}, preLen = 1, preI = 0;
    float g[8] {}, lp[8] {}, lfo = 0.0f;
};
} // namespace candy::dsp
