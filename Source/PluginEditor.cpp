#include "PluginEditor.h"

using namespace juce;

namespace {
const Colour panelBlack { 0xff121212 };
const Colour panelText  { 0xffeae6da };
const Colour silver     { 0xffbfc3c7 };
const Colour jewelRed   { 0xffd2232a };
const Colour pedalFace  { 0xff1d2a24 };
const Colour rackFace   { 0xff1b1b1f };
}

PanelLookAndFeel::PanelLookAndFeel() {
    setColour (Label::textColourId, panelText);
    setColour (ComboBox::backgroundColourId, Colour (0xff1e1e1e));
    setColour (ComboBox::outlineColourId, silver.withAlpha (0.5f));
    setColour (ComboBox::textColourId, panelText);
    setColour (TextButton::buttonColourId, Colour (0xff1e1e1e));
    setColour (TextButton::buttonOnColourId, jewelRed);
    setColour (TextButton::textColourOffId, panelText);
    setColour (PopupMenu::backgroundColourId, Colour (0xff1e1e1e));
}

void PanelLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider& s) {
    const auto bounds = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float r = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const bool numbered = s.getProperties()["panelScale"];

    if (numbered) {     // numbers printed on the panel around the knob
        g.setColour (panelText);
        g.setFont (FontOptions (r * 0.22f, Font::bold));
        for (int i = 1; i <= 10; ++i) {
            const float a = start + (end - start) * (i - 1) / 9.0f;
            const auto p = c.getPointOnCircumference (r * 0.9f, a);
            g.drawText (String (i), Rectangle<float> (r * 0.3f, r * 0.24f).withCentre (p), Justification::centred);
        }
    } else {            // tick marks for the smaller knobs
        g.setColour (panelText.withAlpha (0.35f));
        for (int i = 0; i <= 10; ++i) {
            const float a = start + (end - start) * i / 10.0f;
            g.drawLine (Line<float> (c.getPointOnCircumference (r * 0.86f, a), c.getPointOnCircumference (r * 0.98f, a)), 1.2f);
        }
    }
    const float kr = numbered ? r * 0.66f : r * 0.72f;
    g.setColour (Colours::black.withAlpha (0.6f));
    g.fillEllipse (Rectangle<float> (kr * 2, kr * 2).withCentre (c.translated (0, 3)));
    g.setGradientFill (ColourGradient (Colour (0xff3a3a3a), c.x, c.y - kr, Colour (0xff050505), c.x, c.y + kr, false));
    g.fillEllipse (Rectangle<float> (kr * 2, kr * 2).withCentre (c));
    const float cap = kr * 0.62f;
    g.setGradientFill (ColourGradient (Colour (0xff2a2a2a), c.x, c.y - cap, Colour (0xff0a0a0a), c.x, c.y + cap, false));
    g.fillEllipse (Rectangle<float> (cap * 2, cap * 2).withCentre (c));
    g.setColour (Colours::white.withAlpha (0.08f));
    g.drawEllipse (Rectangle<float> (cap * 2, cap * 2).withCentre (c), 1.0f);
    const float a = start + pos * (end - start);
    g.setColour (panelText);
    g.drawLine (Line<float> (c.getPointOnCircumference (cap * 0.35f, a), c.getPointOnCircumference (kr * 0.95f, a)), 2.5f);
}

void PanelLookAndFeel::drawToggleButton (Graphics& g, ToggleButton& b, bool highlighted, bool) {
    auto r = b.getLocalBounds().toFloat();
    const bool on = b.getToggleState();
    if (b.getProperties()["led"]) {   // LED + label, for effect on/off
        const auto led = Rectangle<float> (12.0f, 12.0f).withCentre ({ r.getX() + 9.0f, r.getCentreY() });
        g.setColour (on ? jewelRed.brighter (0.3f) : Colour (0xff3a1416));
        g.fillEllipse (led);
        if (on) { g.setColour (jewelRed.withAlpha (0.35f)); g.fillEllipse (led.expanded (4.0f)); }
        g.setColour (silver.withAlpha (highlighted ? 0.9f : 0.6f));
        g.drawEllipse (led, 1.0f);
        g.setColour (panelText);
        g.setFont (FontOptions (11.0f, Font::bold));
        g.drawText (b.getButtonText(), r.withTrimmedLeft (22.0f), Justification::centredLeft);
        return;
    }
    // chrome toggle switch, up = on
    auto sw = r.removeFromTop (r.getHeight() - 18).withSizeKeepingCentre (18, 34);
    g.setColour (silver.darker (0.6f));
    g.fillEllipse (sw.withSizeKeepingCentre (18, 18));
    const auto tip = sw.getCentre().translated (0, on ? -14.0f : 14.0f);
    g.setColour (silver);
    g.drawLine (Line<float> (sw.getCentre(), tip), 5.0f);
    g.fillEllipse (Rectangle<float> (8, 8).withCentre (tip));
    g.setColour (panelText);
    g.setFont (FontOptions (12.0f, Font::bold));
    g.drawText (b.getButtonText(), r, Justification::centred);
}

