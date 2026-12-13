#pragma once
// 5-bands multiband compressor, stereo-linked per band, geen JUCE-afhankelijkheid.
//
// Crossover: Linkwitz-Riley 4e orde (2x Butterworth-biquad in serie), 4 splitpunten.
// De lagere banden krijgen een allpass (LR4-som = 2e-orde allpass, Q = 1/sqrt2) per
// hoger splitpunt, zodat de som van alle banden een vlakke magnitude heeft.
//
// Compressor per band: RMS-detector (3 ms) -> soft-knee gain computer (6 dB)
// -> ballistics op de gain reduction (attack/release) -> makeup gain.
// Nul latency (alleen IIR).
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

namespace bp
{
struct BandSettings
{
    float thresholdDb = -20.0f, ratio = 3.0f, attackMs = 10.0f, releaseMs = 150.0f, gainDb = 0.0f;
    bool operator== (const BandSettings& o) const noexcept
    {
        return thresholdDb == o.thresholdDb && ratio == o.ratio && attackMs == o.attackMs
            && releaseMs == o.releaseMs && gainDb == o.gainDb;
    }
};

class MultibandCompressor
{
public:
    static constexpr int numBands = 5, numSplits = numBands - 1, maxChannels = 2;
    static constexpr double kneeDb = 6.0;

    void prepare (double sampleRate, int numChannels)
    {
        sr = sampleRate;
        nCh = std::clamp (numChannels, 1, maxChannels);
        detCoef = std::exp (-1.0 / (0.003 * sr));
        mkCoef  = std::exp (-1.0 / (0.020 * sr));
        const float f[numSplits] = { 120.0f, 500.0f, 2500.0f, 7500.0f };
        setCrossovers (f);
        for (int b = 0; b < numBands; ++b) { band[b].set = {}; updateBand (b); }
        reset();
    }

    void reset()
    {
        for (auto& c : lpS) for (auto& k : c) for (auto& s : k) s = {};
        for (auto& c : hpS) for (auto& k : c) for (auto& s : k) s = {};
        for (auto& c : apS) for (auto& j : c) for (auto& s : j) s = {};
        for (auto& b : band) { b.det = 0.0; b.gr = 0.0; b.mk = b.mkTarget; }
        for (auto& g : grDb) g.store (0.0f);
    }

    void setCrossovers (const float* freqs)
    {
        double prev = 20.0;
        for (int k = 0; k < numSplits; ++k)
        {
            const double f = std::max ((double) freqs[k], prev * 1.2);
            prev = f;
            lp[k] = design (Type::LP, f);
            hp[k] = design (Type::HP, f);
            ap[k] = design (Type::AP, f);
        }
    }

    void setBand (int b, const BandSettings& s) noexcept
    {
        if (s == band[b].set) return;
        band[b].set = s;
        updateBand (b);
    }

    // negatief getal, bv. -4.2 dB
    float getGainReductionDb (int b) const noexcept { return grDb[(size_t) b].load(); }

    void process (float* const* ch, int numChannels, int numSamples) noexcept
    {
        const int nC = std::min (numChannels, nCh);
        std::array<double, numBands> maxGr {};

        for (int i = 0; i < numSamples; ++i)
        {
            double bands[maxChannels][numBands] = {};
            for (int c = 0; c < nC; ++c)
                split (c, (double) ch[c][i], bands[c]);

            double out[maxChannels] = {};
            for (int b = 0; b < numBands; ++b)
            {
                auto& bd = band[b];

                double p = 0.0;
                for (int c = 0; c < nC; ++c) p = std::max (p, bands[c][b] * bands[c][b]);
                bd.det = detCoef * bd.det + (1.0 - detCoef) * p;

                const double lvDb = 10.0 * std::log10 (bd.det + 1.0e-20);
                const double over = lvDb - (double) bd.set.thresholdDb;
                double target = 0.0;
                if (2.0 * over >= -kneeDb)
                {
                    if (2.0 * std::abs (over) <= kneeDb)
                    {
                        const double x = over + kneeDb * 0.5;
                        target = bd.slope * x * x / (2.0 * kneeDb);
                    }
                    else target = bd.slope * over;
                }

                const double coef = target > bd.gr ? bd.atkCoef : bd.relCoef;
                bd.gr = coef * bd.gr + (1.0 - coef) * target;
                maxGr[(size_t) b] = std::max (maxGr[(size_t) b], bd.gr);

                bd.mk += (1.0 - mkCoef) * (bd.mkTarget - bd.mk);
                const double g = std::pow (10.0, (bd.mk - bd.gr) / 20.0);

                for (int c = 0; c < nC; ++c) out[c] += bands[c][b] * g;
            }
            for (int c = 0; c < nC; ++c) ch[c][i] = (float) out[c];
        }

        for (int b = 0; b < numBands; ++b) grDb[(size_t) b].store ((float) -maxGr[(size_t) b]);
    }

private:
    enum class Type { LP, HP, AP };
    struct Coefs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
    struct State { double z1 = 0, z2 = 0; };

