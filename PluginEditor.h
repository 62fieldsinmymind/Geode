#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "Visualizer.h"
#include "PrismView.h"

//==============================================================================
class GeodeLookAndFeel : public juce::LookAndFeel_V4
{
public:
    GeodeLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;
    juce::Label* createSliderTextBox (juce::Slider&) override;

    static juce::ColourGradient iridescent (juce::Rectangle<float> area, float alpha = 1.0f);
    static juce::Colour pitchColour (int pitchClass);
};

//==============================================================================
/** One-octave keyboard that lights up the pitch classes currently resonating. */
class ChordDisplay : public juce::Component
{
public:
    void setMask (uint32_t m) { if (m != mask) { mask = m; repaint(); } }
    void paint (juce::Graphics&) override;

private:
    uint32_t mask = 0;
};

//==============================================================================
class GeodeAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit GeodeAudioProcessorEditor (GeodeAudioProcessor&);
    ~GeodeAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };
    struct Choice
    {
        juce::ComboBox box;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
    };
    struct Toggle
    {
        juce::ToggleButton button;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
    };

    void setupKnob (Knob&, const juce::String& paramId, const juce::String& text);
    void setupChoice (Choice&, const juce::String& paramId, const juce::String& text);
    void setupToggle (Toggle&, const juce::String& paramId, const juce::String& text);
    void placeKnob (Knob&, juce::Rectangle<int> area);
    void placeChoice (Choice&, juce::Rectangle<int> area);

    GeodeAudioProcessor& processor;
    GeodeLookAndFeel lnf;

    Choice root, chord, shape, division;
    Knob octave, layers, decay, brightness, width, rate, strength, shimmer, lowCut, highCut, depth, output;
    Knob formantShift, formantVowel, formantMix;
    Toggle midiFollow, sync;
    ChordDisplay chordDisplay;
    SpectrumVisualizer visualizer { processor };
    PrismVisualizer prism { processor };
    juce::Label chordName;

    juce::Rectangle<int> chordPanel, resonancePanel, filterPanel, motionPanel, formantPanel, outputPanel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GeodeAudioProcessorEditor)
};
