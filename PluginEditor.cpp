#include "PluginEditor.h"
#include "Chords.h"

namespace colours
{
    const juce::Colour bg1      { 0xfffbfcff };   // near-white base
    const juce::Colour bg2      { 0xffffffff };   // controls
    const juce::Colour panel    { 0xffffffff };
    const juce::Colour outline  { 0xffdde2ec };
    const juce::Colour text     { 0xff1c2230 };
    const juce::Colour dimText  { 0xff6b7386 };
    const juce::Colour track    { 0xffe7ebf2 };
    const juce::Colour green    { 0xff19c463 };
    const juce::Colour greenHi  { 0xff6ff59b };
    const juce::Colour greenDk  { 0xff0e9f4c };
}

//==============================================================================
GeodeLookAndFeel::GeodeLookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId, colours::text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, colours::dimText);
    setColour (juce::ComboBox::backgroundColourId, colours::bg2);
    setColour (juce::ComboBox::textColourId, colours::text);
    setColour (juce::ComboBox::outlineColourId, colours::outline);
    setColour (juce::ComboBox::arrowColourId, colours::dimText);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colours::white);
    setColour (juce::PopupMenu::textColourId, colours::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xffdcf8e6));
    setColour (juce::PopupMenu::highlightedTextColourId, colours::text);
    setColour (juce::ToggleButton::textColourId, colours::text);
    setColour (juce::TextEditor::textColourId, colours::text);
    setColour (juce::TextEditor::highlightColourId, colours::green.withAlpha (0.3f));
    setColour (juce::CaretComponent::caretColourId, colours::text);
}

juce::ColourGradient GeodeLookAndFeel::iridescent (juce::Rectangle<float> a, float alpha)
{
    // Saturated chromatic sweep that reads well on a white background.
    juce::ColourGradient g (juce::Colour (0xffec4899).withAlpha (alpha), a.getX(), a.getY(),
                            juce::Colour (0xff10b981).withAlpha (alpha), a.getRight(), a.getBottom(), false);
    g.addColour (0.33, juce::Colour (0xff8b5cf6).withAlpha (alpha));
    g.addColour (0.66, juce::Colour (0xff06b6d4).withAlpha (alpha));
    return g;
}

juce::Colour GeodeLookAndFeel::pitchColour (int pc)
{
    // Walk the hue wheel in fifths so neighbouring chord tones get contrasting colours.
    const float hue = std::fmod ((float) ((pc * 7) % 12) / 12.0f + 0.85f, 1.0f);
    return juce::Colour::fromHSV (hue, 0.78f, 0.9f, 1.0f);
}

void GeodeLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                         float startAngle, float endAngle, juce::Slider& s)
{
    const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (6.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const float angle = startAngle + pos * (endAngle - startAngle);
    const float alpha = s.isEnabled() ? 1.0f : 0.35f;
    const float stroke = juce::jmax (3.0f, radius * 0.13f);
    const float arcR = radius - stroke * 0.5f;
    const auto rounded = [] (float thickness) { return juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded); };

    juce::Path trackArc;
    trackArc.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (colours::track.withMultipliedAlpha (alpha));
    g.strokePath (trackArc, rounded (stroke));

    // Bipolar knobs (e.g. formant shift) fill outwards from the centre.
    const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
    const float arcFrom = bipolar ? 0.5f * (startAngle + endAngle) : startAngle;
    juce::Path valueArc;
    valueArc.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, juce::jmin (arcFrom, angle), juce::jmax (arcFrom, angle), true);

    // Green glow: wide soft strokes under the bright core.
    if (std::abs (angle - arcFrom) > 0.01f)
    {
        g.setColour (colours::green.withAlpha (0.10f * alpha));
        g.strokePath (valueArc, rounded (stroke * 3.2f));
        g.setColour (colours::green.withAlpha (0.18f * alpha));
        g.strokePath (valueArc, rounded (stroke * 2.0f));
    }
    juce::ColourGradient core (colours::greenDk.withMultipliedAlpha (alpha), bounds.getX(), bounds.getBottom(),
                               colours::greenHi.withMultipliedAlpha (alpha), bounds.getRight(), bounds.getY(), false);
    core.addColour (0.5, colours::green.withMultipliedAlpha (alpha));
    g.setGradientFill (core);
    g.strokePath (valueArc, rounded (stroke));

    // Glowing dot at the arc's tip.
    const juce::Point<float> tip (centre.x + arcR * std::sin (angle), centre.y - arcR * std::cos (angle));
    g.setColour (colours::greenHi.withAlpha (0.35f * alpha));
    g.fillEllipse (juce::Rectangle<float> (stroke * 2.2f, stroke * 2.2f).withCentre (tip));
    g.setColour (juce::Colours::white.withAlpha (alpha));
    g.fillEllipse (juce::Rectangle<float> (stroke * 0.7f, stroke * 0.7f).withCentre (tip));

    // Knob body: soft white with a subtle shadow.
    const float knobR = arcR - stroke * 1.25f;
    const auto knob = juce::Rectangle<float> (knobR * 2.0f, knobR * 2.0f).withCentre (centre);
    g.setColour (juce::Colour (0x14000000).withMultipliedAlpha (alpha));
    g.fillEllipse (knob.translated (0.0f, 2.5f).expanded (1.0f));
    g.setGradientFill (juce::ColourGradient (juce::Colours::white, centre.x, knob.getY(),
                                             juce::Colour (0xffeef1f6), centre.x, knob.getBottom(), false));
    g.fillEllipse (knob);
    g.setColour (colours::outline.withMultipliedAlpha (alpha));
    g.drawEllipse (knob, 1.0f);

    juce::Path pointer;
    pointer.addRoundedRectangle (-1.5f, -knobR + 4.0f, 3.0f, knobR * 0.42f, 1.5f);
    pointer.applyTransform (juce::AffineTransform::rotation (angle).translated (centre.x, centre.y));
    g.setColour (colours::text.withMultipliedAlpha (alpha));
    g.fillPath (pointer);
}

void GeodeLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    auto area = b.getLocalBounds().toFloat().reduced (2.0f);
    const bool on = b.getToggleState();
    const float r = area.getHeight() * 0.5f;

    if (on)
    {
        g.setColour (colours::green.withAlpha (0.22f));
        g.fillRoundedRectangle (area.expanded (2.0f), r + 2.0f);
        g.setGradientFill (juce::ColourGradient (colours::greenHi, area.getX(), area.getY(),
                                                 colours::green, area.getX(), area.getBottom(), false));
    }
    else
    {
        g.setColour (highlighted ? juce::Colour (0xfff2f5fa) : colours::bg2);
    }
    g.fillRoundedRectangle (area, r);

    if (! on)
    {
        g.setColour (colours::outline);
        g.drawRoundedRectangle (area, r, 1.0f);
    }

    g.setColour (on ? juce::Colours::white : colours::dimText);
    g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
    g.drawText (b.getButtonText(), area, juce::Justification::centred);
}

void GeodeLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto area = juce::Rectangle<int> (0, 0, w, h).toFloat().reduced (0.5f);
    const float alpha = box.isEnabled() ? 1.0f : 0.45f;
    g.setColour (colours::bg2.withMultipliedAlpha (alpha));
    g.fillRoundedRectangle (area, 7.0f);
    g.setColour (colours::outline.withMultipliedAlpha (alpha));
    g.drawRoundedRectangle (area, 7.0f, 1.0f);

    juce::Path arrow;
    const float ax = (float) w - 16.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (colours::greenDk.withMultipliedAlpha (alpha));
    g.fillPath (arrow);
}

juce::Font GeodeLookAndFeel::getComboBoxFont (juce::ComboBox&) { return juce::FontOptions (14.0f); }
juce::Font GeodeLookAndFeel::getPopupMenuFont() { return juce::FontOptions (14.0f); }

juce::Label* GeodeLookAndFeel::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setColour (juce::Label::textColourId, colours::text);
    l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    l->setFont (juce::FontOptions (12.5f, juce::Font::bold));
    return l;
}

