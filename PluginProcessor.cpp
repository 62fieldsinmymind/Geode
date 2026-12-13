#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Chords.h"

namespace ids
{
    static const juce::String root = "root", chord = "chord", octave = "octave", layers = "layers",
        midi = "midiFollow", decay = "decay", bright = "brightness", width = "width",
        rate = "motionRate", sync = "motionSync", div = "motionDiv", amount = "motionAmount",
        shape = "motionShape", shimmer = "shimmer", lowCut = "lowCut", highCut = "highCut",
        depth = "depth", output = "output",
        fShift = "formantShift", fVowel = "formantVowel", fMix = "formantMix";
}

// Beats (quarter notes) per LFO cycle for each sync division.
static const float kDivisionBeats[] = { 0.25f, 0.5f, 1.0f, 2.0f, 4.0f, 8.0f, 16.0f, 0.333333f, 0.666667f, 1.333333f };

const juce::StringArray& GeodeAudioProcessor::syncDivisionNames()
{
    static const juce::StringArray names { "1/16", "1/8", "1/4", "1/2", "1 bar", "2 bars", "4 bars",
                                           "1/8T", "1/4T", "1/2T" };
    return names;
}

juce::AudioProcessorValueTreeState::ParameterLayout GeodeAudioProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    StringArray roots;
    for (auto* n : geode::noteNames()) roots.add (n);
    StringArray chords;
    for (auto& c : geode::chordTable()) chords.add (c.name);
    StringArray shapes { "Sine", "Triangle", "Square", "Random" };

    auto hz = [] (float v, int) { return v >= 1000.0f ? String (v / 1000.0f, 2) + " kHz" : String ((int) v) + " Hz"; };
    auto pct = [] (float v, int) { return String ((int) std::round (v * 100.0f)) + "%"; };

    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ids::root, 1 }, "Root", roots, 0));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ids::chord, 1 }, "Chord", chords, 0));
    p.push_back (std::make_unique<AudioParameterInt> (ParameterID { ids::octave, 1 }, "Octave", 1, 6, 3));
    p.push_back (std::make_unique<AudioParameterInt> (ParameterID { ids::layers, 1 }, "Layers", 1, 3, 2));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ids::midi, 1 }, "MIDI Follow", false));

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::decay, 1 }, "Decay",
        NormalisableRange<float> (0.1f, 10.0f, 0.0f, 0.4f), 2.5f,
        AudioParameterFloatAttributes().withLabel ("s").withStringFromValueFunction ([] (float v, int) { return String (v, 2) + " s"; })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::bright, 1 }, "Brightness",
        NormalisableRange<float> (0.0f, 1.0f), 0.6f, AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::width, 1 }, "Width",
        NormalisableRange<float> (0.0f, 1.0f), 0.5f, AudioParameterFloatAttributes().withStringFromValueFunction (pct)));

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::rate, 1 }, "Motion Rate",
        NormalisableRange<float> (0.02f, 20.0f, 0.0f, 0.3f), 0.5f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 2) + " Hz"; })));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ids::sync, 1 }, "Motion Sync", false));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ids::div, 1 }, "Motion Division", syncDivisionNames(), 2));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::amount, 1 }, "Motion Strength",
        NormalisableRange<float> (0.0f, 1.0f), 0.3f, AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ids::shape, 1 }, "Motion Shape", shapes, 0));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::shimmer, 1 }, "Shimmer",
        NormalisableRange<float> (0.0f, 1.0f), 0.5f, AudioParameterFloatAttributes().withStringFromValueFunction (pct)));

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::lowCut, 1 }, "Low Cut",
        NormalisableRange<float> (20.0f, 2000.0f, 0.0f, 0.3f), 80.0f, AudioParameterFloatAttributes().withStringFromValueFunction (hz)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::highCut, 1 }, "High Cut",
        NormalisableRange<float> (500.0f, 20000.0f, 0.0f, 0.3f), 12000.0f, AudioParameterFloatAttributes().withStringFromValueFunction (hz)));

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::depth, 1 }, "Depth",
        NormalisableRange<float> (0.0f, 1.0f), 0.6f, AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::output, 1 }, "Output",
        NormalisableRange<float> (-24.0f, 12.0f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; })));

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::fShift, 1 }, "Formant Shift",
        NormalisableRange<float> (-12.0f, 12.0f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("st").withStringFromValueFunction ([] (float v, int)
            { return (v > 0.05f ? "+" : "") + String (v, 1) + " st"; })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::fVowel, 1 }, "Formant Vowel",
        NormalisableRange<float> (0.0f, 4.0f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
        {
            static const char* vowels[] { "A", "E", "I", "O", "U" };
            const int i = jlimit (0, 3, (int) v);
            const float t = v - (float) i;
            if (t < 0.08f) return String (vowels[i]);
            if (t > 0.92f) return String (vowels[i + 1]);
            return String (vowels[i]) + " > " + vowels[i + 1];
        })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ids::fMix, 1 }, "Formant Mix",
        NormalisableRange<float> (0.0f, 1.0f), 0.0f, AudioParameterFloatAttributes().withStringFromValueFunction (pct)));

    return { p.begin(), p.end() };
}

