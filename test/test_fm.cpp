#include "../Source/FmProcessor.h"
#include "rds_decode.h"
#include <cstdio>
#include <random>
using namespace bp;
static int fails = 0;
static void check (const char* what, bool ok, const char* extra = "") { if (! ok) ++fails; std::printf ("%-62s %s  %s\n", what, ok ? "OK  " : "FOUT", extra); }
static char buf[256];
static const double PI = 3.14159265358979323846;

// onafhankelijke CRC: lange deling van (woord * x^10) door g(x) = x^10+x^8+x^7+x^5+x^4+x^3+1
static unsigned remainderOf (unsigned word10)
{
    unsigned long v = (unsigned long) word10 << 10;
    for (int bit = 25; bit >= 10; --bit) if ((v >> bit) & 1ul) v ^= (0x5B9ul << (bit - 10));
    return (unsigned) (v & 0x3FF);
}

static double goertzel (const std::vector<float>& x, double f, double sr, size_t from, size_t to)
{
    double re = 0, im = 0; for (size_t i = from; i < to; ++i) { const double w = 2 * PI * f * (double) i / sr; re += x[i] * std::cos (w); im += x[i] * std::sin (w); }
    return 2.0 * std::sqrt (re * re + im * im) / (double) (to - from);
}

int main()
{
    const double SR = 192000;

    std::printf ("== RDS: checkwoorden en groepen ==\n");
    {
        // syndromen zoals gepubliceerd in de open-source gr-rds-decoder: A=383, B=14, C=303, D=663, C'=748
        const unsigned want[5] = { 383, 14, 303, 748, 663 };
        const unsigned offs[5] = { RdsEncoder::offA, RdsEncoder::offB, RdsEncoder::offC, RdsEncoder::offCp, RdsEncoder::offD };
        bool all = true; for (int i = 0; i < 5; ++i) all = all && remainderOf (offs[i]) == want[i];
        check ("offsetwoorden geven de gepubliceerde syndromen (A,B,C,C',D)", all);
        bool selfcheck = true; for (unsigned info = 0; info < 65536; info += 251) selfcheck = selfcheck && remainderOf (RdsEncoder::block26 ((std::uint16_t) info, RdsEncoder::offA) & 0x3FF) == remainderOf (RdsEncoder::crc10 ((std::uint16_t) info) ^ RdsEncoder::offA);
        check ("encoder-CRC == onafhankelijke lange deling", selfcheck);

        RdsEncoder e; RdsEncoder::Settings s; s.pi = 0x8A5C; s.ps = "AALDONK"; s.rt = "Aaldonk Radio - test van de RDS-encoder 105.8 MHz"; s.pty = 10; s.tp = true; s.ms = true; s.stereo = true;
        e.setSettings (s); e.setClock (61000, 13, 37, 4);
        std::vector<int> bits; for (int i = 0; i < 104 * 80; ++i) bits.push_back (e.nextBit());
        auto d = decodeBits (bits);
        check ("groepen decodeerbaar (sync + checkwoorden)", d.ok && d.badBlocks == 0, (std::to_string (d.groups) + " groepen").c_str());
        check ("PI/PTY/TP", d.pi == 0x8A5C && d.pty == 10 && d.tp);
        check ("PS = 'AALDONK '", d.ps == "AALDONK ", d.ps.c_str());
        check ("RadioText", cutRt (d.rt) == s.rt, cutRt (d.rt).c_str());
        check ("klok 4A: MJD 61000, 13:37", d.mjd == 61000 && d.hour == 13 && d.min == 37);
        check ("stereo-flag (DI) gezet", d.stereoFlag);
    }

    std::printf ("\n== RDS via het MPX-signaal (demodulator) ==\n");
    {
        FmProcessor fm; fm.prepare (SR, 4096);
        RdsEncoder::Settings s; s.pi = 0x8A5C; s.ps = "RADIO 1"; s.rt = "Hallo wereld, dit is RDS."; s.pty = 21;
        fm.rds.setSettings (s); fm.rds.setClock (61234, 8, 5, 2);
        FmProcessor::Params p; p.preEmph = 0; p.stereo = true; p.rdsOn = true; p.rds = 0.04f; fm.setParams (p);
        fm.reset();   // zodat de symboolmachine met de nieuwe tekst begint
        const int N = (int) (SR * 5.0);
        std::vector<float> L ((size_t) N), R ((size_t) N), mpx ((size_t) N);
        for (int i = 0; i < N; ++i) { L[(size_t) i] = (float) (0.3 * std::sin (2 * PI * 1000.0 * i / SR)); R[(size_t) i] = (float) (0.3 * std::sin (2 * PI * 1700.0 * i / SR)); }
        for (int i = 0; i < N; i += 4096) { const int n = std::min (4096, N - i); fm.process (L.data() + i, R.data() + i, mpx.data() + i, n); }

        const auto lp = kaiserLowpass (2500.0, 4500.0, 60.0, SR); Fir f; f.set (lp);
        std::vector<double> bb ((size_t) N);
        for (int i = 0; i < N; ++i) bb[(size_t) i] = f.tick (2.0 * mpx[(size_t) i] * std::cos (2 * PI * 57000.0 * i / SR));
        const double Ts = 8.0 / 19000.0; std::vector<int> syms;
        for (int j = 0; ; ++j) { const double idx = ((double) j + 4.0) * Ts * SR + f.getLatency(); if (idx >= N - 1) break; syms.push_back (bb[(size_t) std::lround (idx)] > 0 ? 1 : 0); }
        std::vector<int> bits; int dprev = 0;
        for (size_t k = 0; k + 1 < syms.size(); k += 2) { const int D = syms[k] > syms[k + 1] ? 1 : 0; bits.push_back (D ^ dprev); dprev = D; }
        auto d = decodeBits (bits);
        std::snprintf (buf, sizeof buf, "%d groepen, %d foute blokken", d.groups, d.badBlocks);
        check ("RDS uit de composite gedemoduleerd: sync + checkwoorden", d.ok && d.badBlocks == 0, buf);
        check ("PI/PTY", d.pi == 0x8A5C && d.pty == 21);
        check ("PS = 'RADIO 1 '", d.ps == "RADIO 1 ", d.ps.c_str());
        check ("RadioText", cutRt (d.rt) == s.rt, cutRt (d.rt).c_str());
        check ("klok 08:05, MJD 61234", d.mjd == 61234 && d.hour == 8 && d.min == 5);
        const double amp = goertzel (mpx, 19000.0, SR, (size_t) SR, (size_t) N);
        std::snprintf (buf, sizeof buf, "%.4f (verwacht 0.09)", amp);
        check ("pilot 19 kHz = 9 %", std::abs (amp - 0.09) < 0.003, buf);
    }

    std::printf ("\n== Stereo-encoder: scheiding en mono-compatibiliteit ==\n");
    {
        auto run = [&] (float l, float r, double fl, double fr, double secs, FmProcessor::Params p, std::vector<float>& mpx, std::vector<float>& L, std::vector<float>& R)
        {
            FmProcessor fm; fm.prepare (SR, 4096); fm.setParams (p); fm.reset();
            const int N = (int) (SR * secs); L.resize ((size_t) N); R.resize ((size_t) N); mpx.resize ((size_t) N);
            for (int i = 0; i < N; ++i) { L[(size_t) i] = (float) (l * std::sin (2 * PI * fl * i / SR)); R[(size_t) i] = (float) (r * std::sin (2 * PI * fr * i / SR)); }
            for (int i = 0; i < N; i += 4096) { const int n = std::min (4096, N - i); fm.process (L.data() + i, R.data() + i, mpx.data() + i, n); }
        };
        FmProcessor::Params p; p.preEmph = 0;
        std::vector<float> mpx, L, R;
        run (0.5f, 0.0f, 1000.0, 1000.0, 2.0, p, mpx, L, R);
        const int N = (int) mpx.size(); const auto lp = kaiserLowpass (15000.0, 18500.0, 70.0, SR); Fir fm_, fs_; fm_.set (lp); fs_.set (lp);
        std::vector<float> dl ((size_t) N), dr ((size_t) N);
        for (int i = 0; i < N; ++i)
        {
            const double m = fm_.tick (mpx[(size_t) i]), s = fs_.tick (2.0 * mpx[(size_t) i] * std::sin (4 * PI * 19000.0 * i / SR));
            dl[(size_t) i] = (float) (m + s); dr[(size_t) i] = (float) (m - s);
        }
        const double aL = goertzel (dl, 1000.0, SR, (size_t) SR, (size_t) N), aR = goertzel (dr, 1000.0, SR, (size_t) SR, (size_t) N);
        std::snprintf (buf, sizeof buf, "L %.3f (verwacht 0.50), R %.4f, scheiding %.1f dB", aL, aR, 20 * std::log10 (aR / aL + 1e-12));
        check ("alleen links: L terug, R < -40 dB", std::abs (aL - 0.5) < 0.02 && aR / aL < 0.01, buf);

        run (0.4f, 0.4f, 1000.0, 1000.0, 2.0, p, mpx, L, R);
        const double a38 = goertzel (mpx, 38000.0, SR, (size_t) SR, mpx.size()), a1k = goertzel (mpx, 1000.0, SR, (size_t) SR, mpx.size());
        std::snprintf (buf, sizeof buf, "1 kHz %.3f, 38 kHz %.5f", a1k, a38);
        check ("mono (L=R): geen 38 kHz-zijbanden", a38 < 5e-4 && std::abs (a1k - 0.4) < 0.02, buf);

        p.stereo = false;
        run (0.4f, 0.0f, 1000.0, 1000.0, 2.0, p, mpx, L, R);
        const double mp = goertzel (mpx, 19000.0, SR, (size_t) SR, mpx.size());
        check ("mono-modus: geen pilot", mp < 5e-4);
    }

    std::printf ("\n== Pre-emphasis 50 us ==\n");
    {
        FmProcessor::Params p; p.preEmph = 1; p.stereo = false; p.pilotOn = false;
        for (double f : { 1000.0, 5000.0, 10000.0, 14000.0 })
        {
            FmProcessor fm; fm.prepare (SR, 4096); fm.setParams (p); fm.reset();
            const int N = (int) (SR * 1.0); std::vector<float> L ((size_t) N), mpx ((size_t) N);
            for (int i = 0; i < N; ++i) L[(size_t) i] = (float) (0.05 * std::sin (2 * PI * f * i / SR));
            std::vector<float> R = L;
            for (int i = 0; i < N; i += 4096) { const int n = std::min (4096, N - i); fm.process (L.data() + i, R.data() + i, mpx.data() + i, n); }
            const double got = 20 * std::log10 (goertzel (mpx, f, SR, (size_t) N / 2, (size_t) N) / 0.05);
            const double w = 2 * PI * f; const double want = 20 * std::log10 (std::hypot (1.0, w * 50e-6) / std::hypot (1.0, w * 1.0 / (2 * PI * 100000.0)));
            std::snprintf (buf, sizeof buf, "%.2f dB (analoog %.2f dB)", got, want);
            check ((std::to_string ((int) f) + " Hz volgt de 50 us-curve (+-0,3 dB)").c_str(), std::abs (got - want) < 0.3, buf);
        }
    }

    std::printf ("\n== Veiligheid: hard programma, MPX-vermogen ==\n");
    {
        FmProcessor fm; fm.prepare (SR, 4096);
        RdsEncoder::Settings s; s.rt = "test"; fm.rds.setSettings (s);
        FmProcessor::Params p; p.driveDb = 12.0f; p.rdsOn = true; p.rds = 0.04f; p.mpxLevelDb = 0.0f; fm.setParams (p); fm.reset();
        std::mt19937 rng (3); std::normal_distribution<float> nd (0.0f, 1.0f);
        const int N = (int) (SR * 4.0); std::vector<float> L ((size_t) N), R ((size_t) N), mpx ((size_t) N);
        for (int i = 0; i < N; ++i) { const double t = (double) i / SR; L[(size_t) i] = (float) (0.9 * std::sin (2 * PI * 80 * t) + 0.5 * nd (rng)); R[(size_t) i] = (float) (0.9 * std::sin (2 * PI * 90 * t + 1) + 0.5 * nd (rng)); }
        for (int i = 0; i < N; i += 4096) { const int n = std::min (4096, N - i); fm.process (L.data() + i, R.data() + i, mpx.data() + i, n); }
        float pk = 0; bool fin = true; for (float v : mpx) { pk = std::max (pk, std::abs (v)); fin = fin && std::isfinite (v); }
        std::snprintf (buf, sizeof buf, "piek %.4f (= %.1f kHz), clip-events %lld", pk, pk * 75.0, (long long) fm.getClipEvents());
        check ("MPX-piek <= 100 % (75 kHz) en eindig", fin && pk <= 1.0f + 1e-6f, buf);
        const double pil = goertzel (mpx, 19000.0, SR, (size_t) SR, (size_t) N);
        check ("pilot blijft aanwezig onder hard programma (9 % +-0,5)", std::abs (pil - 0.09) < 0.005, std::to_string (pil).c_str());
        std::snprintf (buf, sizeof buf, "%.1f dBr (60 s) / %.1f dBr (1 s)", fm.getPowerDbr60s(), fm.getPowerDbr1s());
        check ("MPX-vermogen gemeten", fm.getPowerDbr1s() > -30.0f, buf);
    }
    {
        FmProcessor fm; fm.prepare (SR, 4096); FmProcessor::Params p; p.preEmph = 0; p.stereo = false; p.pilotOn = false; fm.setParams (p); fm.reset();
        const double A = 19.0 / 75.0; const int N = (int) (SR * 4.0); std::vector<float> L ((size_t) N), mpx ((size_t) N);
        for (int i = 0; i < N; ++i) L[(size_t) i] = (float) (A * std::sin (2 * PI * 400.0 * i / SR));
        std::vector<float> R = L; for (int i = 0; i < N; i += 4096) { const int n = std::min (4096, N - i); fm.process (L.data() + i, R.data() + i, mpx.data() + i, n); }
        std::snprintf (buf, sizeof buf, "%.2f dBr", fm.getPowerDbr60s());
        check ("referentie: 400 Hz op 19 kHz-zwaai = 0 dBr (ITU-R SM.1268)", std::abs (fm.getPowerDbr60s()) < 0.15f, buf);
    }
    std::printf ("\n== MPX-vermogensbegrenzer (regellus) ==\n");
    {
        // Hard muziekachtig programma; zonder limiter ruim boven 0 dBr, met limiter hoort het 60 s-gemiddelde onder de limiet te landen.
        auto runLoop = [&] (bool on, double limitDbr, double seconds, double amp, std::vector<float>* pwr60Trace, double* redOut)
        {
            FmProcessor fm; fm.prepare (SR, 4096);
            FmProcessor::Params p; p.driveDb = 6.0f; p.powerLimitOn = on; p.powerLimitDbr = (float) limitDbr; fm.setParams (p); fm.reset();
            std::mt19937 rng (11); std::normal_distribution<float> nd (0.0f, 1.0f);
            const int N = (int) (SR * seconds); std::vector<float> L (4096), R (4096), mpx (4096);
            const auto lp = kaiserLowpass (14000.0, 17000.0, 50.0, SR); Fir fl, fr; fl.set (lp); fr.set (lp);
            double t = 0; int done = 0;
            while (done < N)
            {
                const int n = std::min (4096, N - done);
                for (int i = 0; i < n; ++i, t += 1.0 / SR)
                {
                    const double env = 0.6 + 0.4 * std::sin (2 * PI * 0.05 * t);   // trage niveau-golving (20 s)
                    const double base = amp * env * (0.5 * std::sin (2 * PI * 70 * t) + 0.3 * std::sin (2 * PI * 900 * t) + 0.2 * nd (rng));
                    L[(size_t) i] = (float) fl.tick (base); R[(size_t) i] = (float) fr.tick (amp * env * (0.5 * std::sin (2 * PI * 85 * t + 1) + 0.3 * std::sin (2 * PI * 1300 * t) + 0.2 * nd (rng)));
                }
                fm.process (L.data(), R.data(), mpx.data(), n); done += n;
                if (pwr60Trace && done % (int) (SR * 5) < 4096) pwr60Trace->push_back (fm.getPowerDbr60s());
            }
            if (redOut) *redOut = fm.getPowerLimitReductionDb();
            return fm.getPowerDbr60s();
        };
        double red = 0; std::vector<float> trace;
        const float without = runLoop (false, 0.0, 150.0, 0.7, nullptr, nullptr);
        const float with = runLoop (true, 0.0, 150.0, 0.7, &trace, &red);
        std::snprintf (buf, sizeof buf, "zonder: %.2f dBr, met limiter (limiet 0 dBr): %.2f dBr, reductie %.1f dB", without, with, red);
        check ("zonder limiter ligt het programma boven de limiet (testopzet klopt)", without > 1.0f, buf);
        check ("met limiter landt het 60 s-gemiddelde onder 0 dBr (+0,2 dB tolerantie)", with <= 0.2f, buf);
        check ("limiter grijpt niet over (60 s-vermogen niet > 3 dB onder de limiet)", with > -3.0f, buf);
        double mn = 1e9, mx = -1e9; for (size_t i = trace.size() * 2 / 3; i < trace.size(); ++i) { mn = std::min<double> (mn, trace[i]); mx = std::max<double> (mx, trace[i]); }
        std::snprintf (buf, sizeof buf, "laatste deel: %.2f ... %.2f dBr", mn, mx);
        check ("regellus stabiel (geen oscillatie > 1 dB in het laatste derde deel)", mx - mn < 1.0, buf);
        double red2 = 0; runLoop (true, 0.0, 30.0, 0.05, nullptr, &red2);
        std::snprintf (buf, sizeof buf, "reductie %.2f dB", red2);
        check ("stil programma: reductie blijft ~0 dB", red2 < 0.3, buf);
    }
    std::printf ("\n%s (%d fout%s)\n", fails == 0 ? "ALLES OK" : "FOUTEN GEVONDEN", fails, fails == 1 ? "" : "en");
    return fails;
}