BlackfaceEditor::BlackfaceEditor (BlackfaceProcessor& p) : AudioProcessorEditor (p), proc (p) {
    setLookAndFeel (&lnf);
    // amp
    setupKnob (volume, "volume", "VOLUME", true);
    setupKnob (treble, "treble", "TREBLE", true);
    setupKnob (bass, "bass", "BASS", true);
    setupKnob (input, "input", "INPUT TRIM", false);
    setupKnob (master, "master", "OUTPUT", false);
    setupToggle (bright, "bright", "BRIGHT", false);

    cabBox.addItemList (proc.apvts.getParameter ("cab")->getAllValueStrings(), 1);
    addAndMakeVisible (cabBox);
    cabAtt = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "cab", cabBox);

    addAndMakeVisible (loadIr);
    loadIr.onClick = [this] {
        chooser = std::make_unique<FileChooser> ("Choose a cabinet impulse response", File(), "*.wav;*.aif;*.aiff");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc) {
            const auto f = fc.getResult();
            if (f.existsAsFile()) {
                proc.loadImpulseResponse (f);
                if (auto* prm = proc.apvts.getParameter ("cab")) prm->setValueNotifyingHost (prm->convertTo0to1 (1.0f));
                irLabel.setText (proc.getIrName(), dontSendNotification);
            }
        });
    };
    irLabel.setText (proc.getIrName().isEmpty() ? String ("no IR loaded") : proc.getIrName(), dontSendNotification);
    irLabel.setFont (FontOptions (11.0f));
    irLabel.setJustificationType (Justification::centred);
    addAndMakeVisible (irLabel);

    // JFET preamp pedal
    setupToggle (boostOn, "boostOn", "ON", true);
    setupKnob (pedalDrive, "pedalDrive", "DRIVE", false);
    setupKnob (pedalVolume, "pedalVolume", "VOLUME", false);
    setupKnob (pedalBass, "pedalBass", "BASS", false);
    setupKnob (pedalTreble, "pedalTreble", "TREBLE", false);

    // delay
    setupToggle (delayOn, "delayOn", "ON", true);
    setupToggle (delaySync, "delaySync", "HOST SYNC", true);
    tapButton.onClick = [this] { tap(); };
    addAndMakeVisible (tapButton);
    bpmLabel.setFont (FontOptions (13.0f, Font::bold));
    bpmLabel.setJustificationType (Justification::centred);
    bpmLabel.setText (String (proc.apvts.getRawParameterValue ("delayBpm")->load(), 1) + " BPM", dontSendNotification);
    addAndMakeVisible (bpmLabel);
    divBox.addItemList (BlackfaceProcessor::subdivisionNames(), 1);
    addAndMakeVisible (divBox);
    divAtt = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "delayDiv", divBox);
    setupKnob (delayFeedback, "delayFeedback", "FEEDBACK", false);
    setupKnob (delayTone, "delayTone", "TONE", false);
    setupKnob (delayMix, "delayMix", "MIX", false);

    // reverb
    setupToggle (reverbOn, "reverbOn", "ON", true);
    setupKnob (reverbDecay, "reverbDecay", "DECAY", false);
    setupKnob (reverbPre, "reverbPre", "PRE-DELAY", false);
    setupKnob (reverbTone, "reverbTone", "TONE", false);
    setupKnob (reverbMix, "reverbMix", "MIX", false);

    setSize (900, 590);
    startTimerHz (30);
}

BlackfaceEditor::~BlackfaceEditor() { setLookAndFeel (nullptr); }

