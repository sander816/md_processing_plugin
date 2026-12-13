# Broadcast Processor (stap 1–9 + UI + 28 presets + FM/MPX/RDS)

JUCE 8, VST3 + Standalone.

Keten: input gain -> AGC -> 5-bands multiband (LR4) -> bass/presence enhancer -> stereo width/bass-mono
       -> soft clipper -> look-ahead brickwall limiter.
Enhancer, stereo en clipper draaien op 4x samplerate (juce::dsp::Oversampling, linear-phase FIR,
ca. 61 samples extra latency, altijd actief zodat de latency constant blijft).
Loudness-meter (BS.1770 / EBU R128: momentary, short-term, integrated) op de uitgang; RST wist de integrated-waarde.
Crossover-lijnen zijn te verslepen in het spectrum.
UI: spectrum met gekleurde banden en crossover-lijnen, stereo peak-meters, analoge VU-naald,
GR-meters per band, AGC en limiter. Presets (XML in user-appdata).

## Bouwen

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release -j

Eerste configure haalt JUCE 8.0.6 op via FetchContent.
Linux: `sudo apt install libasound2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libgl1-mesa-dev`

## DSP los testen (zonder JUCE)

    g++ -O2 -std=c++20 test/test_limiter.cpp   -o tl && ./tl
    g++ -O2 -std=c++20 test/test_multiband.cpp -o tm && ./tm
    g++ -O2 -std=c++20 test/test_agc.cpp -o ta && ./ta
    g++ -O2 -std=c++20 test/test_enhancers.cpp -o te && ./te
    g++ -O2 -std=c++20 test/test_loudness.cpp -o tld && ./tld
    g++ -O2 -std=c++20 test/test_fm.cpp -o tfm && ./tfm        # incl. RDS-decoder en stereo-demodulator

## Gebruiken in Ableton Live (Windows of macOS)

Live ondersteunt VST3 (64-bit) op Windows en macOS. Een `.vst3` voor die systemen krijg je via GitHub Actions
(`.github/workflows/build.yml`: zet het project in een eigen GitHub-repo, tabblad Actions -> 'Build VST3' -> Run workflow;
download daarna het artifact voor jouw systeem) of door lokaal te bouwen (zie 'Bouwen').

