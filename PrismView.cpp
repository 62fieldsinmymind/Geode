#include "PrismView.h"
#include "PluginEditor.h"
#include "Chords.h"

namespace
{
    const juce::Colour cardBg  { 0xffffffff };
    const juce::Colour outline { 0xffdde2ec };
    const juce::Colour label   { 0xff8a92a5 };
    const juce::Colour ink     { 0xff1c2230 };
    const juce::Colour green   { 0xff19c463 };

    constexpr float twoPi = juce::MathConstants<float>::twoPi;
    constexpr float tilt = 0.45f; // view the prism from slightly above

    float wrapAngle (float a)
    {
        while (a > juce::MathConstants<float>::pi) a -= twoPi;
        while (a < -juce::MathConstants<float>::pi) a += twoPi;
        return a;
    }
}

PrismVisualizer::PrismVisualizer (GeodeAudioProcessor& p) : processor (p)
{
    for (int j = 0; j < kMaxNodes; ++j)
        angle[(size_t) j] = twoPi * (float) j / 3.0f;
    setOpaque (false);
}

void PrismVisualizer::resized()
{
    plot = getLocalBounds().toFloat().reduced (16.0f, 14.0f).withTrimmedTop (16.0f);
    centre = plot.getCentre().translated (0.0f, -10.0f);
    radius = juce::jmin (plot.getWidth() * 0.36f, plot.getHeight() * 0.58f);
    height = plot.getHeight() * 0.40f;
    bgCache = {};
}

void PrismVisualizer::update()
{
    numNodes = juce::jlimit (1, kMaxNodes, processor.chordSize.load());
    const uint32_t sounding = processor.voiceSounding.load();

    // Group the resonators by chord note (voice i plays chord note i % n, one per octave layer)
    // and combine their energy into one loudness per node.
    std::array<float, kMaxNodes> energy {};
    std::array<bool, kMaxNodes> found {};
    for (int i = 0; i < geode::kMaxVoices; ++i)
    {
        const int j = i % numNodes;
        const float lvl = processor.voiceLevel[(size_t) i].load (std::memory_order_relaxed);
        energy[(size_t) j] += lvl * lvl;
        if (! found[(size_t) j] && ((sounding >> i) & 1u))
        {
            const float f = processor.voiceFreq[(size_t) i].load (std::memory_order_relaxed);
            if (f > 1.0f)
            {
                midiNote[(size_t) j] = (int) std::round (12.0f * std::log2 (f / 440.0f) + 69.0f);
                found[(size_t) j] = true;
            }
        }
    }

    float sum = 0.0f;
    for (int j = 0; j < kMaxNodes; ++j)
    {
        const bool active = j < numNodes;
        const float db = juce::Decibels::gainToDecibels (std::sqrt (energy[(size_t) j]), -100.0f);
        const float target = active ? juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 54.0f) : 0.0f;
        float& l = level[(size_t) j];
        l += (target > l ? 0.45f : 0.10f) * (target - l);

        float& pr = presence[(size_t) j];
        pr += 0.12f * ((active ? 1.0f : 0.0f) - pr);

        // Glide each node to its slot on the n-gon; new nodes appear in place.
        const float targetAngle = twoPi * (float) j / (float) numNodes;
        float& a = angle[(size_t) j];
        if (pr < 0.02f) a = targetAngle;
        else a += 0.14f * wrapAngle (targetAngle - a);

        if (active) sum += l;
    }
    avgLevel += 0.2f * (sum / (float) numNodes - avgLevel);

    spin += (0.12f + 0.55f * avgLevel) / 60.0f; // turns faster when the chord rings louder
    time += 1.0f / 60.0f;
}

PrismVisualizer::P2 PrismVisualizer::project (P3 p) const
{
    const float ct = std::cos (tilt), st = std::sin (tilt);
    const float y = p.y * ct - p.z * st;
    const float z = p.y * st + p.z * ct;
    const float d = radius * 3.4f;
    const float f = d / (d + z);
    return { { centre.x + p.x * f, centre.y + y * f }, z };
}