//==============================================================================
void ChordDisplay::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    static const int whitePcs[] = { 0, 2, 4, 5, 7, 9, 11 };
    static const int blackPcs[] = { 1, 3, -1, 6, 8, 10 };
    const float whiteW = area.getWidth() / 7.0f;

    for (int i = 0; i < 7; ++i)
    {
        auto key = juce::Rectangle<float> (area.getX() + i * whiteW, area.getY(), whiteW, area.getHeight()).reduced (1.5f, 0.0f);
        const int pc = whitePcs[i];
        const bool on = (mask >> pc) & 1u;
        const auto col = GeodeLookAndFeel::pitchColour (pc);
        if (on)
        {
            g.setColour (col.withAlpha (0.25f));
            g.fillRoundedRectangle (key.expanded (2.5f), 6.0f);
        }
        g.setColour (on ? col : juce::Colours::white);
        g.fillRoundedRectangle (key, 4.0f);
        g.setColour (on ? col.darker (0.2f) : colours::outline);
        g.drawRoundedRectangle (key, 4.0f, 1.0f);
        g.setColour (on ? juce::Colours::white : colours::dimText);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (geode::noteNames()[(size_t) pc], key.removeFromBottom (16.0f), juce::Justification::centred);
    }

    for (int i = 0; i < 6; ++i)
    {
        const int pc = blackPcs[i];
        if (pc < 0) continue;
        const float bw = whiteW * 0.6f;
        auto key = juce::Rectangle<float> (area.getX() + (i + 1) * whiteW - bw * 0.5f, area.getY(), bw, area.getHeight() * 0.58f);
        const bool on = (mask >> pc) & 1u;
        g.setColour (juce::Colours::white);
        g.fillRoundedRectangle (key.expanded (1.5f, 0.0f), 3.5f);
        g.setColour (on ? GeodeLookAndFeel::pitchColour (pc) : juce::Colour (0xff2b3040));
        g.fillRoundedRectangle (key, 3.0f);
    }
}

//==============================================================================
GeodeAudioProcessorEditor::GeodeAudioProcessorEditor (GeodeAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&lnf);

    setupChoice (root, "root", "ROOT");
    setupChoice (chord, "chord", "CHORD");
    setupKnob (octave, "octave", "OCTAVE");
    setupKnob (layers, "layers", "LAYERS");
    setupToggle (midiFollow, "midiFollow", "MIDI FOLLOW");

    setupKnob (decay, "decay", "DECAY");
    setupKnob (brightness, "brightness", "BRIGHTNESS");
    setupKnob (width, "width", "WIDTH");

    setupKnob (rate, "motionRate", "RATE");
    setupKnob (strength, "motionAmount", "STRENGTH");
    setupKnob (shimmer, "shimmer", "SHIMMER");
    setupChoice (shape, "motionShape", "SHAPE");
    setupChoice (division, "motionDiv", "DIVISION");
    setupToggle (sync, "motionSync", "SYNC");

    setupKnob (lowCut, "lowCut", "LOW CUT");
    setupKnob (highCut, "highCut", "HIGH CUT");

    setupKnob (formantShift, "formantShift", "SHIFT");
    formantShift.slider.getProperties().set ("bipolar", true);
    formantShift.slider.setDoubleClickReturnValue (true, 0.0);
    setupKnob (formantVowel, "formantVowel", "VOWEL");
    setupKnob (formantMix, "formantMix", "MIX");

    setupKnob (depth, "depth", "DEPTH");
    setupKnob (output, "output", "OUTPUT");

    addAndMakeVisible (visualizer);
    addAndMakeVisible (prism);
    addAndMakeVisible (chordDisplay);
    chordName.setJustificationType (juce::Justification::centredRight);
    chordName.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    chordName.setColour (juce::Label::textColourId, colours::text);
    addAndMakeVisible (chordName);

    setSize (1080, 740);
    startTimerHz (60);
    timerCallback();
}

GeodeAudioProcessorEditor::~GeodeAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void GeodeAudioProcessorEditor::setupKnob (Knob& k, const juce::String& id, const juce::String& text)
{
    k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 68, 18);
    k.slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    k.slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    k.slider.setColour (juce::Slider::textBoxTextColourId, colours::text);
    k.slider.setColour (juce::Slider::textBoxHighlightColourId, colours::green.withAlpha (0.3f));
    k.slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    addAndMakeVisible (k.slider);
    k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, id, k.slider);

    k.label.setText (text, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setFont (juce::FontOptions (11.5f, juce::Font::bold));
    addAndMakeVisible (k.label);
}

