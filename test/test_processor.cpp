// End-to-end test van de volledige plugin-keten (BroadcastProcessor::processBlock),
// zonder host. Bouwen: cmake -B build -DBP_BUILD_TESTS=ON && cmake --build build --target BroadcastProcessorTest
#include <juce_gui_basics/juce_gui_basics.h>
#include "../Source/PluginProcessor.h"
#include "rds_decode.h"
#include <cstdio>
#include <random>

namespace
{
int fails = 0;

void check (const char* what, bool ok, const juce::String& detail = {})
{
    if (! ok) ++fails;
    std::printf ("%-60s %s  %s\n", what, ok ? "OK  " : "FOUT", detail.toRawUTF8());
}

void setParam (BroadcastProcessor& p, const char* id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}
float getParam (BroadcastProcessor& p, const char* id) { return p.apvts.getRawParameterValue (id)->load(); }

void configure (BroadcastProcessor& p, double sr, int block)
{
    p.setRateAndBufferSizeDetails (sr, block);
    p.prepareToPlay (sr, block);
}

void run (BroadcastProcessor& p, std::vector<float>& L, std::vector<float>& R, int block)
{
    juce::MidiBuffer midi;
    for (size_t i = 0; i < L.size(); i += (size_t) block)
    {
        const int n = (int) std::min<size_t> ((size_t) block, L.size() - i);
        juce::AudioBuffer<float> b (2, n);
        for (int k = 0; k < n; ++k) { b.setSample (0, k, L[i + (size_t) k]); b.setSample (1, k, R[i + (size_t) k]); }
        p.processBlock (b, midi);
        for (int k = 0; k < n; ++k) { L[i + (size_t) k] = b.getSample (0, k); R[i + (size_t) k] = b.getSample (1, k); }
    }
}

// alleen limiter actief, ceiling op 0 dB: de keten hoort dan transparant te zijn
void onlyLimiter (BroadcastProcessor& p)
{
    for (auto* id : { bp::ids::agcEnable, bp::ids::mbEnable, bp::ids::excEnable, bp::ids::stEnable, bp::ids::clipEnable })
        setParam (p, id, 0.0f);
    setParam (p, bp::ids::ceiling, 0.0f);
}

std::vector<float> sine (double sr, double f, double a, double seconds)
{
    std::vector<float> v ((size_t) (sr * seconds));
    for (size_t i = 0; i < v.size(); ++i) v[i] = (float) (a * std::sin (2 * M_PI * f * (double) i / sr));
    return v;
}

// "muziek": bas + middentonen + hoge tonen + ruis, met trage niveau-modulatie
std::vector<float> program (double sr, double seconds, unsigned seed, double amp)
{
    std::mt19937 rng (seed); std::normal_distribution<float> nd (0.0f, 1.0f);
    std::vector<float> v ((size_t) (sr * seconds));
    for (size_t i = 0; i < v.size(); ++i)
    {
        const double t = (double) i / sr, env = 0.55 + 0.45 * std::sin (2 * M_PI * 0.4 * t);
        v[i] = (float) (amp * env * (0.45 * std::sin (2 * M_PI * 55 * t) + 0.25 * std::sin (2 * M_PI * 440 * t)
                                   + 0.15 * std::sin (2 * M_PI * 3300 * t) + 0.10 * (double) nd (rng)));
    }
    return v;
}

// grof "spraak"-signaal: 110 Hz stembandtoon met formanten, lettergreep-envelop 3,5 Hz met pauzes
std::vector<float> speechLike (double sr, double seconds, double amp)
{
    std::vector<float> v ((size_t) (sr * seconds));
    const double formants[3] = { 600.0, 1500.0, 2800.0 }, widths[3] = { 250.0, 400.0, 600.0 }, gains[3] = { 1.0, 0.6, 0.3 };
    for (size_t i = 0; i < v.size(); ++i)
    {
        const double t = (double) i / sr;
        const double syl = std::max (0.0, std::sin (2 * M_PI * 3.5 * t)) * (std::fmod (t, 2.0) < 1.6 ? 1.0 : 0.0);
        double x = 0.0;
        for (int h = 1; h <= 40; ++h)
        {
            const double fh = 110.0 * h; double w = 0.0;
            for (int k = 0; k < 3; ++k) w += gains[k] * std::exp (-0.5 * std::pow ((fh - formants[k]) / widths[k], 2.0));
            x += w * std::sin (2 * M_PI * fh * t) / std::sqrt ((double) h);
        }
        v[i] = (float) (amp * syl * x * 0.35);
    }
    return v;
}

double goertzel (const std::vector<float>& x, double f, double sr, size_t from, size_t to = (size_t) -1)
{
    if (to > x.size()) to = x.size();
    double re = 0, im = 0; const size_t n = to - from;
    for (size_t i = 0; i < n; ++i) { const double w = 2 * M_PI * f * (double) i / sr; re += x[from + i] * std::cos (w); im += x[from + i] * std::sin (w); }
    return 2.0 * std::sqrt (re * re + im * im) / (double) n;
}

bool allFinite (const std::vector<float>& v) { for (float x : v) if (! std::isfinite (x)) return false; return true; }
float peakOf (const std::vector<float>& v) { float m = 0; for (float x : v) m = std::max (m, std::abs (x)); return m; }
double maxDiff (const std::vector<float>& a, const std::vector<float>& b) { double m = 0; for (size_t i = 0; i < a.size(); ++i) m = std::max (m, (double) std::abs (a[i] - b[i])); return m; }
const float ceilingLin = std::pow (10.0f, -1.0f / 20.0f);   // default ceiling -1 dB
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 48000;