void PrismVisualizer::drawBackground (juce::Graphics& g)
{
    if (bgCache.isNull() || bgCache.getWidth() != getWidth() * 2 || bgCache.getHeight() != getHeight() * 2)
    {
        bgCache = juce::Image (juce::Image::ARGB, juce::jmax (1, getWidth() * 2), juce::jmax (1, getHeight() * 2), true);
        juce::Graphics gg (bgCache);
        gg.addTransform (juce::AffineTransform::scale (2.0f));
        auto bounds = getLocalBounds().toFloat();
        for (int i = 3; i >= 1; --i)
        {
            gg.setColour (juce::Colour (0x0a1c2230));
            gg.fillRoundedRectangle (bounds.reduced (3.0f).translated (0.0f, (float) i).expanded ((float) i * 0.8f), 12.0f);
        }
        auto card = bounds.reduced (3.0f);
        gg.setColour (cardBg.withAlpha (0.92f));
        gg.fillRoundedRectangle (card, 12.0f);
        juce::ColourGradient glow (juce::Colour (0x2619c463), centre.x, centre.y,
                                   juce::Colour (0x0019c463), centre.x + radius * 1.6f, centre.y, true);
        gg.setGradientFill (glow);
        gg.fillRoundedRectangle (card, 12.0f);
        gg.setColour (outline);
        gg.drawRoundedRectangle (card.reduced (0.5f), 12.0f, 1.0f);

        // Glossy floor: a soft horizon line with a cool sheen below it.
        const float fy = centre.y + height * 0.5f + 10.0f;
        gg.setGradientFill (juce::ColourGradient (juce::Colour (0x00b8f0d0), card.getX(), fy,
                                                  juce::Colour (0x00b8f0d0), card.getRight(), fy, false));
        auto horizon = juce::ColourGradient (juce::Colour (0x0019c463), card.getX() + 20.0f, fy,
                                             juce::Colour (0x0019c463), card.getRight() - 20.0f, fy, false);
        horizon.addColour (0.5, juce::Colour (0x3319c463));
        gg.setGradientFill (horizon);
        gg.fillRect (juce::Rectangle<float> (card.getX() + 20.0f, fy - 0.5f, card.getWidth() - 40.0f, 1.0f));
        gg.setGradientFill (juce::ColourGradient (juce::Colour (0x14a7e9ff), centre.x, fy,
                                                  juce::Colour (0x00a7e9ff), centre.x, card.getBottom(), false));
        gg.fillRect (card.withTop (fy).reduced (2.0f, 0.0f));
    }
    g.drawImage (bgCache, getLocalBounds().toFloat());
}

void PrismVisualizer::drawGlossyBead (juce::Graphics& g, juce::Point<float> c, float size, juce::Colour col, float alpha)
{
    const float r = size * 0.5f;
    // Soft coloured halo.
    g.setColour (col.withAlpha (0.20f * alpha));
    g.fillEllipse (juce::Rectangle<float> (size * 2.3f, size * 2.3f).withCentre (c));
    // Body: radial gradient lit from the upper left, darker rim.
    juce::ColourGradient body (col.brighter (0.9f).withAlpha (alpha), c.x - r * 0.35f, c.y - r * 0.4f,
                               col.darker (0.45f).withAlpha (alpha), c.x + r, c.y + r, true);
    body.addColour (0.45, col.withAlpha (alpha));
    g.setGradientFill (body);
    g.fillEllipse (juce::Rectangle<float> (size, size).withCentre (c));
    // Specular highlight + a faint bounce light along the bottom rim.
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.95f * alpha), c.x - r * 0.25f, c.y - r * 0.55f,
                                             juce::Colours::white.withAlpha (0.0f), c.x - r * 0.25f, c.y - r * 0.05f, false));
    g.fillEllipse (juce::Rectangle<float> (size * 0.62f, size * 0.42f).withCentre (c.translated (-r * 0.18f, -r * 0.38f)));
    juce::Path rim;
    rim.addCentredArc (c.x, c.y, r * 0.82f, r * 0.82f, 0.0f, 2.2f, 4.1f, true);
    g.setColour (juce::Colours::white.withAlpha (0.35f * alpha));
    g.strokePath (rim, juce::PathStrokeType (juce::jmax (0.8f, size * 0.07f)));
}

