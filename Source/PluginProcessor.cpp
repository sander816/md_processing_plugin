#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <chrono>

BroadcastProcessor::BroadcastProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", bp::createLayout())
{
    inputGainParam = apvts.getRawParameterValue (bp::ids::inputGain);
    ceilingParam   = apvts.getRawParameterValue (bp::ids::ceiling);
    releaseParam   = apvts.getRawParameterValue (bp::ids::release);
    mbEnableParam  = apvts.getRawParameterValue (bp::ids::mbEnable);
    agcEnableParam = apvts.getRawParameterValue (bp::ids::agcEnable);
    agcTargetParam = apvts.getRawParameterValue (bp::ids::agcTarget);
    agcRangeParam  = apvts.getRawParameterValue (bp::ids::agcRange);
    agcSpeedParam  = apvts.getRawParameterValue (bp::ids::agcSpeed);
    agcGateParam   = apvts.getRawParameterValue (bp::ids::agcGate);
    excEnableParam = apvts.getRawParameterValue (bp::ids::excEnable);
    bassAmtParam   = apvts.getRawParameterValue (bp::ids::bassAmt);
    bassFreqParam  = apvts.getRawParameterValue (bp::ids::bassFreq);
    presAmtParam   = apvts.getRawParameterValue (bp::ids::presAmt);
    presFreqParam  = apvts.getRawParameterValue (bp::ids::presFreq);
    stEnableParam  = apvts.getRawParameterValue (bp::ids::stEnable);
    widthParam     = apvts.getRawParameterValue (bp::ids::width);
    monoBelowParam = apvts.getRawParameterValue (bp::ids::monoBelow);
    clipEnableParam   = apvts.getRawParameterValue (bp::ids::clipEnable);
    clipHeadroomParam = apvts.getRawParameterValue (bp::ids::clipHeadroom);
    clipSoftParam     = apvts.getRawParameterValue (bp::ids::clipSoft);

    fmEnableP = apvts.getRawParameterValue (bp::ids::fmEnable);   fmMpxOutP = apvts.getRawParameterValue (bp::ids::fmMpxOut);
    fmDriveP = apvts.getRawParameterValue (bp::ids::fmDrive);     fmPreEmphP = apvts.getRawParameterValue (bp::ids::fmPreEmph);
    fmLimRelP = apvts.getRawParameterValue (bp::ids::fmLimRel);   fmMpxLevelP = apvts.getRawParameterValue (bp::ids::fmMpxLevel);
    fmStereoP = apvts.getRawParameterValue (bp::ids::fmStereo);   fmPilotOnP = apvts.getRawParameterValue (bp::ids::fmPilotOn);
    fmPilotP = apvts.getRawParameterValue (bp::ids::fmPilot);     fmRdsOnP = apvts.getRawParameterValue (bp::ids::fmRdsOn);
    fmPowerLimOnP = apvts.getRawParameterValue (bp::ids::fmPowerLimOn); fmPowerLimP = apvts.getRawParameterValue (bp::ids::fmPowerLim);
    fmRdsP = apvts.getRawParameterValue (bp::ids::fmRds);         rdsPtyP = apvts.getRawParameterValue (bp::ids::rdsPty);
    rdsTpP = apvts.getRawParameterValue (bp::ids::rdsTp);         rdsTaP = apvts.getRawParameterValue (bp::ids::rdsTa);
    rdsMsP = apvts.getRawParameterValue (bp::ids::rdsMs);         rdsCtP = apvts.getRawParameterValue (bp::ids::rdsCt);

    for (int i = 0; i < bp::numSplits; ++i)
        xoParam[i] = apvts.getRawParameterValue (bp::xoId (i));

    for (int b = 0; b < bp::numBands; ++b)
        for (int k = 0; k < 5; ++k)
            bandParams[b].p[k] = apvts.getRawParameterValue (bp::bandId (b, bp::ids::bandParams[k]));

    // RDS-tekst bewaren we als properties in de plugin-state
    auto& st = apvts.state;
    if (! st.hasProperty (bp::ids::rdsPiProp)) st.setProperty (bp::ids::rdsPiProp, "8000", nullptr);
    if (! st.hasProperty (bp::ids::rdsPsProp)) st.setProperty (bp::ids::rdsPsProp, "RADIO", nullptr);
    if (! st.hasProperty (bp::ids::rdsRtProp)) st.setProperty (bp::ids::rdsRtProp, "", nullptr);
    syncRdsText();
    st.addListener (this);
}

BroadcastProcessor::~BroadcastProcessor() { apvts.state.removeListener (this); }

void BroadcastProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    agc.prepare (sampleRate, getTotalNumOutputChannels());
    multiband.prepare (sampleRate, getTotalNumOutputChannels());
    maxBlock = juce::jmax (1, samplesPerBlock);
    oversampler.initProcessing ((size_t) maxBlock);
    oversampler.reset();
    const double osRate = sampleRate * (double) oversampler.getOversamplingFactor();
    enhancer.prepare (osRate, getTotalNumOutputChannels());
    stereo.prepare (osRate);
    limiter.prepare (sampleRate, getTotalNumOutputChannels());
    loudness.prepare (sampleRate, getTotalNumOutputChannels());
    // FM/MPX: interne MPX-samplerate >= 128 kHz (host x 1, 2 of 4)
    const int log2 = sampleRate >= 152000.0 ? 0 : (sampleRate >= 76000.0 ? 1 : 2);
    fmFactorLog2.store (log2);
    fmRate.store (sampleRate * (double) (1 << log2));
    if (log2 > 0)
    {
        fmOversampler = std::make_unique<juce::dsp::Oversampling<float>> (2, (size_t) log2,
                            juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
        fmOversampler->initProcessing ((size_t) maxBlock);
        fmOversampler->reset();
    }
    else fmOversampler.reset();
    fm.prepare (fmRate.load(), maxBlock << log2);
    fmMpxBuf.assign ((size_t) maxBlock << log2, 0.0f);
    lastClockMinute = -1;

    // multiband/AGC = 0 latency; oversampler draait altijd mee zodat de latency constant blijft.
    // MPX-uitgang (alleen mogelijk bij host >= 152 kHz) voegt het FM-filter en de FM-limiter toe.
    const bool mpxOutActive = fmEnableP->load() > 0.5f && fmMpxOutP->load() > 0.5f && log2 == 0;
    setLatencySamples (limiter.getLatencySamples() + (int) std::lround (oversampler.getLatencyInSamples())
                       + (mpxOutActive ? fm.getLatencySamples() : 0));

    inGain.reset (sampleRate, 0.02);
    inGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (inputGainParam->load()));
    mbWasOn = true;
    agcWasOn = true;
    prepared.store (true);
    vuCoef = 1.0 - std::exp (-1.0 / (0.065 * sampleRate));   // ~VU: 300 ms naar 99 %
    vuInState = vuOutState = 0.0;
}

bool BroadcastProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && l.getMainInputChannelSet()  == juce::AudioChannelSet::stereo();
}

void BroadcastProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (! prepared.load()) return;   // geen prepareToPlay gehad: audio ongewijzigd doorlaten
    const int n = buffer.getNumSamples();

    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, n);

    measure (buffer, meters.inPeak, meters.inVuDb, vuInState);

    // 1) input gain
    inGain.setTargetValue (juce::Decibels::decibelsToGain (inputGainParam->load()));
    const float g0 = inGain.getCurrentValue();
    inGain.skip (n);
    buffer.applyGainRamp (0, n, g0, inGain.getCurrentValue());

    // 2) AGC
    const bool agcOn = agcEnableParam->load() > 0.5f;
    if (agcOn)
    {
        if (! agcWasOn) agc.reset();
        agc.setParams (agcTargetParam->load(), agcRangeParam->load(), agcSpeedParam->load(), agcGateParam->load());
        agc.process (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), n);
    }
    agcWasOn = agcOn;

    // 3) multiband
    const bool mbOn = mbEnableParam->load() > 0.5f;
    if (mbOn)
    {
        if (! mbWasOn) multiband.reset();

        float xo[bp::numSplits];
        for (int i = 0; i < bp::numSplits; ++i) xo[i] = xoParam[i]->load();
        multiband.setCrossovers (xo);

        for (int b = 0; b < bp::numBands; ++b)
        {
            const auto& p = bandParams[b].p;
            multiband.setBand (b, { p[0]->load(), p[1]->load(), p[2]->load(), p[3]->load(), p[4]->load() });
        }
        multiband.process (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), n);
    }
    mbWasOn = mbOn;

    // 4-6) enhancer + stereo + clipper, op 4x samplerate
    {
        const bool excOn = excEnableParam->load() > 0.5f;
        const bool stOn  = stEnableParam->load()  > 0.5f;
        const bool clipOn = clipEnableParam->load() > 0.5f;

        if (excOn)
            enhancer.setParams (bassAmtParam->load() * 0.01f, bassFreqParam->load(), presAmtParam->load() * 0.01f, presFreqParam->load());
        if (stOn)
            stereo.setParams (widthParam->load() * 0.01f, monoBelowParam->load());
        if (clipOn)
            clipper.setParams (juce::Decibels::decibelsToGain (ceilingParam->load() + clipHeadroomParam->load()),
                               clipSoftParam->load() * 0.01f);

        juce::dsp::AudioBlock<float> full (buffer);
        for (size_t start = 0; start < (size_t) n; start += (size_t) maxBlock)
        {
            auto sub = full.getSubBlock (start, juce::jmin ((size_t) maxBlock, (size_t) n - start));
            auto up = oversampler.processSamplesUp (sub);
            float* ch[2] = { up.getChannelPointer (0), up.getChannelPointer (1) };
            const int nUp = (int) up.getNumSamples();

            if (excOn)  enhancer.process (ch, 2, nUp);
            if (stOn)   stereo.process (ch, 2, nUp);
            if (clipOn) clipper.process (ch, 2, nUp);

            oversampler.processSamplesDown (sub);
        }
    }

    // 7) limiter
    limiter.setCeilingDb (ceilingParam->load());
    limiter.setReleaseMs (releaseParam->load());
    limiter.process (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), n);

    measure (buffer, meters.outPeak, meters.outVuDb, vuOutState);
    loudness.process (buffer.getArrayOfReadPointers(), buffer.getNumChannels(), n);
    pushRing (buffer);

    if (fmEnableP->load() > 0.5f) processFm (buffer, n);
}

