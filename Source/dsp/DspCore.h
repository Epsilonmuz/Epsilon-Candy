#pragma once
// Epsilon Candy - DSP building blocks. Plain C++17, no JUCE, so the same code runs in the plugin,
// the unit tests and the WebAssembly browser lab. Nothing here allocates after prepare().
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace candy::dsp
{
constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

inline float clampf (float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }

// 4-point, 3rd-order Hermite (Catmull-Rom) interpolation.
inline float hermite (float xm1, float x0, float x1, float x2, float t)
{
    const float c1 = 0.5f * (x1 - xm1);
    const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
    const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
    return ((c3 * t + c2) * t + c1) * t + x0;
}

// History ring addressed by absolute sample index (int64), so readers never deal with wrap-around.
class Ring
{
public:
    void prepare (int size) { buf.assign ((size_t) std::max (16, size), 0.0f); n = (long long) buf.size(); }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
    void write (long long idx, float v) { buf[(size_t) (idx % n)] = v; }
    float at (long long idx) const { return idx < 0 ? 0.0f : buf[(size_t) (idx % n)]; }
    float hermiteAt (double pos) const
    {
        const long long i = (long long) std::floor (pos);
        const float t = (float) (pos - (double) i);
        return hermite (at (i - 1), at (i), at (i + 1), at (i + 2), t);
    }
    long long size() const { return n; }
private:
    std::vector<float> buf;
    long long n = 16;
};

// Zero-delay-feedback (TPT) state-variable filter, Simper form. Stable under fast modulation.
struct Svf
{
    float ic1 = 0.0f, ic2 = 0.0f;
    float lp = 0.0f, bp = 0.0f, hp = 0.0f;
    void reset() { ic1 = ic2 = 0.0f; }
    void tick (float x, float fc, float q, float fs)
    {
        const float g = std::tan (kPi * clampf (fc, 10.0f, fs * 0.45f) / fs);
        const float k = 1.0f / std::max (0.05f, q);
        const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
        lp = v2; bp = v1; hp = x - k * v1 - v2;
    }
};

// Smooth saturation for feedback loops: Pade tanh, unity slope at 0.
inline float softSat (float x)
{
    x = clampf (x, -3.0f, 3.0f);
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

// softSat with first-order antiderivative anti-aliasing (ADAA, Parker et al. 2016): the waveshaper is
// evaluated as the slope of its integral between samples, which suppresses the aliasing a static
// saturator makes, with no oversampling and no latency. f(x) = x/9 + 24x/(9x^2+27) inside |x| <= 3.
struct AdaaSat
{
    float x1 = 0.0f, F1 = 0.0f;
    static float F (float x)
    {
        const float a = std::fabs (x);
        if (a <= 3.0f) return x * x / 18.0f + (4.0f / 3.0f) * std::log (9.0f * x * x + 27.0f);
        const float F3 = 9.0f / 18.0f + (4.0f / 3.0f) * std::log (108.0f);
        return F3 + (a - 3.0f);                    // slope 1 outside (|f| = 1)
    }
    void reset() { x1 = 0.0f; F1 = F (0.0f); }
    float process (float x)
    {
        const float Fx = F (x);
        const float d = x - x1;
        float y;
        if (std::fabs (d) < 1.0e-4f) y = softSat (0.5f * (x + x1));
        else y = (Fx - F1) / d;
        x1 = x; F1 = Fx;
        return y;
    }
};

// Output stage: bit-transparent below -1 dBFS, smooth knee above, never exceeds 1.0.
inline float safetyLimit (float x)
{
    constexpr float knee = 0.891f;   // -1 dBFS
    const float a = std::fabs (x);
    if (a <= knee) return x;
    const float over = (a - knee) / (1.0f - knee);
    const float y = knee + (1.0f - knee) * (over / (1.0f + over));
    return x < 0 ? -y : y;
}

// Peak envelope follower with separate attack / release.
struct Envelope
{
    float env = 0.0f, a = 0.0f, r = 0.0f;
    void prepare (float fs, float attackMs, float releaseMs)
    {
        a = 1.0f - std::exp (-1.0f / (0.001f * attackMs * fs));
        r = 1.0f - std::exp (-1.0f / (0.001f * releaseMs * fs));
    }
    float tick (float x)
    {
        const float v = std::fabs (x);
        env += (v > env ? a : r) * (v - env);
        return env;
    }
};

// Iterative radix-2 complex FFT, size fixed in prepare(). Twiddles precomputed.
class Fft
{
public:
    void prepare (int order)
    {
        N = 1 << order;
        cosT.resize ((size_t) N / 2); sinT.resize ((size_t) N / 2); rev.resize ((size_t) N);
        for (int i = 0; i < N / 2; ++i) { cosT[(size_t) i] = std::cos (kTwoPi * (float) i / (float) N); sinT[(size_t) i] = std::sin (kTwoPi * (float) i / (float) N); }
        for (int i = 0; i < N; ++i)
        {
            int r = 0;
            for (int b = 0; b < order; ++b) if (i & (1 << b)) r |= 1 << (order - 1 - b);
            rev[(size_t) i] = r;
        }
    }
    int size() const { return N; }
    // in-place; inverse = true uses conjugate twiddles (caller scales by 1/N)
    void run (float* re, float* im, bool inverse) const
    {
        for (int i = 0; i < N; ++i)
        {
            const int j = rev[(size_t) i];
            if (j > i) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); }
        }
        for (int len = 2; len <= N; len <<= 1)
        {
            const int half = len / 2, step = N / len;
            for (int s = 0; s < N; s += len)
                for (int k = 0; k < half; ++k)
                {
                    const float wr = cosT[(size_t) (k * step)], wi = inverse ? sinT[(size_t) (k * step)] : -sinT[(size_t) (k * step)];
                    const int a = s + k, b = a + half;
                    const float tr = re[b] * wr - im[b] * wi, ti = re[b] * wi + im[b] * wr;
                    re[b] = re[a] - tr; im[b] = im[a] - ti;
                    re[a] += tr; im[a] += ti;
                }
        }
    }
private:
    int N = 0;
    std::vector<float> cosT, sinT;
    std::vector<int> rev;
};

// Deterministic xorshift64* RNG.
struct Rng
{
    std::uint64_t s = 0x9E3779B97F4A7C15ull;
    void seed (std::uint64_t v) { s = v ? v : 0x9E3779B97F4A7C15ull; for (int i = 0; i < 4; ++i) next(); }
    std::uint64_t next() { s ^= s >> 12; s ^= s << 25; s ^= s >> 27; return s * 2685821657736338717ull; }
    float uni() { return (float) (next() >> 40) / 16777216.0f; }                // [0,1)
    float bi() { return uni() * 2.0f - 1.0f; }
};

inline std::uint64_t hashMix (std::uint64_t a, std::uint64_t b)
{
    std::uint64_t h = a * 0x9E3779B97F4A7C15ull ^ (b + 0x7F4A7C159E3779B9ull + (a << 6) + (a >> 2));
    h ^= h >> 31; h *= 0xBF58476D1CE4E5B9ull; h ^= h >> 27; h *= 0x94D049BB133111EBull; h ^= h >> 31;
    return h;
}
} // namespace candy::dsp
