#pragma once
// Tweede venster: FM / MPX / RDS. Opent vanuit de hoofd-editor.
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"
#include "Gui.h"

// ------------------------------------------------------------------ MPX-spectrum (0 - 76 kHz)
class MpxSpectrumView : public juce::Component
{
public:
    explicit MpxSpectrumView (BroadcastProcessor& p) : proc (p)
    {
        for (int i = 0; i < N; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) (N - 1));
        mag.fill (-120.0f);
    }

    void update()
    {
        proc.copyLatestMpx (timeBuf.data(), N);
        for (int i = 0; i < N; ++i) fftBuf[(size_t) i] = timeBuf[(size_t) i] * window[(size_t) i];
        std::fill (fftBuf.begin() + N, fftBuf.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform (fftBuf.data(), true);
        for (int k = 0; k < N / 2; ++k)
        {
            const float db = juce::Decibels::gainToDecibels (fftBuf[(size_t) k] / ((float) N * 0.25f), -120.0f);
            mag[(size_t) k] += (db > mag[(size_t) k] ? 0.5f : 0.15f) * (db - mag[(size_t) k]);
        }
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        using namespace bp::ui;
        auto r = getLocalBounds().toFloat();
        const float w = r.getWidth(), h = r.getHeight();
        const double rate = proc.getFmRate() > 0.0 ? proc.getFmRate() : 192000.0;
        constexpr float fMax = 76000.0f, dbTop = 0.0f, dbBot = -80.0f;
        auto fx = [&] (float f) { return r.getX() + w * f / fMax; };
        auto dy = [&] (float db) { return r.getBottom() - h * juce::jlimit (0.0f, 1.0f, (db - dbBot) / (dbTop - dbBot)); };

        struct Region { float lo, hi; juce::Colour c; const char* name; };
        const Region regions[4] = { { 0.0f, 15000.0f, bandColour (0), "AUDIO L+R" }, { 18000.0f, 20000.0f, green, "PILOT" },
                                    { 23000.0f, 53000.0f, bandColour (2), "STEREO L-R" }, { 54600.0f, 59400.0f, bandColour (3), "RDS" } };

        for (auto& rg : regions)
        {
            g.setColour (rg.c.withAlpha (0.07f));
            g.fillRect (fx (rg.lo), r.getY(), fx (rg.hi) - fx (rg.lo), h);
        }

        g.setFont (juce::Font (juce::FontOptions (10.0f)));
        for (float db : { -20.0f, -40.0f, -60.0f })
        {
            g.setColour (panelEdge.withAlpha (0.7f));
            g.drawHorizontalLine ((int) dy (db), r.getX(), r.getRight());
            g.setColour (dim.withAlpha (0.8f));
            g.drawText (juce::String ((int) db), (int) r.getX() + 3, (int) dy (db) - 12, 30, 12, juce::Justification::left);
        }
        for (float f : { 15000.0f, 19000.0f, 38000.0f, 57000.0f })
        {
            g.setColour (juce::Colours::white.withAlpha (0.25f));
            g.drawVerticalLine ((int) fx (f), r.getY(), r.getBottom());
            g.setColour (dim);
            g.drawText (juce::String ((int) (f / 1000.0f)) + "k", (int) fx (f) + 2, (int) r.getBottom() - 13, 30, 12, juce::Justification::left);
        }

        juce::Path line;
        for (int px = 0; px <= (int) w; px += 2)
        {
            const float f0 = fMax * (float) px / w, f1 = fMax * (float) (px + 2) / w;
            const float lo = juce::jlimit (0.0f, (float) (N / 2 - 2), f0 * (float) N / (float) rate);
            const float hi = juce::jlimit (0.0f, (float) (N / 2 - 2), f1 * (float) N / (float) rate);
            float v = -200.0f;
            for (int i = (int) lo; i <= (int) hi + 1 && i < N / 2; ++i) v = juce::jmax (v, mag[(size_t) i]);
            const float x = r.getX() + (float) px, y = dy (v);
            if (px == 0) line.startNewSubPath (x, y); else line.lineTo (x, y);
        }
        juce::Path fill (line);
        fill.lineTo (r.getRight(), r.getBottom()); fill.lineTo (r.getX(), r.getBottom()); fill.closeSubPath();

        // grijs buiten de gebieden, gekleurd binnen de gebieden
        g.setColour (juce::Colours::white.withAlpha (0.12f)); g.fillPath (fill);
        g.setColour (juce::Colours::white.withAlpha (0.35f)); g.strokePath (line, juce::PathStrokeType (1.0f));
        for (auto& rg : regions)
        {
            g.saveState();
            g.reduceClipRegion (juce::Rectangle<float> (fx (rg.lo), r.getY(), fx (rg.hi) - fx (rg.lo), h).toNearestInt());
            g.setGradientFill (juce::ColourGradient (rg.c.withAlpha (0.65f), 0.0f, r.getY(), rg.c.withAlpha (0.05f), 0.0f, r.getBottom(), false));
            g.fillPath (fill);
            g.setColour (rg.c);
            g.strokePath (line, juce::PathStrokeType (1.6f));
            g.restoreState();
            g.setColour (rg.c.withAlpha (0.9f));
            g.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::bold)));
            g.drawText (rg.name, juce::Rectangle<float> (fx (rg.lo) - 20.0f, r.getY() + 3.0f, fx (rg.hi) - fx (rg.lo) + 40.0f, 12.0f), juce::Justification::centred);
        }
    }

