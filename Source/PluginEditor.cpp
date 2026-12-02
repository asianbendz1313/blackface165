#include "PluginEditor.h"

using namespace juce;

namespace {
const Colour panelBlack { 0xff121212 };
const Colour panelText  { 0xffeae6da };
const Colour silver     { 0xffbfc3c7 };
const Colour jewelRed   { 0xffd2232a };
}

PanelLookAndFeel::PanelLookAndFeel() {
    setColour (Label::textColourId, panelText);
    setColour (ComboBox::backgroundColourId, Colour (0xff1e1e1e));
    setColour (ComboBox::outlineColourId, silver.withAlpha (0.5f));
    setColour (ComboBox::textColourId, panelText);
    setColour (TextButton::buttonColourId, Colour (0xff1e1e1e));
    setColour (TextButton::textColourOffId, panelText);
    setColour (PopupMenu::backgroundColourId, Colour (0xff1e1e1e));
}

void PanelLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider& s) {
    const auto bounds = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float r = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const bool numbered = s.getProperties()["panelScale"];

    // numbers / ticks printed on the panel around the knob
    if (numbered) {
        g.setColour (panelText);
        g.setFont (FontOptions (r * 0.22f, Font::bold));
        for (int i = 1; i <= 10; ++i) {
            const float a = start + (end - start) * (i - 1) / 9.0f;
            const auto p = c.getPointOnCircumference (r * 0.9f, a);
            g.drawText (String (i), Rectangle<float> (r * 0.3f, r * 0.24f).withCentre (p), Justification::centred);
        }
    }
    // skirted black knob
    const float kr = numbered ? r * 0.66f : r * 0.8f;
    g.setColour (Colours::black.withAlpha (0.6f));
    g.fillEllipse (Rectangle<float> (kr * 2, kr * 2).withCentre (c.translated (0, 3)));
    g.setGradientFill (ColourGradient (Colour (0xff3a3a3a), c.x, c.y - kr, Colour (0xff050505), c.x, c.y + kr, false));
    g.fillEllipse (Rectangle<float> (kr * 2, kr * 2).withCentre (c));
    const float cap = kr * 0.62f;
    g.setGradientFill (ColourGradient (Colour (0xff2a2a2a), c.x, c.y - cap, Colour (0xff0a0a0a), c.x, c.y + cap, false));
    g.fillEllipse (Rectangle<float> (cap * 2, cap * 2).withCentre (c));
    g.setColour (Colours::white.withAlpha (0.08f));
    g.drawEllipse (Rectangle<float> (cap * 2, cap * 2).withCentre (c), 1.0f);
    // pointer line
    const float a = start + pos * (end - start);
    g.setColour (panelText);
    g.drawLine (Line<float> (c.getPointOnCircumference (cap * 0.35f, a), c.getPointOnCircumference (kr * 0.95f, a)), 2.5f);
}

void PanelLookAndFeel::drawToggleButton (Graphics& g, ToggleButton& b, bool, bool) {
    // a little chrome toggle switch, up = on
    auto r = b.getLocalBounds().toFloat();
    auto sw = r.removeFromTop (r.getHeight() - 18).withSizeKeepingCentre (18, 34);
    g.setColour (silver.darker (0.6f));
    g.fillEllipse (sw.withSizeKeepingCentre (18, 18));
    const bool on = b.getToggleState();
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
    setupKnob (volume, "volume", "VOLUME", true);
    setupKnob (treble, "treble", "TREBLE", true);
    setupKnob (bass, "bass", "BASS", true);
    setupKnob (input, "input", "INPUT TRIM", false);
    setupKnob (master, "master", "OUTPUT", false);

    addAndMakeVisible (bright);
    brightAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "bright", bright);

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

    setSize (900, 330);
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
    k.label.setFont (FontOptions (panelScale ? 14.0f : 11.0f, Font::bold));
    k.label.setJustificationType (Justification::centred);
    addAndMakeVisible (k.label);
    k.att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k.slider);
}

void BlackfaceEditor::paint (Graphics& g) {
    auto r = getLocalBounds().toFloat();
    // tolex frame
    g.fillAll (Colour (0xff0b0b0b));
    // black faceplate with silver trim
    auto plate = r.reduced (14.0f, 40.0f).withTrimmedBottom (-6.0f);
    g.setColour (silver);
    g.fillRoundedRectangle (plate.expanded (3.0f), 6.0f);
    g.setGradientFill (ColourGradient (Colour (0xff1c1c1c), 0, plate.getY(), panelBlack, 0, plate.getBottom(), false));
    g.fillRoundedRectangle (plate, 4.0f);

    // header
    g.setColour (panelText);
    g.setFont (FontOptions (26.0f, Font::bold | Font::italic));
    g.drawText ("Blackface 165", r.withHeight (40.0f).withTrimmedLeft (22.0f), Justification::centredLeft);
    g.setFont (FontOptions (11.0f));
    g.setColour (panelText.withAlpha (0.6f));
    g.drawText ("AB165 normal channel circuit model  |  2x 6L6GC  |  GZ34", r.withHeight (40.0f).withTrimmedRight (22.0f), Justification::centredRight);

    // section divider
    g.setColour (silver.withAlpha (0.35f));
    g.drawLine (640.0f, plate.getY() + 18.0f, 640.0f, plate.getBottom() - 18.0f, 1.0f);

    // input meter + clip lamp (above the input trim)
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

    g.setColour (panelText.withAlpha (0.45f));
    g.setFont (FontOptions (10.0f));
    g.drawText ("Tip: set Input Trim so your hardest picking peaks near the top of the meter, then use Volume like the amp.",
                r.removeFromBottom (24.0f), Justification::centred);
}

void BlackfaceEditor::resized() {
    auto place = [] (Knob& k, Rectangle<int> area) {
        k.label.setBounds (area.removeFromBottom (20));
        k.slider.setBounds (area);
    };
    place (input, { 30, 92, 78, 110 });
    bright.setBounds (130, 112, 70, 80);
    place (volume, { 210, 78, 130, 160 });
    place (treble, { 340, 78, 130, 160 });
    place (bass, { 470, 78, 130, 160 });

    cabBox.setBounds (660, 88, 210, 26);
    loadIr.setBounds (660, 122, 100, 24);
    irLabel.setBounds (764, 122, 106, 24);
    place (master, { 720, 158, 90, 120 });
}

void BlackfaceEditor::timerCallback() {
    const float pk = proc.inputPeak.exchange (0.0f);
    meter = std::max (pk, meter * 0.85f);
    if (pk >= 0.99f) clipHold = 45;
    clipLit = clipHold > 0;
    if (clipHold > 0) --clipHold;
    repaint (20, 60, 100, 30);
}
