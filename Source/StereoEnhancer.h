#pragma once
// Mid/Side stereo-width + "bass mono" (side-signaal onder de grensfrequentie weg).
#include "Biquad.h"

namespace bp
{
class StereoEnhancer
{
public:
    void prepare (double sampleRate) { sr = sampleRate; monoF = -1.0f; reset(); }
    void reset() { sHp = {}; sHp2 = {}; }

    // width: 1.0 = ongewijzigd, 0 = mono, 2 = dubbel zo breed. monoBelowHz <= 20 = uit.
    void setParams (float width_, float monoBelowHz) noexcept
    {
        width = width_;
        monoOn = monoBelowHz > 20.5f;
        if (monoOn && monoBelowHz != monoF)
        {
            monoF = monoBelowHz;
            hpC = butterworth2 (FilterType::HighPass, monoF, sr);
        }
    }

    void process (float* const* ch, int numChannels, int numSamples) noexcept
    {
        if (numChannels < 2) return;
        if (! monoOn && width == 1.0f) return;
        float* l = ch[0];
        float* r = ch[1];
        for (int i = 0; i < numSamples; ++i)
        {
            const double m = 0.5 * ((double) l[i] + (double) r[i]);
            double s = 0.5 * ((double) l[i] - (double) r[i]);
            if (monoOn)
            {
                s = biquadTick (hpC, sHp, s);       // 4e orde highpass op de side
                s = biquadTick (hpC, sHp2, s);
            }
            s *= (double) width;
            l[i] = (float) (m + s);
            r[i] = (float) (m - s);
        }
    }

private:
    double sr = 48000.0;
    float width = 1.0f, monoF = -1.0f;
    bool monoOn = false;
    BiquadCoefs hpC;
    BiquadState sHp, sHp2;
};
} // namespace bp