void GeodeAudioProcessorEditor::setupChoice (Choice& c, const juce::String& id, const juce::String& text)
{
    if (auto* param = dynamic_cast<juce::AudioParameterChoice*> (processor.apvts.getParameter (id)))
        c.box.addItemList (param->choices, 1);
    addAndMakeVisible (c.box);
    c.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, id, c.box);

    c.label.setText (text, juce::dontSendNotification);
    c.label.setFont (juce::FontOptions (11.5f, juce::Font::bold));
    addAndMakeVisible (c.label);
}

void GeodeAudioProcessorEditor::setupToggle (Toggle& t, const juce::String& id, const juce::String& text)
{
    t.button.setButtonText (text);
    addAndMakeVisible (t.button);
    t.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, id, t.button);
}

void GeodeAudioProcessorEditor::placeKnob (Knob& k, juce::Rectangle<int> area)
{
    k.label.setBounds (area.removeFromTop (16));
    k.slider.setBounds (area);
}

void GeodeAudioProcessorEditor::placeChoice (Choice& c, juce::Rectangle<int> area)
{
    c.label.setBounds (area.removeFromTop (16));
    c.box.setBounds (area.removeFromTop (28));
}

void GeodeAudioProcessorEditor::timerCallback()
{
    visualizer.update();
    visualizer.repaint();
    prism.update();
    prism.repaint();

    chordDisplay.setMask (processor.activePitchClasses.load());

    juce::String name;
    if (processor.usingMidiNotes.load())
    {
        const auto mask = processor.activePitchClasses.load();
        for (int pc = 0; pc < 12; ++pc)
            if ((mask >> pc) & 1u)
                name << geode::noteNames()[(size_t) pc] << " ";
        name = "MIDI  " + name.trim();
    }
    else
    {
        name = root.box.getText() + " " + chord.box.getText();
    }
    chordName.setText (name, juce::dontSendNotification);

    const bool synced = sync.button.getToggleState();
    rate.slider.setEnabled (! synced);
    division.box.setEnabled (synced);
}

void GeodeAudioProcessorEditor::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.fillAll (colours::bg1);

    // Slightly chromatic white: soft pastel light pooling in from each corner.
    auto blob = [&] (juce::Colour c, float cx, float cy, float radius)
    {
        g.setGradientFill (juce::ColourGradient (c, cx, cy, c.withAlpha (0.0f), cx + radius, cy, true));
        g.fillRect (bounds);
    };
    blob (juce::Colour (0x55ffc8e6), 0.0f, 0.0f, bounds.getWidth() * 0.55f);                       // pink
    blob (juce::Colour (0x55c6f1ff), bounds.getRight(), 0.0f, bounds.getWidth() * 0.55f);          // sky
    blob (juce::Colour (0x50cdfadf), 0.0f, bounds.getBottom(), bounds.getWidth() * 0.6f);          // mint
    blob (juce::Colour (0x48ddd6ff), bounds.getRight(), bounds.getBottom(), bounds.getWidth() * 0.55f); // lilac

    // Thin chromatic strip along the top edge.
    g.setGradientFill (GeodeLookAndFeel::iridescent ({ 0.0f, 0.0f, bounds.getWidth(), 4.0f }, 0.9f));
    g.fillRect (0.0f, 0.0f, bounds.getWidth(), 3.0f);

    // Title.
    auto header = juce::Rectangle<float> (22.0f, 14.0f, 300.0f, 40.0f);
    juce::GlyphArrangement ga;
    ga.addLineOfText (juce::FontOptions (30.0f, juce::Font::bold), "GEODE", header.getX(), header.getBottom() - 8.0f);
    juce::Path titlePath;
    ga.createPath (titlePath);
    g.setGradientFill (GeodeLookAndFeel::iridescent (titlePath.getBounds()));
    g.fillPath (titlePath);
    g.setColour (colours::dimText);
    g.setFont (juce::FontOptions (12.5f));
    g.drawText ("HARMONIC RESONATOR", juce::Rectangle<float> (titlePath.getBounds().getRight() + 14.0f, 26.0f, 200.0f, 20.0f),
                juce::Justification::centredLeft);

    auto drawPanel = [&] (juce::Rectangle<int> r, const juce::String& title)
    {
        auto rf = r.toFloat();
        // Soft drop shadow, then a frosted white card.
        for (int i = 3; i >= 1; --i)
        {
            g.setColour (juce::Colour (0x0a1c2230));
            g.fillRoundedRectangle (rf.translated (0.0f, (float) i).expanded ((float) i * 0.8f), 12.0f + (float) i);
        }
        g.setColour (colours::panel.withAlpha (0.86f));
        g.fillRoundedRectangle (rf, 12.0f);
        g.setColour (colours::outline);
        g.drawRoundedRectangle (rf.reduced (0.5f), 12.0f, 1.0f);
        g.setGradientFill (GeodeLookAndFeel::iridescent (rf.withHeight (20.0f)));
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (title, r.reduced (14, 0).withHeight (30), juce::Justification::centredLeft);
    };

    drawPanel (chordPanel, "CHORD");
    drawPanel (resonancePanel, "RESONANCE");
    drawPanel (filterPanel, "FILTER");
    drawPanel (motionPanel, "MOTION");
    drawPanel (formantPanel, "FORMANT");
    drawPanel (outputPanel, "OUTPUT");
}