1. Kopieer de hele map `Broadcast Processor.vst3` naar:
   - Windows: `C:\Program Files\Common Files\VST3\`
   - macOS: `/Library/Audio/Plug-Ins/VST3/`
   - macOS na download van GitHub: eerst `xattr -cr "Broadcast Processor.vst3"` (quarantaine weghalen).
2. Live -> Preferences -> Plug-Ins -> Plug-In Sources: 'VST3 System Folders' (Windows: 'Use VST3 Plug-In System Folders') op On, dan Rescan.
3. Plugin staat onder Plug-Ins -> 'Broadcast Processor'; sleep hem als audio-effect op een stereo track of de Master.
4. Live compenseert de gemelde latency (~300 samples @ 48 kHz) automatisch.
5. MPX-uitgang: zet Live (Preferences -> Audio) op 192 kHz en stuur de track naar een uitgang van je 192 kHz-geluidskaart.
   Op lagere samplerates werkt de FM-stage alleen als monitor.

Het tweede venster ('FM / MPX') is nog niet in Live zelf getest.

## FM / MPX / RDS (tweede venster: knop 'FM / MPX' in de header)

Keten: audio -> drive -> pre-emphasis (50/75 us) -> 17 kHz-voorfilter -> FM-limiter -> 15 kHz-FIR (70 dB)
       -> stereo-encoder (19 kHz pilot, 38 kHz DSB-SC) -> RDS (57 kHz) -> veiligheidsclip op MPX-niveau.
Schaal: MPX 1,0 = 100 % = 75 kHz zwaai. Pilot en RDS krijgen hun deel, de audio de rest (+3 % marge).

- MPX-UITGANG (beide uitgangskanalen dragen dezelfde MPX) kan alleen als de host/geluidskaart op 176,4 kHz of
  hoger draait (192 kHz aanbevolen). Op lagere samplerates draait de FM-stage in MONITOR-modus: de audio-uitgang
  blijft ongewijzigd (bit-identiek aan 'FM uit'), spectrum en meters werken wel (intern 4x/2x oversampled).
- MPX-modus voegt de latency van FM-filter + FM-limiter toe; die wordt gemeld bij (her)laden van de plugin.
- Meters: piekdeviatie (kHz), MPX-vermogen 1 s en 60 s in dBr (0 dBr = 19 kHz zwaai, ITU-R SM.1268), limiter-GR.
- MPX-vermogensbegrenzer (POWER LIMIT, limiet -6 .. +3 dBr, standaard uit): trage regellus die het gemiddelde MPX-vermogen
  over 20 s meet en het audioniveau NA de FM-limiter terugdraait (max 12 dB), met 0,3 dB marge. Bij ruimte loopt de reductie
  weer terug. Pilot en RDS blijven staan. De lus is langzaam (tijdconstante enkele seconden): hij regelt het gemiddelde,
  geen pieken. Een zeer hard programma kost dus loudness; de GR-balk 'POWER LIMIT GR' laat zien hoeveel.
- RDS: PI, PS (8), RadioText (64), PTY, TP/TA/Music, kloktijd (4A, 1x per minuut, met UTC-offset). Geen AF-lijst,
  geen EON/RT+/TMC. De tekst staat in de plugin-state (dus ook in presets en projecten). Stel je eigen, geldige PI in.

## Factory presets (28)

Per categorie in het preset-menu; eigen presets komen onder 'User'. Definities: `Source/FactoryPresets.h`.
Het zijn startpunten, gebaseerd op gangbare broadcast-praktijk per stijl en niet op het gehoor afgesteld.

- Reference: Transparent, Safety Limiter Only, Gentle Leveler
- Music: Pop / Rock Balanced, Warm & Smooth, Bright & Punchy, Loud Commercial
- Dance: Techno / Tech House, House / Deep House, Trance / EDM Festival, Drum & Bass
- Speech: Talk Radio, Podcast / Voice-over, News / Clean Speech, Speech + Music Mix
- FM: FM Standard, FM Loud, FM Smooth Hi-Fi (aanname: pre-emphasis zit in zender of Stereo Tool; hoog dus beperkt)
- Genre: Folk / Schlager, Classical / Acoustic, Hip-Hop / R&B, Rock / Metal, Oldies / Vintage
- Stream: Stream Moderate, Stream Loud (ceiling -1,5 dB als marge voor MP3/AAC)
- Station Styles: Optimod 8500 Style, Radio 538 Style, 3FM Style. INDICATIEF: ze benaderen het geluidskarakter
  (resp. vijfbands 'processed' FM-geluid, zeer luid/dicht commercieel CHR, opener publiek pop/alternatief). Het zijn
  geen officiele instellingen: de echte factory presets van Orban en de instellingen van de zenders zijn niet openbaar.

## End-to-end test van de hele plugin (zonder host)

    cmake -B build -DBP_BUILD_TESTS=ON
    cmake --build build --target BroadcastProcessorTest
    ./build/BroadcastProcessorTest_artefacts/Debug/BroadcastProcessorTest

Test o.a.: gemelde vs gemeten latency, transparantie, ceiling/NaN/mono op hard programma, buffergrootte-
onafhankelijkheid, schakelaars tijdens het draaien, multiband-GR, LUFS, presets, host-state, 44,1/48/96 kHz.
(De preset-test schrijft tijdelijk een bestand in de user-appdata map en verwijdert het weer.)

## Structuur

- `Source/LookaheadLimiter.h`     limiter, 240 samples latency @48k, geen JUCE
- `Source/AgcLeveler.h`           langzame leveler, 0 latency, geen JUCE
- `Source/FmProcessor.h`          FM-stage: pre-emphasis, limiter, stereo-encoder, RDS-modulator, MPX-meters
- `Source/RdsEncoder.h`           RDS-groepen 0A/2A/4A + CRC
- `Source/FirFilter.h`            Kaiser-FIR
- `Source/FmWindow.h`             tweede venster (MPX-spectrum, meters, RDS-invoer)
- `Source/LoudnessMeter.h`        BS.1770 K-weighting + gating, geen JUCE
- `Source/HarmonicEnhancer.h`     bass + presence exciter (geen oversampling)
- `Source/StereoEnhancer.h`       M/S width + bass-mono
- `Source/SoftClipper.h`          soft clipper, drempel = ceiling + headroom
- `Source/Biquad.h`               Butterworth-biquads
- `Source/MultibandCompressor.h`  LR4 crossover + 5x compressor, 0 latency, geen JUCE
- `Source/Parameters.h`           parameter-layout (nieuwe blokken hier toevoegen)
- `Source/PresetManager.h`        save/load via APVTS
- `Source/PluginProcessor.*`      keten
- `Source/PluginEditor.*`         UI-layout
- `Source/Gui.h`                  look & feel, level-/GR-/VU-meters
- `Source/SpectrumView.h`         FFT-spectrum (2048, Hann) van de uitgang

VU-referentie: 0 VU = -14 dBFS RMS (`VuMeter::referenceDbfs` in Gui.h).