    std::printf ("== 1. Latency: gemeld vs gemeten ==\n");
    {
        BroadcastProcessor p; configure (p, sr, 512); onlyLimiter (p);
        std::vector<float> L ((size_t) sr, 0.0f), R = L; L[2000] = 0.3f; R[2000] = 0.3f;
        run (p, L, R, 480);
        size_t pos = 0; float mx = 0; for (size_t i = 0; i < L.size(); ++i) if (std::abs (L[i]) > mx) { mx = std::abs (L[i]); pos = i; }
        const int measured = (int) pos - 2000;
        check ("gemeten latency == gemelde latency (+-1)", std::abs (measured - p.getLatencySamples()) <= 1,
               "gemeld " + juce::String (p.getLatencySamples()) + ", gemeten " + juce::String (measured) + " samples");
    }

    std::printf ("\n== 2. Transparantie (alleen limiter, ceiling 0 dB) ==\n");
    for (double f : { 100.0, 1000.0, 10000.0, 18000.0 })
    {
        BroadcastProcessor p; configure (p, sr, 512); onlyLimiter (p);
        auto L = sine (sr, f, 0.3, 1.0), R = L; run (p, L, R, 480);
        const double dB = 20 * std::log10 (goertzel (L, f, sr, (size_t) sr / 2) / 0.3);
        check (("doorlaat " + juce::String ((int) f) + " Hz binnen 0,05 dB").toRawUTF8(), std::abs (dB) < 0.05, juce::String (dB, 3) + " dB");
    }

    std::printf ("\n== 3. Volledige default-keten op hard programma ==\n");
    {
        BroadcastProcessor p; configure (p, sr, 512);
        auto L = program (sr, 6, 1, 1.6), R = L; run (p, L, R, 480);
        check ("uitgang eindig (geen NaN/inf)", allFinite (L) && allFinite (R));
        check ("piek <= ceiling (-1 dB)", peakOf (L) <= ceilingLin + 1e-6f && peakOf (R) <= ceilingLin + 1e-6f,
               "piek " + juce::String (juce::Decibels::gainToDecibels (std::max (peakOf (L), peakOf (R))), 2) + " dBFS");
        check ("mono blijft mono (L == R)", maxDiff (L, R) < 1e-5, "max verschil " + juce::String (maxDiff (L, R), 8));
        check ("geluid komt door (niet stil)", peakOf (L) > 0.1f);
    }

    std::printf ("\n== 4. Stereo-programma, +12 dB input ==\n");
    {
        BroadcastProcessor p; configure (p, sr, 512); setParam (p, bp::ids::inputGain, 12.0f);
        auto L = program (sr, 6, 2, 0.9), R = program (sr, 6, 3, 0.9); run (p, L, R, 480);
        check ("piek <= ceiling", peakOf (L) <= ceilingLin + 1e-6f && peakOf (R) <= ceilingLin + 1e-6f);
        check ("uitgang eindig", allFinite (L) && allFinite (R));
        check ("kanalen blijven verschillend", maxDiff (L, R) > 0.01);
    }