void BroadcastProcessor::measure (const juce::AudioBuffer<float>& b, std::array<std::atomic<float>, 2>& peaks,
                                  std::atomic<float>& vuDb, double& vuState) noexcept
{
    const int n = b.getNumSamples(), nC = juce::jmin (2, b.getNumChannels());
    for (int c = 0; c < nC; ++c)
        peaks[(size_t) c].store (juce::jmax (peaks[(size_t) c].load(), b.getMagnitude (c, 0, n)));

    const float* l = b.getReadPointer (0);
    const float* r = b.getReadPointer (nC > 1 ? 1 : 0);
    for (int i = 0; i < n; ++i)
        vuState += vuCoef * (0.5 * ((double) l[i] * l[i] + (double) r[i] * r[i]) - vuState);
    vuDb.store ((float) (10.0 * std::log10 (vuState + 1.0e-12)));
}

void BroadcastProcessor::processFm (juce::AudioBuffer<float>& buffer, int n) noexcept
{
    bp::FmProcessor::Params p;
    p.driveDb = fmDriveP->load();
    p.preEmph = (int) std::lround (fmPreEmphP->load());
    p.limReleaseMs = fmLimRelP->load();
    p.mpxLevelDb = fmMpxLevelP->load();
    p.stereo = fmStereoP->load() > 0.5f;
    p.pilotOn = fmPilotOnP->load() > 0.5f;
    p.pilot = fmPilotP->load() * 0.01f;
    p.rdsOn = fmRdsOnP->load() > 0.5f;
    p.rds = fmRdsP->load() * 0.01f;
    p.powerLimitOn = fmPowerLimOnP->load() > 0.5f;
    p.powerLimitDbr = fmPowerLimP->load();
    fm.setParams (p);

    // RDS: nieuwe tekst (alleen als het lock vrij is), vlaggen en kloktijd per minuut
    if (rdsLock.tryEnter())
    {
        if (rdsDirty) { fm.rds.swapSettings (rdsIncoming); rdsDirty = false; }
        rdsLock.exit();
    }
    fm.rds.setFlags ((int) std::lround (rdsPtyP->load()), rdsTpP->load() > 0.5f, rdsTaP->load() > 0.5f,
                     rdsMsP->load() > 0.5f, p.stereo, rdsCtP->load() > 0.5f);

    const long long secs = (long long) std::chrono::duration_cast<std::chrono::seconds> (std::chrono::system_clock::now().time_since_epoch()).count();
    if (secs / 60 != lastClockMinute)
    {
        lastClockMinute = secs / 60;
        const int secOfDay = (int) (secs % 86400);
        fm.rds.setClock (40587 + (int) (secs / 86400), secOfDay / 3600, (secOfDay / 60) % 60,
                         juce::Time::getCurrentTime().getUTCOffsetSeconds() / 1800);
    }

    const int log2 = fmFactorLog2.load();
    const bool mpxOut = fmMpxOutP->load() > 0.5f && log2 == 0;
    auto pushMpx = [this] (const float* src, int count) noexcept
    {
        int pos = mpxRingPos.load (std::memory_order_relaxed);
        for (int i = 0; i < count; ++i) { mpxRing[(size_t) pos].store (src[i], std::memory_order_relaxed); pos = (pos + 1) & (mpxRingSize - 1); }
        mpxRingPos.store (pos, std::memory_order_release);
    };

    for (int start = 0; start < n; start += maxBlock)
    {
        const int len = juce::jmin (maxBlock, n - start);
        if (log2 == 0)
        {
            float* l = buffer.getWritePointer (0, start);
            float* r = buffer.getWritePointer (buffer.getNumChannels() > 1 ? 1 : 0, start);
            fm.process (l, r, fmMpxBuf.data(), len);
            pushMpx (fmMpxBuf.data(), len);
            if (mpxOut)
                for (int c = 0; c < buffer.getNumChannels(); ++c)
                    std::copy (fmMpxBuf.begin(), fmMpxBuf.begin() + len, buffer.getWritePointer (c, start));
        }
        else if (fmOversampler != nullptr)
        {
            juce::dsp::AudioBlock<float> sub = juce::dsp::AudioBlock<float> (buffer).getSubBlock ((size_t) start, (size_t) len);
            auto up = fmOversampler->processSamplesUp (sub);   // monitor-modus: audio-uitgang blijft ongewijzigd
            const int nUp = (int) up.getNumSamples();
            fm.process (up.getChannelPointer (0), up.getChannelPointer (1), fmMpxBuf.data(), nUp);
            pushMpx (fmMpxBuf.data(), nUp);
        }
    }
}

