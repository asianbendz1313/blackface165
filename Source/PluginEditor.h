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
    struct Toggle {
        juce::ToggleButton button;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> att;
    };
    void setupKnob (Knob&, const juce::String& paramId, const juce::String& text, bool panelScale);
    void setupToggle (Toggle&, const juce::String& paramId, const juce::String& text, bool led);
    void tap();

    BlackfaceProcessor& proc;
    PanelLookAndFeel lnf;

    // amp
    Knob volume, treble, bass, input, master;
    Toggle bright;
    juce::ComboBox cabBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> cabAtt;
    juce::TextButton loadIr { "Load IR..." };
    juce::Label irLabel;
    std::unique_ptr<juce::FileChooser> chooser;

    // 1176-style compressor
    Toggle compOn, compParallel;
    Knob compInput, compOutput, compAttack, compRelease;
    juce::ComboBox ratioBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> ratioAtt;
    float grMeter = 0.0f;

    // clean boost
    Toggle cboostOn;
    Knob cboostLevel;

    // JFET preamp pedal
    Toggle boostOn;
    Knob pedalDrive, pedalBass, pedalTreble, pedalVolume;

    // delay
    Toggle delayOn, delaySync;
    juce::TextButton tapButton { "TAP" };
    juce::Label bpmLabel;
    juce::ComboBox divBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> divAtt;
    Knob delayFeedback, delayTone, delayMix;
    std::vector<double> tapTimes;
    int tapFlash = 0;

    // reverb
    Toggle reverbOn;
    Knob reverbDecay, reverbPre, reverbTone, reverbMix;

    float meter = 0.0f;
    bool clipLit = false;
    int clipHold = 0;
};
