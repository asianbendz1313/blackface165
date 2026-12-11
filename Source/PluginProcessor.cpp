#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace {
constexpr float voltsAtFullScale = 2.0f;   // 0 dBFS at the interface = 2 V peak at the "input jack" (typical Hi-Z input with moderate gain)
constexpr float outputNorm = 1.0f / 20.0f; // ~20 V peak on the 4 ohm secondary -> 0 dBFS
// delay subdivisions, in quarter notes
constexpr double subdivisionQuarters[] = { 2.0, 1.0, 1.5, 2.0 / 3.0, 0.5, 0.75, 1.0 / 3.0, 0.25 };
}

const juce::StringArray& BlackfaceProcessor::subdivisionNames() {
    static const juce::StringArray names { "1/2", "1/4", "1/4 dotted", "1/4 triplet", "1/8", "1/8 dotted", "1/8 triplet", "1/16" };
    return names;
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
    auto knob0 = [] (const char* id, const char* name, float def) {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 10.0f, 0.01f), def);
    };
    auto pct = [] (const char* id, const char* name, float hi, float def) {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, hi, 0.1f), def,
                                                      AudioParameterFloatAttributes().withLabel ("%"));
    };
    auto onOff = [] (const char* id, const char* name, bool def) {
        return std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def);
    };

    // amp
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "input", 1 }, "Input Trim", NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (onOff ("bright", "Bright", false));
    l.add (knob ("volume", "Volume", 4.0f));
    l.add (knob ("treble", "Treble", 6.0f));
    l.add (knob ("bass", "Bass", 4.0f));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "cab", 1 }, "Cabinet",
                                                   StringArray { "Greenback-style 2x12", "Loaded IR", "Off (direct)" }, 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "master", 1 }, "Output", NormalisableRange<float> (-40.0f, 6.0f, 0.1f), -6.0f,
                                                  AudioParameterFloatAttributes().withLabel ("dB")));
    // 1176-style compressor (first pedal)
    l.add (onOff ("compOn", "Comp On", false));
    l.add (knob0 ("compInput", "Comp Input", 4.0f));
    l.add (knob0 ("compOutput", "Comp Output", 5.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "compAttack", 1 }, "Comp Attack", NormalisableRange<float> (1.0f, 7.0f, 0.01f), 4.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "compRelease", 1 }, "Comp Release", NormalisableRange<float> (1.0f, 7.0f, 0.01f), 4.0f));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "compRatio", 1 }, "Comp Ratio", StringArray { "4:1", "8:1", "12:1", "20:1", "All" }, 0));
    l.add (onOff ("compParallel", "Comp Parallel", false));
    // clean boost (second pedal)
    l.add (onOff ("cboostOn", "Clean Boost On", false));
    l.add (knob0 ("cboostLevel", "Clean Boost Level", 5.0f));
    // JFET preamp pedal (third pedal, in front of the amp)
    l.add (onOff ("boostOn", "Pedal On", false));
    l.add (knob0 ("pedalDrive", "Pedal Drive", 3.0f));
    l.add (knob0 ("pedalBass", "Pedal Bass", 6.0f));
    l.add (knob0 ("pedalTreble", "Pedal Treble", 6.0f));
    l.add (knob0 ("pedalVolume", "Pedal Volume", 6.0f));
    // delay
    l.add (onOff ("delayOn", "Delay On", false));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "delayBpm", 1 }, "Delay Tempo", NormalisableRange<float> (40.0f, 300.0f, 0.1f), 120.0f,
                                                  AudioParameterFloatAttributes().withLabel ("BPM")));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "delayDiv", 1 }, "Delay Subdivision", subdivisionNames(), 5));
    l.add (onOff ("delaySync", "Delay Host Sync", false));
    l.add (pct ("delayFeedback", "Delay Feedback", 95.0f, 35.0f));
    l.add (knob0 ("delayTone", "Delay Tone", 6.0f));
    l.add (pct ("delayMix", "Delay Mix", 100.0f, 25.0f));
    // reverb
    l.add (onOff ("reverbOn", "Reverb On", false));
    l.add (knob0 ("reverbDecay", "Reverb Decay", 5.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "reverbPre", 1 }, "Reverb Pre-delay", NormalisableRange<float> (0.0f, 200.0f, 0.1f), 20.0f,
                                                  AudioParameterFloatAttributes().withLabel ("ms")));
    l.add (knob0 ("reverbTone", "Reverb Tone", 6.0f));
    l.add (pct ("reverbMix", "Reverb Mix", 100.0f, 20.0f));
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

    const double osRate = sampleRate * (1 << osFactorLog2);
    core.prepare (osRate);
    comp.prepare (osRate);
    cleanBoost.prepare (osRate);
    pedal.prepare (osRate);
    delay.prepare (sampleRate);
    reverb.prepare (sampleRate);
    wetL.setSize (1, samplesPerBlock);
    wetR.setSize (1, samplesPerBlock);

    for (auto* s : { &sVolume, &sTreble, &sBass }) s->reset (sampleRate, 0.05);
    sVolume.setCurrentAndTargetValue (*apvts.getRawParameterValue ("volume"));
    sTreble.setCurrentAndTargetValue (*apvts.getRawParameterValue ("treble"));
    sBass.setCurrentAndTargetValue (*apvts.getRawParameterValue ("bass"));
    for (auto* s : { &sMaster, &sInput, &sDelayMix, &sReverbMix }) s->reset (sampleRate, 0.05);
    sMaster.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("master")->load()));
    sInput.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("input")->load()));
    sDelayMix.setCurrentAndTargetValue (0.0f);
    sReverbMix.setCurrentAndTargetValue (0.0f);

    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) samplesPerBlock, 1 };
    for (auto& f : cab) f.prepare (spec);
    updateCabFilters (sampleRate);
    convolution.prepare (spec);
    if (irFile.existsAsFile()) loadImpulseResponse (irFile);
}

