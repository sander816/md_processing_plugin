#pragma once
// Soft clipper met instelbare knie. Lineair tot knee*T, daarboven tanh-afronding
// die asymptotisch naar T gaat (T = drempel). softness 0 = hard clip, 1 = zeer zacht.
// Let op: geen oversampling, dus bij zware clipping kan aliasing hoorbaar worden.
#include <algorithm>
#include <atomic>
#include <cmath>

namespace bp
{
class SoftClipper
{
public:
    void setParams (float thresholdLin_, float softness01) noexcept
    {
        T = std::max (1.0e-4f, thresholdLin_);
        knee = 1.0f - 0.5f * std::clamp (softness01, 0.0f, 1.0f);
    }

    // negatief getal: de grootste reductie (dB) in het laatste blok
    float getReductionDb() const noexcept { return reduction.load(); }

    void process (float* const* ch, int numChannels, int numSamples) noexcept
    {
        const float kT = knee * T, range = T - kT;
        float maxRed = 1.0f;   // laagste y/x verhouding
        for (int c = 0; c < numChannels; ++c)
        {
            float* d = ch[c];
            for (int i = 0; i < numSamples; ++i)
            {
                const float x = d[i], a = std::abs (x);
                if (a <= kT) continue;
                const float y = range > 1.0e-6f ? kT + range * std::tanh ((a - kT) / range) : T;
                maxRed = std::min (maxRed, y / a);
                d[i] = x < 0.0f ? -y : y;
            }
        }
        reduction.store (20.0f * std::log10 (std::max (maxRed, 1.0e-4f)));
    }

private:
    float T = 1.0f, knee = 0.75f;
    std::atomic<float> reduction { 0.0f };
};
} // namespace bp
