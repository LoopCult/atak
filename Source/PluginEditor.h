#pragma once
#include "PluginProcessor.h"

class AtakLook;
class BandView;
class MeterView;
class XoChip;
class SegmentedChoice;
class ValueEdit;

class AtakEditor : public juce::AudioProcessorEditor
{
public:
    explicit AtakEditor (AtakProcessor&);
    ~AtakEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void refreshForTest();

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;
    static constexpr int nb = AtakProcessor::numBands;

    AtakProcessor& proc;
    std::unique_ptr<AtakLook> look;
    std::unique_ptr<BandView> view[nb];
    std::unique_ptr<MeterView> meters;
    std::unique_ptr<XoChip> chip[3];
    std::unique_ptr<SegmentedChoice> slopeSel;
    std::unique_ptr<ValueEdit> mkEdit[nb], mixEdit, outEdit;   // double-click the number beside a small knob to type an exact value
    std::unique_ptr<juce::Component> logoLink;
    std::unique_ptr<juce::ParameterAttachment> xoAtt[3];
    std::unique_ptr<juce::ResizableCornerComponent> corner;

    juce::Slider tKnob[nb], mkKnob[nb], mixKnob, outKnob, masterKnob;
    std::unique_ptr<SliderAtt> tAtt[nb], mkAtt[nb], mixAtt, outAtt, masterAtt;
    juce::ToggleButton muteBtn[nb], soloBtn[nb], bypBtn[nb], autoBtn[nb], deltaBtn, bypassBtn, clipBtn, initBtn;
    std::unique_ptr<ButtonAtt> muteAtt[nb], soloAtt[nb], bypAtt[nb], autoAtt[nb], deltaAtt, bypassAtt, clipAtt;
    juce::Image logo;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AtakEditor)
};