void GeodeAudioProcessorEditor::resized()
{
    chordName.setBounds (getWidth() - 320, 20, 300, 28);

    const int m = 14;
    const int prismW = 310, vizH = 210;
    visualizer.setBounds (m, 62, getWidth() - 2 * m - prismW - 10, vizH);
    prism.setBounds (visualizer.getRight() + 10, 62, prismW, vizH);
    const int panelTop = visualizer.getBottom() + 10;
    chordPanel     = { m, panelTop, 360, 250 };
    resonancePanel = { chordPanel.getRight() + 10, panelTop, 370, 250 };
    filterPanel    = { resonancePanel.getRight() + 10, panelTop, getWidth() - resonancePanel.getRight() - 10 - m, 250 };
    const int row2 = chordPanel.getBottom() + 10, row2H = getHeight() - row2 - m;
    motionPanel    = { m, row2, 500, row2H };
    formantPanel   = { motionPanel.getRight() + 10, row2, 330, row2H };
    outputPanel    = { formantPanel.getRight() + 10, row2, getWidth() - formantPanel.getRight() - 10 - m, row2H };

    // Chord panel: combos, then octave/layers knobs beside the keyboard.
    {
        auto r = chordPanel.reduced (14).withTrimmedTop (22);
        auto top = r.removeFromTop (46);
        placeChoice (root, top.removeFromLeft (80));
        top.removeFromLeft (8);
        placeChoice (chord, top.removeFromLeft (150));
        top.removeFromLeft (10);
        midiFollow.button.setBounds (top.withTrimmedTop (16).removeFromTop (28));

        r.removeFromTop (12);
        auto knobs = r.removeFromLeft (150);
        placeKnob (octave, knobs.removeFromLeft (75));
        placeKnob (layers, knobs);
        r.removeFromLeft (12);
        chordDisplay.setBounds (r.withTrimmedTop (16).withTrimmedBottom (6));
    }

    auto rowOfKnobs = [] (juce::Rectangle<int> area, std::initializer_list<Knob*> ks)
    {
        const int w = area.getWidth() / (int) ks.size();
        for (auto* k : ks)
        {
            auto cell = area.removeFromLeft (w);
            const int size = juce::jmin (cell.getWidth(), 120);
            auto c = cell.withSizeKeepingCentre (size, juce::jmin (cell.getHeight(), size + 36));
            k->label.setBounds (c.removeFromTop (16));
            k->slider.setBounds (c);
        }
    };

    rowOfKnobs (resonancePanel.reduced (12).withTrimmedTop (30), { &decay, &brightness, &width });
    rowOfKnobs (filterPanel.reduced (12).withTrimmedTop (30), { &lowCut, &highCut });
    rowOfKnobs (formantPanel.reduced (12).withTrimmedTop (24), { &formantShift, &formantVowel, &formantMix });
    rowOfKnobs (outputPanel.reduced (12).withTrimmedTop (24), { &depth, &output });

    // Motion: three knobs, then a column with shape / sync / division.
    {
        auto r = motionPanel.reduced (12).withTrimmedTop (24);
        auto controls = r.removeFromRight (140);
        rowOfKnobs (r, { &rate, &strength, &shimmer });
        controls.removeFromTop (2);
        placeChoice (shape, controls.removeFromTop (46));
        controls.removeFromTop (10);
        sync.button.setBounds (controls.removeFromTop (26));
        controls.removeFromTop (6);
        placeChoice (division, controls.removeFromTop (46));
    }
}