void PrismVisualizer::paint (juce::Graphics& g)
{
    drawBackground (g);

    // Render the prism once into an offscreen layer so it can also be mirrored
    // onto the glossy floor as a reflection.
    const float scale = 2.0f;
    if (prismLayer.isNull() || prismLayer.getWidth() != (int) (getWidth() * scale) || prismLayer.getHeight() != (int) (getHeight() * scale))
        prismLayer = juce::Image (juce::Image::ARGB, juce::jmax (1, (int) (getWidth() * scale)), juce::jmax (1, (int) (getHeight() * scale)), true);
    else
        prismLayer.clear (prismLayer.getBounds());
    {
        juce::Graphics lg (prismLayer);
        lg.addTransform (juce::AffineTransform::scale (scale));
        drawPrism (lg);
    }

    const auto card = getLocalBounds().toFloat().reduced (4.0f);
    {
        // Reflection: flipped about the floor line, faded out with distance.
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path clip;
        clip.addRoundedRectangle (card.withTop (floorY), 11.0f);
        g.reduceClipRegion (clip);
        g.setOpacity (0.32f);
        g.drawImageTransformed (prismLayer, juce::AffineTransform::scale (1.0f / scale, -1.0f / scale).translated (0.0f, 2.0f * floorY));
        g.setOpacity (1.0f);
        g.setGradientFill (juce::ColourGradient (cardBg.withAlpha (0.0f), 0.0f, floorY,
                                                 cardBg.withAlpha (0.97f), 0.0f, floorY + (card.getBottom() - floorY) * 1.1f, false));
        g.fillRect (card.withTop (floorY));
    }

    g.drawImage (prismLayer, getLocalBounds().toFloat());

    // Glass sheen over the whole card.
    juce::Path cardPath;
    cardPath.addRoundedRectangle (card, 11.0f);
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (cardPath);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.38f), card.getX(), card.getY(),
                                             juce::Colours::white.withAlpha (0.0f), card.getX(), card.getY() + card.getHeight() * 0.28f, false));
    g.fillRect (card.withHeight (card.getHeight() * 0.28f));
}