    std::printf ("\n== 5. Resultaat onafhankelijk van buffergrootte (480 vs 1237, > prepare-blok) ==\n");
    {
        auto in = program (sr, 4, 4, 1.2);
        BroadcastProcessor a, b; configure (a, sr, 512); configure (b, sr, 512);
        auto aL = in, aR = in, bL = in, bR = in;
        run (a, aL, aR, 480); run (b, bL, bR, 1237);
        check ("buffer 480 == buffer 1237 (max verschil < 1e-4)", maxDiff (aL, bL) < 1e-4 && maxDiff (aR, bR) < 1e-4,
              "max verschil " + juce::String (maxDiff (aL, bL), 8));
        auto cL = in, cR = in; BroadcastProcessor c; configure (c, sr, 512); run (c, cL, cR, 37);
        check ("buffer 37 == buffer 480 (max verschil < 1e-4)", maxDiff (aL, cL) < 1e-4, "max verschil " + juce::String (maxDiff (aL, cL), 8));
    }

    std::printf ("\n== 6. Blokken in/uitschakelen tijdens het draaien ==\n");
    {
        BroadcastProcessor p; configure (p, sr, 512);
        std::mt19937 rng (7); std::vector<float> outAll;
        bool finite = true; float pk = 0;
        for (int blk = 0; blk < 60; ++blk)
        {
            for (auto* id : { bp::ids::agcEnable, bp::ids::mbEnable, bp::ids::excEnable, bp::ids::stEnable, bp::ids::clipEnable })
                if (rng() % 4 == 0) setParam (p, id, (float) (rng() % 2));
            if (blk % 7 == 0) setParam (p, bp::ids::width, (float) (rng() % 201));
            if (blk % 5 == 0) setParam (p, bp::ids::monoBelow, (float) (20 + rng() % 281));
            auto L = program (sr, 0.05, 10 + (unsigned) blk, 1.4), R = L; run (p, L, R, 480);
            finite = finite && allFinite (L) && allFinite (R); pk = std::max ({ pk, peakOf (L), peakOf (R) });
        }
        check ("60 blokken met wisselende schakelaars: eindig", finite);
        check ("... en piek <= ceiling", pk <= ceilingLin + 1e-6f, juce::String (pk, 4));
    }

    std::printf ("\n== 7. Multiband werkt (60 Hz-bas, AGC uit) ==\n");
    {
        BroadcastProcessor p; configure (p, sr, 512); setParam (p, bp::ids::agcEnable, 0.0f);
        auto L = sine (sr, 60.0, 0.5, 2.0), R = L; run (p, L, R, 480);
        const float gr1 = p.multiband.getGainReductionDb (0), gr4 = p.multiband.getGainReductionDb (3);
        check ("band 1 comprimeert", gr1 < -1.0f, "GR band 1 = " + juce::String (gr1, 1) + " dB");
        check ("band 4 blijft ongemoeid", gr4 > -0.5f, "GR band 4 = " + juce::String (gr4, 1) + " dB");
    }

    std::printf ("\n== 8. Loudness-meter in de keten ==\n");
    {
        BroadcastProcessor p; configure (p, sr, 512); onlyLimiter (p);
        auto L = sine (sr, 997.0, 0.1, 6.0), R = L; run (p, L, R, 480);
        check ("momentary = -20,0 LUFS (+-0,1)", std::abs (p.loudness.getMomentary() + 20.0f) < 0.1f, juce::String (p.loudness.getMomentary(), 2));
        check ("integrated = -20,0 LUFS (+-0,2)", std::abs (p.loudness.getIntegrated() + 20.0f) < 0.2f, juce::String (p.loudness.getIntegrated(), 2));
        p.loudness.requestReset();
        auto L2 = sine (sr, 997.0, 0.1, 1.0), R2 = L2; run (p, L2, R2, 480);
        check ("na reset weer correct", std::abs (p.loudness.getIntegrated() + 20.0f) < 0.3f, juce::String (p.loudness.getIntegrated(), 2));
    }

