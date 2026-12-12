#include "MatterVisualizer.h"
#include "../Text.h"
#include "CustomLookAndFeel.h"
#include "FxColours.h"
#include <algorithm>

namespace md::ui
{

namespace
{
    /** One-pole follower with separate rise and fall times (seconds). */
    float follow (float current, float target, float dt, float rise, float fall)
    {
        const float tc = target > current ? rise : fall;
        return target + (current - target) * std::exp (-dt / juce::jmax (0.001f, tc));
    }

    juce::String lawOf (int group)
    {
        switch (group)
        {
            case 0: return "gravedad, tiempo y masa";
            case 1: return "temperatura y textura";
            case 2: return "evaporación y atmósfera"_u;
            case 3: return "polaridad";
            default: return "";
        }
    }

    float toLinear (float c) { return std::pow (c, 2.2f); }

    constexpr float corner = 8.0f;    // the display panel inside its gasket (the window is drawn by the editor)
}

//==============================================================================
MatterVisualizer::MatterVisualizer()
{
    setOpaque (false);
    setInterceptsMouseClicks (false, false);
    vblank = std::make_unique<juce::VBlankAttachment> (this, [this] (double t) { tick (t); });

    // OpenGL only for this component: the shader draws the chamber, the component's own paint()
    // (caption, rim, corners) is composited on top by JUCE.
    glContext.setRenderer (this);
    glContext.setComponentPaintingEnabled (true);
    glContext.setContinuousRepainting (true);
    glContext.attachTo (*this);
}

MatterVisualizer::~MatterVisualizer()
{
    glContext.detach();
}

void MatterVisualizer::setFocus (int groupIndex, const juce::String& moduleName, juce::Colour moduleColour)
{
    focusGroup = groupIndex;
    focusName = moduleName;
    focusColour = moduleColour;
    repaint();
}

void MatterVisualizer::resized()
{
    buildScene();
}

void MatterVisualizer::tick (double now)
{
    const float dt = lastTime < 0.0 ? 1.0f / 60.0f : (float) juce::jlimit (0.0, 0.1, now - lastTime);
    lastTime = now;
    step (dt);
    // On the GPU the overlay never changes per frame; the CPU fallback redraws at ~30 fps.
    if (! gpuRunning.load() && (++cpuFrame & 1) == 0)
        repaint();
}

void MatterVisualizer::advance (double seconds, int steps)
{
    const float dt = (float) (seconds / juce::jmax (1, steps));
    for (int i = 0; i < steps; ++i) step (dt);
}

//==============================================================================
void MatterVisualizer::step (float dt)
{
    realTime += dt;
    // Gravity of the substance: pitch, plus the spectrum (sub-heavy sinks, bright floats).
    density = juce::jlimit (-1.0f, 1.0f, sDensity + (sBright - 0.45f) * 1.1f);
    const float heavy = juce::jmax (0.0f, -density), light = juce::jmax (0.0f, density);

    // Breaker freezes solid at once and thaws a little slower; the other laws ease in.
    sFreeze  = follow (sFreeze,  physics.freeze,  dt, 0.012f, 0.25f);
    sLaminar = follow (sLaminar, physics.laminar, dt, 0.06f, 0.2f);
    sReverse = follow (sReverse, physics.reverse, dt, 0.04f, 0.3f);
    sTension = follow (sTension, physics.tension, dt, 0.2f, 0.2f);
    sWow     = follow (sWow,     physics.wow,     dt, 0.3f, 0.3f);
    sFlutter = follow (sFlutter, physics.flutter, dt, 0.2f, 0.2f);
    sPores   = follow (sPores,   physics.pores,   dt, 0.3f, 0.3f);
    sHeat    = follow (sHeat,    physics.heat,    dt, 0.15f, 0.3f);
    sMono    = follow (sMono,    physics.monoBass, dt, 0.3f, 0.3f);
    sFog     = follow (sFog,     physics.fog,     dt, 0.3f, 0.6f);
    sGhosts  = follow (sGhosts,  physics.ghosts,  dt, 0.1f, 0.4f);
    for (size_t i = 0; i < sColour.size(); ++i)
        sColour[i] = follow (sColour[i], physics.colourAmount[i], dt, 0.12f, 0.35f);

    // Time itself: breaker bends it (half speed, stopped, backwards), a solid freeze stops it,
    // reverb freeze nearly stops it, and pitch makes it heavy and slow or light and quick.
    float targetRate = (physics.frozen ? 0.15f : physics.flow) * (1.0f - sFreeze);
    targetRate *= 1.0f - 0.45f * heavy + 0.6f * light;
    flowRate = follow (flowRate, targetRate, dt, physics.freeze > 0.5f ? 0.01f : 0.08f, 0.08f);
    time += dt * flowRate;
    // Particles move with time's speed; in reverse, gravity is turned upside down.
    const float pdt = dt * juce::jlimit (0.0f, 1.6f, std::abs (flowRate));
    const float gravitySign = flowRate < -0.05f ? -1.0f : 1.0f;

    Inputs in;
    if (getInputs) in = getInputs();

    // Each band has its own temperament: lows are slow and heavy, highs are nervous.
    sLow   = follow (sLow,   in.low,   dt, 0.10f, 0.55f);
    sMid   = follow (sMid,   in.mid,   dt, 0.05f, 0.28f);
    sHigh  = follow (sHigh,  in.high,  dt, 0.015f, 0.12f);
    sLevel = follow (sLevel, in.level, dt, 0.05f, 0.40f);
    sLevelL = follow (sLevelL, in.levelL, dt, 0.04f, 0.3f);
    sLevelR = follow (sLevelR, in.levelR, dt, 0.04f, 0.3f);
    sPan = follow (sPan, physics.pan, dt, 0.06f, 0.06f);
    sSquash = follow (sSquash, physics.squash, dt, 0.03f, 0.08f);
    sPolarity = follow (sPolarity, physics.polarity, dt, 0.35f, 0.35f);
    sFragment = follow (sFragment, physics.fragment, dt, 0.25f, 0.5f);

    // Spectral brightness from the band balance (a cheap centroid): 0 sub-heavy ... 1 bright.
    // It follows the INPUT, so effects colour the matter but do not change what it is made of;
    // only the effects that really move the spectrum (pitch, sparkless, enhancer, high cut) shift it.
    {
        const bool hasInput = in.inLow >= 0.0f;
        const float lo = hasInput ? in.inLow : in.low, mi = hasInput ? in.inMid : in.mid, hi = hasInput ? in.inHigh : in.high;
        const float lev = hasInput ? in.inLevel : in.level;
        const float sum = lo + mi + hi;
        const float raw = sum > 1.0e-3f ? (0.1f * lo + 0.55f * mi + 1.0f * hi) / sum : 0.3f;
        const float target = lev > 0.01f ? juce::jlimit (0.0f, 1.0f, (raw - 0.22f) / 0.55f + physics.brightShift) : 0.35f;
        sBright = follow (sBright, target, dt, 0.25f, 0.4f);
    }

    // Volume on a spring: tiny and contracted in silence, big with level, kicked outwards by every
    // transient (fast envelope above the slow one), with an elastic overshoot. Heavy matter is slower.
    {
        levelFast = follow (levelFast, in.level, dt, 0.004f, 0.06f);
        levelSlow = follow (levelSlow, in.level, dt, 0.15f, 0.45f);
        const float onset = juce::jmax (0.0f, levelFast - levelSlow * 1.1f);
        const float target = 0.3f + 1.2f * std::pow (juce::jlimit (0.0f, 1.0f, sLevel), 0.6f) + 0.25f * sSquash;
        const float k = 70.0f * (1.0f - 0.45f * heavy + 0.4f * light) * (1.0f - 0.95f * sFreeze);
        const float damp = 2.0f * std::sqrt (k) * 0.32f;
        massVel += ((target - massScale) * k - massVel * damp) * dt + onset * 22.0f * (1.0f - sFreeze);
        massScale = juce::jlimit (0.15f, 2.3f, massScale + massVel * dt);
    }
    sDensity = follow (sDensity, physics.density, dt, 0.4f, 0.4f);
    orbit += dt * (0.25f + 0.5f * sLevel) * sPolarity;

    // Reverse kicks in: the flow inverts at once, the mass is thrown up and the droplets turn back.
    if (physics.reverse > 0.5f && ! wasReversed)
    {
        coreVY += 2.4f;
        for (auto& d : droplets) if (d.alive) { d.vx = -d.vx; d.vy = -d.vy; d.vz = -d.vz; }
    }
    wasReversed = physics.reverse > 0.5f;

    // The core: a heavy spring. More lows = more mass = more inertia. Pitch down sinks it to the
    // floor and slows it; pitch up lifts it and makes it twitch. Tape wow sways it like a slow pendulum.
    {
        float tx = sPan * 0.9f + sWow * 0.28f * std::sin (time * 0.9f) + sFlutter * 0.035f * std::sin (realTime * 23.0f);
        float ty = (density < 0.0f ? density * 0.62f : density * 0.5f) - sSquash * 0.15f + 0.05f * std::sin (time * 0.8f)
                 + sFlutter * 0.03f * std::cos (realTime * 19.0f);
        tx += light * 0.07f * std::sin (realTime * 17.3f) * std::sin (realTime * 5.1f);
        ty += light * 0.06f * std::cos (realTime * 13.1f);
        const float k = 16.0f / (1.0f + 2.5f * sLow) * (1.0f - 0.55f * heavy + 0.9f * light) * (1.0f - 0.97f * sFreeze);
        const float damp = 2.0f * std::sqrt (k) * 0.55f;
        coreVX += ((tx - coreX) * k - coreVX * damp) * dt;
        coreVY += ((ty - coreY) * k - coreVY * damp) * dt;
        coreX += coreVX * dt * (1.0f - sFreeze);
        coreY += coreVY * dt * (1.0f - sFreeze);
    }
    recordTrail (dt);

    // The nuclei: each wants its place around the centre (a slowly turning arrangement whose spread
    // grows with fragmentation and in silence), is carried by a curl flow (divergence-free, so it swirls
    // instead of collapsing), and keeps a little distance from the others. Split by wider, they gather
    // around the left and right bodies.
    {
        constexpr int n = matter::ball::clusterSize;
        const float quiet = 1.0f - juce::jlimit (0.0f, 1.0f, sLevel * 8.0f);
        const float r0 = 0.42f * massScale;
        const float spread = r0 * (0.55f + 1.3f * sFragment + 0.6f * quiet);
        const float cohesion = 14.0f * (1.0f - 0.7f * sFragment) * (1.0f - 0.97f * sFreeze) + 1.0f;
        const float curlAmt = (0.25f + 0.6f * sMid + 0.8f * light - 0.15f * heavy + 0.7f * sFragment) * (1.0f - sFreeze);
        const float turn = time * (0.18f + 0.25f * sMid);
        const float sep = 0.12f + 1.2f * sPolarity;
        const float sway = 0.55f * std::sin (orbit);
        for (int i = 0; i < n; ++i)
        {
            auto& nu = nuclei[(size_t) i];
            // Home: 0 at the centre, the others on a Fibonacci sphere, turning about the vertical axis.
            float hx = 0.0f, hy = 0.0f, hz = 0.0f;
            if (i > 0)
            {
                const float t = ((float) i - 0.5f) / (float) (n - 1);
                const float yy = 1.0f - 2.0f * t, rr = std::sqrt (juce::jmax (0.0f, 1.0f - yy * yy));
                const float a = (float) i * 2.39996f + turn;
                hx = std::cos (a) * rr; hy = yy * 0.8f; hz = std::sin (a) * rr;
            }
            float cx = coreX, cy = coreY, cz = 0.0f;
            if (sPolarity > 0.02f)
            {
                const float dir = (i % 2 == 0) ? 1.0f : -1.0f;      // even nuclei go right, odd ones left
                cx += dir * sep * std::cos (sway) * sPolarity;
                cz += dir * sep * std::sin (sway) * 0.8f * sPolarity;
            }
            const float tx = cx + hx * spread, ty = cy + hy * spread, tz = cz + hz * spread * 0.8f;

            // Curl of A = (sin(1.3y + .7t), sin(1.1z + .5t), sin(1.7x + .6t)) + a second, finer octave.
            const float px = nu.x * 1.6f, py = nu.y * 1.6f, pz = nu.z * 1.6f;
            const float vx = -1.1f * std::cos (1.1f * pz + 0.5f * time) - 0.6f * std::cos (2.3f * pz - 0.9f * time + 1.0f);
            const float vy = -1.7f * std::cos (1.7f * px + 0.6f * time) - 0.5f * std::cos (2.9f * px + 0.8f * time + 2.0f);
            const float vz = -1.3f * std::cos (1.3f * py + 0.7f * time) - 0.7f * std::cos (2.1f * py - 0.7f * time + 0.5f);

            float fx = (tx - nu.x) * cohesion + vx * curlAmt * 2.2f;
            float fy = (ty - nu.y) * cohesion + vy * curlAmt * 2.2f;
            float fz = (tz - nu.z) * cohesion + vz * curlAmt * 2.2f;
            for (int j = 0; j < n; ++j)
            {
                if (j == i) continue;
                const auto& o = nuclei[(size_t) j];
                const float dx = nu.x - o.x, dy = nu.y - o.y, dz = nu.z - o.z;
                const float d2 = dx * dx + dy * dy + dz * dz + 1.0e-4f;
                const float minD = r0 * 0.9f;
                if (d2 < minD * minD)
                {
                    const float push = (minD - std::sqrt (d2)) * 20.0f;
                    const float inv = 1.0f / std::sqrt (d2);
                    fx += dx * inv * push; fy += dy * inv * push; fz += dz * inv * push;
                }
            }
            const float damp = 6.0f * (1.0f + 1.2f * heavy);
            nu.vx += (fx - nu.vx * damp) * dt;
            nu.vy += (fy - nu.vy * damp) * dt;
            nu.vz += (fz - nu.vz * damp) * dt;
            const float move = 1.0f - sFreeze;
            nu.x += nu.vx * dt * move; nu.y += nu.vy * dt * move; nu.z += nu.vz * dt * move;
            nu.phase += dt * (0.3f + 0.2f * (float) i);
            nu.size = 0.88f + 0.22f * std::sin (nu.phase + (float) i * 1.3f) + 0.15f * sMid * std::sin (time * 2.1f + (float) i);
        }
        massRadius = r0 * 1.6f + spread * 0.5f;
    }

    // Rebotes: every hit throws a droplet off the core. It flies with its own speed, hits the chamber
    // walls elastically (squashing flat on impact, stretching in flight), then comes home or dissolves.
    if (lastHits < 0 || physics.satellites <= 0.0f) lastHits = physics.hits;
    for (int k = 0; k < 2 && lastHits != physics.hits; ++k) { ++lastHits; spawnDroplet(); }
    lastHits = physics.hits;

    const float aspect = getHeight() > 0 ? (float) getWidth() / (float) getHeight() : 1.9f;
    const float wallX = 1.3f * aspect - 0.25f, wallY = 1.05f, wallZ = 0.9f;
    const float restitution = 0.55f + 0.4f * physics.bounce;
    for (auto& d : droplets)
    {
        if (! d.alive) continue;
        d.life += pdt;
        if (d.dissolves || d.life < 1.7f)
            d.vy -= 4.2f * gravitySign * (1.0f + 0.6f * heavy - 0.5f * light) * pdt;
        if (! d.dissolves && d.life >= 1.7f)
        {
            // Surface tension wins: the droplet is drawn back and merges into the mass.
            d.vx += ((coreX - d.x) * 9.0f - d.vx * 3.5f) * pdt;
            d.vy += ((coreY - d.y) * 9.0f - d.vy * 3.5f) * pdt;
            d.vz += ((0.0f - d.z) * 9.0f - d.vz * 3.5f) * pdt;
            if (d.life > 3.2f) d.r *= std::exp (-pdt * 3.0f);
        }
        if (d.dissolves && d.life > 1.0f)
            d.r *= std::exp (-pdt * (1.2f + 2.5f * physics.fall));   // evaporates where it lands
        d.x += d.vx * pdt; d.y += d.vy * pdt; d.z += d.vz * pdt;

        float* pos[3] { &d.x, &d.y, &d.z };
        float* vel[3] { &d.vx, &d.vy, &d.vz };
        const float limits[3] { wallX - d.r, wallY - d.r, wallZ - d.r };
        for (int a = 0; a < 3; ++a)
        {
            float& p = *pos[a];
            float& v = *vel[a];
            if ((p > limits[a] && v > 0.0f) || (p < -limits[a] && v < 0.0f))
            {
                p = juce::jlimit (-limits[a], limits[a], p);
                d.sq[a] = juce::jmin (0.55f, d.sq[a] + std::abs (v) * 0.11f);   // splat against the wall
                v = -v * restitution;
            }
            // The squash springs back with a damped wobble (overshoots into a stretch).
            d.sqv[a] += (-d.sq[a] * 170.0f - d.sqv[a] * 9.0f) * dt;
            d.sq[a] += d.sqv[a] * dt;
        }
        if (d.r < 0.02f || d.life > 5.0f) d.alive = false;
    }

    // Sparkless: crystal shards break off the surface and levitate out into the stereo field.
    shardAccumulator += dt * (1.5f + physics.sparkle * 6.0f) * (physics.sparkle > 0.01f ? 1.0f : 0.0f);
    while (shardAccumulator >= 1.0f) { shardAccumulator -= 1.0f; spawnShard(); }
    for (auto& sh : shards)
    {
        if (! sh.alive) continue;
        sh.life -= pdt;
        if (sh.life <= 0.0f) { sh.alive = false; continue; }
        const float k = 1.0f - std::exp (-pdt * 1.4f);
        sh.x += (sh.tx - sh.x) * k;
        sh.y += (sh.ty + 0.12f * std::sin (time * 1.3f + sh.tx * 3.0f) - sh.y) * k;
    }

    // Sparks: highs shed micro-droplets, Sparkless makes grains of light, Tape leaves dust,
    // Delay / Reverb release reflections into the mist.
    const float rateDroplets = sHigh * 22.0f + sLevel * 1.5f, rateGrains = physics.sparkle * 18.0f;
    const float rateReflections = (physics.ghosts + physics.fog * 0.5f) * 6.0f;
    sparkAccumulator += dt * (rateDroplets + rateGrains + rateReflections);
    dustAccumulator += dt * physics.dust * 6.0f;
    while (sparkAccumulator >= 1.0f)
    {
        sparkAccumulator -= 1.0f;
        const float r = random.nextFloat() * juce::jmax (0.001f, rateDroplets + rateGrains + rateReflections);
        spawnSpark (r < rateDroplets ? 0 : (r < rateDroplets + rateGrains ? 1 : 3));
    }
    while (dustAccumulator >= 1.0f) { dustAccumulator -= 1.0f; spawnSpark (2); }

    for (auto& s : sparks)
    {
        if (! s.alive) continue;
        s.life -= pdt;
        if (s.life <= 0.0f) { s.alive = false; continue; }
        if (s.kind == 1)   // grains orbit the mass
        {
            const float dx = s.x - coreX, dz = s.z;
            s.vx += (-dz * 1.2f - dx * 0.3f) * pdt;
            s.vz += (dx * 1.2f - dz * 0.3f) * pdt;
        }
        else if (s.kind == 0)
        {
            s.vy += 0.3f * gravitySign * pdt;
        }
        const float dir = gravitySign;
        s.x += s.vx * pdt * dir; s.y += s.vy * pdt * dir; s.z += s.vz * pdt * dir;
    }

    buildScene();
}

void MatterVisualizer::recordTrail (float dt)
{
    trailAccumulator += dt;
    if (trailAccumulator < 1.0f / 60.0f) return;
    trailAccumulator = 0.0f;
    trailHead = (trailHead + 1) % (int) trail.size();
    trail[(size_t) trailHead] = { coreX, coreY, 0.0f, realTime };
}

juce::Point<float> MatterVisualizer::trailAt (float secondsAgo, float& z) const
{
    // Where the core was `secondsAgo` (the newest sample at least that old).
    const float when = realTime - secondsAgo;
    for (int k = 0; k < (int) trail.size(); ++k)
    {
        const auto& p = trail[(size_t) ((trailHead - k + (int) trail.size()) % (int) trail.size())];
        if (p.t <= when) { z = p.z; return { p.x, p.y }; }
    }
    z = 0.0f;
    return { coreX, coreY };
}

void MatterVisualizer::spawnDroplet()
{
    for (auto& d : droplets)
    {
        if (d.alive) continue;
        const float ang = random.nextFloat() * juce::MathConstants<float>::twoPi;
        const float coreR = massRadius;
        const float sign = flowRate < -0.05f ? -1.0f : 1.0f;
        d = Ball();
        d.alive = true;
        d.dissolves = random.nextFloat() < physics.fall;
        d.x = coreX + std::cos (ang) * coreR * 0.8f;
        d.y = coreY + 0.3f * sign;
        d.z = std::sin (ang) * 0.2f;
        const float kick = 1.0f + 0.6f * physics.bounce;
        d.vx = std::cos (ang) * (1.6f + random.nextFloat() * 2.0f) * kick;
        d.vy = (2.4f + random.nextFloat() * 1.6f) * sign * kick;
        d.vz = (random.nextFloat() - 0.5f) * 1.6f;
        d.r = 0.12f + 0.14f * physics.satellites * (0.7f + 0.5f * random.nextFloat());
        return;
    }
}

void MatterVisualizer::spawnShard()
{
    for (auto& sh : shards)
    {
        if (sh.alive) continue;
        const float coreR = massRadius;
        const float side = random.nextBool() ? 1.0f : -1.0f;
        const float a = random.nextFloat() * juce::MathConstants<float>::twoPi;
        sh.alive = true;
        sh.x = coreX + side * coreR * 0.7f;
        sh.y = coreY + std::sin (a) * coreR * 0.6f;
        sh.z = std::cos (a) * 0.3f;
        sh.tx = coreX + side * (0.9f + 1.3f * random.nextFloat());    // out into the stereo field
        sh.ty = coreY + (random.nextFloat() - 0.4f) * 1.3f;
        sh.size = (0.07f + 0.09f * random.nextFloat()) * (0.75f + 0.5f * physics.sparkle);
        sh.maxLife = sh.life = 1.6f + random.nextFloat() * 1.8f;
        return;
    }
}

void MatterVisualizer::spawnSpark (int kind)
{
    for (auto& s : sparks)
    {
        if (s.alive) continue;
        s.alive = true;
        s.kind = kind;
        const float coreR = massRadius;
        const float a = random.nextFloat() * juce::MathConstants<float>::twoPi;
        const float b = (random.nextFloat() - 0.5f) * juce::MathConstants<float>::pi;
        const float dx = std::cos (a) * std::cos (b), dy = std::sin (b), dz = std::sin (a) * std::cos (b);
        switch (kind)
        {
            case 0:   // micro-droplets from the upper surface
                s.x = coreX + dx * coreR; s.y = coreY + std::abs (dy) * coreR + 0.1f; s.z = dz * coreR;
                s.vx = dx * 0.3f; s.vy = 0.5f + random.nextFloat() * 0.8f; s.vz = dz * 0.3f;
                s.maxLife = s.life = 0.7f + random.nextFloat() * 0.9f;
                s.power = 0.6f + sHigh;
                break;
            case 1:   // grains of light around the mass
            {
                const float rr = coreR * (1.5f + random.nextFloat() * 1.2f);
                s.x = coreX + dx * rr * 1.3f; s.y = coreY + dy * rr * 0.6f; s.z = dz * rr;
                s.vx = s.vy = s.vz = 0.0f;
                s.maxLife = s.life = 0.4f + random.nextFloat() * 0.9f;
                s.power = 0.7f + random.nextFloat() * 0.8f;
                break;
            }
            case 2:   // dust suspended in the chamber
                s.x = (random.nextFloat() - 0.5f) * 4.0f; s.y = (random.nextFloat() - 0.5f) * 2.2f; s.z = (random.nextFloat() - 0.5f) * 1.6f;
                s.vx = (random.nextFloat() - 0.5f) * 0.06f; s.vy = (random.nextFloat() - 0.5f) * 0.04f; s.vz = 0.0f;
                s.maxLife = s.life = 3.0f + random.nextFloat() * 3.0f;
                s.power = 0.10f + 0.08f * random.nextFloat();
                break;
            default:  // reflections leaving the mass into the mist
                s.x = coreX + dx * coreR; s.y = coreY + dy * coreR; s.z = dz * coreR;
                s.vx = dx * 0.5f; s.vy = dy * 0.3f + 0.1f; s.vz = dz * 0.4f;
                s.maxLife = s.life = 1.2f + random.nextFloat();
                s.power = 0.35f;
                break;
        }
        return;
    }
}

void MatterVisualizer::buildScene()
{
    using namespace matter;
    auto& sc = scene;
    sc.time = time;
    auto linear = [] (juce::Colour c, float* out) { out[0] = toLinear (c.getFloatRed()); out[1] = toLinear (c.getFloatGreen()); out[2] = toLinear (c.getFloatBlue()); };
    linear (colours::accent, sc.accent);
    sc.low = sLow; sc.mid = sMid; sc.high = sHigh; sc.level = sLevel;

    const float heavy = juce::jmax (0.0f, -density), light = juce::jmax (0.0f, density);
    sc.brightness = sBright;
    sc.warp = juce::jlimit (0.0f, 1.6f, (0.45f + 0.5f * sMid + 0.4f * light + 0.6f * sFragment + 0.3f * (1.0f - juce::jlimit (0.0f, 1.0f, sLevel * 8.0f))) * (1.0f - 0.8f * sFreeze));

    // ---- Colours: every running effect pours its colour into the matter (amount x mix),
    // layered by its place in the chain.
    {
        std::array<std::pair<int, int>, numFx> active {};
        int count = 0;
        float total = 0.0f, mix[3] {};
        for (int i = 0; i < numFx; ++i)
        {
            float rgb[3];
            linear (fxcolours::glow ((ModuleId) i), rgb);
            const float w = juce::jlimit (0.0f, 1.0f, sColour[(size_t) i]);
            sc.fx[(size_t) i] = { rgb[0], rgb[1], rgb[2], w };
            if (w > 0.001f)
            {
                active[(size_t) count++] = { physics.slot[(size_t) i], i };
                total += w;
                for (int c = 0; c < 3; ++c) mix[c] += rgb[c] * w;
            }
        }
        std::sort (active.begin(), active.begin() + count);
        for (int k = 0; k < count; ++k)
            sc.fxLayer[(size_t) active[(size_t) k].second] = count > 1 ? (float) k / (float) (count - 1) : 0.5f;
        for (int c = 0; c < 3; ++c) sc.fxMix[c] = total > 0.0f ? mix[c] / total : sc.accent[c];
        sc.fxPresence = 1.0f - std::exp (-2.2f * total);
        linear (fxcolours::glow (ModuleId::delay), sc.ghostColour);
        linear (fxcolours::glow (ModuleId::reverb), sc.mistColour);
        linear (fxcolours::glow (ModuleId::sparkless), sc.shardColour);
    }

    // ---- Surface and laws
    sc.heat = sHeat;
    sc.bubbles = physics.heatMode == 0 ? sHeat : 0.0f;
    sc.spikes  = physics.heatMode == 1 ? sHeat : 0.0f;
    sc.facets  = physics.heatMode == 2 ? sHeat * 0.9f : 0.0f;
    sc.pores = sPores;
    sc.crystal = juce::jmax (sFreeze * 0.55f, physics.frozen ? 0.12f : 0.0f);
    sc.frost = juce::jlimit (0.0f, 1.0f, physics.dust * 0.7f + sPores * 0.3f + physics.sparkle * 0.25f + sFog * 0.2f + sFreeze * 0.5f);
    sc.tension = sTension;
    sc.wow = sWow;
    sc.fog = juce::jlimit (0.0f, 1.0f, sFog);
    sc.iridescence = juce::jlimit (0.0f, 1.0f, (0.12f + sHeat * 0.4f + sTension * 0.35f + sLevel * 0.25f) * (1.0f - 0.6f * sFreeze));
    sc.squash = sSquash;
    sc.sway = sWow * 0.4f * (std::sin (time * 0.7f) * 0.8f + 0.3f * std::sin (time * 5.3f));
    sc.freeze = sFreeze;
    sc.laminar = sLaminar;
    sc.reverse = sReverse;
    sc.mistFrozen = physics.frozen ? 1.0f : 0.0f;
    sc.heavy = heavy;
    sc.light = light;
    sc.ghostGlow = sGhosts;
    sc.smoothK = juce::jmax (0.08f, (0.22f + 0.14f * sLow + 0.16f * heavy - 0.08f * light - 0.1f * sTension + 0.05f * sFog - 0.12f * sFragment)
                                    * juce::jlimit (0.6f, 1.4f, massScale));

    for (auto& shape : sc.ballShape) shape = { 1.0f, 1.0f, 1.0f, 0.0f };
    for (auto& c : sc.ballColour) c = { 0.0f, 0.0f, 0.0f, 0.0f };
    for (auto& b : sc.balls) b = { 0.0f, 0.0f, 0.0f, 0.0f };

    // ---- The mass: the cluster of nuclei (similar sizes, carried by the flow). Wider splits it into a
    // left and a right group (mitosis) that swell with their own channel; with mono bass a heavy centre
    // and a tense bridge hold them together.
    const float pol = sPolarity;
    const float r0 = 0.42f * massScale * (1.0f + 0.2f * heavy - 0.12f * light) * (1.0f - 0.06f * sTension);
    float widerRgb[3];
    linear (fxcolours::glow (ModuleId::wider), widerRgb);
    float sideSum[2][4] {};
    for (int i = 0; i < ball::clusterSize; ++i)
    {
        const auto& nu = nuclei[(size_t) i];
        const int group = i % 2 == 0 ? 1 : 0;
        const float channel = pol > 0.02f ? (group == 0 ? sLevelL : sLevelR) : 0.5f;
        const float r = r0 * nu.size * (1.0f + (0.55f * channel - 0.27f) * pol);
        sc.balls[(size_t) i] = { nu.x, nu.y, nu.z, r };
        if (pol > 0.02f) sc.ballColour[(size_t) i] = { widerRgb[0], widerRgb[1], widerRgb[2], 0.35f * pol };
        sideSum[group][0] += nu.x; sideSum[group][1] += nu.y; sideSum[group][2] += nu.z; sideSum[group][3] += 1.0f;
    }
    for (int g = 0; g < 2; ++g)
    {
        const float c = juce::jmax (1.0f, sideSum[g][3]);
        sc.poles[(size_t) g] = { sideSum[g][0] / c, sideSum[g][1] / c, sideSum[g][2] / c, pol > 0.02f ? r0 * 1.25f : 0.0f };
    }
    const float monoCore = r0 * 1.1f * sMono * (0.75f + 0.5f * sLow) * pol;
    if (monoCore > 0.01f) sc.balls[ball::monoCore] = { coreX, coreY, 0.0f, monoCore };
    sc.bridge = pol > 0.12f ? sMono * (0.05f + 0.07f * sLow) * juce::jmin (1.0f, pol * 2.0f) * massScale : 0.0f;

    // ---- Rebotes droplets, squashed on impact and stretched by their speed, in rebotes' colour.
    {
        float rgb[3];
        linear (fxcolours::glow (ModuleId::rebotes), rgb);
        for (int i = 0; i < maxDroplets; ++i)
        {
            const auto& d = droplets[(size_t) i];
            const size_t b = (size_t) (ball::droplets + i);
            if (! d.alive) continue;
            sc.balls[b] = { d.x, d.y, d.z, d.r };
            const float speed = std::sqrt (d.vx * d.vx + d.vy * d.vy + d.vz * d.vz);
            const float stretch = juce::jmin (0.4f, speed * 0.06f);
            const float v[3] { d.vx, d.vy, d.vz };
            float sxyz[3];
            for (int a = 0; a < 3; ++a)
                sxyz[a] = 1.0f + stretch * (speed > 0.001f ? std::abs (v[a]) / speed : 0.0f);
            for (int a = 0; a < 3; ++a)
            {
                const float q = juce::jlimit (-0.4f, 0.6f, d.sq[a]);
                for (int o = 0; o < 3; ++o) sxyz[o] *= o == a ? 1.0f - q : 1.0f + 0.5f * q;
            }
            const float volume = std::cbrt (juce::jmax (0.01f, sxyz[0] * sxyz[1] * sxyz[2]));
            sc.ballShape[b] = { sxyz[0] / volume, sxyz[1] / volume, sxyz[2] / volume, 0.0f };
            sc.ballColour[b] = { rgb[0], rgb[1], rgb[2], 0.9f };
        }
    }

    // ---- Sparkless shards
    for (size_t i = 0; i < shards.size(); ++i)
    {
        const auto& sh = shards[i];
        if (! sh.alive) { sc.shards[i] = { 0.0f, 0.0f, 0.0f, 0.0f }; continue; }
        const float l = sh.life / sh.maxLife;
        sc.shards[i] = { sh.x, sh.y, sh.z, sh.size * juce::jmin (1.0f, 4.0f * l * (1.0f - l) * 1.6f) };
        const float fi = (float) i, spinA = time * (0.7f + 0.13f * fi) + fi * 1.7f, spinB = spinA * 0.6f + fi;
        sc.shardRot[i] = { std::cos (spinA), std::sin (spinA), std::cos (spinB), std::sin (spinB) };
    }

    // ---- Delay ghosts: copies of the mass where it was a moment ago, deeper in the chamber.
    {
        const int count = sGhosts > 0.01f ? juce::jlimit (1, numGhosts, 1 + juce::roundToInt (physics.echoes * 3.5f)) : 0;
        for (int g = 0; g < numGhosts; ++g)
        {
            if (g >= count) { sc.ghosts[(size_t) g] = { 0.0f, 0.0f, 0.0f, 0.0f }; continue; }
            const float k = (float) (g + 1);
            float z;
            const auto p = trailAt (0.18f * k, z);
            const float sideStep = physics.pingPong ? ((g % 2 == 0) ? -0.45f : 0.45f) * k : 0.22f * k;
            sc.ghosts[(size_t) g] = { p.x + sideStep, p.y + 0.1f * k, z + 0.45f * k, massRadius * 0.8f * (0.95f - 0.09f * k) };
        }
    }

    // ---- Sparks, coloured by what made them.
    {
        float grain[3], dust[3], echo[3], mixC[3];
        linear (fxcolours::glow (ModuleId::sparkless), grain);
        linear (fxcolours::glow (ModuleId::tape), dust);
        for (int c = 0; c < 3; ++c)
        {
            echo[c] = 0.5f * (sc.ghostColour[c] + sc.mistColour[c]);
            mixC[c] = sc.accent[c] + (sc.fxMix[c] - sc.accent[c]) * sc.fxPresence;
        }
        for (size_t i = 0; i < sparks.size(); ++i)
        {
            const auto& s = sparks[i];
            float power = 0.0f;
            if (s.alive)
            {
                const float l = s.life / s.maxLife;
                power = s.kind == 1 ? s.power * 4.0f * l * (1.0f - l) : s.power * juce::jmin (1.0f, l * 1.5f);
            }
            sc.sparks[i] = { s.x, s.y, s.z, power };
            const float* c = s.kind == 1 ? grain : (s.kind == 2 ? dust : (s.kind == 3 ? echo : mixC));
            sc.sparkColour[i] = { c[0], c[1], c[2], 0.0f };
        }
    }

    // ---- Pack the live entries at the start of each array: the shader loops stop at the counts.
    {
        int n = 1;   // the core stays in slot 0 (the colour veins flow around it)
        for (int i = 1; i < numBalls; ++i)
        {
            if (sc.balls[(size_t) i][3] <= 0.001f) continue;
            sc.balls[(size_t) n] = sc.balls[(size_t) i];
            sc.ballShape[(size_t) n] = sc.ballShape[(size_t) i];
            sc.ballColour[(size_t) n] = sc.ballColour[(size_t) i];
            ++n;
        }
        sc.ballCount = n;
    }
    auto pack = [] (auto& list, auto&... parallel)
    {
        int n = 0;
        for (size_t i = 0; i < list.size(); ++i)
        {
            if (list[i][3] <= 0.001f) continue;
            list[(size_t) n] = list[i];
            ((parallel[(size_t) n] = parallel[i]), ...);
            ++n;
        }
        return n;
    };
    sc.shardCount = pack (sc.shards, sc.shardRot);
    sc.ghostCount = pack (sc.ghosts);
    sc.sparkCount = pack (sc.sparks, sc.sparkColour);

    const juce::SpinLock::ScopedLockType lock (sceneLock);
    renderScene = sc;
}

//==============================================================================
// OpenGL thread
//==============================================================================
void MatterVisualizer::newOpenGLContextCreated()
{
    using namespace juce::gl;
    auto program = std::make_unique<juce::OpenGLShaderProgram> (glContext);
    if (program->addVertexShader (juce::OpenGLHelpers::translateVertexShaderToV3 (matter::vertexShader()))
        && program->addFragmentShader (juce::OpenGLHelpers::translateFragmentShaderToV3 (matter::fragmentShader()))
        && program->link())
    {
        shader = std::move (program);
        const float quad[] { -1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f, 1.0f, 1.0f };
        glGenBuffers (1, &vertexBuffer);
        glBindBuffer (GL_ARRAY_BUFFER, vertexBuffer);
        glBufferData (GL_ARRAY_BUFFER, sizeof (quad), quad, GL_STATIC_DRAW);
        glBindBuffer (GL_ARRAY_BUFFER, 0);
    }
    else
    {
        DBG ("Matter Chamber shader: " << program->getLastError());
        gpuFailed = true;
    }
}

void MatterVisualizer::renderOpenGL()
{
    using namespace juce::gl;
    const float scale = (float) glContext.getRenderingScale();
    const int w = juce::roundToInt (scale * (float) getWidth()), h = juce::roundToInt (scale * (float) getHeight());
    glViewport (0, 0, w, h);
    juce::OpenGLHelpers::clear (juce::Colour (0xff050508));
    if (shader == nullptr || w <= 0 || h <= 0) return;

    matter::Scene sc;
    {
        const juce::SpinLock::ScopedLockType lock (sceneLock);
        sc = renderScene;
    }

    // Adaptive quality: frames arrive at the display rate while the GPU keeps up. When they come
    // late, the raymarch takes fewer and longer steps; when there is room again, it climbs back.
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (lastFrameMs > 0.0)
        {
            const double interval = juce::jlimit (1.0, 200.0, now - lastFrameMs);
            frameMs += (interval - frameMs) * 0.08;
            if (frameMs > 24.0)      gpuQuality = juce::jmax (0.25f, gpuQuality - 0.02f);
            else if (frameMs < 18.0) gpuQuality = juce::jmin (1.0f, gpuQuality + 0.005f);
        }
        lastFrameMs = now;
        sc.quality = gpuQuality;
    }

