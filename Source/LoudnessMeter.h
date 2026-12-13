#pragma once
// Loudness-meter volgens ITU-R BS.1770-4 / EBU R128, geen JUCE-afhankelijkheid.
//
//  - K-weighting (high-shelf + RLB-highpass), coefficienten voor elke samplerate
//    berekend zoals in libebur128 (bij 48 kHz identiek aan de standaard).
//  - Momentary (400 ms) en short-term (3 s), elke 100 ms bijgewerkt.
//  - Integrated: 400 ms-blokken met 75% overlap, absolute gate -70 LUFS en
//    relatieve gate -10 LU, bijgehouden in een histogram (geen allocatie).
//  - Geen kanaalweging voor surround; alleen L/R (gewicht 1).
// Let op: short-term/momentary tonen in de eerste seconden een kortere window.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace bp
{
class LoudnessMeter
{
public:
    static constexpr int maxChannels = 2;
    static constexpr float silence = -120.0f;

    void prepare (double sampleRate, int numChannels)
    {
        sr = sampleRate;
        nCh = std::clamp (numChannels, 1, maxChannels);
        subLen = std::max (1, (int) std::lround (sr * 0.1));
        designFilters();
        resetState();
    }

    void requestReset() noexcept { resetFlag.store (true); }

    float getMomentary() const noexcept  { return momentary.load(); }
    float getShortTerm() const noexcept  { return shortTerm.load(); }
    float getIntegrated() const noexcept { return integrated.load(); }

    void process (const float* const* ch, int numChannels, int numSamples) noexcept
    {
        if (resetFlag.exchange (false)) resetState();
        const int nC = std::min (numChannels, nCh);

        for (int i = 0; i < numSamples; ++i)
        {
            for (int c = 0; c < nC; ++c)
            {
                auto& s = st[(size_t) c];
                double y = tick (shelf, s.z1a, s.z2a, (double) ch[c][i]);
                y = tick (rlb, s.z1b, s.z2b, y);
                acc[(size_t) c] += y * y;
            }
            if (++subCount >= subLen) finishSubBlock();
        }
    }

private:
    struct Coefs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
    struct State { double z1a = 0, z2a = 0, z1b = 0, z2b = 0; };

    static double tick (const Coefs& c, double& z1, double& z2, double x) noexcept
    {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }

    void designFilters()
    {
        constexpr double pi = 3.14159265358979323846;
        {   // stage 1: high shelf
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (pi * f0 / sr);
            const double Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            shelf = { (Vh + Vb * K / Q + K * K) / a0, 2.0 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0,
                      2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0 };
        }
        {   // stage 2: RLB highpass
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan (pi * f0 / sr);
            const double a0 = 1.0 + K / Q + K * K;
            rlb = { 1.0, -2.0, 1.0, 2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0 };
        }
    }

    void resetState()
    {
        for (auto& s : st) s = {};
        acc.fill (0.0);
        ring.fill (0.0);
        hist.fill (0u);
        subCount = 0; ringPos = 0; filled = 0;
        momentary.store (silence); shortTerm.store (silence); integrated.store (silence);
    }

    static float toLufs (double e) noexcept { return std::max (silence, (float) (-0.691 + 10.0 * std::log10 (e + 1.0e-20))); }

    void finishSubBlock() noexcept
    {
        double e = 0.0;
        for (int c = 0; c < nCh; ++c) { e += acc[(size_t) c] / (double) subLen; acc[(size_t) c] = 0.0; }
        subCount = 0;

        ring[(size_t) ringPos] = e;
        ringPos = (ringPos + 1) % ringLen;
        filled = std::min (filled + 1, ringLen);

        if (filled < 4) return;

        auto meanOfLast = [&] (int count)
        {
            double sum = 0.0;
            for (int k = 1; k <= count; ++k) sum += ring[(size_t) ((ringPos - k + ringLen) % ringLen)];
            return sum / (double) count;
        };

        const double e400 = meanOfLast (4);
        momentary.store (toLufs (e400));
        shortTerm.store (toLufs (meanOfLast (std::min (filled, ringLen))));

        const float l400 = toLufs (e400);
        if (l400 >= absGate)
        {
            const int idx = std::clamp ((int) ((l400 - absGate) * 10.0f), 0, numBins - 1);
            ++hist[(size_t) idx];
        }
        updateIntegrated();
    }

    void updateIntegrated() noexcept
    {
        double sumE = 0.0; std::uint64_t cnt = 0;
        for (int i = 0; i < numBins; ++i)
        {
            if (hist[(size_t) i] == 0) continue;
            sumE += (double) hist[(size_t) i] * binEnergy (i);
            cnt += hist[(size_t) i];
        }
        if (cnt == 0) { integrated.store (silence); return; }

        const double relThr = (double) toLufs (sumE / (double) cnt) - 10.0;
        double sum2 = 0.0; std::uint64_t cnt2 = 0;
        for (int i = 0; i < numBins; ++i)
        {
            if (hist[(size_t) i] == 0 || (double) binLufs (i) < relThr) continue;
            sum2 += (double) hist[(size_t) i] * binEnergy (i);
            cnt2 += hist[(size_t) i];
        }
        integrated.store (cnt2 == 0 ? silence : toLufs (sum2 / (double) cnt2));
    }

    static float  binLufs (int i) noexcept   { return absGate + ((float) i + 0.5f) * 0.1f; }
    static double binEnergy (int i) noexcept { return std::pow (10.0, ((double) binLufs (i) + 0.691) / 10.0); }

    static constexpr int ringLen = 30, numBins = 1100;
    static constexpr float absGate = -70.0f;

    double sr = 48000.0;
    int nCh = 2, subLen = 4800, subCount = 0, ringPos = 0, filled = 0;
    Coefs shelf, rlb;
    std::array<State, maxChannels> st;
    std::array<double, maxChannels> acc {};
    std::array<double, ringLen> ring {};
    std::array<std::uint32_t, numBins> hist {};
    std::atomic<bool> resetFlag { false };
    std::atomic<float> momentary { silence }, shortTerm { silence }, integrated { silence };
};
} // namespace bp