void BlackfaceProcessor::updateCabFilters (double fs) {
    // Greenback-style (G12M, 25 W) 2x12, close-mic'd: tight low-end bump, slight
    // low-mid scoop, the forward upper-mid "bark" around 2 kHz with a presence
    // peak near 3.5 kHz, then a steep roll-off and cone break-up notch above 5 kHz.
    using C = juce::dsp::IIR::Coefficients<float>;
    auto db = [] (float d) { return juce::Decibels::decibelsToGain (d); };
    *cab[0].coefficients = *C::makeHighPass (fs, 68.0, 1.1);
    *cab[1].coefficients = *C::makePeakFilter (fs, 120.0, 0.9f, db (2.0f));
    *cab[2].coefficients = *C::makePeakFilter (fs, 420.0, 1.0f, db (-2.5f));
    *cab[3].coefficients = *C::makePeakFilter (fs, 1900.0, 0.9f, db (4.0f));
    *cab[4].coefficients = *C::makePeakFilter (fs, 3500.0, 2.0f, db (3.0f));
    *cab[5].coefficients = *C::makeLowPass (fs, 5400.0, 0.8);
    *cab[6].coefficients = *C::makeLowPass (fs, 6500.0, 0.6);
    *cab[7].coefficients = *C::makeNotch (fs, 8200.0, 1.5);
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
    auto p = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };

    sVolume.setTargetValue (p ("volume"));
    sTreble.setTargetValue (p ("treble"));
    sBass.setTargetValue (p ("bass"));
    sMaster.setTargetValue (juce::Decibels::decibelsToGain (p ("master")));
    sInput.setTargetValue (juce::Decibels::decibelsToGain (p ("input")));
    const bool bright = p ("bright") > 0.5f;
    const int cabMode = (int) p ("cab");
    const bool boostOn = p ("boostOn") > 0.5f;
    pedal.setControls (p ("pedalDrive"), p ("pedalBass"), p ("pedalTreble"), p ("pedalVolume"));
    const bool compOn = p ("compOn") > 0.5f;
    const bool cboostOn = p ("cboostOn") > 0.5f;
    comp.set (p ("compInput"), p ("compOutput"), p ("compAttack"), p ("compRelease"), (int) p ("compRatio"), p ("compParallel") > 0.5f);
    cleanBoost.setLevel (p ("cboostLevel"));

    // ---- delay tempo: host tempo when synced and available, otherwise tap/manual ----
    double bpm = p ("delayBpm");
    bool hostActive = false;
    if (p ("delaySync") > 0.5f)
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                if (auto hb = pos->getBpm()) { bpm = *hb; hostActive = true; }
    hostTempoActive.store (hostActive);
    effectiveBpm.store ((float) bpm);
    const int div = juce::jlimit (0, 7, (int) p ("delayDiv"));
    delay.setTimeSeconds (60.0 / bpm * subdivisionQuarters[div]);
    delay.setFeedback (p ("delayFeedback") / 100.0);
    delay.setTone (p ("delayTone"));
    sDelayMix.setTargetValue (p ("delayOn") > 0.5f ? p ("delayMix") / 100.0f : 0.0f);

    reverb.setDecay (p ("reverbDecay"));
    reverb.setPreDelayMs (p ("reverbPre"));
    reverb.setTone (p ("reverbTone"));
    sReverbMix.setTargetValue (p ("reverbOn") > 0.5f ? p ("reverbMix") / 100.0f : 0.0f);

    // ---- guitar comes in on the first input channel ----
    float* mono = buffer.getWritePointer (0);
    float peak = 0.0f;
    for (int i = 0; i < n; ++i) {
        peak = std::max (peak, std::abs (mono[i]));
        mono[i] *= sInput.getNextValue() * voltsAtFullScale;
    }
    inputPeak.store (std::max (peak, inputPeak.load() * 0.9f));

    // ---- pedals (compressor -> clean boost -> JFET preamp) + amp, 4x oversampled ----
    juce::dsp::AudioBlock<float> block (&mono, 1, (size_t) n);
    auto up = oversampler->processSamplesUp (block);
    float* x = up.getChannelPointer (0);
    const int factor = 1 << osFactorLog2;
    const int upN = (int) up.getNumSamples();
    constexpr int chunk = 16;   // base-rate samples per parameter update

    for (int start = 0; start < n; start += chunk) {
        const int len = std::min (chunk, n - start);
        bassman::BassmanCore::Params cp;
        cp.volume = sVolume.skip (len);
        cp.treble = sTreble.skip (len);
        cp.bass = sBass.skip (len);
        cp.bright = bright;
        core.setParams (cp);
        for (int i = start * factor; i < std::min (upN, (start + len) * factor); ++i) {
            double v = x[i];
            if (compOn) v = comp.process (v);
            if (cboostOn) v = cleanBoost.process (v);
            if (boostOn) v = pedal.process (v);
            x[i] = (float) core.process (v) * outputNorm;
        }
    }
    oversampler->processSamplesDown (block);
    compGainReduction.store (compOn ? (float) comp.gainReductionDb() : 0.0f);

    // ---- cabinet ----
    if (cabMode == 0) {
        for (auto& f : cab)
            for (int i = 0; i < n; ++i) mono[i] = f.processSample (mono[i]);
    } else if (cabMode == 1 && irFile.existsAsFile()) {
        juce::dsp::ProcessContextReplacing<float> ctx (block);
        convolution.process (ctx);
    }

    // ---- delay (mono) then plate reverb (stereo) ----
    if (wetL.getNumSamples() < n) { wetL.setSize (1, n, false, false, true); wetR.setSize (1, n, false, false, true); }
    float* L = wetL.getWritePointer (0);
    float* R = wetR.getWritePointer (0);
    for (int i = 0; i < n; ++i) {
        const float dry = mono[i];
        const float d = delay.process (dry);
        const float withDelay = dry + sDelayMix.getNextValue() * d;
        float rl, rr;
        reverb.process (withDelay, rl, rr);
        const float rm = sReverbMix.getNextValue();
        const float g = sMaster.getNextValue();
        L[i] = std::clamp ((withDelay + rm * rl) * g, -1.5f, 1.5f);
        R[i] = std::clamp ((withDelay + rm * rr) * g, -1.5f, 1.5f);
    }
    buffer.copyFrom (0, 0, wetL, 0, 0, n);
    if (buffer.getNumChannels() > 1) buffer.copyFrom (1, 0, wetR, 0, 0, n);
    for (int ch = 2; ch < buffer.getNumChannels(); ++ch) buffer.copyFrom (ch, 0, wetL, 0, 0, n);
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
