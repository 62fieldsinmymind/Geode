#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"

/** "Prism" display: the incoming sound as a faint ghost spectrum, the refracted
    output as an iridescent spectrum, and a glowing crystal column rising at each
    resonator's frequency as it rings. Call update() from a UI timer. */
class SpectrumVisualizer : public juce::Component
{
public:
    explicit SpectrumVisualizer (GeodeAudioProcessor&);

    void update();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    static constexpr int fftOrder = 12;
    static constexpr int fftSize = 1 << fftOrder;
    static constexpr int numPoints = 220;
    static constexpr float minFreq = 30.0f, maxFreq = 18000.0f;
    static constexpr float floorDb = -84.0f, ceilDb = -6.0f;

    void computeSpectrum (const std::vector<float>& history, std::array<float, numPoints>& smoothed);
    float freqToX (float f) const;
    juce::Path makeSpectrumPath (const std::array<float, numPoints>& s, bool closed) const;
    void drawGrid (juce::Graphics&);
    void drawCrystals (juce::Graphics&);

    GeodeAudioProcessor& processor;

    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann };
    std::vector<float> historyIn, historyOut, fftData;
    std::array<float, numPoints> specIn {}, specOut {};

    std::array<float, geode::kMaxVoices> voiceLevel {}, voiceFreq {};
    uint32_t sounding = 0;

    struct Spark { float x, y, vy, vx, life, size; juce::Colour colour; };
    std::vector<Spark> sparks;
    juce::Random rng;
    float time = 0.0f;

    juce::Rectangle<float> plot;
    juce::Image gridCache;
};
