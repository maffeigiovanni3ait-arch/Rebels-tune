#pragma once
#include "TuneProcessor.h"
#include <deque>

class TuneLookAndFeel : public juce::LookAndFeel_V4
{
public:
    TuneLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    static juce::Colour accent() { return juce::Colour (0xffe3202a); }
};

class TuneEditor : public juce::AudioProcessorEditor, public juce::Timer
{
public:
    explicit TuneEditor (TuneProcessor&);
    ~TuneEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    struct Knob { juce::Slider slider; juce::Label label; std::unique_ptr<SliderAtt> att; };

    void stepPreset (int delta);
    void drawPitchView (juce::Graphics&, juce::Rectangle<float> r, float s);

    TuneProcessor& proc;
    TuneLookAndFeel lnf;
    std::array<Knob, tune::kNumFloatParams> knobs;
    juce::Label keyLabel, scaleLabel;
    juce::ComboBox keyBox, scaleBox, presetBox;
    std::unique_ptr<ComboAtt> keyAtt, scaleAtt;
    juce::TextButton prevBtn { "<" }, nextBtn { ">" };
    juce::ToggleButton bypassBtn { "BYPASS" };
    std::unique_ptr<ButtonAtt> bypassAtt;
    juce::Image logo;
    juce::Rectangle<int> logoRect;
    juce::Rectangle<float> pitchPanel, keyPanel, corrPanel, outPanel, graphRect;
    std::deque<std::pair<float, float>> history; // (rilevata, corretta)
    float viewCentre = 60.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TuneEditor)
};