void PrismVisualizer::drawPrism (juce::Graphics& g)
{

    // Header: name + node count.
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.setColour (label);
    g.drawText ("PRISM", juce::Rectangle<float> (16.0f, 9.0f, 80.0f, 14.0f), juce::Justification::centredLeft);
    g.setColour (ink.withAlpha (0.7f));
    g.drawText ("n = " + juce::String (numNodes), juce::Rectangle<float> ((float) getWidth() - 96.0f, 9.0f, 80.0f, 14.0f),
                juce::Justification::centredRight);

    // --- Build the geometry.
    struct Node { int idx; P2 top, bot; float lvl; juce::Colour col; float pres; };
    std::vector<Node> nodes;
    nodes.reserve (kMaxNodes);
    for (int j = 0; j < kMaxNodes; ++j)
    {
        const float pres = presence[(size_t) j];
        if (pres < 0.01f) continue;
        const float lvl = level[(size_t) j];
        const float th = angle[(size_t) j] + spin;
        // Gentle breathing so a silent prism still feels alive.
        const float breathe = 1.0f + 0.03f * std::sin (time * 1.3f + (float) j);
        const float r = radius * (0.26f + 0.74f * lvl) * pres * breathe;
        const float h = height * (0.22f + 0.78f * lvl) * pres;
        const int pc = ((midiNote[(size_t) j] % 12) + 12) % 12;
        nodes.push_back ({ j,
                           project ({ r * std::cos (th), -h * 0.5f, r * std::sin (th) }),
                           project ({ 0.8f * r * std::cos (th), h * 0.5f, 0.8f * r * std::sin (th) }),
                           lvl, GeodeLookAndFeel::pitchColour (pc), pres });
    }
    const int count = (int) nodes.size();
    floorY = centre.y + height * 0.5f;
    for (const auto& n : nodes) floorY = juce::jmax (floorY, n.bot.pt.y);
    floorY += 6.0f;
    if (count == 0) return;

    auto mix = [] (juce::Colour a, juce::Colour b) { return a.interpolatedWith (b, 0.5f); };

    // --- Faces (back to front), translucent glass.
    struct Face { juce::Path path; float depth; juce::Colour a, b; juce::Point<float> pa, pb; float lvl; };
    std::vector<Face> faces;
    if (count >= 2)
    {
        for (int k = 0; k < count; ++k)
        {
            if (count == 2 && k == 1) break; // two nodes form a single ribbon
            const auto& A = nodes[(size_t) k];
            const auto& B = nodes[(size_t) ((k + 1) % count)];
            Face f;
            f.path.startNewSubPath (A.top.pt);
            f.path.lineTo (B.top.pt);
            f.path.lineTo (B.bot.pt);
            f.path.lineTo (A.bot.pt);
            f.path.closeSubPath();
            f.depth = 0.25f * (A.top.depth + B.top.depth + A.bot.depth + B.bot.depth);
            f.a = A.col; f.b = B.col; f.pa = A.top.pt; f.pb = B.top.pt;
            f.lvl = 0.5f * (A.lvl + B.lvl);
            faces.push_back (std::move (f));
        }
    }
    std::sort (faces.begin(), faces.end(), [] (const Face& x, const Face& y) { return x.depth > y.depth; });

    if (count >= 3)
    {
        // Bottom cap, drawn first (it's underneath).
        juce::Path bottomCap;
        bottomCap.startNewSubPath (nodes[0].bot.pt);
        for (int k = 1; k < count; ++k) bottomCap.lineTo (nodes[(size_t) k].bot.pt);
        bottomCap.closeSubPath();
        g.setColour (green.withAlpha (0.06f + 0.10f * avgLevel));
        g.fillPath (bottomCap);
    }

    int faceIndex = 0;
    for (const auto& f : faces)
    {
        const bool front = f.depth < 0.0f;
        const float alpha = (front ? 0.12f : 0.06f) + 0.24f * f.lvl;
        g.setGradientFill (juce::ColourGradient (f.a.withAlpha (alpha), f.pa, f.b.withAlpha (alpha), f.pb, false));
        g.fillPath (f.path);

        if (front)
        {
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (f.path);
            const auto fb = f.path.getBounds();
            // Glassy top-lit gradient.
            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.45f), fb.getX(), fb.getY(),
                                                     juce::Colours::white.withAlpha (0.0f), fb.getX(), fb.getY() + fb.getHeight() * 0.55f, false));
            g.fillRect (fb);
            // Specular glint that sweeps across each face as the prism turns.
            const float glint = 0.5f + 0.45f * std::sin (spin * 2.2f + (float) faceIndex * 1.7f);
            juce::ColourGradient streak (juce::Colours::white.withAlpha (0.0f), fb.getX(), fb.getBottom(),
                                         juce::Colours::white.withAlpha (0.0f), fb.getRight(), fb.getY(), false);
            streak.addColour (juce::jlimit (0.05, 0.95, (double) glint - 0.06), juce::Colours::white.withAlpha (0.0f));
            streak.addColour (juce::jlimit (0.06, 0.96, (double) glint), juce::Colours::white.withAlpha (0.55f));
            streak.addColour (juce::jlimit (0.07, 0.97, (double) glint + 0.05), juce::Colours::white.withAlpha (0.0f));
            g.setGradientFill (streak);
            g.fillRect (fb);
        }
        ++faceIndex;
    }

    if (count >= 3)
    {
        // Top cap with a chromatic sheen.
        juce::Path topCap;
        topCap.startNewSubPath (nodes[0].top.pt);
        for (int k = 1; k < count; ++k) topCap.lineTo (nodes[(size_t) k].top.pt);
        topCap.closeSubPath();
        g.setGradientFill (GeodeLookAndFeel::iridescent (topCap.getBounds(), 0.12f + 0.20f * avgLevel));
        g.fillPath (topCap);
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (topCap);
        const auto tb = topCap.getBounds();
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.7f), tb.getX(), tb.getY(),
                                                 juce::Colours::white.withAlpha (0.0f), tb.getCentreX(), tb.getCentreY() + tb.getHeight() * 0.1f, false));
        g.fillRect (tb);
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.fillEllipse (juce::Rectangle<float> (tb.getWidth() * 0.45f, tb.getHeight() * 0.22f)
                           .withCentre ({ tb.getX() + tb.getWidth() * 0.38f, tb.getY() + tb.getHeight() * 0.3f }));
    }

    // --- Light rays from the core to each top node (their length tracks loudness too).
    const auto core = project ({ 0.0f, 0.0f, 0.0f }).pt;
    for (const auto& n : nodes)
    {
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.0f), core,
                                                 n.col.withAlpha (0.25f + 0.5f * n.lvl), n.top.pt, false));
        g.drawLine ({ core, n.top.pt }, 1.0f + 1.5f * n.lvl);
    }

    // --- Edges: thicker and brighter when the two notes they join are louder.
    auto drawEdge = [&] (juce::Point<float> p0, juce::Point<float> p1, juce::Colour c0, juce::Colour c1,
                         float lvl, float depth)
    {
        const bool back = depth > 0.0f;
        const float w = 1.0f + 2.8f * lvl;
        const float a = back ? 0.35f : 1.0f;
        juce::Path e; e.startNewSubPath (p0); e.lineTo (p1);
        g.setColour (mix (c0, c1).withAlpha (0.16f * a * (0.3f + lvl)));
        g.strokePath (e, juce::PathStrokeType (w * 3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setGradientFill (juce::ColourGradient (c0.withAlpha (0.9f * a), p0, c1.withAlpha (0.9f * a), p1, false));
        g.strokePath (e, juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (! back)
        {
            // Polished bevel: a thin bright line riding just above the edge.
            juce::Path hl; hl.startNewSubPath (p0.translated (0.0f, -w * 0.22f)); hl.lineTo (p1.translated (0.0f, -w * 0.22f));
            g.setColour (juce::Colours::white.withAlpha (0.75f));
            g.strokePath (hl, juce::PathStrokeType (juce::jmax (0.6f, w * 0.3f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    };

    // Back edges first, then front ones.
    for (int pass = 0; pass < 2; ++pass)
    {
        const bool wantBack = pass == 0;
        for (int k = 0; k < count; ++k)
        {
            const auto& A = nodes[(size_t) k];
            if (count >= 2 && ! (count == 2 && k == 1))
            {
                const auto& B = nodes[(size_t) ((k + 1) % count)];
                const float l = 0.5f * (A.lvl + B.lvl);
                const float dTop = 0.5f * (A.top.depth + B.top.depth), dBot = 0.5f * (A.bot.depth + B.bot.depth);
                if ((dTop > 0.0f) == wantBack) drawEdge (A.top.pt, B.top.pt, A.col, B.col, l, dTop);
                if ((dBot > 0.0f) == wantBack) drawEdge (A.bot.pt, B.bot.pt, A.col, B.col, l * 0.8f, dBot);
            }
            const float dV = 0.5f * (A.top.depth + A.bot.depth);
            if ((dV > 0.0f) == wantBack) drawEdge (A.top.pt, A.bot.pt, A.col, A.col.darker (0.2f), A.lvl, dV);
        }
    }

    // --- Glowing core.
    const float coreR = 3.0f + 9.0f * avgLevel;
    g.setColour (green.withAlpha (0.14f));
    g.fillEllipse (juce::Rectangle<float> (coreR * 4.0f, coreR * 4.0f).withCentre (core));
    drawGlossyBead (g, core, coreR * 1.8f, green, 0.95f);

    // --- Nodes and labels (sorted so nearer nodes draw on top).
    std::vector<const Node*> order;
    for (const auto& n : nodes) order.push_back (&n);
    std::sort (order.begin(), order.end(), [] (const Node* a, const Node* b) { return a->top.depth > b->top.depth; });

    for (const auto* n : order)
    {
        const float s = (5.0f + 9.0f * n->lvl) * n->pres;
        const float sb = (3.0f + 4.0f * n->lvl) * n->pres;
        drawGlossyBead (g, n->bot.pt, sb, n->col, 0.7f * n->pres);
        drawGlossyBead (g, n->top.pt, s * 1.15f, n->col, n->pres);

        // Label pushed outward from the core.
        auto dir = n->top.pt - core;
        const float len = juce::jmax (1.0f, dir.getDistanceFromOrigin());
        const auto lp = n->top.pt + dir * ((s * 0.9f + 10.0f) / len);
        const int midi = midiNote[(size_t) n->idx];
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.setColour (n->col.darker (0.3f).withAlpha (n->pres * (0.55f + 0.45f * n->lvl)));
        g.drawText (juce::String (geode::noteNames()[(size_t) (((midi % 12) + 12) % 12)]) + juce::String (midi / 12 - 1),
                    juce::Rectangle<float> (36.0f, 12.0f).withCentre (lp), juce::Justification::centred);
    }
}
