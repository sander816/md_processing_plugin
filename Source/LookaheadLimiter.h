#pragma once
// Look-ahead brickwall limiter, stereo-linked, geen JUCE-afhankelijkheid.
//
// Werking:
//  1. Peak-detectie per sample, incl. benadering van inter-sample (true) peaks
//     via 4-punts Catmull-Rom op 3 tussenpunten.
//  2. Doelgain = ceiling / peak.
//  3. Sliding-window minimum over de look-ahead (monotone deque, O(1) per sample).
//  4. Envelope: directe attack, exponentiele release.
//  5. Boxcar-gemiddelde over de look-ahead => gladde attack-ramp die gegarandeerd
//     op tijd klaar is voordat de piek de uitgang bereikt.
//  6. Audio loopt door een delay van `L` samples (= rapporteerde latency).
//  7. Harde clamp als laatste vangnet (clampEvents telt hoe vaak die ingrijpt).
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace bp
{
class LookaheadLimiter
{
public:
    static constexpr int maxChannels = 2;
    static constexpr double lookaheadMs = 5.0;

    void prepare (double sampleRate, int numChannels, double lookaheadMillis = lookaheadMs)
    {
        sr = sampleRate;
        numCh = std::clamp (numChannels, 1, maxChannels);
        L = std::max (2, (int) std::lround (lookaheadMillis * 0.001 * sr));
        delaySize = L + 1;
        for (auto& d : delay) d.assign ((size_t) delaySize, 0.0f);
        dqVal.assign ((size_t) L + 2, 1.0f);
        dqIdx.assign ((size_t) L + 2, 0);
        boxBuf.assign ((size_t) L, 1.0);
        updateCoefficients();
        reset();
    }

    void reset()
    {
        for (auto& d : delay) std::fill (d.begin(), d.end(), 0.0f);
        for (auto& h : hist) h.fill (0.0f);
        std::fill (dqVal.begin(), dqVal.end(), 1.0f);
        std::fill (dqIdx.begin(), dqIdx.end(), (int64_t) 0);
        std::fill (boxBuf.begin(), boxBuf.end(), 1.0);
        dqHead = 0; dqCount = 0; counter = 0;
        boxPos = 0; boxSum = (double) boxBuf.size();
        env = 1.0; wr = 0;
        grDb.store (0.0f);
    }

    void setCeilingDb (float db) noexcept { ceilingLin = std::pow (10.0f, db / 20.0f); }

    void setReleaseMs (float ms) noexcept
    {
        if (ms != releaseMs) { releaseMs = ms; updateCoefficients(); }
    }

    int   getLatencySamples() const noexcept { return L; }
    float getGainReductionDb() const noexcept { return grDb.load(); }
    int64_t getClampEvents() const noexcept { return clampEvents; }

    void process (float* const* ch, int numChannels, int numSamples) noexcept
    {
        if (L == 0) return;
        const int nC = std::min (numChannels, numCh);
        float minGain = 1.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            float peak = 0.0f;
            for (int c = 0; c < nC; ++c)
            {
                const float x = ch[c][i];
                auto& h = hist[(size_t) c];
                h[0] = h[1]; h[1] = h[2]; h[2] = h[3]; h[3] = x;
                peak = std::max ({ peak, std::abs (h[2]), interpPeak (h[0], h[1], h[2], h[3]) });
                delay[(size_t) c][(size_t) wr] = x;
            }

            const float target = peak > ceilingLin ? ceilingLin / peak : 1.0f;
            const double gMin = (double) pushMin (target);

            env = gMin < env ? gMin : gMin + relCoef * (env - gMin);

            boxSum += env - boxBuf[(size_t) boxPos];
            boxBuf[(size_t) boxPos] = env;
            if (++boxPos >= L) boxPos = 0;
            const float gain = (float) (boxSum / (double) L);
            minGain = std::min (minGain, gain);

            const int rd = (wr + 1) % delaySize;   // oudste sample = x[n - L]
            for (int c = 0; c < nC; ++c)
            {
                float y = delay[(size_t) c][(size_t) rd] * gain;
                const float yc = std::clamp (y, -ceilingLin, ceilingLin);
                if (yc != y) ++clampEvents;
                ch[c][i] = yc;
            }
            wr = rd;
        }

        grDb.store (20.0f * std::log10 (std::max (minGain, 1.0e-6f)));
    }

private:
    static float interpPeak (float p0, float p1, float p2, float p3) noexcept
    {
        // Catmull-Rom tussen p1 en p2 op t = 0.25, 0.5, 0.75
        const float a = -p0 + 3.0f * p1 - 3.0f * p2 + p3;
        const float b = 2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3;
        const float c = -p0 + p2;
        float m = 0.0f;
        for (float t : { 0.25f, 0.5f, 0.75f })
            m = std::max (m, std::abs (0.5f * (2.0f * p1 + c * t + b * t * t + a * t * t * t)));
        return m;
    }

    float pushMin (float t) noexcept
    {
        const size_t cap = dqVal.size();
        while (dqCount > 0)
        {
            const size_t b = (dqHead + (size_t) dqCount - 1) % cap;
            if (dqVal[b] >= t) --dqCount; else break;
        }
        const size_t pos = (dqHead + (size_t) dqCount) % cap;
        dqVal[pos] = t; dqIdx[pos] = counter; ++dqCount;
        while (dqIdx[dqHead] <= counter - L) { dqHead = (dqHead + 1) % cap; --dqCount; }
        ++counter;
        return dqVal[dqHead];
    }

    void updateCoefficients() noexcept
    {
        relCoef = std::exp (-1.0 / (0.001 * (double) releaseMs * sr));
    }

    double sr = 48000.0;
    int numCh = 2, L = 0, delaySize = 1, wr = 0;
    float ceilingLin = 0.891251f;      // -1 dB
    float releaseMs = 80.0f;
    double relCoef = 0.99, env = 1.0, boxSum = 0.0;
    int boxPos = 0;

    std::array<std::vector<float>, maxChannels> delay;
    std::array<std::array<float, 4>, maxChannels> hist {};
    std::vector<float> dqVal;
    std::vector<int64_t> dqIdx;
    size_t dqHead = 0; int dqCount = 0; int64_t counter = 0;
    std::vector<double> boxBuf;
    int64_t clampEvents = 0;
    std::atomic<float> grDb { 0.0f };
};
} // namespace bp
