#pragma once
// Kaiser-window FIR (laagdoorlaat) + eenvoudige FIR-filterklasse. Geen JUCE-afhankelijkheid.
#include <algorithm>
#include <cmath>
#include <vector>

namespace bp
{
inline double besselI0 (double x)
{
    double sum = 1.0, term = 1.0;
    for (int k = 1; k < 60; ++k) { term *= (x / (2.0 * k)) * (x / (2.0 * k)); sum += term; if (term < 1.0e-14 * sum) break; }
    return sum;
}

// passEdge/stopEdge in Hz, attenDb = stopband-demping. Lineaire fase, oneven aantal taps, DC-gain 1.
inline std::vector<double> kaiserLowpass (double passEdge, double stopEdge, double attenDb, double sr)
{
    const double pi = 3.14159265358979323846;
    const double beta = attenDb > 50.0 ? 0.1102 * (attenDb - 8.7)
                       : attenDb > 21.0 ? 0.5842 * std::pow (attenDb - 21.0, 0.4) + 0.07886 * (attenDb - 21.0) : 0.0;
    const double dw = 2.0 * pi * (stopEdge - passEdge) / sr;
    int N = (int) std::ceil ((attenDb - 7.95) / (2.285 * dw));
    if (N % 2 == 0) ++N;
    const double fc = 0.5 * (passEdge + stopEdge) / sr;   // genormaliseerd (cycles/sample)
    const int M = (N - 1) / 2;
    std::vector<double> h ((size_t) N);
    double sum = 0.0;
    for (int n = 0; n < N; ++n)
    {
        const double k = (double) (n - M);
        const double sinc = k == 0.0 ? 2.0 * fc : std::sin (2.0 * pi * fc * k) / (pi * k);
        const double r = k / (double) M;
        const double w = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / besselI0 (beta);
        h[(size_t) n] = sinc * w;
        sum += h[(size_t) n];
    }
    for (auto& v : h) v /= sum;
    return h;
}

class Fir
{
public:
    void set (const std::vector<double>& taps)
    {
        h = taps; N = (int) h.size();
        buf.assign ((size_t) (2 * N), 0.0);
        pos = 0;
    }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0); pos = 0; }
    int getLatency() const noexcept { return (N - 1) / 2; }

    double tick (double x) noexcept
    {
        if (--pos < 0) pos = N - 1;
        buf[(size_t) pos] = buf[(size_t) (pos + N)] = x;
        const double* b = &buf[(size_t) pos];
        double acc = 0.0;
        for (int i = 0; i < N; ++i) acc += h[(size_t) i] * b[i];
        return acc;
    }

private:
    std::vector<double> h, buf;
    int N = 1, pos = 0;
};
} // namespace bp
