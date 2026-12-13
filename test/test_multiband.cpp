#include "../Source/MultibandCompressor.h"
#include <cstdio>
#include <vector>

static double rms (const std::vector<float>& v, size_t from)
{ double s = 0; for (size_t i = from; i < v.size(); ++i) s += (double) v[i] * v[i]; return std::sqrt (s / (double) (v.size() - from)); }

int main()
{
    const double sr = 48000; const int N = 48000 * 2;
    bp::MultibandCompressor mb; mb.prepare (sr, 2);

    // 1) Vlakke som: ratio 1, gain 0 => magnitude moet gelijk blijven
    for (int b = 0; b < 5; ++b) mb.setBand (b, { 0.0f, 1.0f, 10.0f, 100.0f, 0.0f });
    std::printf ("Vlakheid (ratio 1):\n");
    double worst = 0;
    for (double f : { 30.0, 80.0, 120.0, 250.0, 500.0, 1000.0, 2500.0, 5000.0, 7500.0, 12000.0, 18000.0 })
    {
        mb.reset();
        std::vector<float> L (N), R (N);
        for (int i = 0; i < N; ++i) L[i] = R[i] = 0.5f * (float) std::sin (2 * M_PI * f * i / sr);
        for (int i = 0; i < N; i += 512) { int n = std::min (512, N - i); float* p[2] = { L.data() + i, R.data() + i }; mb.process (p, 2, n); }
        const double db = 20 * std::log10 (rms (L, 48000) / (0.5 / std::sqrt (2.0)));
        worst = std::max (worst, std::abs (db));
        std::printf ("  %6.0f Hz: %+.4f dB\n", f, db);
    }
    std::printf ("  worst-case afwijking: %.4f dB\n\n", worst);

    // 2) Compressie: 60 Hz luid (band 1) + 5 kHz zacht (band 4)
    mb.prepare (sr, 2);
    for (int b = 0; b < 5; ++b) mb.setBand (b, { -20.0f, 4.0f, 5.0f, 100.0f, 0.0f });
    std::vector<float> L (N), R (N), ref;
    for (int i = 0; i < N; ++i)
        L[i] = R[i] = 0.5f * (float) std::sin (2 * M_PI * 60.0 * i / sr) + 0.003f * (float) std::sin (2 * M_PI * 5000.0 * i / sr);
    ref = L;
    for (int i = 0; i < N; i += 512) { int n = std::min (512, N - i); float* p[2] = { L.data() + i, R.data() + i }; mb.process (p, 2, n); }
    std::printf ("Band-GR (dB): ");
    for (int b = 0; b < 5; ++b) std::printf ("b%d=%.1f ", b + 1, mb.getGainReductionDb (b));
    std::printf ("\n  uitgang RMS / ingang RMS: %.2f dB (verwacht: duidelijk lager door band 1)\n",
                 20 * std::log10 (rms (L, 48000) / rms (ref, 48000)));
    // 3) Stabiliteit bij extreme instellingen en NaN-check
    mb.prepare (sr, 2);
    for (int b = 0; b < 5; ++b) mb.setBand (b, { -60.0f, 20.0f, 1.0f, 20.0f, 12.0f });
    float mx = 0; bool bad = false;
    for (int i = 0; i < N; i += 512)
    {
        std::vector<float> a (512), c (512);
        for (int k = 0; k < 512; ++k) a[k] = c[k] = (float) (((i + k) * 7919) % 2000) / 1000.0f - 1.0f;
        float* p[2] = { a.data(), c.data() }; mb.process (p, 2, 512);
        for (float v : a) { if (!std::isfinite (v)) bad = true; mx = std::max (mx, std::abs (v)); }
    }
    std::printf ("Extreme instellingen: NaN/inf=%s, piek=%.2f\n", bad ? "JA" : "nee", mx);
}
