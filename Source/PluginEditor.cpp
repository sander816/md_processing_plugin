#include "PluginEditor.h"

namespace
{
    constexpr int knobCellW = 68, knobCellH = 86;

    juce::String fmtHz (float f)
    {
        return f >= 1000.0f ? juce::String (f / 1000.0f, f >= 10000.0f ? 0 : 1) + "k" : juce::String ((int) f);
    }
}

BroadcastEditor::BroadcastEditor (BroadcastProcessor& p)
    : AudioProcessorEditor (&p), proc (p), spectrum (p)
{
    setLookAndFeel (&lnf);

    using namespace bp;
    makeKnob (inputKnob,      ids::inputGain, "INPUT",   ui::green);
    makeKnob (ceilingKnob,    ids::ceiling,   "CEILING", ui::red);
    makeKnob (limReleaseKnob, ids::release,   "RELEASE", ui::red);
    makeKnob (agcTarget, ids::agcTarget, "TARGET", ui::green);
    makeKnob (agcRange,  ids::agcRange,  "RANGE",  ui::green);
    makeKnob (agcSpeed,  ids::agcSpeed,  "SPEED",  ui::green);
    makeKnob (agcGate,   ids::agcGate,   "GATE",   ui::green);

    static const char* names[5] = { "THRESH", "RATIO", "ATTACK", "RELEASE", "GAIN" };
    for (int b = 0; b < numBands; ++b)
    {
        for (int k = 0; k < 5; ++k)
            makeKnob (bandKnobs[(size_t) b][(size_t) k], bandId (b, ids::bandParams[k]), names[k], ui::bandColour (b));
        bandMeters[(size_t) b].setRange (12.0f);
        bandMeters[(size_t) b].setAccent (ui::bandColour (b));
        addAndMakeVisible (bandMeters[(size_t) b]);
    }
    makeKnob (bassAmtKnob,  ids::bassAmt,   "BASS",      ui::amber);
    makeKnob (bassFreqKnob, ids::bassFreq,  "BASS FREQ", ui::amber);
    makeKnob (presAmtKnob,  ids::presAmt,   "PRESENCE",  ui::amber);
    makeKnob (presFreqKnob, ids::presFreq,  "PRES FREQ", ui::amber);
    makeKnob (widthKnob,    ids::width,     "WIDTH",     ui::bandColour (2));
    makeKnob (monoKnob,     ids::monoBelow, "MONO <",    ui::bandColour (2));
    makeKnob (clipHeadKnob, ids::clipHeadroom, "HEADROOM", ui::bandColour (3));
    makeKnob (clipSoftKnob, ids::clipSoft,     "SOFTNESS", ui::bandColour (3));

    agcMeter.setBipolar (true);
    agcMeter.setRange (20.0f);
    agcMeter.setShowText (true);
    limMeter.setRange (6.0f);
    limMeter.setShowText (true);
    limMeter.setAccent (ui::red);
    clipMeter.setRange (6.0f);
    clipMeter.setAccent (ui::bandColour (3));

    for (auto* c : std::initializer_list<juce::Component*> { &inMeter, &outMeter, &vu, &lufs, &lufsReset, &agcMeter, &limMeter, &clipMeter, &spectrum })
        addAndMakeVisible (c);

    for (auto* t : { &mbToggle, &agcToggle, &excToggle, &stToggle, &clipToggle })
        addAndMakeVisible (*t);
    excToggle.setColour (juce::ToggleButton::tickColourId, ui::amber);
    stToggle.setColour (juce::ToggleButton::tickColourId, ui::bandColour (2));
    clipToggle.setColour (juce::ToggleButton::tickColourId, ui::bandColour (3));
    mbToggle.setColour (juce::ToggleButton::tickColourId, ui::bandColour (0));
    agcToggle.setColour (juce::ToggleButton::tickColourId, ui::green);
    mbAtt  = std::make_unique<ButtonAtt> (proc.apvts, ids::mbEnable, mbToggle);
    agcAtt = std::make_unique<ButtonAtt> (proc.apvts, ids::agcEnable, agcToggle);
    excAtt = std::make_unique<ButtonAtt> (proc.apvts, ids::excEnable, excToggle);
    stAtt  = std::make_unique<ButtonAtt> (proc.apvts, ids::stEnable, stToggle);
    clipAtt = std::make_unique<ButtonAtt> (proc.apvts, ids::clipEnable, clipToggle);

    addAndMakeVisible (presetBox);
    addAndMakeVisible (saveButton);
    addAndMakeVisible (fmButton);
    fmButton.onClick = [this] { toggleFmWindow(); };
    lufsReset.onClick = [this] { proc.loudness.requestReset(); };
    presetBox.setTextWhenNothingSelected ("Presets");
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id >= 1001)    proc.presets.loadFactory (id - 1001);
        else if (id > 0)   proc.presets.load (presetBox.getText());
    };
    saveButton.onClick = [this] { promptSavePreset(); };
    refreshPresetList();

    setSize (1100, 764);
    startTimerHz (30);
}