    shader->use();
    const auto id = shader->getProgramID();
    auto loc = [id] (const char* name) { return glGetUniformLocation (id, name); };
    glUniform2f (loc ("uRes"), (GLfloat) w, (GLfloat) h);
    glUniform1f (loc ("uTime"), sc.time);
    glUniform3f (loc ("uAccent"), sc.accent[0], sc.accent[1], sc.accent[2]);
    glUniform4f (loc ("uBands"), sc.low, sc.mid, sc.high, sc.level);
    glUniform4f (loc ("uSurf"), sc.bubbles, sc.spikes, sc.facets, sc.pores);
    glUniform4f (loc ("uSurf2"), sc.crystal, sc.frost, sc.tension, sc.wow);
    glUniform4f (loc ("uAir"), sc.fog, sc.iridescence, sc.squash, sc.sway);
    glUniform4f (loc ("uFlow"), sc.freeze, sc.laminar, sc.reverse, sc.mistFrozen);
    glUniform4f (loc ("uGrav"), sc.heavy, sc.light, sc.bridge, sc.ghostGlow);
    glUniform1f (loc ("uHeat"), sc.heat);
    glUniform1f (loc ("uK"), sc.smoothK);
    glUniform1f (loc ("uQuality"), sc.quality);
    glUniform4f (loc ("uMatter"), sc.brightness, sc.warp, 0.0f, 0.0f);
    glUniform4f (loc ("uCounts"), (GLfloat) sc.ballCount, (GLfloat) sc.shardCount, (GLfloat) sc.ghostCount, (GLfloat) sc.sparkCount);
    glUniform4fv (loc ("uPoles"), 2, sc.poles[0].data());
    glUniform4fv (loc ("uBalls"), matter::numBalls, sc.balls[0].data());
    glUniform4fv (loc ("uBallShape"), matter::numBalls, sc.ballShape[0].data());
    glUniform4fv (loc ("uBallCol"), matter::numBalls, sc.ballColour[0].data());
    glUniform4fv (loc ("uShards"), matter::numShards, sc.shards[0].data());
    glUniform4fv (loc ("uShardRot"), matter::numShards, sc.shardRot[0].data());
    glUniform4fv (loc ("uGhosts"), matter::numGhosts, sc.ghosts[0].data());
    glUniform4fv (loc ("uSparks"), matter::numSparks, sc.sparks[0].data());
    glUniform4fv (loc ("uSparkCol"), matter::numSparks, sc.sparkColour[0].data());
    glUniform4fv (loc ("uFx"), matter::numFx, sc.fx[0].data());
    glUniform1fv (loc ("uFxLayer"), matter::numFx, sc.fxLayer.data());
    glUniform4f (loc ("uFxMix"), sc.fxMix[0], sc.fxMix[1], sc.fxMix[2], sc.fxPresence);
    glUniform3f (loc ("uGhostCol"), sc.ghostColour[0], sc.ghostColour[1], sc.ghostColour[2]);
    glUniform3f (loc ("uMistCol"), sc.mistColour[0], sc.mistColour[1], sc.mistColour[2]);
    glUniform3f (loc ("uShardCol"), sc.shardColour[0], sc.shardColour[1], sc.shardColour[2]);

