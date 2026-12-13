#include "../Source/HarmonicEnhancer.h"
#include "../Source/StereoEnhancer.h"
#include "../Source/SoftClipper.h"
#include <cstdio>
#include <vector>
static const double SR = 48000;
static double goertzel (const std::vector<float>& x, double f, size_t from)
{
    double re = 0, im = 0; size_t n = x.size() - from;
    for (size_t i = 0; i < n; ++i) { double w = 2 * M_PI * f * (double) i / SR; re += x[from + i] * std::cos (w); im += x[from + i] * std::sin (w); }
    return 2.0 * std::sqrt (re * re + im * im) / (double) n;
}
static double db (double v) { return 20 * std::log10 (v + 1e-12); }
static std::vector<float> sine (double f, double a, int n, double phase = 0) { std::vector<float> v (n); for (int i = 0; i < n; ++i) v[i] = (float) (a * std::sin (2 * M_PI * f * i / SR + phase)); return v; }

int main()
{
    const int N = (int) SR * 2;
    std::printf ("== HarmonicEnhancer ==\n");
    {
        bp::HarmonicEnhancer e; e.prepare (SR, 2);
        auto x = sine (1000, 0.3, N), y = x; float* p[2] = { y.data(), y.data() };
        e.setParams (0, 100, 0, 4000); { auto z = x; float* q[2] = { z.data(), z.data() }; e.process (q, 2, N);
          double err = 0; for (int i = 0; i < N; ++i) err = std::max (err, (double) std::abs (z[i] - x[i])); std::printf ("amount 0: max verschil = %.1e (moet 0)\n", err); }
        for (double a : { 0.3, 0.03 })
        {
            bp::HarmonicEnhancer b; b.prepare (SR, 2); b.setParams (1.0f, 100.0f, 0, 4000);
            auto s = sine (80, a, N); float* q[2] = { s.data(), s.data() }; b.process (q, 2, N);
            std::printf ("bass 80 Hz in = %.2f: grondtoon %.1f dB, 160 Hz %.1f dB, 240 Hz %.1f dB\n", a, db (goertzel (s, 80, N / 2)), db (goertzel (s, 160, N / 2)), db (goertzel (s, 240, N / 2)));
        }
        bp::HarmonicEnhancer c; c.prepare (SR, 2); c.setParams (0, 100, 1.0f, 2000);
        auto s = sine (3000, 0.1, N); float* q[2] = { s.data(), s.data() }; c.process (q, 2, N);
        std::printf ("presence 3 kHz in (100%%, fp 2k): grondtoon verandering %+.2f dB, 9 kHz %.1f dB (grondtoon %.1f dB), 15 kHz %.1f dB\n",
                     db (goertzel (s, 3000, N / 2) / 0.1), db (goertzel (s, 9000, N / 2)), db (goertzel (s, 3000, N / 2)), db (goertzel (s, 15000, N / 2)));
        (void) p;
    }
    std::printf ("\n== StereoEnhancer ==\n");
    {
        bp::StereoEnhancer st; st.prepare (SR);
        auto m = sine (1000, 0.3, N); auto l = m, r = m; float* p[2] = { l.data(), r.data() };
        st.setParams (2.0f, 20.0f); st.process (p, 2, N);
        double err = 0; for (int i = 0; i < N; ++i) err = std::max (err, (double) std::abs (l[i] - m[i])); std::printf ("mono bij width 200%%: verschil = %.1e (moet 0)\n", err);
        auto a = sine (1000, 0.3, N), b = sine (1000, 0.3, N, M_PI); float* q[2] = { a.data(), b.data() };
        st.setParams (0.0f, 20.0f); st.process (q, 2, N);
        err = 0; for (int i = 0; i < N; ++i) err = std::max (err, (double) std::abs (a[i] - b[i])); std::printf ("width 0 => L==R: verschil = %.1e\n", err);
        auto s1 = sine (1000, 0.2, N), s2 = s1; for (auto& v : s2) v = -v; float* w2[2] = { s1.data(), s2.data() };
        st.setParams (2.0f, 20.0f); st.process (w2, 2, N);
        std::printf ("width 200%% op pure side: %.2f -> %.2f (verwacht 0.40)\n", 0.2, goertzel (s1, 1000, N / 2));
        for (double f : { 50.0, 2000.0 })
        {
            bp::StereoEnhancer s; s.prepare (SR); s.setParams (1.0f, 200.0f);
            auto x1 = sine (f, 0.2, N), x2 = x1; for (auto& v : x2) v = -v; float* pp[2] = { x1.data(), x2.data() }; s.process (pp, 2, N);
            std::printf ("bass-mono 200 Hz, side %4.0f Hz: %.1f dB\n", f, db (goertzel (x1, f, N / 2) / 0.2));
        }
    }
    std::printf ("\n== SoftClipper ==\n");
    {
        bp::SoftClipper c; c.setParams (0.8f, 0.5f);
        std::vector<float> x (N); for (int i = 0; i < N; ++i) x[i] = (float) (3.0 * std::sin (2 * M_PI * 200.0 * i / SR));
        auto y = x; float* p[1] = { y.data() }; c.process (p, 1, N);
        float mx = 0; for (float v : y) mx = std::max (mx, std::abs (v));
        std::printf ("piek uit = %.4f (drempel 0.8), reductie meter = %.1f dB\n", mx, c.getReductionDb());
        auto q = sine (200, 0.3, N); auto z = q; float* pz[1] = { z.data() }; c.process (pz, 1, N);
        double err = 0; for (int i = 0; i < N; ++i) err = std::max (err, (double) std::abs (z[i] - q[i])); std::printf ("onder de knie: verschil = %.1e\n", err);
        c.setParams (0.8f, 0.0f); auto h = x; float* ph[1] = { h.data() }; c.process (ph, 1, N);
        float mh = 0; for (float v : h) mh = std::max (mh, std::abs (v)); std::printf ("hard clip (softness 0): piek = %.4f\n", mh);
    }
}