BroadcastEditor::~BroadcastEditor()
{
    stopTimer();
    fmWindow.reset();
    setLookAndFeel (nullptr);
}

void BroadcastEditor::makeKnob (KnobCell& k, const juce::String& paramId, const juce::String& name, juce::Colour accent)
{
    k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 58, 16);
    k.slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    k.slider.setColour (juce::Slider::textBoxBackgroundColourId, bp::ui::track.withAlpha (0.6f));
    k.slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
    k.label.setText (name, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setColour (juce::Label::textColourId, bp::ui::dim);
    k.label.setInterceptsMouseClicks (false, false);
    k.att = std::make_unique<SliderAtt> (proc.apvts, paramId, k.slider);
    addAndMakeVisible (k.slider);
    addAndMakeVisible (k.label);
}

void BroadcastEditor::placeKnob (KnobCell& k, juce::Rectangle<int> r)
{
    k.label.setBounds (r.removeFromTop (14));
    k.slider.setBounds (r);
}

void BroadcastEditor::toggleFmWindow()
{
    if (fmWindow != nullptr) { fmWindow->toFront (true); return; }
    juce::Component::SafePointer<BroadcastEditor> safe (this);
    fmWindow = std::make_unique<FmWindow> (proc, lnf, [safe]
    {
        juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->fmWindow.reset(); });   // niet binnen de eigen callback verwijderen
    });
}

void BroadcastEditor::refreshPresetList()
{
    presetBox.clear (juce::dontSendNotification);

    // factory presets per categorie (id 1001+), daarna user presets (id 1+)
    juce::String lastCategory;
    const auto& factoryList = bp::factory::all();
    for (size_t i = 0; i < factoryList.size(); ++i)
    {
        if (lastCategory != factoryList[i].category)
        {
            if (lastCategory.isNotEmpty()) presetBox.addSeparator();
            lastCategory = factoryList[i].category;
            presetBox.addSectionHeading (lastCategory);
        }
        presetBox.addItem (factoryList[i].name, 1001 + (int) i);
    }

    const auto userNames = proc.presets.getPresetNames();
    if (userNames.size() > 0)
    {
        presetBox.addSeparator();
        presetBox.addSectionHeading ("User");
        for (int i = 0; i < userNames.size(); ++i)
            presetBox.addItem (userNames[i], 1 + i);
    }
}

void BroadcastEditor::promptSavePreset()
{
    auto* w = new juce::AlertWindow ("Save preset", "Name:", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", "", "");
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<BroadcastEditor> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result)
    {
        if (result != 1 || safe == nullptr) return;
        auto name = w->getTextEditorContents ("name").trim();
        if (name.isEmpty()) return;
        safe->proc.presets.save (name);
        safe->refreshPresetList();
        safe->presetBox.setText (name, juce::dontSendNotification);
    }), true);
}

