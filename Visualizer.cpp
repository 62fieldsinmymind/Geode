#include "Visualizer.h"
#include "PluginEditor.h"
#include "Chords.h"

namespace
{
    const juce::Colour vizBg   { 0xffffffff };
    const juce::Colour gridCol { 0xffe9edf3 };
    const juce::Colour label   { 0xff8a92a5 };
    const juce::Colour ghost   { 0xff3a4152 };

    // Iridescent colour for a position across the spectrum (0 = low, 1 = high).
    juce::Colour spectrumColour (float t)
    {
        static const juce::Colour stops[] { juce::Colour (0xffec4899), juce::Colour (0xff8b5cf6),
                                            juce::Colour (0xff06b6d4), juce::Colour (0xff10b981) };
        t = juce::jlimit (0.0f, 1.0f, t) * 3.0f;
        const int i = juce::jmin (2, (int) t);
        return stops[i].interpolatedWith (stops[i + 1], t - (float) i);
    }
}

SpectrumVisualizer::SpectrumVisualizer (GeodeAudioProcessor& p) : processor (p)
{
    historyIn.assign ((size_t) fftSize, 0.0f);
    historyOut.assign ((size_t) fftSize, 0.0f);
    fftData.assign ((size_t) fftSize * 2, 0.0f);
    specIn.fill (0.0f);
    specOut.fill (0.0f);
    sparks.reserve (400);
    setOpaque (false);
}

void SpectrumVisualizer::resized()
{
    plot = getLocalBounds().toFloat().reduced (14.0f, 10.0f).withTrimmedBottom (16.0f).withTrimmedTop (14.0f);
    gridCache = {};
}

float SpectrumVisualizer::freqToX (float f) const
{
    const float t = std::log (juce::jlimit (minFreq, maxFreq, f) / minFreq) / std::log (maxFreq / minFreq);
    return plot.getX() + t * plot.getWidth();
}

void SpectrumVisualizer::computeSpectrum (const std::vector<float>& history, std::array<float, numPoints>& smoothed)
{
    std::copy (history.begin(), history.end(), fftData.begin());
    std::fill (fftData.begin() + fftSize, fftData.end(), 0.0f);
    window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);
    fft.performFrequencyOnlyForwardTransform (fftData.data(), true);

    const float sr = (float) processor.uiSampleRate.load();
    const float binHz = sr / (float) fftSize;
    const float norm = 4.0f / (float) fftSize; // Hann: full-scale sine -> ~1.0

    for (int k = 0; k < numPoints; ++k)
    {
        // Each display point covers a slice of the log axis; take the loudest bin in it.
        const float f0 = minFreq * std::pow (maxFreq / minFreq, (float) k / numPoints);
        const float f1 = minFreq * std::pow (maxFreq / minFreq, (float) (k + 1) / numPoints);
        int b0 = (int) std::floor (f0 / binHz), b1 = (int) std::ceil (f1 / binHz);
        b0 = juce::jlimit (1, fftSize / 2 - 1, b0);
        b1 = juce::jlimit (b0, fftSize / 2 - 1, b1);

        float mag = 0.0f;
        if (b1 - b0 <= 1)
        {
            // Low end: interpolate between bins for a smooth curve.
            const float exact = 0.5f * (f0 + f1) / binHz;
            const int i = juce::jlimit (1, fftSize / 2 - 2, (int) exact);
            const float fr = exact - (float) i;
            mag = fftData[(size_t) i] + fr * (fftData[(size_t) i + 1] - fftData[(size_t) i]);
        }
        else
        {
            for (int b = b0; b <= b1; ++b)
                mag = juce::jmax (mag, fftData[(size_t) b]);
        }

        // Gentle +3 dB/oct tilt so the display looks balanced for musical material.
        const float tilt = 3.0f * std::log2 (juce::jmax (f0, 1.0f) / 1000.0f);
        const float db = juce::Decibels::gainToDecibels (mag * norm, -120.0f) + tilt;
        const float target = juce::jlimit (0.0f, 1.0f, (db - floorDb) / (ceilDb - floorDb));

        float& s = smoothed[(size_t) k];
        s = target > s ? s + 0.6f * (target - s) : s + 0.12f * (target - s);
    }
}

