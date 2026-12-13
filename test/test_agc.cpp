#include "../Source/AgcLeveler.h"
#include <cstdio>
#include <vector>
int main()
{
    const double sr = 48000;
    bp::AgcLeveler agc; agc.prepare (sr, 2); agc.setParams (-18.0f, 12.0f, 3.0f, -45.0f);
    auto run = [&] (double seconds, double peakDb, const char* what)
    {
        const int N = (int) (seconds * sr);
        const double a = std::pow (10.0, peakDb / 20.0);
        for (int i = 0; i < N; i += 512)
        {
            std::vector<float> L (512), R (512);
            for (int k = 0; k < 512; ++k) L[k] = R[k] = (float) (a * std::sin (2 * M_PI * 1000.0 * (i + k) / sr));
            float* p[2] = { L.data(), R.data() }; agc.process (p, 2, 512);
        }
        std::printf ("%-34s gain = %+6.2f dB\n", what, agc.getGainDb());
    };
    // sinus-piek -21 dBFS = RMS -24 dBFS: hoort +6 dB te krijgen voor target -18
    run (1, -21, "start, -24 dB RMS, na 1 s");
    run (3, -21, "na 4 s (verwacht ~ +6, max)");
    run (10, -21, "na 14 s (verwacht +6)");
    run (3, -3, "luid -6 dB RMS, na 3 s");
    run (6, -3, "na 9 s (verwacht -12 begrensd)");
    run (5, -70, "stilte: gain moet bevriezen");
}