void BlackfaceEditor::setupKnob (Knob& k, const String& id, const String& text, bool panelScale) {
    k.slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    k.slider.setRotaryParameters (MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
    k.slider.getProperties().set ("panelScale", panelScale);
    k.slider.setPopupDisplayEnabled (true, true, this);
    addAndMakeVisible (k.slider);
    k.label.setText (text, dontSendNotification);
    k.label.setFont (FontOptions (panelScale ? 14.0f : 10.5f, Font::bold));
    k.label.setJustificationType (Justification::centred);
    addAndMakeVisible (k.label);
    k.att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k.slider);
}

void BlackfaceEditor::setupToggle (Toggle& t, const String& id, const String& text, bool led) {
    t.button.setButtonText (text);
    t.button.getProperties().set ("led", led);
    addAndMakeVisible (t.button);
    t.att = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, id, t.button);
}

void BlackfaceEditor::tap() {
    const double now = Time::getMillisecondCounterHiRes();
    if (! tapTimes.empty() && now - tapTimes.back() > 2000.0) tapTimes.clear();
    tapTimes.push_back (now);
    if (tapTimes.size() > 5) tapTimes.erase (tapTimes.begin());
    tapFlash = 4;
    if (tapTimes.size() >= 2) {
        const double avg = (tapTimes.back() - tapTimes.front()) / (double) (tapTimes.size() - 1);
        const float bpm = (float) jlimit (40.0, 300.0, 60000.0 / avg);
        if (auto* prm = proc.apvts.getParameter ("delayBpm")) prm->setValueNotifyingHost (prm->convertTo0to1 (bpm));
        if (auto* s = proc.apvts.getParameter ("delaySync")) s->setValueNotifyingHost (0.0f);   // tapping takes over from host tempo
    }
}