GeodeAudioProcessor::GeodeAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "GeodeState", createLayout())
{
    auto get = [this] (const juce::String& id) { return apvts.getRawParameterValue (id); };
    pRoot = get (ids::root); pChord = get (ids::chord); pOctave = get (ids::octave);
    pLayers = get (ids::layers); pMidi = get (ids::midi);
    pDecay = get (ids::decay); pBright = get (ids::bright); pWidth = get (ids::width);
    pRate = get (ids::rate); pSync = get (ids::sync); pDiv = get (ids::div);
    pAmount = get (ids::amount); pShape = get (ids::shape); pShimmer = get (ids::shimmer);
    pLowCut = get (ids::lowCut); pHighCut = get (ids::highCut);
    pDepth = get (ids::depth); pOutput = get (ids::output);
    pFShift = get (ids::fShift); pFVowel = get (ids::fVowel); pFMix = get (ids::fMix);

    scopeIn.assign ((size_t) kScopeFifoSize, 0.0f);
    scopeOut.assign ((size_t) kScopeFifoSize, 0.0f);
    for (int i = 0; i < geode::kMaxVoices; ++i)
    {
        voiceLevel[(size_t) i].store (0.0f);
        voiceFreq[(size_t) i].store (0.0f);
    }

    heldNotes.reserve (128);
    latchedNotes.reserve (128);
    chordScratch.reserve (128);
    noteScratch.reserve (512);
}

bool GeodeAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void GeodeAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    uiSampleRate.store (sampleRate);
    engine.prepare (sampleRate, samplesPerBlock);
    // Generous size so hosts that send bigger blocks than announced don't allocate on the audio thread.
    inputMonoScratch.assign ((size_t) juce::jmax (samplesPerBlock, 1) * 4 + 8192, 0.0f);
}

float GeodeAudioProcessor::computeMotionRate()
{
    if (pSync->load() < 0.5f)
        return pRate->load();

    double bpm = 120.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm())
                bpm = *b;

    const int idx = juce::jlimit (0, (int) std::size (kDivisionBeats) - 1, (int) pDiv->load());
    const double beatsPerCycle = kDivisionBeats[idx];
    return (float) (bpm / 60.0 / beatsPerCycle);
}

void GeodeAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    // --- MIDI: latch the most recently played chord.
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn())
        {
            if (heldNotes.empty())
                latchedNotes.clear();
            const int n = m.getNoteNumber();
            if (std::find (heldNotes.begin(), heldNotes.end(), n) == heldNotes.end()) heldNotes.push_back (n);
            if (std::find (latchedNotes.begin(), latchedNotes.end(), n) == latchedNotes.end()) latchedNotes.push_back (n);
        }
        else if (m.isNoteOff())
        {
            heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), m.getNoteNumber()), heldNotes.end());
        }
        else if (m.isAllNotesOff() || m.isAllSoundOff())
        {
            heldNotes.clear();
        }
    }

    // --- Decide which notes the resonators are tuned to.
    const int layers = juce::jlimit (1, 3, (int) pLayers->load());
    auto& notes = noteScratch;
    int perLayer = 1;
    const bool midiMode = pMidi->load() > 0.5f && ! latchedNotes.empty();
    if (midiMode)
    {
        auto& chord = chordScratch;
        chord.assign (latchedNotes.begin(), latchedNotes.end());
        std::sort (chord.begin(), chord.end());
        if (chord.size() > 8) chord.resize (8);
        perLayer = (int) chord.size();
        geode::buildMidiNotes (chord, layers, notes);
    }
    else
    {
        const int chordIdx = (int) pChord->load();
        perLayer = (int) geode::chordTable()[(size_t) juce::jlimit (0, (int) geode::chordTable().size() - 1, chordIdx)].intervals.size();
        geode::buildChordNotes ((int) pRoot->load(), chordIdx, juce::jlimit (1, 6, (int) pOctave->load()), layers, notes);
    }
    if (notes.size() > (size_t) geode::kMaxVoices)
        notes.resize ((size_t) geode::kMaxVoices);
    engine.setNotes (notes, perLayer);

    uint32_t mask = 0;
    for (int n : notes) mask |= (1u << (n % 12));
    activePitchClasses.store (mask);
    usingMidiNotes.store (midiMode);
    chordSize.store (juce::jlimit (1, 8, perLayer));

    // --- Parameters.
    geode::EngineParams p;
    p.decaySeconds = pDecay->load();
    p.brightness   = pBright->load();
    p.width        = pWidth->load();
    p.motionRateHz = computeMotionRate();
    p.motionAmount = pAmount->load();
    p.motionShape  = (int) pShape->load();
    p.shimmer      = pShimmer->load();
    p.lowCutHz     = pLowCut->load();
    p.highCutHz    = pHighCut->load();
    p.depth        = pDepth->load();
    p.outputGain   = juce::Decibels::decibelsToGain (pOutput->load());
    p.formantShift = pFShift->load();
    p.formantVowel = pFVowel->load();
    p.formantMix   = pFMix->load();
    engine.setParams (p);

    // --- Audio.
    const int numIn = getTotalNumInputChannels();
    for (int ch = numIn; ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    float* left = buffer.getWritePointer (0);
    float* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    const int numSamples = buffer.getNumSamples();

    // Keep a mono copy of the input for the visualiser's "before" spectrum.
    const int tapped = juce::jmin (numSamples, (int) inputMonoScratch.size());
    for (int i = 0; i < tapped; ++i)
        inputMonoScratch[(size_t) i] = right != nullptr ? 0.5f * (left[i] + right[i]) : left[i];

    engine.process (left, right, numSamples);

    pushToScope (inputMonoScratch.data(), left, right, tapped);

    uint32_t sounding = 0;
    for (int i = 0; i < geode::kMaxVoices; ++i)
    {
        voiceLevel[(size_t) i].store (engine.getVoiceMeter (i), std::memory_order_relaxed);
        voiceFreq[(size_t) i].store (engine.getVoiceFrequency (i), std::memory_order_relaxed);
        if (engine.isVoiceSounding (i)) sounding |= (1u << i);
    }
    voiceSounding.store (sounding);
}

void GeodeAudioProcessor::pushToScope (const float* in, const float* left, const float* right, int n)
{
    // If the UI isn't draining the FIFO (editor closed), just drop samples.
    int start1, size1, start2, size2;
    scopeFifo.prepareToWrite (n, start1, size1, start2, size2);
    auto copy = [&] (int dst, int src, int count)
    {
        for (int i = 0; i < count; ++i)
        {
            const int s = src + i;
            scopeIn[(size_t) (dst + i)] = in[s];
            scopeOut[(size_t) (dst + i)] = right != nullptr ? 0.5f * (left[s] + right[s]) : left[s];
        }
    };
    copy (start1, 0, size1);
    copy (start2, size1, size2);
    scopeFifo.finishedWrite (size1 + size2);
}

void GeodeAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void GeodeAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* GeodeAudioProcessor::createEditor()
{
    return new GeodeAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new GeodeAudioProcessor();
}