    struct Band
    {
        BandSettings set;
        double slope = 0.0, atkCoef = 0.0, relCoef = 0.0;
        double mk = 0.0, mkTarget = 0.0;   // makeup in dB
        double det = 0.0, gr = 0.0;
    };

    Coefs design (Type t, double f) const
    {
        constexpr double Q = 0.70710678118654752;
        f = std::clamp (f, 10.0, 0.45 * sr);
        const double w = 2.0 * 3.14159265358979323846 * f / sr;
        const double cw = std::cos (w), alpha = std::sin (w) / (2.0 * Q);
        const double a0 = 1.0 + alpha, a1 = -2.0 * cw, a2 = 1.0 - alpha;
        double b0, b1, b2;
        switch (t)
        {
            case Type::LP: b0 = (1.0 - cw) * 0.5; b1 = 1.0 - cw;    b2 = b0; break;
            case Type::HP: b0 = (1.0 + cw) * 0.5; b1 = -(1.0 + cw); b2 = b0; break;
            default:       b0 = 1.0 - alpha;      b1 = -2.0 * cw;   b2 = 1.0 + alpha; break;
        }
        return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
    }

    static double tick (const Coefs& c, State& s, double x) noexcept
    {
        const double y = c.b0 * x + s.z1;
        s.z1 = c.b1 * x - c.a1 * y + s.z2;
        s.z2 = c.b2 * x - c.a2 * y;
        return y;
    }

    void split (int c, double x, double* bands) noexcept
    {
        double rest = x;
        for (int k = 0; k < numSplits; ++k)
        {
            double lo = tick (lp[k], lpS[c][k][0], rest);
            lo = tick (lp[k], lpS[c][k][1], lo);
            double hi = tick (hp[k], hpS[c][k][0], rest);
            hi = tick (hp[k], hpS[c][k][1], hi);
            bands[k] = lo;
            rest = hi;
            for (int j = 0; j < k; ++j)
                bands[j] = tick (ap[k], apS[c][j][k], bands[j]);
        }
        bands[numBands - 1] = rest;
    }

    void updateBand (int b) noexcept
    {
        auto& bd = band[b];
        bd.slope    = 1.0 - 1.0 / std::max (1.0, (double) bd.set.ratio);
        bd.atkCoef  = std::exp (-1.0 / (0.001 * std::max (0.1, (double) bd.set.attackMs)  * sr));
        bd.relCoef  = std::exp (-1.0 / (0.001 * std::max (0.1, (double) bd.set.releaseMs) * sr));
        bd.mkTarget = (double) bd.set.gainDb;
    }

    double sr = 48000.0, detCoef = 0.99, mkCoef = 0.99;
    int nCh = 2;
    std::array<Coefs, numSplits> lp, hp, ap;
    std::array<std::array<std::array<State, 2>, numSplits>, maxChannels> lpS, hpS;
    std::array<std::array<std::array<State, numSplits>, numSplits>, maxChannels> apS;
    std::array<Band, numBands> band;
    std::array<std::atomic<float>, numBands> grDb {};
};
} // namespace bp
