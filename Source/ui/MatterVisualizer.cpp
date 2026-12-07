#include "MatterVisualizer.h"
#include "CustomLookAndFeel.h"

namespace md::ui
{

namespace
{
    // Smooth 3D value noise (deterministic). Sampling it on a circle (cos, sin) gives a seamless closed shape.
    float hash (int x, int y, int z)
    {
        auto h = (juce::uint32) (x * 374761393 + y * 668265263 + z * 2147483647);
        h = (h ^ (h >> 13)) * 1274126177u;
        h ^= h >> 16;
        return (float) (h & 0xffffff) / (float) 0xffffff * 2.0f - 1.0f;
    }

    float smooth (float t) { return t * t * (3.0f - 2.0f * t); }

    float noise3 (float x, float y, float z)
    {
        const int xi = (int) std::floor (x), yi = (int) std::floor (y), zi = (int) std::floor (z);
        const float xf = smooth (x - (float) xi), yf = smooth (y - (float) yi), zf = smooth (z - (float) zi);
        auto lerp = [] (float a, float b, float t) { return a + (b - a) * t; };
        const float x00 = lerp (hash (xi, yi, zi),         hash (xi + 1, yi, zi),         xf);
        const float x10 = lerp (hash (xi, yi + 1, zi),     hash (xi + 1, yi + 1, zi),     xf);
        const float x01 = lerp (hash (xi, yi, zi + 1),     hash (xi + 1, yi, zi + 1),     xf);
        const float x11 = lerp (hash (xi, yi + 1, zi + 1), hash (xi + 1, yi + 1, zi + 1), xf);
        return lerp (lerp (x00, x10, yf), lerp (x01, x11, yf), zf);
    }

    /** One-pole follower with separate rise and fall times (seconds). */
    float follow (float current, float target, float dt, float rise, float fall)
    {
        const float tc = target > current ? rise : fall;
        return target + (current - target) * std::exp (-dt / juce::jmax (0.001f, tc));
    }