private:
    static constexpr int order = 13, N = 1 << order;
    BroadcastProcessor& proc;
    juce::dsp::FFT fft { order };
    std::array<float, N> window {}, timeBuf {};
    std::array<float, 2 * N> fftBuf {};
    std::array<float, N / 2> mag {};
};

// ------------------------------------------------------------------ paneel
class FmPanel : public juce::Component, private juce::Timer
{
public:
    explicit FmPanel (BroadcastProcessor& p) : proc (p), spectrum (p)
    {
        using namespace bp;
        addAndMakeVisible (spectrum);

        auto toggle = [this] (juce::ToggleButton& b, std::unique_ptr<ButtonAtt>& att, const char* id, juce::Colour c)
        { b.setColour (juce::ToggleButton::tickColourId, c); addAndMakeVisible (b); att = std::make_unique<ButtonAtt> (proc.apvts, id, b); };
        toggle (enableT, enableA, ids::fmEnable, ui::amber);   toggle (mpxOutT, mpxOutA, ids::fmMpxOut, ui::amber);
        toggle (stereoT, stereoA, ids::fmStereo, ui::bandColour (2)); toggle (pilotT, pilotA, ids::fmPilotOn, ui::green);
        toggle (rdsT, rdsA, ids::fmRdsOn, ui::bandColour (3));
        toggle (tpT, tpA, ids::rdsTp, ui::bandColour (3)); toggle (taT, taA, ids::rdsTa, ui::bandColour (3));
        toggle (msT, msA, ids::rdsMs, ui::bandColour (3)); toggle (ctT, ctA, ids::rdsCt, ui::bandColour (3));

        makeKnob (drive, ids::fmDrive, "DRIVE", ui::amber);       makeKnob (limRel, ids::fmLimRel, "LIM REL", ui::amber);
        makeKnob (mpxLevel, ids::fmMpxLevel, "MPX LEVEL", ui::amber);
        makeKnob (pilot, ids::fmPilot, "PILOT %", ui::green);     makeKnob (rdsLevel, ids::fmRds, "RDS %", ui::bandColour (3));

        preEmph.addItemList (juce::StringArray { "Off", "50 us (EU)", "75 us (US)" }, 1);
        preEmphA = std::make_unique<ComboAtt> (proc.apvts, ids::fmPreEmph, preEmph);
        pty.addItemList (ptyNames(), 1);
        ptyA = std::make_unique<ComboAtt> (proc.apvts, ids::rdsPty, pty);
        addAndMakeVisible (preEmph); addAndMakeVisible (pty);

        auto text = [this] (juce::TextEditor& e, const char* prop, int maxLen, const juce::String& allowed)
        {
            e.setInputRestrictions (maxLen, allowed);
            e.setText (proc.apvts.state.getProperty (prop).toString(), false);
            e.onTextChange = [this, &e, prop] { proc.apvts.state.setProperty (prop, e.getText(), nullptr); };
            addAndMakeVisible (e);
        };
        text (piE, ids::rdsPiProp, 4, "0123456789abcdefABCDEF");
        text (psE, ids::rdsPsProp, 8, {});
        text (rtE, ids::rdsRtProp, 64, {});

        for (auto* l : { &piL, &psL, &rtL, &ptyL, &emphL })
        { l->setColour (juce::Label::textColourId, bp::ui::dim); l->setInterceptsMouseClicks (false, false); addAndMakeVisible (l); }
        piL.setText ("PI (hex)", juce::dontSendNotification); psL.setText ("PS", juce::dontSendNotification);
        rtL.setText ("RadioText", juce::dontSendNotification); ptyL.setText ("PTY", juce::dontSendNotification);
        emphL.setText ("PRE-EMPHASIS", juce::dontSendNotification);

        limGr.setRange (6.0f); limGr.setShowText (true); limGr.setAccent (bp::ui::amber);
        addAndMakeVisible (limGr);

        plT.setColour (juce::ToggleButton::tickColourId, bp::ui::amber);
        addAndMakeVisible (plT);
        plA = std::make_unique<ButtonAtt> (proc.apvts, ids::fmPowerLimOn, plT);
        plSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        plSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 18);
        plSlider.setTextValueSuffix (" dBr");
        plSlider.setColour (juce::Slider::trackColourId, bp::ui::amber);
        plSlider.setColour (juce::Slider::thumbColourId, bp::ui::amber);
        plSlider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (plSlider);
        plSA = std::make_unique<SliderAtt> (proc.apvts, ids::fmPowerLim, plSlider);
        plGr.setRange (12.0f); plGr.setShowText (true); plGr.setAccent (bp::ui::amber);
        addAndMakeVisible (plGr);

