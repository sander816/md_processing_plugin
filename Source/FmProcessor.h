#pragma once
// FM-stage: pre-emphasis -> FM-limiter -> 15 kHz-laagdoorlaat -> stereo-encoder (19 kHz pilot,
// 38 kHz DSB-SC) -> RDS (57 kHz BPSK, biphase) -> composite (MPX) met veiligheidsclip.
// Draait op MPX-samplerate (>= 128 kHz; 176,4/192 kHz aanbevolen). Geen JUCE-afhankelijkheid.
//
// MPX-vermogensbegrenzer: een trage regellus meet het gemiddelde MPX-vermogen over 20 s (bins van 100 ms) en
// draait het audioniveau NA de FM-limiter terug (max 12 dB) zodra dat boven de limiet komt; bij ruimte loopt de reductie weer terug.
// De loop is bewust langzaam (tijdconstante enkele seconden) omdat het 60 s-gemiddelde zelf ook traag is.
//
// Schaal: MPX 1,0 = 100 % modulatie = 75 kHz zwaai. Pilot en RDS staan als fractie van die 100 %.
// De audio krijgt de resterende ruimte: audioCeil = level * (1 - pilot - rds) * 0,97.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>
#include "Biquad.h"
#include "FirFilter.h"
#include "LookaheadLimiter.h"
#include "RdsEncoder.h"

namespace bp
{
class FmProcessor
{
public:
    struct Params
    {
        float driveDb = 0.0f;
        int   preEmph = 1;            // 0 uit, 1 = 50 us (EU), 2 = 75 us (VS)
        float limReleaseMs = 50.0f;
        float mpxLevelDb = 0.0f;      // 0 dB = 100 % = 75 kHz zwaai
        bool  stereo = true, pilotOn = true;
        float pilot = 0.09f;          // fractie van 75 kHz
        bool  rdsOn = false;
        float rds = 0.035f;           // fractie van 75 kHz (0,035 = 2,6 kHz)
        bool  powerLimitOn = false;   // automatische MPX-vermogensbegrenzing
        float powerLimitDbr = 0.0f;   // doel voor het gemiddelde MPX-vermogen (0 dBr = 19 kHz-zwaai sinus)
    };

    FmProcessor()
    {
        for (int i = 0; i <= 2048; ++i) rcTable[(size_t) i] = rc ((double) i / 256.0 - 4.0);
    }

    RdsEncoder rds;   // alleen vanuit dezelfde thread als process() aanraken

    void prepare (double rate, int maxSamples)
    {
        sr = rate;
        scratchL.assign ((size_t) maxSamples, 0.0f);
        scratchR.assign ((size_t) maxSamples, 0.0f);
        limiter.prepare (sr, 2, 1.5);
        const auto taps = kaiserLowpass (15000.0, 18500.0, 70.0, sr);
        fir[0].set (taps); fir[1].set (taps);
        plSlew = 1.0 - std::exp (-1.0 / (0.05 * sr));
        designPreEmph();
        // 8e-orde Butterworth (4 biquads) op 17 kHz: houdt ultrasone rommel (bv. bij 192 kHz-host) buiten de limiter
        const double qs[4] = { 2.5629, 0.9000, 0.6013, 0.5098 };
        for (int k = 0; k < 4; ++k) preLpf[(size_t) k] = biquadRbj (FilterType::LowPass, 17000.0, qs[k], sr);
        binEnergy.fill (0.0);
        reset();
    }

    void reset()
    {
        limiter.reset(); fir[0].reset(); fir[1].reset();
        emphZ[0] = emphZ[1] = 0.0;
        for (auto& c : preLpfS) for (auto& st : c) st = {};
        phase = 0.0; cycle = 0; dPrev = 0; curSym = 1; a.fill (0.0);
        startSymbol();
        sumSq = 0.0; sumCount = 0; binPos = 0; binsFilled = 0;
        bins100.fill (0.0); pos100 = 0; filled100 = 0; sum100 = 0.0; cnt100 = 0; plGainDb = 0.0; plGainLin = 1.0;
        plReduction.store (0.0f);
        peakDev.store (0.0f); power1s.store (-120.0f); power60s.store (-120.0f);
    }

