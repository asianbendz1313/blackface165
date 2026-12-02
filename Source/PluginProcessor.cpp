#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace {
constexpr float voltsAtFullScale = 1.0f;   // 0 dBFS at the interface = 1 V peak at the "input jack"
constexpr float outputNorm = 1.0f / 20.0f; // ~20 V peak on the 4 ohm secondary -> 0 dBFS
}

BlackfaceProcessor::BlackfaceProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout BlackfaceProcessor::createLayout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto knob = [] (const char* id, const char* name, float def) {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (1.0f, 10.0f, 0.01f), def);
    };
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "input", 1 }, "Input Trim", NormalisableRange<float> (-18.0f, 18.0f, 0.1f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "bright", 1 }, "Bright", false));
    l.add (knob ("volume", "Volume", 4.0f));
    l.add (knob ("treble", "Treble", 6.0f));
    l.add (knob ("bass", "Bass", 4.0f));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "cab", 1 }, "Cabinet",
                                                   StringArray { "2x12 (built-in)", "Loaded IR", "Off (direct)" }, 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "master", 1 }, "Output", NormalisableRange<float> (-40.0f, 6.0f, 0.1f), -6.0f,
                                                  AudioParameterFloatAttributes().withLabel ("dB")));
    return l;
}

bool BlackfaceProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const {
    const auto out = layouts.getMainOutputChannelSet();
    const auto in = layouts.getMainInputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo())
        && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void BlackfaceProcessor::prepareToPlay (double sampleRate, int samplesPerBlock) {
    baseRate = sampleRate;
    oversampler = std::make_unique<juce::dsp::Oversampling<float>> (1, osFactorLog2,
        juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    oversampler->initProcessing ((size_t) samplesPerBlock);
    setLatencySamples ((int) std::round (oversampler->getLatencyInSamples()));

    core.prepare (sampleRate * (1 << osFactorLog2));

    for (auto* s : { &sVolume, &sTreble, &sBass }) s->reset (sampleRate, 0.05);
    sVolume.setCurrentAndTargetValue (*apvts.getRawParameterValue ("volume"));
    sTreble.setCurrentAndTargetValue (*apvts.getRawParameterValue ("treble"));
    sBass.setCurrentAndTargetValue (*apvts.getRawParameterValue ("bass"));
    sMaster.reset (sampleRate, 0.05);
    sInput.reset (sampleRate, 0.05);
    sMaster.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("master")->load()));
    sInput.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("input")->load()));

    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) samplesPerBlock, 1 };
    for (auto& f : cab) f.prepare (spec);
    updateCabFilters (sampleRate);
    convolution.prepare (spec);
    if (irFile.existsAsFile()) loadImpulseResponse (irFile);
}

void BlackfaceProcessor::updateCabFilters (double fs) {
    // Approximate open-back 2x12 piggyback cab, close-mic'd: speaker low-end resonance,
    // slight low-mid dip, upper-mid presence, steep top-end roll-off.
    using C = juce::dsp::IIR::Coefficients<float>;
    *cab[0].coefficients = *C::makeHighPass (fs, 70.0, 0.9);
    *cab[1].coefficients = *C::makePeakFilter (fs, 110.0, 1.2f, juce::Decibels::decibelsToGain (3.0f));
    *cab[2].coefficients = *C::makePeakFilter (fs, 500.0, 0.9f, juce::Decibels::decibelsToGain (-3.0f));
    *cab[3].coefficients = *C::makePeakFilter (fs, 2400.0, 1.4f, juce::Decibels::decibelsToGain (4.0f));
    *cab[4].coefficients = *C::makeLowPass (fs, 5200.0, 0.7);
    *cab[5].coefficients = *C::makeLowPass (fs, 6500.0, 0.55);
}

void BlackfaceProcessor::loadImpulseResponse (const juce::File& f) {
    if (! f.existsAsFile()) return;
    irFile = f;
    convolution.loadImpulseResponse (f, juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::yes, 0,
                                     juce::dsp::Convolution::Normalise::yes);
}

void BlackfaceProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0 || oversampler == nullptr) return;

    sVolume.setTargetValue (*apvts.getRawParameterValue ("volume"));
    sTreble.setTargetValue (*apvts.getRawParameterValue ("treble"));
    sBass.setTargetValue (*apvts.getRawParameterValue ("bass"));
    sMaster.setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("master")->load()));
    sInput.setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("input")->load()));
    const bool bright = apvts.getRawParameterValue ("bright")->load() > 0.5f;
    const int cabMode = (int) apvts.getRawParameterValue ("cab")->load();

    // guitar comes in on the first input channel
    float* mono = buffer.getWritePointer (0);
    float peak = 0.0f;
    for (int i = 0; i < n; ++i) {
        peak = std::max (peak, std::abs (mono[i]));
        mono[i] *= sInput.getNextValue() * voltsAtFullScale;
    }
    inputPeak.store (std::max (peak, inputPeak.load() * 0.9f));

    juce::dsp::AudioBlock<float> block (&mono, 1, (size_t) n);
    auto up = oversampler->processSamplesUp (block);
    float* x = up.getChannelPointer (0);
    const int factor = 1 << osFactorLog2;
    const int upN = (int) up.getNumSamples();
    constexpr int chunk = 16;   // base-rate samples per parameter update

    for (int start = 0; start < n; start += chunk) {
        const int len = std::min (chunk, n - start);
        bassman::BassmanCore::Params p;
        p.volume = sVolume.skip (len);
        p.treble = sTreble.skip (len);
        p.bass = sBass.skip (len);
        p.bright = bright;
        core.setParams (p);
        for (int i = start * factor; i < std::min (upN, (start + len) * factor); ++i)
            x[i] = (float) core.process ((double) x[i]) * outputNorm;
    }
    oversampler->processSamplesDown (block);

    if (cabMode == 0) {
        for (auto& f : cab)
            for (int i = 0; i < n; ++i) mono[i] = f.processSample (mono[i]);
    } else if (cabMode == 1 && irFile.existsAsFile()) {
        juce::dsp::ProcessContextReplacing<float> ctx (block);
        convolution.process (ctx);
    }

    for (int i = 0; i < n; ++i) mono[i] = std::clamp (mono[i] * sMaster.getNextValue(), -1.5f, 1.5f);
    for (int ch = 1; ch < buffer.getNumChannels(); ++ch) buffer.copyFrom (ch, 0, buffer, 0, 0, n);
}

juce::AudioProcessorEditor* BlackfaceProcessor::createEditor() { return new BlackfaceEditor (*this); }

void BlackfaceProcessor::getStateInformation (juce::MemoryBlock& dest) {
    auto state = apvts.copyState();
    state.setProperty ("irPath", irFile.getFullPathName(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void BlackfaceProcessor::setStateInformation (const void* data, int size) {
    if (auto xml = getXmlFromBinary (data, size)) {
        auto state = juce::ValueTree::fromXml (*xml);
        if (state.isValid()) {
            const juce::String path = state.getProperty ("irPath").toString();
            apvts.replaceState (state);
            if (path.isNotEmpty()) loadImpulseResponse (juce::File (path));
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BlackfaceProcessor(); }
