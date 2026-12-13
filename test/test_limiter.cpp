#include "../Source/LookaheadLimiter.h"
#include <cstdio>
#include <random>
int main()
{
    const double sr = 48000; const int N = 48000 * 6; const int blk = 512;
    bp::LookaheadLimiter lim; lim.prepare (sr, 2); lim.setCeilingDb (-1.0f); lim.setReleaseMs (80);
    std::vector<float> L (N), R (N), inL, inR;
    std::mt19937 rng (1); std::normal_distribution<float> nd (0, 0.5f);
    for (int i = 0; i < N; ++i)
    {
        float t = i / sr, amp = (t < 1) ? 0.3f : (t < 3) ? 2.5f : (t < 4) ? 0.3f : 4.0f;
        float s = std::sin (2 * M_PI * 12000.0 * t) * amp;
        L[i] = (t > 4.5) ? nd (rng) * 3 : s;
        R[i] = (t > 4.5) ? nd (rng) * 3 : std::sin (2 * M_PI * 100.0 * t) * amp;
    }
    inL = L; inR = R;
    for (int i = 0; i < N; i += blk)
    {
        int n = std::min (blk, N - i); float* p[2] = { L.data() + i, R.data() + i };
        lim.process (p, 2, n);
    }
    float mx = 0; for (int i = 0; i < N; ++i) mx = std::max ({ mx, std::abs (L[i]), std::abs (R[i]) });
    std::printf ("latency=%d samples  max out=%.5f (ceiling 0.89125)  clamp events=%lld\n",
                 lim.getLatencySamples(), mx, (long long) lim.getClampEvents());
    int d = lim.getLatencySamples(); double err = 0;
    for (int i = 100 + d; i < 40000; ++i) err = std::max (err, (double) std::abs (L[i] - inL[i - d]));
    std::printf ("transparantie onder ceiling (eerste 0.8 s): max fout=%.2e\n", err);
}