void BroadcastEditor::timerCallback()
{
    auto& m = proc.meters;
    inMeter.update  (m.inPeak[0].exchange (0.0f),  m.inPeak[1].exchange (0.0f));
    outMeter.update (m.outPeak[0].exchange (0.0f), m.outPeak[1].exchange (0.0f));
    vu.setLevelDb (m.outVuDb.load());
    lufs.setValues (proc.loudness.getMomentary(), proc.loudness.getShortTerm(), proc.loudness.getIntegrated());

    for (int b = 0; b < bp::numBands; ++b)
        bandMeters[(size_t) b].setValueDb (proc.multiband.getGainReductionDb (b));
    agcMeter.setValueDb (proc.agc.getGainDb());
    limMeter.setValueDb (proc.limiter.getGainReductionDb());
    clipMeter.setValueDb (proc.clipper.getReductionDb());
    spectrum.update();

    bool xoChanged = false;
    for (int i = 0; i < bp::numSplits; ++i)
    {
        const float f = proc.apvts.getRawParameterValue (bp::xoId (i))->load();
        if (f != lastXo[(size_t) i]) { lastXo[(size_t) i] = f; xoChanged = true; }
    }
    if (xoChanged) for (auto& r : bandInfoAreas) repaint (r);
    repaint (outPeakTextArea);
}

void BroadcastEditor::drawPanel (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title, juce::Colour accent) const
{
    g.setColour (bp::ui::panel);
    g.fillRoundedRectangle (r.toFloat(), 10.0f);
    g.setColour (bp::ui::panelEdge);
    g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 10.0f, 1.0f);
    if (title.isNotEmpty())
    {
        g.setColour (accent);
        g.fillEllipse ((float) r.getX() + 11.0f, (float) r.getY() + 12.0f, 6.0f, 6.0f);
        g.setColour (bp::ui::dim);
        g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
        g.drawText (title, r.getX() + 22, r.getY() + 7, r.getWidth() - 30, 16, juce::Justification::centredLeft);
    }
}

void BroadcastEditor::paint (juce::Graphics& g)
{
    using namespace bp;
    g.setGradientFill (juce::ColourGradient (ui::bg.brighter (0.04f), 0.0f, 0.0f, ui::bg, 0.0f, (float) getHeight(), false));
    g.fillAll();

    // header
    g.setColour (ui::text);
    g.setFont (juce::Font (juce::FontOptions (20.0f, juce::Font::bold)));
    g.drawText ("BROADCAST", headerArea.getX(), headerArea.getY(), 130, headerArea.getHeight(), juce::Justification::centredLeft);
    g.setColour (ui::bandColour (0));
    g.drawText ("PROCESSOR", headerArea.getX() + 134, headerArea.getY(), 140, headerArea.getHeight(), juce::Justification::centredLeft);
    g.setColour (ui::dim);
    g.setFont (juce::Font (juce::FontOptions (11.0f)));
    g.drawText ("AGC > MULTIBAND > ENHANCER > STEREO > CLIPPER > LIMITER", headerArea.getX() + 290, headerArea.getY() + 3, 400, headerArea.getHeight(), juce::Justification::centredLeft);

    drawPanel (g, inPanel,   "INPUT",    ui::green);
    drawPanel (g, outPanel,  "OUTPUT",   ui::amber);
    drawPanel (g, specPanel, "SPECTRUM", ui::bandColour (0));
    drawPanel (g, agcPanel,  "", ui::green);
    drawPanel (g, enhPanel, "", ui::amber);
    drawPanel (g, stPanel, "", ui::bandColour (2));
    drawPanel (g, clipPanel, "", ui::bandColour (3));
    drawPanel (g, limPanel, "LIMITER", ui::red);

    g.setColour (ui::dim);
    g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
    g.drawText ("LEVELER GAIN", agcPanel.getX() + 12, agcMeter.getY() - 16, 120, 14, juce::Justification::centredLeft);
    g.drawText ("LIMITER GR", limMeterLabelArea, juce::Justification::centredLeft);

    // output peak readout
    g.setColour (ui::text);
    g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
    const float pk = outMeter.getHoldDb();
    g.drawText ("PEAK " + (pk < -99.0f ? juce::String ("-inf") : juce::String (pk, 1)) + " dBFS",
                outPeakTextArea, juce::Justification::centredLeft);
    g.setColour (ui::dim);
    g.setFont (juce::Font (juce::FontOptions (10.0f)));
    g.drawText ("LOUDNESS IN LUFS", outPeakTextArea, juce::Justification::centredRight);

    // band cards
    float xo[numSplits];
    for (int i = 0; i < numSplits; ++i) xo[i] = proc.apvts.getRawParameterValue (xoId (i))->load();
    for (int b = 0; b < numBands; ++b)
    {
        drawPanel (g, bandPanels[(size_t) b], "BAND " + juce::String (b + 1), ui::bandColour (b));
        const float lo = b == 0 ? 20.0f : xo[b - 1], hi = b == numBands - 1 ? 20000.0f : xo[b];
        g.setColour (ui::bandColour (b));
        g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
        g.drawText (fmtHz (lo) + " - " + fmtHz (hi), bandInfoAreas[(size_t) b], juce::Justification::centred);
    }
}

