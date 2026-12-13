#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

/** A slowly rotating 3D prism with one node per chord note (n = notes in the chord).
    Each node's distance from the core and its height track how loud that note's
    resonance is, so every edge (top ring, bottom ring and the vertical edges)
    stretches and shrinks with the audio. Call update() from a UI timer. */
class PrismVisualizer : public juce::Component
{
public:
    explicit PrismVisualizer (GeodeAudioProcessor&);

    void update();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    static constexpr int kMaxNodes = 8;

    struct P3 { float x, y, z; };
    struct P2 { juce::Point<float> pt; float depth; };
    P2 project (P3 p) const;
    void drawBackground (juce::Graphics&);
    void drawPrism (juce::Graphics&);
    static void drawGlossyBead (juce::Graphics&, juce::Point<float> c, float size, juce::Colour col, float alpha);

    GeodeAudioProcessor& processor;

    int numNodes = 3;
    std::array<float, kMaxNodes> level {}, angle {}, presence {};
    std::array<int, kMaxNodes> midiNote {};
    float spin = 0.0f, time = 0.0f, avgLevel = 0.0f;

    juce::Rectangle<float> plot;
    juce::Point<float> centre;
    float radius = 60.0f, height = 60.0f;
    juce::Image bgCache, prismLayer;
    float floorY = 0.0f;
};