    const auto position = glGetAttribLocation (id, "position");
    glBindBuffer (GL_ARRAY_BUFFER, vertexBuffer);
    if (position >= 0)
    {
        glEnableVertexAttribArray ((GLuint) position);
        glVertexAttribPointer ((GLuint) position, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        glDrawArrays (GL_TRIANGLE_STRIP, 0, 4);
        glDisableVertexAttribArray ((GLuint) position);
    }
    glBindBuffer (GL_ARRAY_BUFFER, 0);

    if (! gpuRunning.exchange (true))
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MatterVisualizer> (this)]
        {
            if (safe != nullptr) safe->repaint();
        });
}

void MatterVisualizer::openGLContextClosing()
{
    using namespace juce::gl;
    shader.reset();
    if (vertexBuffer != 0) glDeleteBuffers (1, &vertexBuffer);
    vertexBuffer = 0;
    gpuRunning = false;
}

//==============================================================================
void MatterVisualizer::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    if (! gpuRunning.load())
    {
        // CPU raymarch of the same scene: full resolution for snapshots, reduced on screen.
        const bool offscreen = ! isShowing();
        const float res = offscreen ? (float) g.getInternalContext().getPhysicalPixelScaleFactor() : 0.34f;
        const int w = juce::jmax (8, juce::roundToInt ((float) getWidth() * res));
        const int h = juce::jmax (8, juce::roundToInt ((float) getHeight() * res));
        if (cpuImage.getWidth() != w || cpuImage.getHeight() != h)
            cpuImage = juce::Image (juce::Image::RGB, w, h, false);
        auto cpuScene = scene;
        cpuScene.quality = offscreen ? 1.0f : 0.5f;
        matter::renderCpu (cpuScene, cpuImage);

        juce::Graphics::ScopedSaveState save (g);
        juce::Path clip;
        clip.addRoundedRectangle (bounds, corner);
        g.reduceClipRegion (clip);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (cpuImage, bounds);
    }

    paintOverlay (g);
}

