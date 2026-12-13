#include "../Source/LoudnessMeter.h"
#include <cstdio>
#include <vector>
static void feed (bp::LoudnessMeter& m, double sr, double seconds, double freq, double amp, bool rightOn = true)
{
    const int N = (int) (seconds * sr); static long long t = 0;
    for (int i = 0; i < N; i += 480)
    {
        const int n = std::min (480, N - i); std::vector<float> L ((size_t) n), R ((size_t) n);
        for (int k = 0; k < n; ++k, ++t) { L[(size_t) k] = (float) (amp * std::sin (2 * M_PI * freq * (double) t / sr)); R[(size_t) k] = rightOn ? L[(size_t) k] : 0.0f; }
        const float* p[2] = { L.data(), R.data() }; m.process (p, 2, n);
    }
}
int main()
{
    int fails = 0;
    auto check = [&] (const char* what, double got, double want, double tol)
    { const bool ok = std::abs (got - want) <= tol; if (! ok) ++fails; std::printf ("%-56s %8.2f  (verwacht %.2f +-%.2f) %s\n", what, got, want, tol, ok ? "OK" : "FOUT"); };

    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        char b[96];
        bp::LoudnessMeter m1; m1.prepare (sr, 2); feed (m1, sr, 6, 997, 1.0, false);
        std::snprintf (b, sizeof b, "%.0f Hz: 0 dBFS sinus in 1 kanaal (BS.1770 ref)", sr); check (b, m1.getMomentary(), -3.01, 0.05);
        bp::LoudnessMeter m2; m2.prepare (sr, 2); feed (m2, sr, 6, 997, 0.1);
        std::snprintf (b, sizeof b, "%.0f Hz: -20 dBFS stereo sinus, momentary", sr); check (b, m2.getMomentary(), -20.0, 0.05);
        std::snprintf (b, sizeof b, "%.0f Hz: idem, short-term", sr); check (b, m2.getShortTerm(), -20.0, 0.05);
        std::snprintf (b, sizeof b, "%.0f Hz: idem, integrated", sr); check (b, m2.getIntegrated(), -20.0, 0.1);
    }
    {
        const double sr = 48000; bp::LoudnessMeter m; m.prepare (sr, 2);
        feed (m, sr, 10, 997, 0.1);          // -20 LUFS
        feed (m, sr, 10, 997, 0.001);        // -60 LUFS: onder relatieve gate
        check ("gating: 10 s -20 + 10 s -60 LUFS, integrated", m.getIntegrated(), -20.0, 0.15);
        feed (m, sr, 10, 997, 0.0);          // stilte
        check ("gating: + 10 s stilte, integrated", m.getIntegrated(), -20.0, 0.15);
        check ("stilte: momentary (ondergrens -120)", m.getMomentary(), -120.0, 0.01);
        m.requestReset(); feed (m, sr, 1, 997, 0.1);
        check ("na reset + 1 s signaal: integrated", m.getIntegrated(), -20.0, 0.15);
    }
    {
        const double sr = 48000; bp::LoudnessMeter m; m.prepare (sr, 2);
        feed (m, sr, 10, 997, 0.1); feed (m, sr, 10, 997, 0.4);   // -20 en -8 LUFS
        check ("twee niveaus (-20 / -8 LUFS): integrated", m.getIntegrated(), -10.7, 0.2);
    }
    std::printf ("%s\n", fails == 0 ? "ALLES OK" : "FOUTEN GEVONDEN");
    return fails;
}