void SpectrumVisualizer::update()
{
    // Drain everything the audio thread has written; keep the most recent fftSize samples.
    auto& fifo = processor.scopeFifo;
    const int ready = fifo.getNumReady();
    if (ready > 0)
    {
        int s1, n1, s2, n2;
        fifo.prepareToRead (ready, s1, n1, s2, n2);
        auto append = [this] (int start, int count)
        {
            if (count <= 0) return;
            const int keep = juce::jmin (count, fftSize);
            const int from = start + count - keep;
            const size_t shift = (size_t) keep;
            std::move (historyIn.begin() + (long) shift, historyIn.end(), historyIn.begin());
            std::move (historyOut.begin() + (long) shift, historyOut.end(), historyOut.begin());
            std::copy (processor.scopeIn.begin() + from, processor.scopeIn.begin() + from + keep, historyIn.end() - (long) keep);
            std::copy (processor.scopeOut.begin() + from, processor.scopeOut.begin() + from + keep, historyOut.end() - (long) keep);
        };
        append (s1, n1);
        append (s2, n2);
        fifo.finishedRead (n1 + n2);
    }

    computeSpectrum (historyIn, specIn);
    computeSpectrum (historyOut, specOut);

    sounding = processor.voiceSounding.load();
    for (int i = 0; i < geode::kMaxVoices; ++i)
    {
        const float lvl = processor.voiceLevel[(size_t) i].load (std::memory_order_relaxed);
        // Map to a dB-ish 0..1 scale so quiet resonances are still visible.
        const float target = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (lvl, -100.0f) + 60.0f) / 54.0f);
        float& v = voiceLevel[(size_t) i];
        v = target > v ? v + 0.5f * (target - v) : v + 0.15f * (target - v);
        voiceFreq[(size_t) i] = processor.voiceFreq[(size_t) i].load (std::memory_order_relaxed);
    }

    // Sparks drift up from ringing crystals.
    time += 1.0f / 60.0f;
    for (int i = 0; i < geode::kMaxVoices; ++i)
    {
        const float lvl = voiceLevel[(size_t) i];
        if (((sounding >> i) & 1u) == 0 || lvl < 0.15f || sparks.size() >= 380)
            continue;
        if (rng.nextFloat() < lvl * lvl * 0.5f)
        {
            const float x = freqToX (voiceFreq[(size_t) i]);
            const float top = plot.getBottom() - lvl * plot.getHeight() * 0.82f;
            const int pc = ((int) std::round (12.0f * std::log2 (voiceFreq[(size_t) i] / 440.0f) + 69.0f) % 12 + 12) % 12;
            sparks.push_back ({ x + (rng.nextFloat() - 0.5f) * 8.0f, top, -(0.4f + 1.4f * rng.nextFloat() * lvl),
                                (rng.nextFloat() - 0.5f) * 0.4f, 1.0f, 1.0f + 2.0f * rng.nextFloat(),
                                GeodeLookAndFeel::pitchColour (pc) });
        }
    }
    for (auto& s : sparks)
    {
        s.x += s.vx + 0.25f * std::sin (time * 3.0f + s.y * 0.05f);
        s.y += s.vy;
        s.life -= 0.018f;
    }
    sparks.erase (std::remove_if (sparks.begin(), sparks.end(),
                                  [this] (const Spark& s) { return s.life <= 0.0f || s.y < plot.getY(); }),
                  sparks.end());
}

juce::Path SpectrumVisualizer::makeSpectrumPath (const std::array<float, numPoints>& s, bool closed) const
{
    juce::Path p;
    const float bottom = plot.getBottom();
    auto pointAt = [&] (int k)
    {
        const float f = minFreq * std::pow (maxFreq / minFreq, ((float) k + 0.5f) / numPoints);
        return juce::Point<float> (freqToX (f), bottom - s[(size_t) k] * plot.getHeight());
    };

    if (closed) p.startNewSubPath (plot.getX(), bottom);
    else p.startNewSubPath (pointAt (0));
    if (closed) p.lineTo (pointAt (0));

    // Smooth curve through the points (quadratic through midpoints).
    for (int k = 1; k < numPoints; ++k)
    {
        const auto prev = pointAt (k - 1), cur = pointAt (k);
        p.quadraticTo (prev, (prev + cur) * 0.5f);
    }
    p.lineTo (pointAt (numPoints - 1));
    if (closed)
    {
        p.lineTo (plot.getRight(), bottom);
        p.closeSubPath();
    }
    return p;
}

