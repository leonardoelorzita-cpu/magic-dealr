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
    // Breaker bends time itself: half speed, frozen or running backwards. Reverb freeze almost stops it.
    flowTime = follow (flowTime, physics.frozen ? 0.15f : physics.flow, dt, 0.08f, 0.08f);
    time += dt * flowTime;
    sPan = follow (sPan, physics.pan, dt, 0.06f, 0.06f);
    sSquash = follow (sSquash, physics.squash, dt, 0.03f, 0.08f);
    sway = physics.currents * (std::sin (time * 0.7f) * 0.8f + noise3 (time * 2.2f, 3.0f, 1.0f) * 0.35f);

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

    // Rebotes: every hit throws a droplet off the mass, which falls and bounces on the floor.
    if (lastHits < 0 || physics.satellites <= 0.0f) lastHits = physics.hits;
    for (int k = 0; k < 4 && lastHits != physics.hits; ++k) { ++lastHits; spawnDroplet(); }
    lastHits = physics.hits;
    const float floorY = (float) getHeight() * 0.86f;
    for (auto& d : droplets)
    {
        if (! d.alive) continue;
        d.life -= dt;
        d.vel.y += 420.0f * dt;
        d.pos += d.vel * dt;
        if (d.pos.y > floorY - d.radius && d.vel.y > 0.0f)
        {
            d.pos.y = floorY - d.radius;
            d.vel.y *= -0.62f;
            d.vel.x *= 0.85f;
            d.radius *= 0.9f;
        }
        if (d.life <= 0.0f || d.radius < 0.8f || d.pos.x < -20.0f || d.pos.x > (float) getWidth() + 20.0f) d.alive = false;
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

void MatterVisualizer::spawnDroplet()
{
    for (auto& d : droplets)
    {
        if (d.alive) continue;
        const int i = random.nextInt (numPoints);
        d.alive = true;
        d.pos = points[(size_t) i];
        const auto out = (d.pos - centre);
        const float len = juce::jmax (1.0f, out.getDistanceFromOrigin());
        d.vel = out / len * (90.0f + random.nextFloat() * 120.0f) + juce::Point<float> (0.0f, -140.0f - random.nextFloat() * 80.0f);
        d.radius = baseRadius * (0.07f + 0.10f * physics.satellites) * (0.6f + random.nextFloat() * 0.6f);
        d.life = 2.2f + random.nextFloat();
        return;
    }
}

void MatterVisualizer::buildOutline()
{
    const float t = time;
    const float radius = baseRadius * (0.88f + 0.42f * sLevel) * (1.0f - 0.25f * physics.density);
    const float widen = (1.0f + 0.14f * sLow + 0.45f * physics.polarity) * (1.0f + 0.18f * sSquash);
    const float flatten = (1.0f - 0.07f * sLow) * (1.0f - 0.28f * sSquash);
    const float cx = centre.x + sPan * baseRadius * 0.7f + sway * baseRadius * 0.16f;
    const float cy = centre.y - physics.density * baseRadius * 0.3f + sSquash * baseRadius * 0.18f;
    const float heat = physics.heat;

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

        // Temperature: the surface boils; fold grows sharp crests; bit freezes into crystal steps.
        r += heat * (0.035f + 0.05f * sLevel) * noise3 (ca * 4.0f + 3.0f, sa * 4.0f, t * 4.0f);
        if (physics.heatMode == 1) r += heat * 0.11f * (std::abs (std::sin (5.0f * a + t * 1.3f)) - 0.4f);
        if (physics.heatMode == 2 && heat > 0.01f)
        {
            const float steps = 16.0f - 10.0f * heat;
            r = std::round (r * steps) / steps;
        }

        // Currents (tape): the mass sways and shears like something carried by water.
        const float shear = sway * 0.14f * sa;
        points[(size_t) i] = { cx + (ca + shear) * radius * r * widen, cy + sa * radius * r * flatten };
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
void MatterVisualizer::paintLaws (juce::Graphics& g, juce::Rectangle<float> bounds)
{
    const auto accent = colours::accent;
    const auto box = outline.getBounds();
    const auto c = box.getCentre();

    // Wider: two poles of light pull the mass apart.
    if (physics.polarity > 0.01f)
    {
        for (int side = -1; side <= 1; side += 2)
        {
            const auto pole = juce::Point<float> (c.x + (float) side * bounds.getWidth() * 0.36f, c.y);
            const float pr = baseRadius * (0.9f + 0.5f * physics.polarity);
            juce::ColourGradient glow (accent.brighter (0.5f).withAlpha (0.22f * physics.polarity), pole.x, pole.y,
                                       accent.withAlpha (0.0f), pole.x + pr, pole.y, true);
            g.setGradientFill (glow);
            g.fillEllipse (juce::Rectangle<float> (pr * 2.0f, pr * 2.0f).withCentre (pole));
        }
    }

    // Reverb: the edges evaporate into a mist that fills the chamber.
    if (physics.fog > 0.01f)
    {
        const float fr = baseRadius * (2.2f + 1.4f * physics.fog);
        juce::ColourGradient mist ((physics.frozen ? juce::Colours::white : accent.brighter (0.3f)).withAlpha (0.16f * physics.fog), c.x, c.y,
                                   accent.withAlpha (0.0f), c.x + fr, c.y, true);
        g.setGradientFill (mist);
        g.fillEllipse (juce::Rectangle<float> (fr * 2.4f, fr * 1.5f).withCentre (c));
        for (int k = 0; k < 3; ++k)
        {
            const float s = 1.08f + 0.12f * (float) k * physics.fog;
            g.setColour (accent.brighter (0.6f).withAlpha (0.10f * physics.fog));
            g.strokePath (outline, juce::PathStrokeType (6.0f + 6.0f * (float) k), juce::AffineTransform::scale (s, s, c.x, c.y));
        }
    }

    // Delay: ghost silhouettes peel off the mass and drift away, fading like echoes.
    if (physics.ghosts > 0.01f)
    {
        for (int k = 0; k < 3; ++k)
        {
            const float ph = std::fmod (std::abs (time) * 0.35f + (float) k / 3.0f, 1.0f);
            const float dir = k % 2 == 0 ? 1.0f : -1.0f;
            const auto tf = juce::AffineTransform::scale (1.0f + 0.25f * ph, 1.0f + 0.25f * ph, c.x, c.y)
                                .translated (dir * ph * baseRadius * 1.6f, -ph * baseRadius * 0.3f);
            g.setColour (accent.brighter (0.4f).withAlpha (0.20f * physics.ghosts * (1.0f - ph)));
            g.fillPath (outline, tf);
            g.setColour (accent.brighter (0.9f).withAlpha (0.25f * physics.ghosts * (1.0f - ph)));
            g.strokePath (outline, juce::PathStrokeType (1.0f), tf);
        }
    }
}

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

    paintLaws (g, bounds);

    // The mass.
    const auto box = outline.getBounds();
    {
        const auto hot = accent.brighter (0.75f).interpolatedWith (juce::Colour (0xffffa25c), physics.heat * 0.45f);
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

    // Layers (enhancer): core, outline and halo separate into three skins.
    if (physics.layers > 0.01f)
    {
        const auto c = box.getCentre();
        for (int k = 1; k <= 2; ++k)
        {
            const float s = 1.0f + (0.07f + 0.05f * sMid) * (float) k * physics.layers;
            g.setColour (accent.brighter (0.8f).withAlpha (0.28f * physics.layers / (float) k));
            g.strokePath (outline, juce::PathStrokeType (1.0f), juce::AffineTransform::scale (s, s, c.x, c.y));
        }
        g.setColour (juce::Colours::white.withAlpha (0.10f * physics.layers));
        g.fillPath (outline, juce::AffineTransform::scale (0.62f, 0.62f, c.x, c.y - box.getHeight() * 0.05f));
    }

    // Sparkless: luminous grains orbiting the mass, twinkling as the engine fires them.
    if (physics.sparkle > 0.01f)
    {
        const int count = 6 + (int) (physics.sparkle * 30.0f);
        for (int k = 0; k < count; ++k)
        {
            const float fk = (float) k;
            const float ang = fk * 2.399963f + time * (0.25f + 0.05f * (float) (k % 5)) * (k % 2 == 0 ? 1.0f : -1.0f);
            const float dist = baseRadius * (1.25f + 0.65f * (0.5f + 0.5f * noise3 (fk * 1.7f, time * 0.3f, 2.0f)));
            const auto pos = juce::Point<float> (box.getCentreX() + std::cos (ang) * dist * 1.3f, box.getCentreY() + std::sin (ang) * dist * 0.8f);
            const float tw = juce::jmax (0.0f, noise3 (fk * 3.1f, time * 3.0f, 5.0f));
            const float sz = 1.2f + 2.4f * tw;
            g.setColour (spark.withAlpha (0.18f * physics.sparkle * (0.4f + tw)));
            g.fillEllipse (juce::Rectangle<float> (sz * 5.0f, sz * 5.0f).withCentre (pos));
            g.setColour (juce::Colours::white.withAlpha (juce::jmin (1.0f, 0.3f + tw) * physics.sparkle));
            g.fillEllipse (juce::Rectangle<float> (sz, sz).withCentre (pos));
        }
    }

    // Dust (tape noise): specks suspended in the chamber, drifting slowly.
    if (physics.dust > 0.01f)
    {
        const int count = 8 + (int) (physics.dust * 34.0f);
        for (int k = 0; k < count; ++k)
        {
            const float fk = (float) k;
            const float x = bounds.getX() + bounds.getWidth() * (0.5f + 0.5f * noise3 (fk * 0.73f, time * 0.04f, 11.0f) * 1.6f);
            const float y = bounds.getY() + bounds.getHeight() * (0.5f + 0.5f * noise3 (fk * 0.91f, time * 0.05f, 23.0f) * 1.6f);
            g.setColour (juce::Colours::white.withAlpha (0.07f + 0.18f * physics.dust * (0.5f + 0.5f * noise3 (fk, time * 2.0f, 4.0f))));
            g.fillRect (juce::Rectangle<float> (1.4f, 1.4f).withCentre ({ x, y }));
        }
    }

    // Frozen reverb: the mist crystallises into facets across the mass.
    if (physics.frozen)
    {
        juce::Path facets;
        for (int i = 0; i < numPoints; i += 4)
        {
            facets.startNewSubPath (points[(size_t) i]);
            facets.lineTo (points[(size_t) ((i + numPoints / 2 - 3) % numPoints)]);
        }
        g.setColour (juce::Colours::white.withAlpha (0.22f));
        g.strokePath (facets, juce::PathStrokeType (0.8f));
    }

    // Rebotes droplets.
    for (auto& d : droplets)
    {
        if (! d.alive) continue;
        const float alpha = juce::jlimit (0.0f, 1.0f, d.life);
        const auto rect = juce::Rectangle<float> (d.radius * 2.0f, d.radius * 2.0f).withCentre (d.pos);
        juce::ColourGradient drop (accent.brighter (0.9f).withAlpha (alpha), rect.getX() + rect.getWidth() * 0.35f, rect.getY() + rect.getHeight() * 0.3f,
                                   accent.darker (0.3f).withAlpha (alpha * 0.9f), rect.getRight(), rect.getBottom(), true);
        g.setGradientFill (drop);
        g.fillEllipse (rect);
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