    std::printf ("\n== 9. Presets en plugin-state ==\n");
    {
        BroadcastProcessor p; configure (p, sr, 512);
        setParam (p, bp::ids::width, 150.0f); setParam (p, bp::ids::bassAmt, 55.0f); setParam (p, bp::xoId (1).toRawUTF8(), 640.0f);
        check ("preset opslaan", p.presets.save ("e2e_tmp_preset"));
        setParam (p, bp::ids::width, 100.0f); setParam (p, bp::ids::bassAmt, 0.0f);
        check ("preset laden", p.presets.load ("e2e_tmp_preset"));
        check ("waarden hersteld", std::abs (getParam (p, bp::ids::width) - 150.0f) < 0.6f && std::abs (getParam (p, bp::ids::bassAmt) - 55.0f) < 0.6f
                                   && std::abs (getParam (p, "xo2") - 640.0f) < 1.5f,
               "width " + juce::String (getParam (p, bp::ids::width), 1) + ", bass " + juce::String (getParam (p, bp::ids::bassAmt), 1));
        check ("preset in lijst", p.presets.getPresetNames().contains ("e2e_tmp_preset"));
        p.presets.getFolder().getChildFile ("e2e_tmp_preset.xml").deleteFile();

        juce::MemoryBlock blob; p.getStateInformation (blob);
        BroadcastProcessor q; configure (q, sr, 512); q.setStateInformation (blob.getData(), (int) blob.getSize());
        // p staat nu op de waarden uit de geladen preset; q moet die na setStateInformation exact overnemen
        bool same = true; juce::String diff;
        for (auto* prm : p.getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
            {
                const float a = p.apvts.getRawParameterValue (r->paramID)->load();
                const float b = q.apvts.getRawParameterValue (r->paramID)->load();
                if (std::abs (a - b) > 1e-3f) { same = false; diff += r->paramID + " (" + juce::String (a) + " vs " + juce::String (b) + ") "; }
            }
        check ("state round-trip: alle parameters identiek", same,
              "width " + juce::String (getParam (q, bp::ids::width), 1) + ", bass " + juce::String (getParam (q, bp::ids::bassAmt), 1)
              + ", xo2 " + juce::String (getParam (q, "xo2"), 0) + " " + diff);
    }

    std::printf ("\n== 10. Andere samplerates en kleine buffers ==\n");
    for (double rate : { 44100.0, 96000.0 })
        for (int block : { 64, 480 })
        {
            BroadcastProcessor p; configure (p, rate, block);
            auto L = program (rate, 3, 5, 1.5), R = L; run (p, L, R, block);
            const juce::String tag = juce::String ((int) rate) + " Hz / buffer " + juce::String (block);
            check (("eindig, piek <= ceiling, mono blijft mono @ " + tag).toRawUTF8(),
                   allFinite (L) && peakOf (L) <= ceilingLin + 1e-6f && maxDiff (L, R) < 1e-5,
                   "latency " + juce::String (p.getLatencySamples()) + " samples");
        }

    std::printf ("\n== 11. Factory presets (%d) ==\n", (int) bp::factory::all().size());
    {
        const auto& list = bp::factory::all();
        check ("aantal factory presets = 28", list.size() == 28, juce::String ((int) list.size()));
        juce::StringArray names; for (auto& sp : list) names.add (sp.name);
        names.removeDuplicates (false);
        check ("namen uniek", names.size() == (int) list.size());

        std::printf ("%-8s %-24s %9s %9s %10s %s\n", "cat", "preset", "LUFS(I)", "piek dBFS", "GR b1/b3/b5", "(testsignaal)");
        bool allOk = true;
        for (size_t i = 0; i < list.size(); ++i)
        {
            const auto& sp = list[i];
            BroadcastProcessor p; configure (p, sr, 512);
            check ((juce::String ("laden: ") + sp.name).toRawUTF8(), p.presets.loadFactory ((int) i)
                   && std::abs (getParam (p, bp::ids::ceiling) - sp.ceiling) < 0.06f && std::abs (getParam (p, bp::ids::width) - sp.width) < 0.6f
                   && std::abs (getParam (p, "b3_ratio") - sp.band[2].ratio) < 0.06f && (getParam (p, bp::ids::agcEnable) > 0.5f) == sp.agc);
            const bool speech = juce::String (sp.category) == "Speech";
            auto L = speech ? speechLike (sr, 8.0, 0.9) : program (sr, 8.0, 21, 0.9), R = L;
            run (p, L, R, 480);
            const float ceilLin = juce::Decibels::decibelsToGain (sp.ceiling);
            const bool ok = allFinite (L) && allFinite (R) && peakOf (L) <= ceilLin + 1e-6f && maxDiff (L, R) < 1e-5;
            allOk = allOk && ok;
            std::printf ("%-8s %-24s %9.1f %9.2f %4.1f/%4.1f/%4.1f  %s%s\n", sp.category, sp.name, p.loudness.getIntegrated(),
                         juce::Decibels::gainToDecibels (peakOf (L)), p.multiband.getGainReductionDb (0), p.multiband.getGainReductionDb (2),
                         p.multiband.getGainReductionDb (4), speech ? "spraak" : "muziek", ok ? "" : "   <-- FOUT");
        }
        check ("alle presets: eindig, piek <= eigen ceiling, mono blijft mono", allOk);
    }

    std::printf ("\n== 12. FM / MPX / RDS in de volledige plugin ==\n");
    {
        auto setChoice = [] (BroadcastProcessor& p, const char* id, int index) { setParam (p, id, (float) index); };
        const double hs = 192000.0;

        // ---- MPX-uitgang @ 192 kHz ----
        BroadcastProcessor ref; configure (ref, hs, 512);
        BroadcastProcessor p; configure (p, hs, 512);
        setParam (p, bp::ids::fmEnable, 1.0f); setParam (p, bp::ids::fmMpxOut, 1.0f); setChoice (p, bp::ids::fmPreEmph, 0);
        setParam (p, bp::ids::fmRdsOn, 1.0f); setParam (p, bp::ids::fmRds, 4.0f);
        p.apvts.state.setProperty (bp::ids::rdsPiProp, "8A5C", nullptr);
        p.apvts.state.setProperty (bp::ids::rdsPsProp, "AALDONK", nullptr);
        p.apvts.state.setProperty (bp::ids::rdsRtProp, "Plugin test RadioText", nullptr);
        configure (p, hs, 512);   // opnieuw voorbereiden: FM-stage start schoon, latency wordt opnieuw gemeld
        check ("MPX-modus meldt extra latency (FM-filter + FM-limiter)", p.getLatencySamples() > ref.getLatencySamples(),
               juce::String (p.getLatencySamples()) + " vs " + juce::String (ref.getLatencySamples()) + " samples");

        const size_t N = (size_t) (hs * 6.0);
        auto L = program (hs, 6.0, 31, 0.8), R = program (hs, 6.0, 32, 0.8);
        run (p, L, R, 480);
        check ("MPX-uitgang eindig en piek <= 100 % (75 kHz)", allFinite (L) && peakOf (L) <= 1.0f + 1e-6f, "piek " + juce::String (peakOf (L), 4));
        check ("beide uitgangskanalen dragen dezelfde MPX", maxDiff (L, R) < 1e-7f);
        const double pil = goertzel (L, 19000.0, hs, (size_t) hs, N);
        check ("pilot 19 kHz = 9 % (+-0,5)", std::abs (pil - 0.09) < 0.005, juce::String (pil, 4));

        const auto lp = bp::kaiserLowpass (2500.0, 4500.0, 60.0, hs); bp::Fir f; f.set (lp);
        std::vector<double> bb (N);
        for (size_t i = 0; i < N; ++i) bb[i] = f.tick (2.0 * L[i] * std::cos (2 * M_PI * 57000.0 * (double) i / hs));
        const double Ts = 8.0 / 19000.0; std::vector<int> syms;
        for (int j = 0;; ++j) { const double idx = ((double) j + 4.0) * Ts * hs + f.getLatency(); if (idx >= (double) N - 1) break; syms.push_back (bb[(size_t) std::lround (idx)] > 0 ? 1 : 0); }
        std::vector<int> bits; int dprev = 0;
        for (size_t k = 0; k + 1 < syms.size(); k += 2) { const int D = syms[k] > syms[k + 1] ? 1 : 0; bits.push_back (D ^ dprev); dprev = D; }
        auto d = decodeBits (bits);
        check ("RDS uit de plugin-uitvoer gedecodeerd (sync + checkwoorden)", d.ok && d.badBlocks == 0,
               juce::String (d.groups) + " groepen, " + juce::String (d.badBlocks) + " foute blokken");
        check ("PI = 8A5C, PS = 'AALDONK '", d.pi == 0x8A5C && d.ps == "AALDONK ", juce::String (d.ps));
        check ("RadioText uit state", cutRt (d.rt) == "Plugin test RadioText", juce::String (cutRt (d.rt)));
        check ("PTY = 10 (Pop Music) en klok (4A) aanwezig", d.pty == 10 && d.mjd > 60000, "MJD " + juce::String (d.mjd));

        // ---- Monitor-modus @ 48 kHz: audio ongewijzigd, MPX-meters actief ----
        BroadcastProcessor off; configure (off, sr, 512);
        BroadcastProcessor mon; configure (mon, sr, 512);
        setParam (mon, bp::ids::fmEnable, 1.0f); setParam (mon, bp::ids::fmMpxOut, 1.0f); setParam (mon, bp::ids::fmRdsOn, 1.0f);
        auto in = program (sr, 5.0, 41, 0.8);
        auto oL = in, oR = in, mL = in, mR = in;
        run (off, oL, oR, 480); run (mon, mL, mR, 480);
        check ("48 kHz-host: MPX-uitgang niet mogelijk -> audio bit-identiek aan FM uit", maxDiff (oL, mL) == 0.0 && maxDiff (oR, mR) == 0.0);
        check ("intern MPX-rate 192 kHz (4x oversampling)", mon.getFmFactorLog2() == 2 && std::abs (mon.getFmRate() - 192000.0) < 1.0,
               juce::String (mon.getFmRate(), 0) + " Hz");
        std::vector<float> ring (8192); mon.copyLatestMpx (ring.data(), 8192);
        const double mp = goertzel (ring, 19000.0, mon.getFmRate(), 0, ring.size());
        check ("monitor: pilot zichtbaar in de MPX-ring (9 % +-1)", std::abs (mp - 0.09) < 0.01, juce::String (mp, 4));
        check ("monitor: deviatie- en vermogensmeters actief", mon.fm.takePeakDeviationKHz() > 5.0f && mon.fm.getPowerDbr1s() > -60.0f,
               juce::String (mon.fm.getPowerDbr1s(), 1) + " dBr");

        // ---- MPX-vermogensbegrenzer in de plugin ----
        {
            BroadcastProcessor pl; configure (pl, hs, 512);
            setParam (pl, bp::ids::fmEnable, 1.0f); setParam (pl, bp::ids::fmDrive, 12.0f);
            setParam (pl, bp::ids::fmPowerLimOn, 1.0f); setParam (pl, bp::ids::fmPowerLim, -6.0f);
            auto aL = program (hs, 10.0, 51, 0.9), aR = program (hs, 10.0, 52, 0.9);
            run (pl, aL, aR, 480);
            check ("MPX-vermogensbegrenzer grijpt in bij te hoog vermogen", pl.fm.getPowerLimitReductionDb() > 0.3f,
                   "reductie " + juce::String (pl.fm.getPowerLimitReductionDb(), 2) + " dB, vermogen " + juce::String (pl.fm.getPowerDbr1s(), 1) + " dBr");
            BroadcastProcessor pn; configure (pn, hs, 512);
            setParam (pn, bp::ids::fmEnable, 1.0f); setParam (pn, bp::ids::fmDrive, 12.0f);
            auto bL = program (hs, 10.0, 51, 0.9), bR = program (hs, 10.0, 52, 0.9); run (pn, bL, bR, 480);
            check ("uitgeschakeld: geen reductie", pn.fm.getPowerLimitReductionDb() < 0.01f, juce::String (pn.fm.getPowerLimitReductionDb(), 3));
        }

        // ---- RDS-tekst in state / presets ----
        mon.apvts.state.setProperty (bp::ids::rdsPsProp, "TESTPS", nullptr);
        check ("RDS PS-tekst staat in de state", mon.apvts.state.getProperty (bp::ids::rdsPsProp).toString() == "TESTPS");
        check ("preset met RDS-tekst opslaan", mon.presets.save ("e2e_tmp_rds"));
        mon.apvts.state.setProperty (bp::ids::rdsPsProp, "ANDERS", nullptr);
        check ("preset laden herstelt RDS-tekst", mon.presets.load ("e2e_tmp_rds") && mon.apvts.state.getProperty (bp::ids::rdsPsProp).toString() == "TESTPS");
        mon.presets.getFolder().getChildFile ("e2e_tmp_rds.xml").deleteFile();
        juce::MemoryBlock blob; mon.getStateInformation (blob);
        BroadcastProcessor q; configure (q, sr, 512); q.setStateInformation (blob.getData(), (int) blob.getSize());
        check ("host-state herstelt RDS-tekst en FM-parameters", q.apvts.state.getProperty (bp::ids::rdsPsProp).toString() == "TESTPS"
                                                                  && getParam (q, bp::ids::fmEnable) > 0.5f && getParam (q, bp::ids::fmRdsOn) > 0.5f);
    }

    std::printf ("\n%s (%d fout%s)\n", fails == 0 ? "ALLE TESTS GESLAAGD" : "ER ZIJN FOUTEN", fails, fails == 1 ? "" : "en");
    return fails == 0 ? 0 : 1;
}