        setSize (1000, 620);
        startTimerHz (30);
    }

    ~FmPanel() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        using namespace bp::ui;
        g.setGradientFill (juce::ColourGradient (bg.brighter (0.04f), 0.0f, 0.0f, bg, 0.0f, (float) getHeight(), false));
        g.fillAll();

        g.setColour (text);
        g.setFont (juce::Font (juce::FontOptions (20.0f, juce::Font::bold)));
        g.drawText ("FM", headerArea.getX(), headerArea.getY(), 36, headerArea.getHeight(), juce::Justification::centredLeft);
        g.setColour (amber);
        g.drawText ("/ MPX / RDS", headerArea.getX() + 38, headerArea.getY(), 160, headerArea.getHeight(), juce::Justification::centredLeft);

        g.setColour (statusColour);
        g.setFont (juce::Font (juce::FontOptions (12.0f)));
        g.drawFittedText (statusText, statusArea, juce::Justification::centredRight, 2);

        panel (g, specPanel, "MPX SPECTRUM", bandColour (0));
        panel (g, meterPanel, "MODULATION", amber);
        panel (g, stagePanel, "", amber);
        panel (g, stereoPanel, "", bandColour (2));
        panel (g, rdsPanel, "", bandColour (3));

        drawBar (g, devBar, "PEAK DEVIATION", devKHz, 0.0f, 100.0f, 75.0f, juce::String (devHold, 1) + " kHz  (hold)", true);
        drawBar (g, p60Bar, "MPX POWER  60 s", power60, -15.0f, 5.0f, 0.0f, juce::String (power60, 1) + " dBr", true);
        drawBar (g, p1Bar, "MPX POWER  1 s", power1, -15.0f, 5.0f, 0.0f, juce::String (power1, 1) + " dBr", false);
        g.setColour (dim);
        g.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::bold)));
        g.drawText ("LIMITER GR", limGr.getX(), limGr.getY() - 14, 120, 12, juce::Justification::centredLeft);
        g.drawText ("POWER LIMIT GR  (level reduction)", plGr.getX(), plGr.getY() - 14, 220, 12, juce::Justification::centredLeft);
        g.setFont (juce::Font (juce::FontOptions (10.0f)));
        g.drawFittedText ("0 dBr = 19 kHz deviation (ITU-R SM.1268). White markers: 75 kHz and 0 dBr.",
                          juce::Rectangle<int> (meterPanel.getX() + 12, meterPanel.getBottom() - 34, meterPanel.getWidth() - 24, 28),
                          juce::Justification::topLeft, 2);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (14);
        headerArea = area.removeFromTop (36);
        statusArea = headerArea.withTrimmedLeft (200);
        area.removeFromTop (8);

        auto row1 = area.removeFromTop (290);
        meterPanel = row1.removeFromRight (310); row1.removeFromRight (10);
        specPanel = row1;
        spectrum.setBounds (specPanel.reduced (8).withTrimmedTop (16));
        {
            auto m = meterPanel.reduced (12, 8);
            m.removeFromTop (40);
            devBar = m.removeFromTop (14); m.removeFromTop (16);
            p60Bar = m.removeFromTop (14); m.removeFromTop (16);
            p1Bar  = m.removeFromTop (14); m.removeFromTop (14);
            m.removeFromTop (14); limGr.setBounds (m.removeFromTop (20));
            m.removeFromTop (6);
            auto plRow = m.removeFromTop (24);
            plT.setBounds (plRow.removeFromLeft (150));
            plSlider.setBounds (plRow);
            m.removeFromTop (6);
            m.removeFromTop (14); plGr.setBounds (m.removeFromTop (20));
        }
        area.removeFromTop (10);

        auto row2 = area;
        stagePanel = row2.removeFromLeft (350); row2.removeFromLeft (10);
        stereoPanel = row2.removeFromLeft (190); row2.removeFromLeft (10);
        rdsPanel = row2;

        {
            auto s = stagePanel.reduced (12, 10);
            auto top = s.removeFromTop (26);
            enableT.setBounds (top.removeFromLeft (130)); mpxOutT.setBounds (top.removeFromLeft (130));
            s.removeFromTop (6);
            auto knobs = s.removeFromTop (90);
            const int cw = knobs.getWidth() / 3;
            place (drive, knobs.removeFromLeft (cw)); place (limRel, knobs.removeFromLeft (cw)); place (mpxLevel, knobs);
            s.removeFromTop (8);
            emphL.setBounds (s.removeFromTop (14));
            preEmph.setBounds (s.removeFromTop (26).removeFromLeft (180));
        }
        {
            auto s = stereoPanel.reduced (12, 10);
            stereoT.setBounds (s.removeFromTop (26).removeFromLeft (150));
            s.removeFromTop (4);
            pilotT.setBounds (s.removeFromTop (26).removeFromLeft (150));
            s.removeFromTop (6);
            place (pilot, s.removeFromTop (90).withSizeKeepingCentre (70, 90));
        }
        {
            auto s = rdsPanel.reduced (12, 10);
            rdsT.setBounds (s.removeFromTop (26).removeFromLeft (110));
            s.removeFromTop (4);
            auto upper = s.removeFromTop (92);
            auto knobCol = upper.removeFromRight (74);
            place (rdsLevel, knobCol.removeFromTop (90));
            upper.removeFromRight (10);
            auto row = upper.removeFromTop (44);
            auto pa = row.removeFromLeft (80); piL.setBounds (pa.removeFromTop (14)); piE.setBounds (pa.removeFromTop (26));
            row.removeFromLeft (10);
            auto pb = row.removeFromLeft (130); psL.setBounds (pb.removeFromTop (14)); psE.setBounds (pb.removeFromTop (26));
            upper.removeFromTop (6);
            ptyL.setBounds (upper.removeFromTop (14)); pty.setBounds (upper.removeFromTop (26).removeFromLeft (200));
            s.removeFromTop (6);
            rtL.setBounds (s.removeFromTop (14)); rtE.setBounds (s.removeFromTop (26));
            s.removeFromTop (10);
            auto flags = s.removeFromTop (26);
            const int fw = flags.getWidth() / 4;
            tpT.setBounds (flags.removeFromLeft (fw)); taT.setBounds (flags.removeFromLeft (fw));
            msT.setBounds (flags.removeFromLeft (fw)); ctT.setBounds (flags);
        }
    }

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    struct Knob { juce::Slider slider; juce::Label label; std::unique_ptr<SliderAtt> att; };

    void makeKnob (Knob& k, const char* id, const char* name, juce::Colour accent)
    {
        k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
        k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 58, 16);
        k.slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
        k.slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        k.slider.setColour (juce::Slider::textBoxBackgroundColourId, bp::ui::track.withAlpha (0.6f));
        k.label.setText (name, juce::dontSendNotification);
        k.label.setJustificationType (juce::Justification::centred);
        k.label.setColour (juce::Label::textColourId, bp::ui::dim);
        k.label.setInterceptsMouseClicks (false, false);
        k.att = std::make_unique<SliderAtt> (proc.apvts, id, k.slider);
        addAndMakeVisible (k.slider); addAndMakeVisible (k.label);
    }
    static void place (Knob& k, juce::Rectangle<int> r) { k.label.setBounds (r.removeFromTop (14)); k.slider.setBounds (r); }

    static void panel (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title, juce::Colour accent)
    {
        using namespace bp::ui;
        g.setColour (bp::ui::panel); g.fillRoundedRectangle (r.toFloat(), 10.0f);
        g.setColour (panelEdge);     g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 10.0f, 1.0f);
        if (title.isNotEmpty())
        {
            g.setColour (accent); g.fillEllipse ((float) r.getX() + 11.0f, (float) r.getY() + 12.0f, 6.0f, 6.0f);
            g.setColour (dim); g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
            g.drawText (title, r.getX() + 22, r.getY() + 7, r.getWidth() - 30, 16, juce::Justification::centredLeft);
        }
    }

    static void drawBar (juce::Graphics& g, juce::Rectangle<int> bar, const juce::String& title, float value, float lo, float hi,
                         float marker, const juce::String& readout, bool bold)
    {
        using namespace bp::ui;
        g.setColour (dim); g.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::bold)));
        g.drawText (title, bar.getX(), bar.getY() - 13, 140, 12, juce::Justification::left);
        g.setColour (bold ? text : dim); g.drawText (readout, bar.getX() + 100, bar.getY() - 13, bar.getWidth() - 100, 12, juce::Justification::right);
        g.setColour (track); g.fillRoundedRectangle (bar.toFloat(), 3.0f);
        const float f = juce::jlimit (0.0f, 1.0f, (value - lo) / (hi - lo)), fm = (marker - lo) / (hi - lo);
        g.setColour (value > marker ? red : (value > marker - (hi - lo) * 0.1f ? amber : green));
        g.fillRoundedRectangle (bar.toFloat().withWidth ((float) bar.getWidth() * f), 3.0f);
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.fillRect ((float) bar.getX() + (float) bar.getWidth() * fm - 1.0f, (float) bar.getY() - 2.0f, 2.0f, (float) bar.getHeight() + 4.0f);
    }

    void timerCallback() override
    {
        spectrum.update();

        const float pk = proc.fm.takePeakDeviationKHz();
        devKHz = pk > devKHz ? pk : juce::jmax (pk, devKHz - 4.0f);
        if (pk >= devHold || ++holdAge > 60) { devHold = pk; holdAge = 0; }
        if (devHold < devKHz) devHold = devKHz;
        power60 = proc.fm.getPowerDbr60s(); power1 = proc.fm.getPowerDbr1s();
        limGr.setValueDb (proc.fm.getLimiterGrDb());
        plGr.setValueDb (-proc.fm.getPowerLimitReductionDb());

        const bool on = proc.apvts.getRawParameterValue (bp::ids::fmEnable)->load() > 0.5f;
        const bool want = proc.apvts.getRawParameterValue (bp::ids::fmMpxOut)->load() > 0.5f;
        const int l2 = proc.getFmFactorLog2();
        const double hostKHz = proc.getFmRate() / (double) (1 << l2) / 1000.0, mpxKHz = proc.getFmRate() / 1000.0;
        juce::String t; juce::Colour c = bp::ui::dim;
        if (! on)               t = "FM stage is off. Enable it to monitor the MPX or to output it.";
        else if (l2 == 0 && want) { t = "MPX OUTPUT ACTIVE at " + juce::String (hostKHz, 1) + " kHz. Route output 1 or 2 to the transmitter's MPX input. Latency includes the FM stage."; c = bp::ui::green; }
        else if (l2 == 0)       t = "Monitoring MPX at " + juce::String (hostKHz, 1) + " kHz. MPX out is off: the plugin outputs plain audio.";
        else if (want)          { t = "MPX output needs a host/sound-card rate of 176.4 kHz or higher (now " + juce::String (hostKHz, 1) + " kHz). Monitor only: the output stays plain audio."; c = bp::ui::amber; }
        else                    t = "Monitoring MPX (" + juce::String (mpxKHz, 0) + " kHz internal, " + juce::String (1 << l2) + "x oversampled). Use a 192 kHz host to output MPX.";
        if (t != statusText || c != statusColour) { statusText = t; statusColour = c; repaint (statusArea); }
        repaint (meterPanel);
    }

    BroadcastProcessor& proc;
    MpxSpectrumView spectrum;
    bp::ui::GrMeter limGr, plGr;
    juce::ToggleButton plT { "POWER LIMIT" };
    std::unique_ptr<ButtonAtt> plA;
    juce::Slider plSlider;
    std::unique_ptr<SliderAtt> plSA;
    juce::Rectangle<int> devBar, p60Bar, p1Bar;

    juce::ToggleButton enableT { "FM STAGE" }, mpxOutT { "MPX OUT" }, stereoT { "STEREO" }, pilotT { "PILOT" }, rdsT { "RDS" },
                       tpT { "TP" }, taT { "TA" }, msT { "MUSIC" }, ctT { "CLOCK" };
    std::unique_ptr<ButtonAtt> enableA, mpxOutA, stereoA, pilotA, rdsA, tpA, taA, msA, ctA;
    Knob drive, limRel, mpxLevel, pilot, rdsLevel;
    juce::ComboBox preEmph, pty;
    std::unique_ptr<ComboAtt> preEmphA, ptyA;
    juce::TextEditor piE, psE, rtE;
    juce::Label piL, psL, rtL, ptyL, emphL;

    juce::Rectangle<int> headerArea, statusArea, specPanel, meterPanel, stagePanel, stereoPanel, rdsPanel;
    float devKHz = 0.0f, devHold = 0.0f, power60 = -120.0f, power1 = -120.0f;
    int holdAge = 0;
    juce::String statusText; juce::Colour statusColour { bp::ui::dim };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FmPanel)
};

// ------------------------------------------------------------------ venster
class FmWindow : public juce::DocumentWindow
{
public:
    FmWindow (BroadcastProcessor& p, juce::LookAndFeel& lnf, std::function<void()> onClosed)
        : juce::DocumentWindow ("Broadcast Processor - FM / MPX / RDS", bp::ui::bg, juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton),
          closed (std::move (onClosed))
    {
        setLookAndFeel (&lnf);
        setUsingNativeTitleBar (true);
        setContentOwned (new FmPanel (p), true);
        setResizable (false, false);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }
    ~FmWindow() override { setLookAndFeel (nullptr); }
    void closeButtonPressed() override { if (closed) closed(); }

private:
    std::function<void()> closed;
};