    const char* lawOf (int group)
    {
        switch (group)
        {
            case 0: return "gravity, time and mass";
            case 1: return "temperature and texture";
            case 2: return "evaporation and atmosphere";
            case 3: return "polarity";
            default: return "";
        }
    }
}

//==============================================================================
MatterVisualizer::MatterVisualizer()
{
    setOpaque (false);
    setInterceptsMouseClicks (false, false);
    vblank = std::make_unique<juce::VBlankAttachment> (this, [this] (double t) { tick (t); });
}

MatterVisualizer::~MatterVisualizer() = default;

void MatterVisualizer::setFocus (int groupIndex, const juce::String& moduleName)
{
    focusGroup = groupIndex;
    focusName = moduleName;
    repaint();
}

void MatterVisualizer::resized()
{
    const auto r = getLocalBounds().toFloat();
    centre = { r.getCentreX(), r.getCentreY() + r.getHeight() * 0.04f };
    baseRadius = juce::jmin (r.getWidth(), r.getHeight()) * 0.2f;
    buildOutline();
}

void MatterVisualizer::tick (double now)
{
    const float dt = lastTime < 0.0 ? 1.0f / 60.0f : (float) juce::jlimit (0.0, 0.1, now - lastTime);
    lastTime = now;
    step (dt);
    repaint();
}

void MatterVisualizer::advance (double seconds, int steps)
{
    const float dt = (float) (seconds / juce::jmax (1, steps));
    for (int i = 0; i < steps; ++i) step (dt);
}

void MatterVisualizer::step (float dt)
{
    time += dt * (physics.frozen ? 0.15f : 1.0f);

    Inputs in;
    if (getInputs) in = getInputs();

    // Each band has its own temperament: lows are slow and heavy, highs are nervous.
    sLow   = follow (sLow,   in.low,   dt, 0.10f, 0.55f);
    sMid   = follow (sMid,   in.mid,   dt, 0.05f, 0.28f);
    sHigh  = follow (sHigh,  in.high,  dt, 0.015f, 0.12f);
    sLevel = follow (sLevel, in.level, dt, 0.05f, 0.40f);

    buildOutline();

    // Volatility: highs sublimate into dust rising from the upper surface (plus a faint idle drift).
    spawnAccumulator += dt * (sHigh * 70.0f + sLevel * 6.0f + 0.6f);
    while (spawnAccumulator >= 1.0f)
    {
        spawnAccumulator -= 1.0f;
        const int i = random.nextInt (numPoints / 2) + numPoints * 3 / 4;   // upper half of the outline
        spawnParticle (points[(size_t) (i % numPoints)], 0.6f + sHigh * 1.4f);
    }

    const float ceiling = 6.0f;
    for (auto& p : particles)
    {
        if (! p.alive) continue;
        p.life -= dt;
        if (p.life <= 0.0f || p.pos.y < ceiling) { p.alive = false; continue; }
        p.vel.x += (noise3 (p.pos.x * 0.02f, p.pos.y * 0.02f, time * 0.5f) * 30.0f - p.vel.x * 0.5f) * dt;
        p.pos += p.vel * dt;
    }
}

void MatterVisualizer::spawnParticle (const juce::Point<float>& at, float upward)
{
    for (auto& p : particles)
    {
        if (p.alive) continue;
        p.alive = true;
        p.pos = at;
        p.vel = { (random.nextFloat() - 0.5f) * 18.0f, -(14.0f + random.nextFloat() * 34.0f) * upward };
        p.maxLife = p.life = 0.8f + random.nextFloat() * 1.1f;
        p.size = 0.8f + random.nextFloat() * 1.6f;
        return;
    }
}

void MatterVisualizer::buildOutline()
{
    const float t = time;
    const float radius = baseRadius * (0.88f + 0.42f * sLevel) * (1.0f - 0.25f * physics.density);
    const float widen = 1.0f + 0.14f * sLow + 0.45f * physics.polarity;
    const float flatten = 1.0f - 0.07f * sLow;

    for (int i = 0; i < numPoints; ++i)
    {
        const float a = juce::MathConstants<float>::twoPi * (float) i / (float) numPoints - juce::MathConstants<float>::halfPi;
        const float ca = std::cos (a), sa = std::sin (a);

        float r = 1.0f;
        r += 0.03f * std::sin (t * 0.9f + a * 2.0f);                                   // idle breathing
        r += (0.05f + 0.24f * sLow) * noise3 (ca * 0.9f, sa * 0.9f, t * 0.32f);        // viscous lumps (slow)
        r += 0.11f * sLow * juce::jmax (0.0f, sa);                                     // weight: the bottom sags
        r += sMid * 0.075f * std::sin (6.0f * a + t * 2.6f) * (0.7f + 0.3f * noise3 (ca, sa, t));   // folds
        r += sMid * 0.07f * noise3 (ca * 2.3f + 5.0f, sa * 2.3f, t * 1.15f);           // elastic crests
        r += sHigh * 0.04f * noise3 (ca * 6.0f + 9.0f, sa * 6.0f, t * 5.5f);           // nervous edge

        points[(size_t) i] = { centre.x + ca * radius * r * widen, centre.y + sa * radius * r * flatten };
    }

    // Closed Catmull-Rom spline through the points.
    outline.clear();
    outline.preallocateSpace (numPoints * 7 + 4);
    outline.startNewSubPath (points[0]);
    for (int i = 0; i < numPoints; ++i)
    {
        const auto& p0 = points[(size_t) ((i - 1 + numPoints) % numPoints)];
        const auto& p1 = points[(size_t) i];
        const auto& p2 = points[(size_t) ((i + 1) % numPoints)];
        const auto& p3 = points[(size_t) ((i + 2) % numPoints)];
        outline.cubicTo (p1 + (p2 - p0) / 6.0f, p2 - (p3 - p1) / 6.0f, p2);
    }
    outline.closeSubPath();
}

//==============================================================================
void MatterVisualizer::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced (1.0f);
    const float corner = 18.0f;
    const auto accent = colours::accent;

    // The chamber: always dark, whatever the skin, tinted by the accent.
    const auto deep = juce::Colour (0xff0c0d12).interpolatedWith (accent, 0.05f);
    const auto lift = juce::Colour (0xff181a22).interpolatedWith (accent, 0.08f);
    g.setGradientFill (juce::ColourGradient (deep, bounds.getCentreX(), bounds.getY(), lift, bounds.getCentreX(), bounds.getBottom(), false));
    g.fillRoundedRectangle (bounds, corner);

