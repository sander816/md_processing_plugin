#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Parameters.h"
#include "AgcLeveler.h"
#include "MultibandCompressor.h"
#include "HarmonicEnhancer.h"
#include "StereoEnhancer.h"
#include "SoftClipper.h"
#include "LoudnessMeter.h"
#include "FmProcessor.h"
#include "LookaheadLimiter.h"
#include "PresetManager.h"

class BroadcastProcessor : public juce::AudioProcessor, private juce::ValueTree::Listener
{
public:
    BroadcastProcessor();
    ~BroadcastProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Broadcast Processor"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    bp::PresetManager presets { apvts };
    bp::AgcLeveler agc;
    bp::MultibandCompressor multiband;
    bp::HarmonicEnhancer enhancer;
    bp::StereoEnhancer stereo;
    bp::SoftClipper clipper;
    bp::LoudnessMeter loudness;   // BS.1770 / EBU R128, gemeten op de uitgang
    bp::LookaheadLimiter limiter;

    // --- metering (audio thread schrijft, editor leest) ---
    struct Meters
    {
        std::array<std::atomic<float>, 2> inPeak {}, outPeak {};   // lineair, editor reset met exchange(0)
        std::atomic<float> inVuDb { -100.0f }, outVuDb { -100.0f }; // dBFS RMS met VU-ballistiek
    } meters;

    // --- FM / MPX ---
    bp::FmProcessor fm;
    int getFmFactorLog2() const noexcept { return fmFactorLog2.load(); }   // 0 = host draait zelf op MPX-samplerate
    double getFmRate() const noexcept    { return fmRate.load(); }
    void copyLatestMpx (float* dst, int count) const noexcept;
    void syncRdsText();   // leest PI/PS/RT uit apvts.state (message-thread)

    // laatste N samples van de uitgang (mono) voor de spectrumweergave
    void copyLatestOutput (float* dst, int count) const noexcept;

private:
    struct BandPtrs { std::atomic<float>* p[5] = {}; };

    std::atomic<float>* inputGainParam = nullptr;
    std::atomic<float>* ceilingParam   = nullptr;
    std::atomic<float>* releaseParam   = nullptr;
    std::atomic<float>* mbEnableParam  = nullptr;
    std::atomic<float>* xoParam[bp::numSplits] = {};
    BandPtrs bandParams[bp::numBands];

    std::atomic<float>* agcEnableParam = nullptr;
    std::atomic<float>* agcTargetParam = nullptr;
    std::atomic<float>* agcRangeParam  = nullptr;
    std::atomic<float>* agcSpeedParam  = nullptr;
    std::atomic<float>* agcGateParam   = nullptr;

    std::atomic<float>* excEnableParam = nullptr; std::atomic<float>* bassAmtParam = nullptr;
    std::atomic<float>* bassFreqParam = nullptr;   std::atomic<float>* presAmtParam = nullptr;
    std::atomic<float>* presFreqParam = nullptr;   std::atomic<float>* stEnableParam = nullptr;
    std::atomic<float>* widthParam = nullptr;      std::atomic<float>* monoBelowParam = nullptr;
    std::atomic<float>* clipEnableParam = nullptr; std::atomic<float>* clipHeadroomParam = nullptr;
    std::atomic<float>* clipSoftParam = nullptr;

    static constexpr int ringSize = 8192;
    std::array<std::atomic<float>, ringSize> ring {};
    std::atomic<int> ringPos { 0 };

    void processFm (juce::AudioBuffer<float>&, int n) noexcept;
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeRedirected (juce::ValueTree&) override;

    std::atomic<float>* fmEnableP = nullptr; std::atomic<float>* fmMpxOutP = nullptr; std::atomic<float>* fmDriveP = nullptr;
    std::atomic<float>* fmPreEmphP = nullptr; std::atomic<float>* fmLimRelP = nullptr; std::atomic<float>* fmMpxLevelP = nullptr;
    std::atomic<float>* fmStereoP = nullptr; std::atomic<float>* fmPilotOnP = nullptr; std::atomic<float>* fmPilotP = nullptr;
    std::atomic<float>* fmPowerLimOnP = nullptr; std::atomic<float>* fmPowerLimP = nullptr;
    std::atomic<float>* fmRdsOnP = nullptr; std::atomic<float>* fmRdsP = nullptr; std::atomic<float>* rdsPtyP = nullptr;
    std::atomic<float>* rdsTpP = nullptr; std::atomic<float>* rdsTaP = nullptr; std::atomic<float>* rdsMsP = nullptr;
    std::atomic<float>* rdsCtP = nullptr;

    std::atomic<int> fmFactorLog2 { 2 };
    std::atomic<double> fmRate { 192000.0 };
    std::unique_ptr<juce::dsp::Oversampling<float>> fmOversampler;
    std::vector<float> fmMpxBuf;
    static constexpr int mpxRingSize = 16384;
    std::array<std::atomic<float>, mpxRingSize> mpxRing {};
    std::atomic<int> mpxRingPos { 0 };
    juce::SpinLock rdsLock;
    bp::RdsEncoder::Settings rdsIncoming;
    bool rdsDirty = false;
    long long lastClockMinute = -1;

    void measure (const juce::AudioBuffer<float>&, std::array<std::atomic<float>, 2>& peaks,
                  std::atomic<float>& vuDb, double& vuState) noexcept;
    void pushRing (const juce::AudioBuffer<float>&) noexcept;

    double vuCoef = 0.0, vuInState = 0.0, vuOutState = 0.0;
    // enhancer + stereo + clipper draaien op 4x samplerate (aliasing onderdrukken)
    juce::dsp::Oversampling<float> oversampler { 2, 2, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true };
    int maxBlock = 512;
    std::atomic<bool> prepared { false };   // processBlock voor prepareToPlay: veilig doorlaten

    bool agcWasOn = true;
    bool mbWasOn = true;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> inGain;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BroadcastProcessor)
};
