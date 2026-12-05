#pragma once
// STFT spectral freeze: captures the magnitude spectrum of the moment before the move
// (Hann-windowed FFT, 3-bin smoothing) and resynthesises it as an endless pad with
// phase-vocoder phase advance plus controlled random phase drift (the "shimmer").
// 75 % overlap-add with Hann synthesis windows, normalised so the pad sits at the source level.
#include "DspCore.h"

namespace candy::dsp
{
class SpectralFreeze
{
public:
    void prepare (double fs)
    {
        const int order = fs > 70000.0 ? 12 : 11;   // ~43 ms window at any rate
        fft.prepare (order);
        N = fft.size(); hop = N / 4; bins = N / 2 + 1;
        win.resize ((size_t) N);
        for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (kTwoPi * (float) i / (float) N);
        for (int c = 0; c < 2; ++c)
        {
            mag[c].assign ((size_t) bins, 0.0f); ph[c].assign ((size_t) bins, 0.0f);
            ola[c].assign ((size_t) N, 0.0f);
        }
        re.assign ((size_t) N, 0.0f); im.assign ((size_t) N, 0.0f);
        reset();
    }

    void reset()
    {
        for (int c = 0; c < 2; ++c) { std::fill (ola[c].begin(), ola[c].end(), 0.0f); std::fill (mag[c].begin(), mag[c].end(), 0.0f); }
        head = 0; count = 0;
    }

    // Analyse the N samples that end just before absolute index `end`.
    void capture (const Ring& L, const Ring& R, long long end, std::uint64_t seed)
    {
        rng.seed (seed);
        for (int c = 0; c < 2; ++c)
        {
            const Ring& src = c == 0 ? L : R;
            for (int i = 0; i < N; ++i) { re[(size_t) i] = src.at (end - N + i) * win[(size_t) i]; im[(size_t) i] = 0.0f; }
            fft.run (re.data(), im.data(), false);
            for (int k = 0; k < bins; ++k)
            {
                mag[c][(size_t) k] = std::sqrt (re[(size_t) k] * re[(size_t) k] + im[(size_t) k] * im[(size_t) k]);
                ph[c][(size_t) k] = std::atan2 (im[(size_t) k], re[(size_t) k]);
            }
            // light smoothing across bins: a lusher, less "stuck" pad
            float prev = mag[c][0];
            for (int k = 1; k + 1 < bins; ++k)
            {
                const float cur = mag[c][(size_t) k];
                mag[c][(size_t) k] = 0.25f * prev + 0.5f * cur + 0.25f * mag[c][(size_t) k + 1];
                prev = cur;
            }
            std::fill (ola[c].begin(), ola[c].end(), 0.0f);
        }
        head = 0; count = 0;
    }

    void next (float& l, float& r, float shimmer)
    {
        if (count == 0) synth (shimmer);
        l = ola[0][(size_t) head]; r = ola[1][(size_t) head];
        ola[0][(size_t) head] = 0.0f; ola[1][(size_t) head] = 0.0f;
        head = (head + 1) % N;
        count = (count + 1) % hop;
    }

private:
    void synth (float shimmer)
    {
        const float norm = 1.0f / ((float) N * 1.5f);   // IFFT 1/N, Hann^2 at 75 % overlap sums to 1.5
        for (int c = 0; c < 2; ++c)
        {
            for (int k = 0; k < bins; ++k)
            {
                float& p = ph[c][(size_t) k];
                p += kTwoPi * (float) k * (float) hop / (float) N + shimmer * kPi * rng.bi();
                p = std::remainder (p, kTwoPi);
                re[(size_t) k] = mag[c][(size_t) k] * std::cos (p);
                im[(size_t) k] = mag[c][(size_t) k] * std::sin (p);
            }
            im[0] = 0.0f; im[(size_t) bins - 1] = 0.0f;
            for (int k = 1; k < N / 2; ++k) { re[(size_t) (N - k)] = re[(size_t) k]; im[(size_t) (N - k)] = -im[(size_t) k]; }
            fft.run (re.data(), im.data(), true);
            for (int i = 0; i < N; ++i)
                ola[c][(size_t) ((head + i) % N)] += re[(size_t) i] * win[(size_t) i] * norm;
        }
    }

    Fft fft;
    int N = 2048, hop = 512, bins = 1025, head = 0, count = 0;
    std::vector<float> win, re, im, mag[2], ph[2], ola[2];
    Rng rng;
};

// Delay-line granular pitch shifter: two Hann-windowed taps half a grain apart sweep the history
// ring at the pitch ratio, so the pitch can glide continuously (the RISE move). Hermite reads.
class GrainShifter
{
public:
    void prepare (double fs) { grain = (float) (0.046 * fs); }
    void reset() { phase = 0.0f; }
    void next (const Ring& L, const Ring& R, long long writeIdx, float ratio, float& l, float& r)
    {
        phase += (ratio - 1.0f) / grain;
        phase -= std::floor (phase);
        l = r = 0.0f;
        for (int t = 0; t < 2; ++t)
        {
            float p = phase + 0.5f * (float) t;
            p -= std::floor (p);
            const float delay = 3.0f + grain * (1.0f - p);
            const float w = std::sin (kPi * p);
            const double pos = (double) writeIdx - (double) delay;
            l += w * w * L.hermiteAt (pos);
            r += w * w * R.hermiteAt (pos);
        }
    }
private:
    float grain = 2000.0f, phase = 0.0f;
};
} // namespace candy::dsp