    {
    juce::Graphics::ScopedSaveState clipState (g);
    juce::Path chamber;
    chamber.addRoundedRectangle (bounds, corner);
    g.reduceClipRegion (chamber);

    // Atmosphere: a soft glow that breathes with the level.
    {
        const float glowR = baseRadius * (2.4f + 1.2f * sLevel);
        juce::ColourGradient glow (accent.withAlpha (0.10f + 0.22f * sLevel), centre.x, centre.y,
                                   accent.withAlpha (0.0f), centre.x + glowR, centre.y, true);
        g.setGradientFill (glow);
        g.fillEllipse (juce::Rectangle<float> (glowR * 2.0f, glowR * 2.0f).withCentre (centre));
    }

    // Reflection on the chamber floor.
    {
        const auto floorC = juce::Point<float> (centre.x, bounds.getBottom() - bounds.getHeight() * 0.12f);
        const float w = baseRadius * (1.6f + 0.6f * sLow);
        juce::ColourGradient pool (accent.withAlpha (0.10f + 0.12f * sLow), floorC.x, floorC.y,
                                   accent.withAlpha (0.0f), floorC.x + w, floorC.y, true);
        g.setGradientFill (pool);
        g.fillEllipse (juce::Rectangle<float> (w * 2.0f, w * 0.34f).withCentre (floorC));
    }

    // The mass.
    const auto box = outline.getBounds();
    {
        const auto hot = accent.brighter (0.75f);
        juce::ColourGradient body (hot.withAlpha (0.96f), box.getX() + box.getWidth() * 0.38f, box.getY() + box.getHeight() * 0.32f,
                                   accent.darker (0.55f).withAlpha (0.92f), box.getRight(), box.getBottom(), true);
        body.addColour (0.55, accent.withAlpha (0.9f));
        g.setGradientFill (body);
        g.fillPath (outline);
    }

    // Viscous core: heavier and darker with the lows.
    {
        const float cw = box.getWidth() * (0.42f + 0.12f * sLow), ch = box.getHeight() * (0.30f + 0.10f * sLow);
        const auto cc = juce::Point<float> (box.getCentreX(), box.getCentreY() + box.getHeight() * (0.10f + 0.06f * sLow));
        juce::ColourGradient core (accent.darker (0.9f).withAlpha (0.10f + 0.25f * sLow), cc.x, cc.y,
                                   accent.darker (0.9f).withAlpha (0.0f), cc.x + cw * 0.5f, cc.y, true);
        g.setGradientFill (core);
        g.fillEllipse (juce::Rectangle<float> (cw, ch).withCentre (cc));
    }

    // Surface: a bright rim (tension) and a glossy highlight.
    g.setColour (accent.brighter (0.9f).withAlpha (0.35f + 0.4f * sMid));
    g.strokePath (outline, juce::PathStrokeType (1.1f + 0.8f * sMid));
    {
        const auto hl = juce::Rectangle<float> (box.getWidth() * 0.30f, box.getHeight() * 0.14f)
                            .withCentre ({ box.getX() + box.getWidth() * 0.38f, box.getY() + box.getHeight() * 0.22f });
        juce::ColourGradient gloss (juce::Colours::white.withAlpha (0.28f), hl.getCentreX(), hl.getCentreY(),
                                    juce::Colours::white.withAlpha (0.0f), hl.getRight(), hl.getCentreY(), true);
        g.setGradientFill (gloss);
        g.fillEllipse (hl);
    }

    // Dust and sparks.
    const auto spark = accent.brighter (1.0f);
    for (auto& p : particles)
    {
        if (! p.alive) continue;
        const float life = p.life / p.maxLife;
        const float alpha = juce::jlimit (0.0f, 1.0f, life * (2.0f - life)) * 0.9f;
        g.setColour (spark.withAlpha (alpha * 0.22f));
        g.fillEllipse (juce::Rectangle<float> (p.size * 4.0f, p.size * 4.0f).withCentre (p.pos));
        g.setColour (spark.withAlpha (alpha));
        g.fillEllipse (juce::Rectangle<float> (p.size, p.size).withCentre (p.pos));
    }

    // Inner shadow: the chamber is sunk into the panel.
    {
        juce::Path frame;
        frame.addRectangle (bounds.expanded (40.0f));
        frame.addRoundedRectangle (bounds, corner);
        frame.setUsingNonZeroWinding (false);
        juce::DropShadow (juce::Colours::black.withAlpha (0.85f), 22, { 0, 6 }).drawForPath (g, frame);
        juce::DropShadow (accent.withAlpha (0.10f), 10, { 0, -2 }).drawForPath (g, frame);
    }

    // Caption: the chamber and, in detail view, the law of the focused group.
    {
        auto text = bounds.reduced (18.0f, 14.0f);
        auto line = text.removeFromTop (16.0f);
        auto* lnf = dynamic_cast<CustomLookAndFeel*> (&getLookAndFeel());
        const auto font = lnf != nullptr ? lnf->font (11.5f, CustomLookAndFeel::Weight::Regular) : juce::Font (juce::FontOptions (11.5f));
        g.setFont (font);
        g.setColour (juce::Colours::white.withAlpha (0.42f));
        CustomLookAndFeel::drawSpacedText (g, "MATTER CHAMBER", line, font, 1.6f, juce::Justification::centredLeft);
        if (focusGroup >= 0)
        {
            g.setColour (accent.brighter (0.6f).withAlpha (0.85f));
            g.drawText (focusName + "  ·  " + lawOf (focusGroup), line, juce::Justification::centredRight);
        }
    }

    }

    // 1 px rim lit by the accent.
    g.setColour (accent.withAlpha (0.45f));
    g.drawRoundedRectangle (bounds.reduced (0.5f), corner, 1.0f);
}

} // namespace md::ui
