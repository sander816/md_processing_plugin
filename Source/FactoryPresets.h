#pragma once
// 28 factory presets (25 algemene + 3 'Station Styles'). Alle waarden zijn startpunten, gebaseerd op gangbare broadcast-praktijk per
// stijl (niet op het gehoor afgesteld). Elke preset zet ALLE parameters, dus laden is altijd
// reproduceerbaar. Wijzig de waarden hieronder om eigen varianten te maken.
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <vector>
#include "Parameters.h"

namespace bp::factory
{
struct BandSpec { float thresh = -22, ratio = 2.5f, attack = 10, release = 150, gain = 0; };

struct PresetSpec
{
    const char* category = "";
    const char* name = "";
    float inputGain = 0;

    bool agc = true;   float agcTarget = -18, agcRange = 10, agcSpeed = 3, agcGate = -45;
    bool mb = true;    float xo[4] = { 120, 500, 2500, 7500 };
    BandSpec band[5] = { { -22, 2.5f, 30, 300, 0 }, { -22, 2.5f, 20, 200, 0 }, { -22, 2.5f, 10, 150, 0 },
                         { -22, 2.5f, 5, 100, 0 },  { -22, 2.5f, 3, 80, 0 } };
    bool exc = true;   float bass = 20, bassFreq = 100, pres = 20, presFreq = 4000;
    bool st = true;    float width = 100, monoBelow = 20;   // monoBelow 20 = uit
    bool clip = true;  float clipHead = 2, clipSoft = 50;
    float ceiling = -1, limRelease = 80;
};

using A5 = std::array<float, 5>;

namespace detail
{
inline void bands (PresetSpec& s, A5 thr, A5 ratio, A5 atk, A5 rel, A5 gain)
{
    for (int i = 0; i < 5; ++i) s.band[i] = { thr[(size_t) i], ratio[(size_t) i], atk[(size_t) i], rel[(size_t) i], gain[(size_t) i] };
}
inline A5 all (float v) { return { v, v, v, v, v }; }
inline void setXo (PresetSpec& s, float a, float b, float c, float d) { s.xo[0] = a; s.xo[1] = b; s.xo[2] = c; s.xo[3] = d; }
inline void agcSet (PresetSpec& s, float target, float range, float speed, float gate = -45.0f)
{ s.agc = true; s.agcTarget = target; s.agcRange = range; s.agcSpeed = speed; s.agcGate = gate; }

constexpr A5 atkDef { 30, 20, 10, 5, 3 }, relDef { 300, 200, 150, 100, 80 };
}

inline const std::vector<PresetSpec>& all()
{
    using namespace detail;
    static const std::vector<PresetSpec> presets = []
    {
        std::vector<PresetSpec> v;
        auto add = [&v] (const char* cat, const char* name) -> PresetSpec& { v.emplace_back(); v.back().category = cat; v.back().name = name; return v.back(); };

        // ------------------------------------------------------------------ Reference
        { auto& p = add ("Reference", "Transparent");
          agcSet (p, -20, 6, 2, -50); bands (p, all (-26), all (1.5f), { 40, 30, 20, 15, 10 }, { 500, 400, 300, 250, 200 }, all (0));
          p.bass = 0; p.pres = 0; p.clip = false; p.limRelease = 150; }
        { auto& p = add ("Reference", "Safety Limiter Only");
          p.agc = false; p.mb = false; p.exc = false; p.st = false; p.clip = false; p.limRelease = 120; }
        { auto& p = add ("Reference", "Gentle Leveler");
          agcSet (p, -18, 10, 2, -50); bands (p, all (-24), all (1.8f), { 40, 30, 20, 15, 10 }, { 400, 300, 250, 200, 150 }, all (0));
          p.exc = false; p.clip = false; p.limRelease = 120; }

        // ------------------------------------------------------------------ Music
        { auto& p = add ("Music", "Pop / Rock Balanced");
          agcSet (p, -18, 8, 3); p.width = 105; }
        { auto& p = add ("Music", "Warm & Smooth");
          agcSet (p, -19, 8, 2.5f);
          bands (p, { -22, -22, -22, -20, -18 }, all (2.2f), { 40, 30, 15, 8, 5 }, { 400, 300, 250, 200, 150 }, { 1, 1, 0, -1, -1.5f });
          p.bass = 25; p.bassFreq = 90; p.pres = 10; p.presFreq = 3000; p.clipSoft = 70; }
        { auto& p = add ("Music", "Bright & Punchy");
          agcSet (p, -17, 8, 3.5f);
          bands (p, { -22, -22, -23, -24, -24 }, all (3.0f), { 35, 25, 12, 6, 3 }, { 250, 180, 120, 90, 70 }, { 1, 0, 0, 1, 1.5f });
          p.bass = 30; p.pres = 30; p.presFreq = 5000; p.width = 110; p.clipHead = 1.5f; p.clipSoft = 40; p.limRelease = 70; }
        { auto& p = add ("Music", "Loud Commercial");
          agcSet (p, -16, 10, 4);
          bands (p, all (-26), all (4.0f), { 20, 15, 8, 4, 2 }, { 200, 150, 100, 70, 60 }, { 2, 1, 1, 1.5f, 1.5f });
          p.bass = 30; p.pres = 30; p.width = 115; p.clipHead = 3; p.clipSoft = 30; p.limRelease = 50; }

        // ------------------------------------------------------------------ Dance
        { auto& p = add ("Dance", "Techno / Tech House");
          agcSet (p, -16, 8, 3); setXo (p, 100, 400, 2500, 8000);
          bands (p, all (-24), { 4, 3, 3, 3.5f, 3.5f }, { 40, 20, 12, 6, 3 }, { 180, 150, 110, 80, 70 }, { 1.5f, 0, 0, 1, 1 });
          p.bass = 35; p.bassFreq = 80; p.pres = 25; p.presFreq = 5000; p.width = 110; p.monoBelow = 120;
          p.clipHead = 3; p.clipSoft = 30; p.limRelease = 50; }
        { auto& p = add ("Dance", "House / Deep House");
          agcSet (p, -17, 8, 3); setXo (p, 110, 450, 2200, 7000);
          bands (p, all (-23), all (3.0f), { 35, 25, 12, 6, 4 }, { 220, 170, 130, 100, 80 }, { 1, 0, 0, 0, 0.5f });
          p.bass = 30; p.bassFreq = 90; p.pres = 20; p.presFreq = 4500; p.width = 115; p.monoBelow = 100;
          p.clipHead = 2.5f; p.clipSoft = 40; p.limRelease = 60; }
        { auto& p = add ("Dance", "Trance / EDM Festival");
          agcSet (p, -15, 10, 4);
          bands (p, all (-26), all (4.0f), { 30, 15, 8, 4, 2 }, { 160, 120, 90, 70, 60 }, { 2, 0, 0.5f, 1.5f, 2 });
          p.bass = 35; p.bassFreq = 70; p.pres = 35; p.presFreq = 6000; p.width = 130; p.monoBelow = 100;
          p.clipHead = 3.5f; p.clipSoft = 25; p.limRelease = 40; }
        { auto& p = add ("Dance", "Drum & Bass");
          agcSet (p, -16, 8, 3); setXo (p, 90, 350, 2000, 7500);
          bands (p, all (-25), { 4, 3, 3, 3.5f, 3.5f }, { 25, 15, 8, 4, 2 }, { 140, 110, 90, 70, 60 }, { 2, 0, 0, 1, 1 });
          p.bass = 40; p.bassFreq = 60; p.pres = 25; p.presFreq = 5000; p.width = 115; p.monoBelow = 130;
          p.clipHead = 3; p.clipSoft = 30; p.limRelease = 45; }

        // ------------------------------------------------------------------ Speech
        { auto& p = add ("Speech", "Talk Radio");
          agcSet (p, -20, 15, 5, -52); setXo (p, 150, 600, 2500, 6000);
          bands (p, { -28, -26, -26, -26, -26 }, { 2, 3.5f, 3.5f, 3, 2.5f }, { 20, 10, 6, 4, 3 }, { 250, 160, 120, 100, 80 }, { -4, 1, 1.5f, 1, 0 });
          p.bass = 0; p.pres = 30; p.presFreq = 3500; p.width = 60; p.monoBelow = 150; p.clipHead = 2; }
        { auto& p = add ("Speech", "Podcast / Voice-over");
          agcSet (p, -18, 12, 4, -50); setXo (p, 150, 600, 2500, 6000);
          bands (p, all (-25), { 2, 3, 3, 2.5f, 2.5f }, atkDef, relDef, { -3, 1, 1, 1, 0 });
          p.bass = 10; p.pres = 25; p.presFreq = 3500; p.width = 80; p.monoBelow = 120; p.clip = false; p.limRelease = 100; }
        { auto& p = add ("Speech", "News / Clean Speech");
          agcSet (p, -20, 10, 3, -52); setXo (p, 150, 600, 2500, 6000);
          bands (p, all (-27), { 1.8f, 2.5f, 2.5f, 2.2f, 2 }, atkDef, relDef, { -4, 0, 1, 1, 0 });
          p.bass = 0; p.pres = 15; p.presFreq = 4000; p.width = 50; p.monoBelow = 150; p.clipHead = 1; p.clipSoft = 60; p.limRelease = 100; }
        { auto& p = add ("Speech", "Speech + Music Mix");
          agcSet (p, -19, 10, 3.5f);
          bands (p, all (-24), { 2.5f, 3, 3, 2.8f, 2.5f }, atkDef, relDef, { -1, 0.5f, 1, 0.5f, 0 });
          p.bass = 15; p.pres = 25; p.presFreq = 3800; p.width = 90; p.monoBelow = 100; }

        // ------------------------------------------------------------------ FM (aanname: pre-emphasis 50 us zit in zender/Stereo Tool, dus hoog beperkt houden)
        { auto& p = add ("FM", "FM Standard");
          agcSet (p, -18, 8, 3);
          bands (p, all (-23), all (3.0f), atkDef, relDef, { 1, 0, 0, 0, -1.5f });
          p.pres = 8; p.presFreq = 3500; p.width = 95; p.monoBelow = 60; p.clipHead = 1.5f; p.ceiling = -1.5f; p.limRelease = 70; }
        { auto& p = add ("FM", "FM Loud");
          agcSet (p, -16, 10, 4);
          bands (p, all (-26), all (4.0f), { 20, 15, 8, 4, 2 }, { 200, 150, 100, 70, 60 }, { 1.5f, 0.5f, 0.5f, 0, -2.5f });
          p.bass = 25; p.bassFreq = 90; p.pres = 10; p.presFreq = 3500; p.monoBelow = 60; p.clipHead = 2.5f; p.clipSoft = 35;
          p.ceiling = -1.5f; p.limRelease = 50; }
        { auto& p = add ("FM", "FM Smooth Hi-Fi");
          agcSet (p, -19, 6, 2); bands (p, all (-24), all (2.0f), { 40, 30, 20, 15, 10 }, { 500, 400, 300, 250, 200 }, { 0, 0, 0, 0, -1.5f });
          p.bass = 15; p.pres = 5; p.monoBelow = 60; p.clipHead = 1; p.clipSoft = 60; p.ceiling = -2; p.limRelease = 120; }

        // ------------------------------------------------------------------ Genre
        { auto& p = add ("Genre", "Folk / Schlager");
          agcSet (p, -18, 8, 2.5f); setXo (p, 130, 550, 2800, 7500);
          bands (p, all (-22), { 2.2f, 2.5f, 2.8f, 2.5f, 2.2f }, { 35, 25, 15, 8, 5 }, { 300, 220, 160, 120, 100 }, { 0, 0.5f, 1, 0.5f, 0 });
          p.bass = 12; p.pres = 25; p.presFreq = 3500; p.monoBelow = 80; p.clipHead = 1.5f; p.clipSoft = 60; p.limRelease = 100; }
        { auto& p = add ("Genre", "Classical / Acoustic");
          agcSet (p, -20, 4, 0.8f, -55);
          bands (p, all (-30), all (1.4f), { 60, 50, 40, 30, 25 }, { 600, 500, 400, 350, 300 }, all (0));
          p.bass = 0; p.pres = 0; p.clip = false; p.limRelease = 200; }
        { auto& p = add ("Genre", "Hip-Hop / R&B");
          agcSet (p, -16, 8, 3); setXo (p, 100, 400, 2200, 7000);
          bands (p, all (-24), { 4, 3, 3, 3, 3 }, { 35, 20, 10, 5, 3 }, { 200, 160, 120, 90, 80 }, { 1.5f, 0, 1, 0.5f, 0.5f });
          p.bass = 40; p.bassFreq = 60; p.pres = 22; p.monoBelow = 120; p.clipHead = 3; p.clipSoft = 35; p.limRelease = 50; }
        { auto& p = add ("Genre", "Rock / Metal");
          agcSet (p, -16, 8, 3);
          bands (p, all (-24), all (3.5f), { 25, 15, 8, 5, 3 }, { 220, 160, 120, 90, 80 }, { 0, -0.5f, 0.5f, 1, 1 });
          p.bass = 15; p.pres = 30; p.presFreq = 4500; p.width = 110; p.monoBelow = 80; p.clipHead = 3; p.clipSoft = 30; p.limRelease = 55; }
        { auto& p = add ("Genre", "Oldies / Vintage");
          agcSet (p, -19, 8, 2.5f);
          bands (p, all (-23), all (2.5f), atkDef, relDef, { 1, 1, 0, -1.5f, -3 });
          p.pres = 5; p.width = 60; p.monoBelow = 150; p.clipSoft = 60; p.limRelease = 100; }

        // ------------------------------------------------------------------ Stream (ceiling -1,5 dB: marge voor inter-sample overs bij MP3/AAC)
        { auto& p = add ("Stream", "Stream Moderate");
          agcSet (p, -19, 8, 2.5f); bands (p, all (-23), all (2.5f), atkDef, relDef, all (0));
          p.bass = 15; p.pres = 15; p.clipHead = 1.5f; p.clipSoft = 60; p.ceiling = -1.5f; p.limRelease = 100; }
        { auto& p = add ("Stream", "Stream Loud");
          agcSet (p, -17, 10, 3.5f); bands (p, all (-25), all (3.2f), { 25, 18, 9, 5, 3 }, { 220, 170, 120, 90, 70 }, all (0));
          p.bass = 25; p.pres = 25; p.width = 110; p.clipHead = 2.5f; p.clipSoft = 40; p.ceiling = -1.5f; p.limRelease = 60; }

        // ------------------------------------------------------------------ Station Styles
        // INDICATIEF: benaderen het geluidskarakter, het zijn geen officiele instellingen van een zender of fabrikant
        // (die zijn niet openbaar). Bedoeld om van daaruit op het gehoor bij te stellen.
        { auto& p = add ("Station Styles", "Optimod 8500 Style");
          // Vijfbands "processed" geluid: brede AGC-range, dichte multiband-compressie, FM-voorzichtig hoog (pre-emphasis)
          agcSet (p, -17, 14, 4, -50); setXo (p, 120, 500, 2200, 6500);
          bands (p, all (-26), { 3.5f, 4, 4, 4.5f, 4.5f }, { 25, 15, 8, 4, 2 }, { 250, 180, 130, 90, 70 }, { 1.5f, 0.5f, 0.5f, 1, -2 });
          p.bass = 25; p.bassFreq = 90; p.pres = 12; p.presFreq = 4000; p.width = 100; p.monoBelow = 60;
          p.clipHead = 2.5f; p.clipSoft = 35; p.ceiling = -1.5f; p.limRelease = 50; }
        { auto& p = add ("Station Styles", "Radio 538 Style");
          // Commercieel CHR: zeer luid en dicht, strakke punch in de bas, helder, breed stereobeeld
          agcSet (p, -15.5f, 12, 4.5f, -50); setXo (p, 110, 450, 2200, 7500);
          bands (p, all (-27), { 4, 4, 4, 4.5f, 4.5f }, { 30, 15, 8, 4, 2 }, { 170, 130, 95, 70, 55 }, { 2, 0.5f, 1, 1.5f, 0.5f });
          p.bass = 35; p.bassFreq = 80; p.pres = 30; p.presFreq = 5500; p.width = 115; p.monoBelow = 100;
          p.clipHead = 3; p.clipSoft = 25; p.ceiling = -1.5f; p.limRelease = 40; }
        { auto& p = add ("Station Styles", "3FM Style");
          // Publiek pop/alternatief: nog steeds luid, maar opener en dynamischer dan een commercieel CHR-geluid
          agcSet (p, -17.5f, 10, 3, -50);
          bands (p, all (-24), all (3.0f), { 35, 22, 12, 6, 3 }, { 260, 190, 140, 100, 80 }, { 1, 0, 0.5f, 0.5f, 0 });
          p.bass = 28; p.bassFreq = 90; p.pres = 22; p.presFreq = 5000; p.width = 110; p.monoBelow = 80;
          p.clipHead = 2; p.clipSoft = 45; p.ceiling = -1.5f; p.limRelease = 60; }

        return v;
    }();
    return presets;
}

// Zet alle parameters van de APVTS naar de waarden van de preset.
inline void apply (juce::AudioProcessorValueTreeState& s, const PresetSpec& p)
{
    auto set = [&s] (const juce::String& id, float value)
    {
        if (auto* prm = s.getParameter (id))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 (value));
            prm->endChangeGesture();
        }
    };
    set (ids::inputGain, p.inputGain);
    set (ids::agcEnable, p.agc ? 1.0f : 0.0f);  set (ids::agcTarget, p.agcTarget); set (ids::agcRange, p.agcRange);
    set (ids::agcSpeed, p.agcSpeed);            set (ids::agcGate, p.agcGate);
    set (ids::mbEnable, p.mb ? 1.0f : 0.0f);
    for (int i = 0; i < numSplits; ++i) set (xoId (i), p.xo[i]);
    for (int b = 0; b < numBands; ++b)
    {
        set (bandId (b, "thresh"), p.band[b].thresh);   set (bandId (b, "ratio"), p.band[b].ratio);
        set (bandId (b, "attack"), p.band[b].attack);   set (bandId (b, "release"), p.band[b].release);
        set (bandId (b, "gain"), p.band[b].gain);
    }
    set (ids::excEnable, p.exc ? 1.0f : 0.0f);  set (ids::bassAmt, p.bass);   set (ids::bassFreq, p.bassFreq);
    set (ids::presAmt, p.pres);                 set (ids::presFreq, p.presFreq);
    set (ids::stEnable, p.st ? 1.0f : 0.0f);    set (ids::width, p.width);    set (ids::monoBelow, p.monoBelow);
    set (ids::clipEnable, p.clip ? 1.0f : 0.0f); set (ids::clipHeadroom, p.clipHead); set (ids::clipSoft, p.clipSoft);
    set (ids::ceiling, p.ceiling);              set (ids::release, p.limRelease);
}
} // namespace bp::factory
