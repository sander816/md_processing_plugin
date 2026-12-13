#pragma once
// Langzame breedband-leveler (AGC), stereo-linked, geen JUCE-afhankelijkheid.
//
// Meet het ingangsniveau (RMS, ~300 ms), berekent de gain die nodig is om op
// `targetDb` uit te komen (begrensd tot +-rangeDb) en laat de gain daar met een
// vaste snelheid (dB/s) naartoe lopen. Omlaag gaat 2x zo snel als omhoog.
// Onder de gate (stilte) bevriest de gain, zodat ruis niet wordt opgetrokken.
#include <algorithm>
#include <atomic>
#include <cmath>

namespace bp
{
class AgcLeveler
{
public:
    static constexpr int maxChannels = 2;
    static constexpr double deadbandDb = 0.5;

    void prepare (double sampleRate, int numChannels)
    {
        sr = sampleRate;
        nCh = std::clamp (numChannels, 1, maxChannels);
        detCoef = std::exp (-1.0 / (0.3 * sr));
        reset();
    }

    void reset() { pw = 0.0; gainDb = 0.0; gainOut.store (0.0f); }

    void setParams (float targetDb_, float rangeDb_, float speedDbPerSec, float gateDb_) noexcept
    {
        target = targetDb_;
        gate = gateDb_;
        range  = std::max (0.0, (double) rangeDb_);
        upStep = std::max (0.01, (double) speedDbPerSec) / sr;
    }

    float getGainDb() const noexcept { return gainOut.load(); }

    void process (float* const* ch, int numChannels, int numSamples) noexcept
    {
        const int nC = std::min (numChannels, nCh);
        gainDb = std::clamp (gainDb, -range, range);

        for (int i = 0; i < numSamples; ++i)
        {
            double p = 0.0;
            for (int c = 0; c < nC; ++c) p = std::max (p, (double) ch[c][i] * (double) ch[c][i]);
            pw = detCoef * pw + (1.0 - detCoef) * p;

            const double lvDb = 10.0 * std::log10 (pw + 1.0e-20);
            if (lvDb > gate)
            {
                const double desired = std::clamp (target - lvDb, -range, range);
                const double err = desired - gainDb;
                if (err > deadbandDb)       gainDb += std::min (err,  upStep);
                else if (err < -deadbandDb) gainDb += std::max (err, -2.0 * upStep);
            }

            const float g = (float) std::pow (10.0, gainDb / 20.0);
            for (int c = 0; c < nC; ++c) ch[c][i] *= g;
        }
        gainOut.store ((float) gainDb);
    }

private:
    double sr = 48000.0, detCoef = 0.99, pw = 0.0, gainDb = 0.0;
    double target = -18.0, gate = -45.0, range = 10.0, upStep = 3.0 / 48000.0;
    int nCh = 2;
    std::atomic<float> gainOut { 0.0f };
};
} // namespace bp