    void setParams (const Params& p) noexcept
    {
        if (p.preEmph != params.preEmph) { params.preEmph = p.preEmph; designPreEmph(); }
        params = p;
        driveLin = std::pow (10.0, (double) p.driveDb / 20.0);
        levelLin = std::pow (10.0, (double) p.mpxLevelDb / 20.0);
        pilotEff = (p.stereo && p.pilotOn) ? (double) p.pilot : 0.0;
        rdsEff = p.rdsOn ? (double) p.rds : 0.0;
        audioCeil = std::max (0.05, levelLin * (1.0 - pilotEff - rdsEff) * 0.97);
        limiter.setCeilingDb ((float) (20.0 * std::log10 (audioCeil)));
        limiter.setReleaseMs (p.limReleaseMs);
    }

    int getLatencySamples() const noexcept { return fir[0].getLatency() + limiter.getLatencySamples(); }
    double getRate() const noexcept { return sr; }

    float takePeakDeviationKHz() noexcept { return peakDev.exchange (0.0f); }
    float getPowerDbr1s() const noexcept { return power1s.load(); }
    float getPowerDbr60s() const noexcept { return power60s.load(); }
    std::int64_t getClipEvents() const noexcept { return clipEvents; }
    float getLimiterGrDb() const noexcept { return limiter.getGainReductionDb(); }
    float getPowerLimitReductionDb() const noexcept { return plReduction.load(); }

    // n <= maxSamples uit prepare(). inL/inR worden niet gewijzigd.
    void process (const float* inL, const float* inR, float* mpx, int n) noexcept
    {
        const double plTarget = std::pow (10.0, -plGainDb / 20.0);
        float* sl = scratchL.data();
        float* sR = scratchR.data();
        for (int i = 0; i < n; ++i)
        {
            double l = (double) inL[i] * driveLin, r = (double) inR[i] * driveLin;
            if (params.preEmph != 0) { l = emph (l, emphZ[0]); r = emph (r, emphZ[1]); }
            for (size_t k = 0; k < 4; ++k) { l = biquadTick (preLpf[k], preLpfS[0][k], l); r = biquadTick (preLpf[k], preLpfS[1][k], r); }
            sl[i] = (float) l; sR[i] = (float) r;
        }
        float* ch[2] = { sl, sR };
        limiter.process (ch, 2, n);

        const double pilotAmp = pilotEff * levelLin, rdsAmp = rdsEff * levelLin;
        const double inc = 19000.0 / sr, twoPi = 6.283185307179586;
        double blockPeak = 0.0;

        for (int i = 0; i < n; ++i)
        {
            plGainLin += (plTarget - plGainLin) * plSlew;   // vermogensregeling NA de limiter: direct effect op het MPX-vermogen
            const double l = fir[0].tick ((double) sl[i] * plGainLin), r = fir[1].tick ((double) sR[i] * plGainLin);
            const double m = 0.5 * (l + r), s = 0.5 * (l - r);
            const double th = twoPi * phase;

            double out = m;
            if (params.stereo)
            {
                out += s * std::sin (2.0 * th);
                if (pilotEff > 0.0) out += pilotAmp * std::sin (th);
            }
            if (rdsEff > 0.0) out += rdsAmp * baseband() * std::cos (3.0 * th);

            if (out > levelLin)       { out = levelLin;  ++clipEvents; }
            else if (out < -levelLin) { out = -levelLin; ++clipEvents; }
            mpx[i] = (float) out;

            blockPeak = std::max (blockPeak, std::abs (out));
            sumSq += out * out; sum100 += out * out;
            if (++sumCount >= (int) sr) finishSecond();
            if (++cnt100 >= (int) (sr * 0.1)) tickPower();

            phase += inc;
            if (phase >= 1.0)
            {
                phase -= 1.0;
                cycle = (cycle + 1) & 15;
                if ((cycle & 7) == 0) startSymbol();
            }
        }
        peakDev.store (std::max (peakDev.load(), (float) (blockPeak * 75.0)));
    }

private:
    static double rc (double t) noexcept   // raised cosine, roll-off 1 (t in symboolperioden)
    {
        const double pi = 3.14159265358979323846;
        const double at = std::abs (t);
        if (at < 1.0e-9) return 1.0;
        if (std::abs (at - 0.5) < 1.0e-6) return 0.5;
        return std::sin (pi * t) / (pi * t) * std::cos (pi * t) / (1.0 - 4.0 * t * t);
    }

    double baseband() const noexcept
    {
        const double x = (((double) (cycle & 7) + phase) / 8.0) * 256.0;
        const int i0 = (int) x;
        const double fr = x - (double) i0;
        double sum = 0.0;
        for (int m = 0; m < 8; ++m)
        {
            const size_t idx = (size_t) (m * 256 + i0);
            sum += a[(size_t) m] * (rcTable[idx] * (1.0 - fr) + rcTable[idx + 1] * fr);
        }
        return sum;
    }