void BroadcastEditor::resized()
{
    auto area = getLocalBounds().reduced (14);

    headerArea = area.removeFromTop (40);
    {
        auto h = headerArea.reduced (0, 6);
        saveButton.setBounds (h.removeFromRight (60));
        h.removeFromRight (8);
        presetBox.setBounds (h.removeFromRight (200));
        h.removeFromRight (24);
        mbToggle.setBounds (h.removeFromRight (130));
        h.removeFromRight (16);
        fmButton.setBounds (h.removeFromRight (90));
    }
    area.removeFromTop (10);

    // ---- rij 1: input | spectrum | output
    auto row1 = area.removeFromTop (236);
    inPanel = row1.removeFromLeft (130);
    row1.removeFromLeft (10);
    outPanel = row1.removeFromRight (250);
    row1.removeFromRight (10);
    specPanel = row1;

    {
        auto in = inPanel.reduced (10);
        in.removeFromTop (22);
        placeKnob (inputKnob, in.removeFromBottom (knobCellH).withSizeKeepingCentre (knobCellW, knobCellH));
        in.removeFromBottom (6);
        inMeter.setBounds (in.withSizeKeepingCentre (72, in.getHeight()).withTrimmedTop (8));
    }
    {
        auto out = outPanel.reduced (10);
        out.removeFromTop (22);
        vu.setBounds (out.removeFromTop (96));
        out.removeFromTop (6);
        outMeter.setBounds (out.removeFromTop (30));
        out.removeFromTop (3);
        outPeakTextArea = out.removeFromTop (16);
        out.removeFromTop (3);
        auto lrow = out.removeFromTop (38);
        lufsReset.setBounds (lrow.removeFromRight (40).withSizeKeepingCentre (40, 24));
        lrow.removeFromRight (4);
        lufs.setBounds (lrow);
    }
    inMeter.setVertical (true);
    outMeter.setVertical (false);
    spectrum.setBounds (specPanel.reduced (8).withTrimmedTop (18));

    area.removeFromTop (10);

    // ---- rij 2: AGC + 5 banden
    auto row2 = area.removeFromTop (300);
    agcPanel = row2.removeFromLeft (170);
    row2.removeFromLeft (10);
    {
        auto a = agcPanel.reduced (10);
        auto head = a.removeFromTop (24);
        agcToggle.setBounds (head.removeFromLeft (110));
        a.removeFromTop (6);
        auto r1 = a.removeFromTop (knobCellH);
        placeKnob (agcTarget, r1.removeFromLeft (r1.getWidth() / 2));
        placeKnob (agcRange, r1);
        auto r2 = a.removeFromTop (knobCellH);
        placeKnob (agcSpeed, r2.removeFromLeft (r2.getWidth() / 2));
        placeKnob (agcGate, r2);
        a.removeFromTop (22);
        agcMeter.setBounds (a.removeFromTop (22));
    }

    const int gap = 8;
    const int cardW = (row2.getWidth() - gap * (bp::numBands - 1)) / bp::numBands;
    for (int b = 0; b < bp::numBands; ++b)
    {
        bandPanels[(size_t) b] = row2.removeFromLeft (cardW);
        row2.removeFromLeft (gap);
        auto c = bandPanels[(size_t) b].reduced (8);
        c.removeFromTop (22);
        bandMeters[(size_t) b].setBounds (c.removeFromLeft (14).reduced (0, 4));
        c.removeFromLeft (6);
        const int cw = c.getWidth() / 2;
        auto& k = bandKnobs[(size_t) b];
        auto r1 = c.removeFromTop (knobCellH);
        placeKnob (k[0], r1.removeFromLeft (cw)); placeKnob (k[1], r1);
        auto r2 = c.removeFromTop (knobCellH);
        placeKnob (k[2], r2.removeFromLeft (cw)); placeKnob (k[3], r2);
        auto r3 = c.removeFromTop (knobCellH);
        placeKnob (k[4], r3.removeFromLeft (cw));
        bandInfoAreas[(size_t) b] = r3.withSizeKeepingCentre (r3.getWidth(), 20);
    }

    area.removeFromTop (10);

    // ---- rij 3: enhancer | stereo | clipper | limiter
    auto row3 = area;
    enhPanel  = row3.removeFromLeft (300); row3.removeFromLeft (10);
    stPanel   = row3.removeFromLeft (170); row3.removeFromLeft (10);
    clipPanel = row3.removeFromLeft (190); row3.removeFromLeft (10);
    limPanel  = row3;

    auto knobsRow = [&] (juce::Rectangle<int> panelRect, juce::ToggleButton* toggle, std::initializer_list<KnobCell*> knobs, int reserveRight = 0)
    {
        auto r = panelRect.reduced (10, 8);
        if (toggle != nullptr) toggle->setBounds (r.removeFromTop (24).removeFromLeft (130));
        r.removeFromRight (reserveRight);
        const int cw = r.getWidth() / (int) knobs.size();
        for (auto* k : knobs) placeKnob (*k, r.removeFromLeft (cw).withSizeKeepingCentre (knobCellW, knobCellH));
    };
    knobsRow (enhPanel, &excToggle, { &bassAmtKnob, &bassFreqKnob, &presAmtKnob, &presFreqKnob });
    knobsRow (stPanel, &stToggle, { &widthKnob, &monoKnob });
    knobsRow (clipPanel, &clipToggle, { &clipHeadKnob, &clipSoftKnob }, 22);
    {
        auto c = clipPanel.reduced (10, 8);
        c.removeFromTop (28);
        clipMeter.setBounds (c.removeFromRight (14).reduced (0, 4));
    }
    {
        auto m = limPanel.reduced (10, 8);
        m.removeFromTop (16);
        placeKnob (ceilingKnob, m.removeFromLeft (knobCellW + 8).withSizeKeepingCentre (knobCellW, knobCellH));
        placeKnob (limReleaseKnob, m.removeFromLeft (knobCellW + 8).withSizeKeepingCentre (knobCellW, knobCellH));
        m.removeFromLeft (14);
        limMeterLabelArea = m.removeFromTop (m.getHeight() / 2 - 8).removeFromBottom (14);
        limMeter.setBounds (m.withTrimmedTop (6).withHeight (26));
    }
}
