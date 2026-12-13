#pragma once
// Bass- en presence-enhancer (harmonische exciter), geen JUCE-afhankelijkheid.
//
// Bass:     low band -> niveau-onafhankelijke saturatie (env * tanh(3 x / env))
//           -> highpass (haalt de grondtoon weg) -> lowpass -> bijmengen.
//           Geeft extra 2e/3e harmonischen, dus meer "gevoelde" bas op kleine speakers.
// Presence: zelfde principe op de band boven `presFreq`; alleen de gegenereerde
//           harmonischen worden bijgemengd (grondtoon blijft dus ongemoeid en in fase).
//           Geen oversampling: harmonischen boven Nyquist kunnen terugvouwen,
//           daarom wordt de wet-tak begrensd op 16 kHz.
#include <array>
#include "Biquad.h"

namespace bp
{
class HarmonicEnhancer
{
public:
    static constexpr int maxChannels = 2;

    void prepare (double sampleRate, int numChannels)
    {
        sr = sampleRate;
        nCh = std::clamp (numChannels, 1, maxChannels);
        envRel = std::exp (-1.0 / (0.05 * sr));
        bassF = presF = -1.0f;   // forceer herberekening
        reset();
    }

    void reset() { for (auto& s : st) s = {}; }

    // amounts 0..1, frequenties in Hz
    void setParams (float bassAmount, float bassFreq, float presAmount, float presFreq) noexcept
    {
        bassAmt = bassAmount; presAmt = presAmount;
        if (bassFreq != bassF)
        {
            bassF = bassFreq;
            bLpC  = butterworth2 (FilterType::LowPass,  bassF, sr);
            bHpC  = butterworth2 (FilterType::HighPass, bassF * 1.5, sr);
            bLp2C = butterworth2 (FilterType::LowPass,  bassF * 5.0, sr);
        }
        if (presFreq != presF)
        {
            presF = presFreq;
            pHpC  = butterworth2 (FilterType::HighPass, presF, sr);
            pHp2C = butterworth2 (FilterType::HighPass, presF * 1.5, sr);
            pLpC  = butterworth2 (FilterType::LowPass,  std::min (16000.0, 0.4 * sr), sr);
        }
    }

    void process (float* const* ch, int numChannels, int numSamples) noexcept
    {
        if (bassAmt <= 0.0f && presAmt <= 0.0f) return;
        const int nC = std::min (numChannels, nCh);
        for (int c = 0; c < nC; ++c)
        {
            auto& s = st[(size_t) c];
            for (int i = 0; i < numSamples; ++i)
            {
                const double x = (double) ch[c][i];
                double out = x;

                if (bassAmt > 0.0f)
                {
                    double lo = biquadTick (bLpC, s.bLp[0], x);
                    lo = biquadTick (bLpC, s.bLp[1], lo);
                    const double a = std::abs (lo);
                    s.env = a > s.env ? a : envRel * s.env + (1.0 - envRel) * a;
                    double h = s.env * std::tanh (3.0 * lo / (s.env + 1.0e-4));
                    h = biquadTick (bHpC, s.bHp[0], h);
                    h = biquadTick (bHpC, s.bHp[1], h);
                    h = biquadTick (bLp2C, s.bLp2, h);
                    out += 0.5 * (double) bassAmt * h;
                }
                if (presAmt > 0.0f)
                {
                    double hp = biquadTick (pHpC, s.pHp[0], x);
                    hp = biquadTick (pHpC, s.pHp[1], hp);
                    const double a = std::abs (hp);
                    s.env2 = a > s.env2 ? a : envRel * s.env2 + (1.0 - envRel) * a;
                    double w = s.env2 * std::tanh (3.0 * hp / (s.env2 + 1.0e-4));
                    w = biquadTick (pHp2C, s.pHp2[0], w);
                    w = biquadTick (pHp2C, s.pHp2[1], w);
                    w = biquadTick (pLpC, s.pLp, w);
                    out += 0.5 * (double) presAmt * w;
                }
                ch[c][i] = (float) out;
            }
        }
    }

private:
    struct State
    {
        std::array<BiquadState, 2> bLp, bHp;
        BiquadState bLp2;
        std::array<BiquadState, 2> pHp, pHp2;
        BiquadState pLp;
        double env = 0.0, env2 = 0.0;
    };

    double sr = 48000.0, envRel = 0.999;
    int nCh = 2;
    float bassAmt = 0.0f, presAmt = 0.0f, bassF = -1.0f, presF = -1.0f;
    BiquadCoefs bLpC, bHpC, bLp2C, pHpC, pHp2C, pLpC;
    std::array<State, maxChannels> st;
};
} // namespace bp
