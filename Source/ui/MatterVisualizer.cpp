#include "MatterVisualizer.h"
#include "CustomLookAndFeel.h"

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

    float toLinear (float c) { return std::pow (c, 2.2f); }

    constexpr float corner = 18.0f;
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

void MatterVisualizer::setFocus (int groupIndex, const juce::String& moduleName)
{
    focusGroup = groupIndex;
    focusName = moduleName;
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
    // Breaker bends time itself: half speed, frozen or running backwards. Reverb freeze almost stops it.
    flowRate = follow (flowRate, physics.frozen ? 0.15f : physics.flow, dt, 0.08f, 0.08f);
    time += dt * flowRate;

    Inputs in;
    if (getInputs) in = getInputs();

    // Each band has its own temperament: lows are slow and heavy, highs are nervous.
    sLow   = follow (sLow,   in.low,   dt, 0.10f, 0.55f);
    sMid   = follow (sMid,   in.mid,   dt, 0.05f, 0.28f);
    sHigh  = follow (sHigh,  in.high,  dt, 0.015f, 0.12f);
    sLevel = follow (sLevel, in.level, dt, 0.05f, 0.40f);
    sPan = follow (sPan, physics.pan, dt, 0.06f, 0.06f);
    sSquash = follow (sSquash, physics.squash, dt, 0.03f, 0.08f);
    sPolarity = follow (sPolarity, physics.polarity, dt, 0.25f, 0.25f);
    sDensity = follow (sDensity, physics.density, dt, 0.3f, 0.3f);

    // The core: a heavy spring. More lows = more mass = more inertia.
    {
        const float tx = sPan * 0.9f;
        const float ty = sDensity * 0.35f - sSquash * 0.15f + 0.05f * std::sin (time * 0.8f);
        const float k = 16.0f / (1.0f + 2.5f * sLow);
        const float damp = 2.0f * std::sqrt (k) * 0.55f;
        coreVX += ((tx - coreX) * k - coreVX * damp) * dt;
        coreVY += ((ty - coreY) * k - coreVY * damp) * dt;
        coreX += coreVX * dt;
        coreY += coreVY * dt;
    }

    // Rebotes: every hit throws a droplet off the core; it bounces off the chamber walls, then is pulled home.
    if (lastHits < 0 || physics.satellites <= 0.0f) lastHits = physics.hits;
    for (int k = 0; k < 2 && lastHits != physics.hits; ++k) { ++lastHits; spawnDroplet(); }
    lastHits = physics.hits;

    const float aspect = getHeight() > 0 ? (float) getWidth() / (float) getHeight() : 1.9f;
    const float wallX = 1.3f * aspect - 0.25f, wallY = 1.05f, wallZ = 0.9f;
    for (auto& d : droplets)
    {
        if (! d.alive) continue;
        d.life += dt;
        if (d.life < 1.7f)
        {
            d.vy -= 4.2f * dt;
        }
        else
        {
            // Surface tension wins: the droplet is drawn back and merges into the mass.
            d.vx += ((coreX - d.x) * 9.0f - d.vx * 3.5f) * dt;
            d.vy += ((coreY - d.y) * 9.0f - d.vy * 3.5f) * dt;
            d.vz += ((0.0f - d.z) * 9.0f - d.vz * 3.5f) * dt;
            if (d.life > 3.2f) d.r *= std::exp (-dt * 3.0f);
        }
        d.x += d.vx * dt; d.y += d.vy * dt; d.z += d.vz * dt;
        auto bounce = [] (float& p, float& v, float limit)
        {
            if (p > limit && v > 0.0f) { p = limit; v = -v * 0.72f; }
            if (p < -limit && v < 0.0f) { p = -limit; v = -v * 0.72f; }
        };
        bounce (d.x, d.vx, wallX - d.r);
        bounce (d.y, d.vy, wallY - d.r);
        bounce (d.z, d.vz, wallZ - d.r);
        if (d.r < 0.02f || d.life > 5.0f) d.alive = false;
    }

    // Sparks: highs shed micro-droplets, Sparkless makes grains of light, Tape leaves dust,
    // Delay / Reverb release reflections into the mist.
    sparkAccumulator += dt * (sHigh * 22.0f + sLevel * 1.5f + physics.sparkle * 18.0f + (physics.ghosts + physics.fog * 0.5f) * 6.0f);
    dustAccumulator += dt * physics.dust * 6.0f;
    while (sparkAccumulator >= 1.0f)
    {
        sparkAccumulator -= 1.0f;
        const float total = sHigh * 22.0f + sLevel * 1.5f + physics.sparkle * 18.0f + (physics.ghosts + physics.fog * 0.5f) * 6.0f;
        const float r = random.nextFloat() * juce::jmax (0.001f, total);
        spawnSpark (r < sHigh * 22.0f + sLevel * 1.5f ? 0 : (r < sHigh * 22.0f + sLevel * 1.5f + physics.sparkle * 18.0f ? 1 : 3));
    }
    while (dustAccumulator >= 1.0f) { dustAccumulator -= 1.0f; spawnSpark (2); }

    for (auto& s : sparks)
    {
        if (! s.alive) continue;
        s.life -= dt;
        if (s.life <= 0.0f) { s.alive = false; continue; }
        if (s.kind == 1)   // grains orbit the mass
        {
            const float dx = s.x - coreX, dz = s.z;
            s.vx += (-dz * 1.2f - dx * 0.3f) * dt;
            s.vz += (dx * 1.2f - dz * 0.3f) * dt;
        }
        else if (s.kind == 0)
        {
            s.vy += 0.3f * dt;
        }
        s.x += s.vx * dt; s.y += s.vy * dt; s.z += s.vz * dt;
    }

    buildScene();
}

