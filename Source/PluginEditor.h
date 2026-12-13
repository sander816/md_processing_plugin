#pragma once
#include "PluginProcessor.h"
#include "Gui.h"
#include "SpectrumView.h"
#include "FmWindow.h"

class BroadcastEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit BroadcastEditor (BroadcastProcessor&);
    ~BroadcastEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    struct KnobCell
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<SliderAtt> att;
    };

    void makeKnob (KnobCell&, const juce::String& paramId, const juce::String& name, juce::Colour accent);
    static void placeKnob (KnobCell&, juce::Rectangle<int>);
    void drawPanel (juce::Graphics&, juce::Rectangle<int>, const juce::String& title, juce::Colour accent) const;
    void timerCallback() override;
    void refreshPresetList();
    void promptSavePreset();

    BroadcastProcessor& proc;
    bp::ui::ModernLnF lnf;

    // meters / displays
    bp::ui::LevelMeter inMeter, outMeter;
    bp::ui::VuMeter vu;
    bp::ui::LufsDisplay lufs;
    juce::TextButton lufsReset { "RST" };
    bp::ui::GrMeter agcMeter, limMeter, clipMeter;
    std::array<bp::ui::GrMeter, bp::numBands> bandMeters;
    SpectrumView spectrum;

    // controls
    KnobCell inputKnob, ceilingKnob, limReleaseKnob;
    KnobCell bassAmtKnob, bassFreqKnob, presAmtKnob, presFreqKnob, widthKnob, monoKnob, clipHeadKnob, clipSoftKnob;
    KnobCell agcTarget, agcRange, agcSpeed, agcGate;
    std::array<std::array<KnobCell, 5>, bp::numBands> bandKnobs;

    juce::ToggleButton mbToggle { "MULTIBAND" }, agcToggle { "AGC" }, excToggle { "ENHANCER" },
                       stToggle { "STEREO" }, clipToggle { "CLIPPER" };
    std::unique_ptr<ButtonAtt> mbAtt, agcAtt, excAtt, stAtt, clipAtt;
    juce::ComboBox presetBox;
    juce::TextButton saveButton { "Save" };
    juce::TextButton fmButton { "FM / MPX" };
    std::unique_ptr<FmWindow> fmWindow;
    void toggleFmWindow();

    // layout
    juce::Rectangle<int> headerArea, inPanel, outPanel, specPanel, agcPanel, enhPanel, stPanel, clipPanel, limPanel;
    std::array<juce::Rectangle<int>, bp::numBands> bandPanels, bandInfoAreas;
    juce::Rectangle<int> limMeterLabelArea, outPeakTextArea;
    std::array<float, bp::numSplits> lastXo {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BroadcastEditor)
};