void BroadcastProcessor::copyLatestMpx (float* dst, int count) const noexcept
{
    count = juce::jmin (count, mpxRingSize);
    int pos = (mpxRingPos.load (std::memory_order_acquire) - count) & (mpxRingSize - 1);
    for (int i = 0; i < count; ++i)
    {
        dst[i] = mpxRing[(size_t) pos].load (std::memory_order_relaxed);
        pos = (pos + 1) & (mpxRingSize - 1);
    }
}

void BroadcastProcessor::syncRdsText()
{
    bp::RdsEncoder::Settings s;
    auto& st = apvts.state;
    s.pi = (std::uint16_t) (st.getProperty (bp::ids::rdsPiProp).toString().getHexValue32() & 0xFFFF);
    s.ps = st.getProperty (bp::ids::rdsPsProp).toString().substring (0, 8).toStdString();
    s.rt = st.getProperty (bp::ids::rdsRtProp).toString().substring (0, 64).toStdString();
    s.pty = (int) std::lround (rdsPtyP->load());
    s.tp = rdsTpP->load() > 0.5f; s.ta = rdsTaP->load() > 0.5f; s.ms = rdsMsP->load() > 0.5f;
    s.stereo = fmStereoP->load() > 0.5f; s.ct = rdsCtP->load() > 0.5f;
    const juce::SpinLock::ScopedLockType sl (rdsLock);
    std::swap (rdsIncoming, s);
    rdsDirty = true;
}

void BroadcastProcessor::valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& id)
{
    if (tree == apvts.state && (id == juce::Identifier (bp::ids::rdsPiProp) || id == juce::Identifier (bp::ids::rdsPsProp)
                                || id == juce::Identifier (bp::ids::rdsRtProp)))
        syncRdsText();
}

void BroadcastProcessor::valueTreeRedirected (juce::ValueTree& tree)
{
    if (tree == apvts.state) syncRdsText();   // preset geladen / host-state hersteld
}

void BroadcastProcessor::pushRing (const juce::AudioBuffer<float>& b) noexcept
{
    const int n = b.getNumSamples();
    const float* l = b.getReadPointer (0);
    const float* r = b.getReadPointer (b.getNumChannels() > 1 ? 1 : 0);
    int pos = ringPos.load (std::memory_order_relaxed);
    for (int i = 0; i < n; ++i)
    {
        ring[(size_t) pos].store (0.5f * (l[i] + r[i]), std::memory_order_relaxed);
        pos = (pos + 1) & (ringSize - 1);
    }
    ringPos.store (pos, std::memory_order_release);
}

void BroadcastProcessor::copyLatestOutput (float* dst, int count) const noexcept
{
    count = juce::jmin (count, ringSize);
    int pos = (ringPos.load (std::memory_order_acquire) - count) & (ringSize - 1);
    for (int i = 0; i < count; ++i)
    {
        dst[i] = ring[(size_t) pos].load (std::memory_order_relaxed);
        pos = (pos + 1) & (ringSize - 1);
    }
}

juce::AudioProcessorEditor* BroadcastProcessor::createEditor() { return new BroadcastEditor (*this); }

void BroadcastProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void BroadcastProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BroadcastProcessor(); }