void BlackfaceEditor::paint (Graphics& g) {
    auto r = getLocalBounds().toFloat();
    g.fillAll (Colour (0xff0b0b0b));

    // ---- amp faceplate ----
    auto plate = Rectangle<float> (14.0f, 40.0f, r.getWidth() - 28.0f, 256.0f);
    g.setColour (silver);
    g.fillRoundedRectangle (plate.expanded (3.0f), 6.0f);
    g.setGradientFill (ColourGradient (Colour (0xff1c1c1c), 0, plate.getY(), panelBlack, 0, plate.getBottom(), false));
    g.fillRoundedRectangle (plate, 4.0f);

    g.setColour (panelText);
    g.setFont (FontOptions (26.0f, Font::bold | Font::italic));
    g.drawText ("Blackface 165", Rectangle<float> (22.0f, 0.0f, 400.0f, 40.0f), Justification::centredLeft);
    g.setFont (FontOptions (11.0f));
    g.setColour (panelText.withAlpha (0.6f));
    g.drawText ("AB165 normal channel circuit model  |  2x 6L6GC  |  GZ34", Rectangle<float> (0.0f, 0.0f, r.getWidth() - 22.0f, 40.0f), Justification::centredRight);

    g.setColour (silver.withAlpha (0.35f));
    g.drawLine (640.0f, plate.getY() + 18.0f, 640.0f, plate.getBottom() - 18.0f, 1.0f);

    // input meter
    auto m = Rectangle<float> (34.0f, 70.0f, 70.0f, 8.0f);
    g.setColour (Colour (0xff2b2b2b));
    g.fillRoundedRectangle (m, 3.0f);
    const float lvl = jlimit (0.0f, 1.0f, (Decibels::gainToDecibels (meter, -48.0f) + 48.0f) / 48.0f);
    g.setColour (meter > 0.89f ? jewelRed : Colour (0xff7fc97f));
    g.fillRoundedRectangle (m.withWidth (m.getWidth() * lvl), 3.0f);
    g.setColour (panelText.withAlpha (0.6f));
    g.setFont (FontOptions (10.0f));
    g.drawText (clipLit ? "INPUT CLIP" : "input level", m.translated (0, 9).withHeight (12), Justification::centred);

    // pilot jewel
    const auto jewel = Rectangle<float> (26.0f, 26.0f).withCentre ({ 614.0f, 262.0f });
    g.setGradientFill (ColourGradient (jewelRed.brighter (0.6f), jewel.getX() + 8, jewel.getY() + 6, jewelRed.darker (0.7f),
                                       jewel.getRight(), jewel.getBottom(), true));
    g.fillEllipse (jewel);
    g.setColour (silver);
    g.drawEllipse (jewel.expanded (2.0f), 3.0f);

    // ---- effects row: boost pedal, delay, plate reverb ----
    auto section = [&] (Rectangle<float> b, Colour face, const String& title, const String& sub) {
        g.setColour (Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (b.translated (0, 3), 8.0f);
        g.setColour (face);
        g.fillRoundedRectangle (b, 8.0f);
        g.setColour (silver.withAlpha (0.4f));
        g.drawRoundedRectangle (b, 8.0f, 1.2f);
        g.setColour (panelText);
        g.setFont (FontOptions (14.0f, Font::bold));
        g.drawText (title, b.reduced (12.0f, 8.0f).withHeight (18.0f), Justification::centredLeft);
        g.setColour (panelText.withAlpha (0.5f));
        g.setFont (FontOptions (10.0f));
        g.drawText (sub, b.reduced (12.0f, 8.0f).withHeight (18.0f), Justification::centredRight);
    };
    section ({ 14.0f, 312.0f, 196.0f, 236.0f }, pedalFace, "JFET PREAMP", "3x J201");
    section ({ 220.0f, 312.0f, 400.0f, 236.0f }, rackFace, "DELAY", "tap tempo");
    section ({ 630.0f, 312.0f, 256.0f, 236.0f }, rackFace, "PLATE REVERB", "stereo");

    if (tapFlash > 0) {
        g.setColour (jewelRed.withAlpha (0.5f));
        g.drawRoundedRectangle (tapButton.getBounds().toFloat().expanded (3.0f), 6.0f, 3.0f);
    }

    g.setColour (panelText.withAlpha (0.45f));
    g.setFont (FontOptions (10.0f));
    g.drawText ("Tip: set Input Trim so your hardest picking peaks near the top of the meter, then use Volume like the amp.",
                r.removeFromBottom (36.0f), Justification::centred);
}

void BlackfaceEditor::resized() {
    auto place = [] (Knob& k, Rectangle<int> area) {
        k.label.setBounds (area.removeFromBottom (18));
        k.slider.setBounds (area);
    };
    // amp
    place (input, { 30, 92, 78, 110 });
    bright.button.setBounds (130, 112, 70, 80);
    place (volume, { 210, 70, 130, 160 });
    place (treble, { 340, 70, 130, 160 });
    place (bass, { 470, 70, 130, 160 });
    cabBox.setBounds (660, 80, 210, 26);
    loadIr.setBounds (660, 114, 100, 24);
    irLabel.setBounds (764, 114, 106, 24);
    place (master, { 720, 150, 90, 120 });

    // JFET preamp pedal: 2x2 knobs
    boostOn.button.setBounds (26, 340, 80, 22);
    place (pedalDrive,  { 24, 368, 86, 88 });
    place (pedalVolume, { 114, 368, 86, 88 });
    place (pedalBass,   { 24, 456, 86, 88 });
    place (pedalTreble, { 114, 456, 86, 88 });

    // delay
    delayOn.button.setBounds (232, 340, 60, 22);
    divBox.setBounds (340, 340, 150, 24);
    delaySync.button.setBounds (502, 340, 110, 22);
    tapButton.setBounds (236, 392, 92, 64);
    bpmLabel.setBounds (226, 462, 112, 22);
    place (delayFeedback, { 340, 384, 92, 120 });
    place (delayTone, { 432, 384, 92, 120 });
    place (delayMix, { 524, 384, 92, 120 });

    // reverb
    reverbOn.button.setBounds (642, 340, 60, 22);
    place (reverbDecay, { 638, 392, 62, 100 });
    place (reverbPre, { 700, 392, 62, 100 });
    place (reverbTone, { 762, 392, 62, 100 });
    place (reverbMix, { 824, 392, 62, 100 });
}

void BlackfaceEditor::timerCallback() {
    const float pk = proc.inputPeak.exchange (0.0f);
    meter = std::max (pk, meter * 0.85f);
    if (pk >= 0.99f) clipHold = 45;
    clipLit = clipHold > 0;
    if (clipHold > 0) --clipHold;
    repaint (20, 60, 100, 30);

    const String bpmText = String (proc.effectiveBpm.load(), 1) + (proc.hostTempoActive.load() ? " BPM (host)" : " BPM");
    if (bpmLabel.getText() != bpmText) bpmLabel.setText (bpmText, dontSendNotification);
    if (tapFlash > 0 && --tapFlash == 0) repaint();
    else if (tapFlash > 0) repaint (tapButton.getBounds().expanded (6));
}