void SpectrumVisualizer::drawGrid (juce::Graphics& g)
{
    if (gridCache.isNull() || gridCache.getWidth() != getWidth() || gridCache.getHeight() != getHeight())
    {
        const float scale = 2.0f;
        gridCache = juce::Image (juce::Image::ARGB, juce::jmax (1, (int) (getWidth() * scale)),
                                 juce::jmax (1, (int) (getHeight() * scale)), true);
        juce::Graphics gg (gridCache);
        gg.addTransform (juce::AffineTransform::scale (scale));

        auto bounds = getLocalBounds().toFloat();
        for (int i = 3; i >= 1; --i)
        {
            gg.setColour (juce::Colour (0x0a1c2230));
            gg.fillRoundedRectangle (bounds.reduced (3.0f).translated (0.0f, (float) i).expanded ((float) i * 0.8f), 12.0f);
        }
        auto card = bounds.reduced (3.0f);
        gg.setColour (vizBg.withAlpha (0.92f));
        gg.fillRoundedRectangle (card, 12.0f);
        // Faint green light rising from the floor of the display.
        juce::ColourGradient glow (juce::Colour (0x2219c463), card.getCentreX(), card.getBottom(),
                                   juce::Colour (0x0019c463), card.getCentreX(), card.getY() - 40.0f, true);
        gg.setGradientFill (glow);
        gg.fillRoundedRectangle (card, 12.0f);
        gg.setColour (juce::Colour (0xffdde2ec));
        gg.drawRoundedRectangle (card.reduced (0.5f), 12.0f, 1.0f);

        gg.setFont (juce::FontOptions (10.0f));
        for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
        {
            const float x = freqToX (f);
            gg.setColour (gridCol);
            gg.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
            gg.setColour (label);
            const juce::String txt = f >= 1000.0f ? juce::String ((int) (f / 1000.0f)) + "k" : juce::String ((int) f);
            gg.drawText (txt, juce::Rectangle<float> (x - 20.0f, plot.getBottom() + 2.0f, 40.0f, 14.0f), juce::Justification::centred);
        }
        for (int i = 1; i < 4; ++i)
        {
            gg.setColour (gridCol.withAlpha (0.6f));
            gg.drawHorizontalLine ((int) (plot.getY() + plot.getHeight() * (float) i / 4.0f), plot.getX(), plot.getRight());
        }

        // Legend.
        auto legend = juce::Rectangle<float> (plot.getRight() - 120.0f, bounds.getY() + 6.0f, 120.0f, 14.0f);
        gg.setColour (ghost.withAlpha (0.45f));
        gg.fillRect (legend.getX(), legend.getCentreY() - 1.0f, 14.0f, 2.0f);
        gg.setColour (label);
        gg.drawText ("IN", legend.withTrimmedLeft (18.0f), juce::Justification::centredLeft);
        gg.setGradientFill (GeodeLookAndFeel::iridescent ({ legend.getX() + 46.0f, 0.0f, 14.0f, 1.0f }));
        gg.fillRect (legend.getX() + 46.0f, legend.getCentreY() - 1.0f, 14.0f, 2.0f);
        gg.setColour (label);
        gg.drawText ("OUT", legend.withTrimmedLeft (64.0f), juce::Justification::centredLeft);
    }
    g.drawImage (gridCache, getLocalBounds().toFloat());
}

