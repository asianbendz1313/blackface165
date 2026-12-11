#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "dsp/BassmanCore.h"
#include "dsp/Effects.h"

class BlackfaceProcessor : public juce::AudioProcessor {
public:
    BlackfaceProcessor();
    ~BlackfaceProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    using juce::AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Blackface 165"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    void loadImpulseResponse (const juce::File& f);
    juce::String getIrName() const { return irFile.getFileNameWithoutExtension(); }

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> inputPeak { 0.0f };
    std::atomic<float> effectiveBpm { 120.0f };   // tempo the delay is using (tap or host)
    std::atomic<bool> hostTempoActive { false };
    std::atomic<float> compGainReduction { 0.0f };   // dB, for the meter

    static const juce::StringArray& subdivisionNames();

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void updateCabFilters (double fs);

    static constexpr int osFactorLog2 = 2;          // 4x oversampling
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    bassman::BassmanCore core;
    juce::SmoothedValue<double> sVolume, sTreble, sBass;
    juce::SmoothedValue<float> sMaster, sInput;

    using Biquad = juce::dsp::IIR::Filter<float>;
    std::array<Biquad, 8> cab;
    juce::AudioBuffer<float> wetL, wetR;

    bassman::FetCompressor comp;
    bassman::CleanBoost cleanBoost;
    bassman::JfetPreamp pedal;
    bassman::TempoDelay delay;
    bassman::PlateReverb reverb;
    juce::SmoothedValue<float> sDelayMix, sReverbMix;
    juce::dsp::Convolution convolution;
    juce::File irFile;
    double baseRate = 48000.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BlackfaceProcessor)
};