void MatterVisualizer::spawnDroplet()
{
    for (auto& d : droplets)
    {
        if (d.alive) continue;
        const float ang = random.nextFloat() * juce::MathConstants<float>::twoPi;
        const float coreR = 0.5f + 0.22f * sLow;
        d.alive = true;
        d.life = 0.0f;
        d.x = coreX + std::cos (ang) * coreR * 0.8f;
        d.y = coreY + 0.3f;
        d.z = std::sin (ang) * 0.2f;
        d.vx = std::cos (ang) * (1.4f + random.nextFloat() * 1.6f);
        d.vy = 2.2f + random.nextFloat() * 1.4f;
        d.vz = (random.nextFloat() - 0.5f) * 1.2f;
        d.r = 0.11f + 0.13f * physics.satellites * (0.7f + 0.5f * random.nextFloat());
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
        const float coreR = 0.5f + 0.22f * sLow;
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
    auto& sc = scene;
    sc.time = time;
    const auto acc = colours::accent;
    sc.accent[0] = toLinear (acc.getFloatRed());
    sc.accent[1] = toLinear (acc.getFloatGreen());
    sc.accent[2] = toLinear (acc.getFloatBlue());
    sc.low = sLow; sc.mid = sMid; sc.high = sHigh; sc.level = sLevel;

    const float heat = physics.heat;
    sc.heat = heat;
    sc.fold = physics.heatMode == 1 ? heat : 0.0f;
    sc.crystal = juce::jmax (physics.heatMode == 2 ? heat * 0.6f : 0.0f, physics.frozen ? 0.45f : 0.0f);
    sc.frost = juce::jlimit (0.0f, 1.0f, physics.dust * 0.9f + physics.sparkle * 0.35f + physics.fog * 0.35f + (physics.frozen ? 0.4f : 0.0f));
    sc.fog = juce::jlimit (0.0f, 1.0f, juce::jmax (physics.fog, physics.ghosts * 0.7f));
    sc.iridescence = juce::jlimit (0.0f, 1.0f, 0.12f + heat * 0.55f + physics.layers * 0.35f + sLevel * 0.25f);
    sc.squash = sSquash;
    sc.sway = physics.currents * (std::sin (time * 0.7f) * 0.8f + 0.3f * std::sin (time * 5.3f));
    sc.smoothK = 0.26f + 0.16f * sLow + 0.1f * sPolarity;

    // Balls: core, three orbiting lobes (mids), two polarity lobes (wider), droplets (rebotes).
    const float coreR = (0.5f + 0.2f * sLow + 0.1f * sLevel) * (1.0f - 0.18f * sDensity) * (1.0f - 0.35f * sPolarity);
    sc.balls[0] = { coreX, coreY, 0.0f, coreR };
    for (int i = 0; i < 3; ++i)
    {
        const float fi = (float) i;
        const float th = time * (0.35f + 0.25f * sMid) * (1.0f + 0.3f * fi) + fi * 2.1f;
        const float o = coreR * (0.95f + 0.35f * sMid + 0.3f * std::sin (time * 0.45f + fi * 2.3f));   // lobes split off and merge back
        sc.balls[(size_t) (1 + i)] = { coreX + std::cos (th) * o, coreY + std::sin (th * 0.8f + fi) * o * 0.55f, std::sin (th) * o * 0.8f,
                                      coreR * (0.42f + 0.15f * sMid + 0.08f * std::sin (time * 1.3f + fi * 1.7f)) };
    }
    const bool poles = sPolarity > 0.02f;
    for (int side = 0; side < 2; ++side)
    {
        const float dir = side == 0 ? -1.0f : 1.0f;
        sc.balls[(size_t) (4 + side)] = { coreX + dir * (0.3f + 1.05f * sPolarity), coreY + 0.04f * std::sin (time + dir), 0.0f,
                                         poles ? 0.3f + 0.24f * sPolarity : 0.0f };
    }
    for (int i = 0; i < maxDroplets; ++i)
    {
        const auto& d = droplets[(size_t) i];
        sc.balls[(size_t) (6 + i)] = { d.x, d.y, d.z, d.alive ? d.r : 0.0f };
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
    }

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

    shader->use();
    const auto id = shader->getProgramID();
    glUniform2f (glGetUniformLocation (id, "uRes"), (GLfloat) w, (GLfloat) h);
    glUniform1f (glGetUniformLocation (id, "uTime"), sc.time);
    glUniform3f (glGetUniformLocation (id, "uAccent"), sc.accent[0], sc.accent[1], sc.accent[2]);
    glUniform4f (glGetUniformLocation (id, "uBands"), sc.low, sc.mid, sc.high, sc.level);
    glUniform4f (glGetUniformLocation (id, "uLook"), sc.heat, sc.fold, sc.crystal, sc.frost);
    glUniform4f (glGetUniformLocation (id, "uAir"), sc.fog, sc.iridescence, sc.squash, sc.sway);
    glUniform1f (glGetUniformLocation (id, "uK"), sc.smoothK);
    glUniform4fv (glGetUniformLocation (id, "uBalls"), matter::numBalls, sc.balls[0].data());
    glUniform4fv (glGetUniformLocation (id, "uSparks"), matter::numSparks, sc.sparks[0].data());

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
        matter::renderCpu (scene, cpuImage);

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
    const auto bounds = getLocalBounds().toFloat();
    const auto inner = bounds.reduced (1.0f);
    const auto accent = colours::accent;

    // Round the corners of the GPU surface into the raised panel.
    {
        juce::Path outside;
        outside.addRectangle (bounds);
        outside.addRoundedRectangle (inner, corner);
        outside.setUsingNonZeroWinding (false);
        g.setColour (colours::face);
        g.fillPath (outside);
    }

    // Inner shadow: the chamber is sunk into the panel.
    {
        juce::Graphics::ScopedSaveState save (g);
        juce::Path chamber;
        chamber.addRoundedRectangle (inner, corner);
        g.reduceClipRegion (chamber);
        juce::Path frame;
        frame.addRectangle (inner.expanded (40.0f));
        frame.addRoundedRectangle (inner, corner);
        frame.setUsingNonZeroWinding (false);
        juce::DropShadow (juce::Colours::black.withAlpha (0.8f), 20, { 0, 6 }).drawForPath (g, frame);

        // Caption: the chamber and, in detail view, the law of the focused group.
        auto text = inner.reduced (18.0f, 14.0f);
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

    // 1 px rim lit by the accent.
    g.setColour (accent.withAlpha (0.45f));
    g.drawRoundedRectangle (inner.reduced (0.5f), corner, 1.0f);
}

} // namespace md::ui
