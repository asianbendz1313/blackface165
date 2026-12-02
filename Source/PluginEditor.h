#pragma once
#include "PluginProcessor.h"

class PanelLookAndFeel : public juce::LookAndFeel_V4 {
public:
    PanelLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
};

class BlackfaceEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit BlackfaceEditor (BlackfaceProcessor&);
    ~BlackfaceEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    struct Knob {
        juce::Slider slider; juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };
    void setupKnob (Knob&, const juce::String& paramId, const juce::String& text, bool panelScale);

    BlackfaceProcessor& proc;
    PanelLookAndFeel lnf;
    Knob volume, treble, bass, input, master;
    juce::ToggleButton bright { "BRIGHT" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> brightAtt;
    juce::ComboBox cabBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> cabAtt;
    juce::TextButton loadIr { "Load IR..." };
    juce::Label irLabel;
    std::unique_ptr<juce::FileChooser> chooser;
    float meter = 0.0f;
    bool clipLit = false;
    int clipHold = 0;
};
