#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace bp
{
inline constexpr int numBands = 5;
inline constexpr int numSplits = numBands - 1;

namespace ids
{
    inline constexpr auto inputGain = "inputGain";
    inline constexpr auto ceiling   = "ceiling";
    inline constexpr auto release   = "release";
    inline constexpr auto mbEnable  = "mbEnable";
    inline constexpr auto agcEnable = "agcEnable";
    inline constexpr auto agcTarget = "agcTarget";
    inline constexpr auto agcRange  = "agcRange";
    inline constexpr auto agcSpeed  = "agcSpeed";
    inline constexpr auto agcGate   = "agcGate";
    inline constexpr auto excEnable = "excEnable";
    inline constexpr auto bassAmt   = "bassAmt";
    inline constexpr auto bassFreq  = "bassFreq";
    inline constexpr auto presAmt   = "presAmt";
    inline constexpr auto presFreq  = "presFreq";
    inline constexpr auto stEnable  = "stEnable";
    inline constexpr auto width     = "width";
    inline constexpr auto monoBelow = "monoBelow";
    inline constexpr auto clipEnable   = "clipEnable";
    inline constexpr auto clipHeadroom = "clipHeadroom";
    inline constexpr auto clipSoft     = "clipSoft";

    // FM / MPX
    inline constexpr auto fmEnable   = "fmEnable";
    inline constexpr auto fmMpxOut   = "fmMpxOut";
    inline constexpr auto fmDrive    = "fmDrive";
    inline constexpr auto fmPreEmph  = "fmPreEmph";
    inline constexpr auto fmLimRel   = "fmLimRel";
    inline constexpr auto fmMpxLevel = "fmMpxLevel";
    inline constexpr auto fmPowerLimOn = "fmPowerLimOn";
    inline constexpr auto fmPowerLim   = "fmPowerLim";
    inline constexpr auto fmStereo   = "fmStereo";
    inline constexpr auto fmPilotOn  = "fmPilotOn";
    inline constexpr auto fmPilot    = "fmPilot";
    inline constexpr auto fmRdsOn    = "fmRdsOn";
    inline constexpr auto fmRds      = "fmRds";
    inline constexpr auto rdsPty     = "rdsPty";
    inline constexpr auto rdsTp      = "rdsTp";
    inline constexpr auto rdsTa      = "rdsTa";
    inline constexpr auto rdsMs      = "rdsMs";
    inline constexpr auto rdsCt      = "rdsCt";

    // RDS-tekst zit als properties in apvts.state (geen numerieke parameters)
    inline constexpr auto rdsPiProp = "rdsPI";
    inline constexpr auto rdsPsProp = "rdsPS";
    inline constexpr auto rdsRtProp = "rdsRT";

    // per-band parameternamen (zie bandId)
    inline constexpr const char* bandParams[5] = { "thresh", "ratio", "attack", "release", "gain" };
}

inline const juce::StringArray& ptyNames()
{
    static const juce::StringArray names { "None", "News", "Current Affairs", "Information", "Sport", "Education", "Drama", "Culture",
        "Science", "Varied", "Pop Music", "Rock Music", "Easy Listening", "Light Classical", "Serious Classical", "Other Music",
        "Weather", "Finance", "Children's Programmes", "Social Affairs", "Religion", "Phone In", "Travel", "Leisure",
        "Jazz Music", "Country Music", "National Music", "Oldies Music", "Folk Music", "Documentary", "Alarm Test", "Alarm" };
    return names;
}

inline juce::String bandId (int band, const char* name) { return "b" + juce::String (band + 1) + "_" + name; }
inline juce::String xoId (int i)                          { return "xo" + juce::String (i + 1); }

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { ids::inputGain, 1 }, "Input Gain",
        NormalisableRange<float> (-12.0f, 24.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB")));

    layout.add (std::make_unique<AudioParameterBool> (
        ParameterID { ids::mbEnable, 1 }, "Multiband", true));

    layout.add (std::make_unique<AudioParameterBool> (
        ParameterID { ids::agcEnable, 1 }, "AGC", true));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { ids::agcTarget, 1 }, "AGC Target",
        NormalisableRange<float> (-36.0f, -6.0f, 0.1f), -18.0f, AudioParameterFloatAttributes().withLabel ("dB")));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { ids::agcRange, 1 }, "AGC Range",
        NormalisableRange<float> (0.0f, 20.0f, 0.1f), 10.0f, AudioParameterFloatAttributes().withLabel ("dB")));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { ids::agcSpeed, 1 }, "AGC Speed",
        NormalisableRange<float> (0.5f, 20.0f, 0.1f, 0.5f), 3.0f, AudioParameterFloatAttributes().withLabel ("dB/s")));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { ids::agcGate, 1 }, "AGC Gate",
        NormalisableRange<float> (-70.0f, -20.0f, 0.5f), -45.0f, AudioParameterFloatAttributes().withLabel ("dB")));

    // crossovers: niet-overlappende bereiken, dus altijd gesorteerd
    const float xoMin[numSplits] = { 40.0f, 250.0f, 1200.0f, 5000.0f };
    const float xoMax[numSplits] = { 250.0f, 1200.0f, 5000.0f, 12000.0f };
    const float xoDef[numSplits] = { 120.0f, 500.0f, 2500.0f, 7500.0f };
    for (int i = 0; i < numSplits; ++i)
        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { xoId (i), 1 }, "Crossover " + String (i + 1),
            NormalisableRange<float> (xoMin[i], xoMax[i], 1.0f, 0.5f), xoDef[i],
            AudioParameterFloatAttributes().withLabel ("Hz")));

    // per band: lage banden langzamer, hoge banden sneller
    const float atkDef[numBands] = { 30.0f, 20.0f, 10.0f, 5.0f, 3.0f };
    const float relDef[numBands] = { 300.0f, 200.0f, 150.0f, 100.0f, 80.0f };
    for (int b = 0; b < numBands; ++b)
    {
        const String n = "Band " + String (b + 1) + " ";
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "thresh"), 1 }, n + "Threshold",
            NormalisableRange<float> (-60.0f, 0.0f, 0.1f), -22.0f, AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "ratio"), 1 }, n + "Ratio",
            NormalisableRange<float> (1.0f, 20.0f, 0.1f, 0.5f), 2.5f, AudioParameterFloatAttributes().withLabel (":1")));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "attack"), 1 }, n + "Attack",
            NormalisableRange<float> (1.0f, 200.0f, 0.1f, 0.4f), atkDef[b], AudioParameterFloatAttributes().withLabel ("ms")));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "release"), 1 }, n + "Release",
            NormalisableRange<float> (20.0f, 2000.0f, 1.0f, 0.4f), relDef[b], AudioParameterFloatAttributes().withLabel ("ms")));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "gain"), 1 }, n + "Gain",
            NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel ("dB")));
    }

    // enhancer
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::excEnable, 1 }, "Enhancer", true));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::bassAmt, 1 }, "Bass Amount",
        NormalisableRange<float> (0.0f, 100.0f, 1.0f), 20.0f, AudioParameterFloatAttributes().withLabel ("%")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::bassFreq, 1 }, "Bass Frequency",
        NormalisableRange<float> (50.0f, 200.0f, 1.0f), 100.0f, AudioParameterFloatAttributes().withLabel ("Hz")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::presAmt, 1 }, "Presence Amount",
        NormalisableRange<float> (0.0f, 100.0f, 1.0f), 20.0f, AudioParameterFloatAttributes().withLabel ("%")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::presFreq, 1 }, "Presence Frequency",
        NormalisableRange<float> (1500.0f, 10000.0f, 10.0f, 0.5f), 4000.0f, AudioParameterFloatAttributes().withLabel ("Hz")));

    // stereo
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::stEnable, 1 }, "Stereo", true));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::width, 1 }, "Stereo Width",
        NormalisableRange<float> (0.0f, 200.0f, 1.0f), 100.0f, AudioParameterFloatAttributes().withLabel ("%")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::monoBelow, 1 }, "Mono Below",
        NormalisableRange<float> (20.0f, 300.0f, 1.0f, 0.6f), 20.0f,
        AudioParameterFloatAttributes().withLabel ("Hz")
            .withStringFromValueFunction ([] (float v, int) { return v <= 20.5f ? juce::String ("Off") : juce::String ((int) v); })));

    // clipper
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::clipEnable, 1 }, "Clipper", true));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::clipHeadroom, 1 }, "Clip Headroom",
        NormalisableRange<float> (0.0f, 6.0f, 0.1f), 2.0f, AudioParameterFloatAttributes().withLabel ("dB")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::clipSoft, 1 }, "Clip Softness",
        NormalisableRange<float> (0.0f, 100.0f, 1.0f), 50.0f, AudioParameterFloatAttributes().withLabel ("%")));

    // FM / MPX
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::fmEnable, 1 }, "FM Stage", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::fmMpxOut, 1 }, "MPX Output", false));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::fmDrive, 1 }, "FM Drive",
        NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel ("dB")));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::fmPreEmph, 1 }, "Pre-emphasis",
        StringArray { "Off", "50 us (EU)", "75 us (US)" }, 1));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::fmLimRel, 1 }, "FM Limiter Release",
        NormalisableRange<float> (10.0f, 300.0f, 1.0f, 0.5f), 50.0f, AudioParameterFloatAttributes().withLabel ("ms")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::fmMpxLevel, 1 }, "MPX Level",
        NormalisableRange<float> (-12.0f, 0.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel ("dB")));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::fmPowerLimOn, 1 }, "MPX Power Limiter", false));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::fmPowerLim, 1 }, "MPX Power Limit",
        NormalisableRange<float> (-6.0f, 3.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel ("dBr")));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::fmStereo, 1 }, "FM Stereo", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::fmPilotOn, 1 }, "Pilot", true));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::fmPilot, 1 }, "Pilot Level",
        NormalisableRange<float> (5.0f, 12.0f, 0.1f), 9.0f, AudioParameterFloatAttributes().withLabel ("%")));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::fmRdsOn, 1 }, "RDS", false));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::fmRds, 1 }, "RDS Level",
        NormalisableRange<float> (1.0f, 8.0f, 0.1f), 3.5f, AudioParameterFloatAttributes().withLabel ("%")));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::rdsPty, 1 }, "RDS PTY", ptyNames(), 10));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::rdsTp, 1 }, "RDS TP", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::rdsTa, 1 }, "RDS TA", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::rdsMs, 1 }, "RDS Music", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::rdsCt, 1 }, "RDS Clock", true));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { ids::ceiling, 1 }, "Ceiling",
        NormalisableRange<float> (-12.0f, 0.0f, 0.1f), -1.0f,
        AudioParameterFloatAttributes().withLabel ("dBTP")));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { ids::release, 1 }, "Limiter Release",
        NormalisableRange<float> (10.0f, 500.0f, 1.0f, 0.5f), 80.0f,
        AudioParameterFloatAttributes().withLabel ("ms")));

    return layout;
}
} // namespace bp