void MatterVisualizer::paintOverlay (juce::Graphics& g)
{
    // The chamber is the instrument's main display, seen through a thick protective glass. The editor draws the
    // window around it (sloped wall + black gasket); this overlay rounds the GL surface into the gasket and
    // draws what sits on the glass: the shadow of the upper wall, the printed caption and the reflections.
    const auto bounds = getLocalBounds().toFloat();
    const auto accent = colours::accent;

    // Round the corners of the GPU surface into the gasket.
    {
        juce::Path outside;
        outside.addRectangle (bounds);
        outside.addRoundedRectangle (bounds, corner);
        outside.setUsingNonZeroWinding (false);
        g.setColour (juce::Colours::black);
        g.fillPath (outside);
    }

    juce::Graphics::ScopedSaveState save (g);
    juce::Path chamber;
    chamber.addRoundedRectangle (bounds, corner);
    g.reduceClipRegion (chamber);

    // The upper wall of the window shades the top of the glass; the glass edge is dark all round.
    {
        juce::Path frame;
        frame.addRectangle (bounds.expanded (40.0f));
        frame.addRoundedRectangle (bounds, corner);
        frame.setUsingNonZeroWinding (false);
        juce::DropShadow (juce::Colours::black.withAlpha (0.75f), 16, { 2, 6 }).drawForPath (g, frame);
    }

    // Caption: the chamber and, in detail view, the law of the focused group (printed on the inside of the glass).
    {
        auto text = bounds.reduced (18.0f, 14.0f);
        auto line = text.removeFromTop (16.0f);
        auto* lnf = dynamic_cast<CustomLookAndFeel*> (&getLookAndFeel());
        const auto font = lnf != nullptr ? lnf->font (11.0f, CustomLookAndFeel::Weight::Medium) : juce::Font (juce::FontOptions (11.0f));
        g.setFont (font);
        g.setColour (juce::Colours::white.withAlpha (0.45f));
        CustomLookAndFeel::drawSpacedText (g, "CÁMARA DE MATERIA"_u, line, font, 1.6f, juce::Justification::centredLeft);
        if (focusGroup >= 0)
        {
            g.setColour ((focusColour.isTransparent() ? accent.brighter (0.6f) : focusColour).withAlpha (0.9f));
            g.drawText (focusName + "  ·  "_u + lawOf (focusGroup), line, juce::Justification::centredRight);
        }
        // Graticule ticks in the corners, as on a scope's glass.
        g.setColour (juce::Colours::white.withAlpha (0.16f));
        const auto in = bounds.reduced (14.0f);
        for (auto c : { in.getTopLeft(), in.getTopRight(), in.getBottomLeft(), in.getBottomRight() })
        {
            const float sx = c.x < bounds.getCentreX() ? 1.0f : -1.0f, sy = c.y < bounds.getCentreY() ? 1.0f : -1.0f;
            g.fillRect (juce::Rectangle<float> (12.0f, 1.0f).withPosition (sx > 0 ? c.x : c.x - 12.0f, sy > 0 ? c.y : c.y - 1.0f));
            g.fillRect (juce::Rectangle<float> (1.0f, 12.0f).withPosition (sx > 0 ? c.x : c.x - 1.0f, sy > 0 ? c.y : c.y - 12.0f));
        }
    }

    // Reflections on the cover glass: one broad diagonal band and a thin streak, both faint.
    {
        const float h = bounds.getHeight(), x0 = bounds.getX() + bounds.getWidth() * 0.16f;
        juce::Path band;
        band.addQuadrilateral (x0, bounds.getY(), x0 + h * 0.42f, bounds.getY(), x0 - h * 0.18f, bounds.getBottom(), x0 - h * 0.60f, bounds.getBottom());
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.075f), x0, bounds.getY(),
                                                 juce::Colours::white.withAlpha (0.01f), x0 - h * 0.4f, bounds.getBottom(), false));
        g.fillPath (band);
        juce::Path streak;
        const float x1 = x0 + h * 0.58f;
        streak.addQuadrilateral (x1, bounds.getY(), x1 + 9.0f, bounds.getY(), x1 - h * 0.6f + 9.0f, bounds.getBottom(), x1 - h * 0.6f, bounds.getBottom());
        g.setColour (juce::Colours::white.withAlpha (0.035f));
        g.fillPath (streak);
        // The top edge of the glass catches the light.
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.14f), bounds.getX(), bounds.getY(),
                                                 juce::Colours::white.withAlpha (0.0f), bounds.getX(), bounds.getY() + 10.0f, false));
        g.fillRect (bounds.withHeight (10.0f));
    }

    g.setColour (juce::Colours::black.withAlpha (0.9f));
    g.drawRoundedRectangle (bounds.reduced (0.5f), corner, 1.0f);
}

} // namespace md::ui
