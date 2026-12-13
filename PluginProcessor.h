#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "GeodeEngine.h"
#include <atomic>

class GeodeAudioProcessor : public juce::AudioProcessor
{
public:
    GeodeAudioProcessor();
    ~GeodeAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static const juce::StringArray& syncDivisionNames();

    juce::AudioProcessorValueTreeState apvts;

    /** Bit i set => pitch class i is currently resonating (read by the editor). */
    std::atomic<uint32_t> activePitchClasses { 0 };
    std::atomic<bool> usingMidiNotes { false };
    /** Distinct chord notes per octave layer; voice i plays chord note (i % chordSize). */
    std::atomic<int> chordSize { 3 };

    // --- Visualiser feeds (audio thread writes, UI thread reads; lock-free).
    static constexpr int kScopeFifoSize = 1 << 15;
    juce::AbstractFifo scopeFifo { kScopeFifoSize };
    std::vector<float> scopeIn, scopeOut;              // mono input / output, kScopeFifoSize each
    std::array<std::atomic<float>, geode::kMaxVoices> voiceLevel, voiceFreq;
    std::atomic<uint32_t> voiceSounding { 0 };          // bit i => voice i sounding
    std::atomic<double> uiSampleRate { 44100.0 };

private:
    float computeMotionRate();

    geode::GeodeEngine engine;
    std::vector<int> heldNotes, latchedNotes, chordScratch, noteScratch;
    double currentSampleRate = 44100.0;
    std::vector<float> inputMonoScratch;
    void pushToScope (const float* in, const float* left, const float* right, int n);

    std::atomic<float>* pRoot = nullptr; std::atomic<float>* pChord = nullptr;
    std::atomic<float>* pOctave = nullptr; std::atomic<float>* pLayers = nullptr;
    std::atomic<float>* pMidi = nullptr;
    std::atomic<float>* pDecay = nullptr; std::atomic<float>* pBright = nullptr;
    std::atomic<float>* pWidth = nullptr;
    std::atomic<float>* pRate = nullptr; std::atomic<float>* pSync = nullptr;
    std::atomic<float>* pDiv = nullptr; std::atomic<float>* pAmount = nullptr;
    std::atomic<float>* pShape = nullptr; std::atomic<float>* pShimmer = nullptr;
    std::atomic<float>* pLowCut = nullptr; std::atomic<float>* pHighCut = nullptr;
    std::atomic<float>* pDepth = nullptr; std::atomic<float>* pOutput = nullptr;
    std::atomic<float>* pFShift = nullptr; std::atomic<float>* pFVowel = nullptr; std::atomic<float>* pFMix = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GeodeAudioProcessor)
};