    void startSymbol() noexcept
    {
        if ((cycle & 15) == 0)
        {
            const int bit = rds.nextBit();
            dPrev ^= bit;                               // differentiele codering
            curSym = dPrev ? 1.0 : -1.0;
            push (curSym);
        }
        else push (-curSym);                            // tweede helft van de biphase-bit
    }
    void push (double v) noexcept { for (int m = 7; m > 0; --m) a[(size_t) m] = a[(size_t) (m - 1)]; a[0] = v; }

    void designPreEmph() noexcept
    {
        if (params.preEmph == 0) return;
        const double t1 = params.preEmph == 1 ? 50.0e-6 : 75.0e-6, t2 = 1.0 / (2.0 * 3.14159265358979323846 * 100000.0);
        const double K = 2.0 * sr;
        const double d = 1.0 + K * t2;
        eb0 = (1.0 + K * t1) / d; eb1 = (1.0 - K * t1) / d; ea1 = (1.0 - K * t2) / d;
    }
    double emph (double x, double& z) const noexcept { const double y = eb0 * x + z; z = eb1 * x - ea1 * y; return y; }

    void tickPower() noexcept
    {
        constexpr double pRef = (19.0 / 75.0) * (19.0 / 75.0) * 0.5;
        bins100[(size_t) pos100] = sum100 / (double) cnt100;
        pos100 = (pos100 + 1) % 200; filled100 = std::min (filled100 + 1, 200);
        sum100 = 0.0; cnt100 = 0;
        if (filled100 < 30) return;   // eerst ~3 s meten voordat de lus ingrijpt

        double avg = 0.0;
        for (int i = 0; i < filled100; ++i) avg += bins100[(size_t) i];
        avg /= (double) filled100;
        const double p20 = 10.0 * std::log10 (avg / pRef + 1.0e-12);

        if (params.powerLimitOn)
        {
            const double err = p20 - ((double) params.powerLimitDbr - 0.3);   // 0,3 dB marge
            if (err > 0.0)       plGainDb += err * 0.008;        // aandraaien
            else if (err < -0.5) plGainDb += err * 0.004;        // loslaten, half zo snel
        }
        else plGainDb -= 0.02;                                    // uit: reductie rustig terug naar 0
        plGainDb = std::clamp (plGainDb, 0.0, 12.0);
        plReduction.store ((float) plGainDb);
    }

    void finishSecond() noexcept
    {
        constexpr double pRef = (19.0 / 75.0) * (19.0 / 75.0) * 0.5;   // 19 kHz-zwaai sinus (ITU-R SM.1268)
        const double ms = sumSq / (double) sumCount;
        binEnergy[(size_t) binPos] = ms;
        binPos = (binPos + 1) % 60; binsFilled = std::min (binsFilled + 1, 60);
        double avg = 0.0; for (int i = 0; i < binsFilled; ++i) avg += binEnergy[(size_t) i];
        avg /= (double) binsFilled;
        power1s.store ((float) (10.0 * std::log10 (ms / pRef + 1.0e-12)));
        power60s.store ((float) (10.0 * std::log10 (avg / pRef + 1.0e-12)));
        sumSq = 0.0; sumCount = 0;
    }

    Params params;
    double sr = 192000.0, driveLin = 1.0, levelLin = 1.0, pilotEff = 0.09, rdsEff = 0.0, audioCeil = 0.8;
    double eb0 = 1, eb1 = 0, ea1 = 0, emphZ[2] = { 0, 0 };
    LookaheadLimiter limiter;
    std::array<Fir, 2> fir;
    std::array<BiquadCoefs, 4> preLpf;
    std::array<std::array<BiquadState, 4>, 2> preLpfS {};
    std::vector<float> scratchL, scratchR;

    double phase = 0.0;
    int cycle = 0, dPrev = 0;
    double curSym = 1.0;
    std::array<double, 8> a {};
    std::array<double, 2049> rcTable {};

    double sumSq = 0.0; int sumCount = 0, binPos = 0, binsFilled = 0;
    std::array<double, 60> binEnergy {};
    double plGainDb = 0.0, plGainLin = 1.0, plSlew = 0.001, sum100 = 0.0;
    int pos100 = 0, filled100 = 0, cnt100 = 0;
    std::array<double, 200> bins100 {};
    std::atomic<float> plReduction { 0.0f };
    std::int64_t clipEvents = 0;
    std::atomic<float> peakDev { 0.0f }, power1s { -120.0f }, power60s { -120.0f };
};
} // namespace bp