void SpectrumVisualizer::drawCrystals (juce::Graphics& g)
{
    const float bottom = plot.getBottom();

    for (int i = 0; i < geode::kMaxVoices; ++i)
    {
        if (((sounding >> i) & 1u) == 0 && voiceLevel[(size_t) i] < 0.01f)
            continue;

        const float f = voiceFreq[(size_t) i];
        if (f < minFreq || f > maxFreq) continue;

        const float lvl = voiceLevel[(size_t) i];
        const int midi = (int) std::round (12.0f * std::log2 (f / 440.0f) + 69.0f);
        const int pc = ((midi % 12) + 12) % 12;
        const auto col = GeodeLookAndFeel::pitchColour (pc);
        const float x = freqToX (f);
        const float h = juce::jmax (6.0f, lvl * plot.getHeight() * 0.82f);
        const float top = bottom - h;

        // Soft glow beam.
        const float glowW = 10.0f + 18.0f * lvl;
        g.setGradientFill (juce::ColourGradient (col.withAlpha (0.0f), x, top, col.withAlpha (0.22f * (0.3f + lvl)), x, bottom, false));
        g.fillRect (x - glowW * 0.5f, top, glowW, h);

        // Core beam.
        g.setGradientFill (juce::ColourGradient (col.withAlpha (0.95f), x, top, col.withAlpha (0.15f), x, bottom, false));
        g.fillRect (x - 1.5f, top, 3.0f, h);

        // Faceted crystal at the tip, gently rotating with time.
        const float r = 4.0f + 7.0f * lvl;
        const float wob = 0.15f * std::sin (time * 1.7f + (float) i);
        juce::Path gem;
        gem.startNewSubPath (0.0f, -r * 1.5f);
        gem.lineTo (r * 0.8f, -r * 0.3f);
        gem.lineTo (r * 0.55f, r * 0.9f);
        gem.lineTo (-r * 0.55f, r * 0.9f);
        gem.lineTo (-r * 0.8f, -r * 0.3f);
        gem.closeSubPath();
        auto xf = juce::AffineTransform::rotation (wob).translated (x, top);
        gem.applyTransform (xf);

        g.setColour (col.withAlpha (0.25f * lvl));
        g.fillEllipse (x - r * 2.2f, top - r * 2.2f, r * 4.4f, r * 4.4f);
        g.setGradientFill (juce::ColourGradient (col.brighter (0.6f), x - r, top - r, col.darker (0.4f), x + r, top + r, false));
        g.fillPath (gem);

        // Highlight facet.
        juce::Path facet;
        facet.startNewSubPath (0.0f, -r * 1.5f);
        facet.lineTo (r * 0.8f, -r * 0.3f);
        facet.lineTo (0.0f, 0.0f);
        facet.closeSubPath();
        facet.applyTransform (xf);
        g.setColour (juce::Colours::white.withAlpha (0.55f));
        g.fillPath (facet);
        g.setColour (col.darker (0.35f).withAlpha (0.8f));
        g.strokePath (gem, juce::PathStrokeType (0.9f));

        // Note name above the tallest part of the column.
        if (lvl > 0.08f)
        {
            g.setColour (col.darker (0.25f).withAlpha (juce::jmin (1.0f, lvl * 2.0f)));
            g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
            const juce::String name = juce::String (geode::noteNames()[(size_t) pc]) + juce::String (midi / 12 - 1);
            g.drawText (name, juce::Rectangle<float> (x - 18.0f, top - r * 1.5f - 15.0f, 36.0f, 12.0f), juce::Justification::centred);
        }
    }
}

void SpectrumVisualizer::paint (juce::Graphics& g)
{
    drawGrid (g);

    g.saveState();
    g.reduceClipRegion (plot.toNearestInt().expanded (0, 2));

    // Input: faint ghost.
    auto inFill = makeSpectrumPath (specIn, true);
    g.setColour (ghost.withAlpha (0.05f));
    g.fillPath (inFill);
    g.setColour (ghost.withAlpha (0.35f));
    g.strokePath (makeSpectrumPath (specIn, false), juce::PathStrokeType (1.0f));

    // Output: iridescent fill and glowing outline, coloured across the spectrum.
    juce::ColourGradient across (spectrumColour (0.0f), plot.getX(), 0.0f, spectrumColour (1.0f), plot.getRight(), 0.0f, false);
    for (int i = 1; i < 6; ++i)
        across.addColour (i / 6.0, spectrumColour ((float) i / 6.0f));

    auto outFill = makeSpectrumPath (specOut, true);
    auto outLine = makeSpectrumPath (specOut, false);

    {
        auto fillGrad = across;
        for (int i = 0; i < fillGrad.getNumColours(); ++i)
            fillGrad.setColour (i, fillGrad.getColour (i).withAlpha (0.20f));
        g.setGradientFill (fillGrad);
        g.fillPath (outFill);

        // Darken towards the floor so the fill reads as light rising from below.
        g.setGradientFill (juce::ColourGradient (juce::Colours::transparentBlack, 0.0f, plot.getY(),
                                                 vizBg.withAlpha (0.75f), 0.0f, plot.getBottom(), false));
        g.fillPath (outFill);
    }
    {
        auto glow = across;
        for (int i = 0; i < glow.getNumColours(); ++i)
            glow.setColour (i, glow.getColour (i).withAlpha (0.18f));
        g.setGradientFill (glow);
        g.strokePath (outLine, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setGradientFill (across);
        g.strokePath (outLine, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    drawCrystals (g);

    for (const auto& s : sparks)
    {
        g.setColour (s.colour.withAlpha (juce::jlimit (0.0f, 1.0f, s.life) * 0.9f));
        g.fillEllipse (s.x - s.size * 0.5f, s.y - s.size * 0.5f, s.size, s.size);
    }

    g.restoreState();
}
