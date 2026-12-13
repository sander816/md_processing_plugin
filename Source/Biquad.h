#pragma once
// Kleine biquad-helpers (Butterworth 2e orde, RBJ), double precisie.
#include <algorithm>
#include <cmath>

namespace bp
{
enum class FilterType { LowPass, HighPass };

struct BiquadCoefs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
struct BiquadState { double z1 = 0, z2 = 0; };

inline BiquadCoefs biquadRbj (FilterType t, double f, double Q, double sr)
{
    f = std::clamp (f, 5.0, 0.45 * sr);
    const double w = 2.0 * 3.14159265358979323846 * f / sr;
    const double cw = std::cos (w), alpha = std::sin (w) / (2.0 * Q);
    const double a0 = 1.0 + alpha;
    double b0, b1;
    if (t == FilterType::LowPass) { b0 = (1.0 - cw) * 0.5; b1 = 1.0 - cw; }
    else                          { b0 = (1.0 + cw) * 0.5; b1 = -(1.0 + cw); }
    return { b0 / a0, b1 / a0, b0 / a0, -2.0 * cw / a0, (1.0 - alpha) / a0 };
}

inline BiquadCoefs butterworth2 (FilterType t, double f, double sr) { return biquadRbj (t, f, 0.70710678118654752, sr); }

inline double biquadTick (const BiquadCoefs& c, BiquadState& s, double x) noexcept
{
    const double y = c.b0 * x + s.z1;
    s.z1 = c.b1 * x - c.a1 * y + s.z2;
    s.z2 = c.b2 * x - c.a2 * y;
    return y;
}
} // namespace bp
