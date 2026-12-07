#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <functional>

namespace md::ui
{

/** "La Cámara de Materia": one unified visualizer. A dark, sunken neumorphic chamber where a mass of
    sound-matter floats and changes state with the audio:
      - lows  = viscosity and weight (slow, dense deformation of the core, the mass sags),
      - mids  = surface tension (elastic ripples, folds and crests on the outline),
      - highs = volatility (fast edge vibration that sublimates into dust rising from the surface).

    The editor fills Physics from the running modules, so each group changes its physical law
    (see the comments on each field): the mass shows the real chain.

    Cheap by design: a 44-point smoothed closed Path, a few gradient layers and a fixed pool of 64
    particles, driven by a VBlankAttachment (~60 fps). Nothing is allocated per frame. */
class MatterVisualizer : public juce::Component
{
public:
    struct Inputs { float low = 0.0f, mid = 0.0f, high = 0.0f, level = 0.0f; };

    /** Laws of the chamber. All 0 = neutral. Filled from the modules' state by the editor in phases 2-5. */
    struct Physics
    {
        // Movement
        float density = 0.0f;     // pitch: -1 heavy/large ... +1 light/floating
        float flow = 1.0f;        // breaker: 1 normal, 0 frozen, -1 reversed
        float squash = 0.0f;      // breaker volume lane: how much the mass is pressed down
        float pan = 0.0f;         // breaker pan lane: pushes the mass sideways
        float satellites = 0.0f;  // rebotes: size of the droplets that break off
        int hits = 0;             // rebotes: running count of hits (each new one throws a droplet)
        // Color
        float heat = 0.0f;        // saturation: 0 smooth ... 1 boiling
        int heatMode = 0;         // 0 tube/tape, 1 fold (sharp crests), 2 bit (crystal blocks)
        float currents = 0.0f;    // tape wow/flutter: sways the mass
        float dust = 0.0f;        // tape noise: suspended specks
        float layers = 0.0f;      // enhancer: core / outline / halo separation
        // Space
        float sparkle = 0.0f;     // sparkless: luminous grains
        float ghosts = 0.0f;      // delay: ghost silhouettes drifting away
        float fog = 0.0f;         // reverb: edges dissolve into mist
        bool frozen = false;      // reverb freeze: the mist crystallises
        // Output
        float polarity = 0.0f;    // wider: stretches the mass towards two poles
    };

    MatterVisualizer();
    ~MatterVisualizer() override;

    std::function<Inputs()> getInputs;
    void setPhysics (const Physics& p) { physics = p; }

    /** Detail view: names the law of the focused group in the chamber (-1 = global view). */
    void setFocus (int groupIndex, const juce::String& moduleName);

    /** Advances the simulation by `seconds` without a display (snapshot tool / tests). */
    void advance (double seconds, int steps = 30);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void tick (double now);
    void step (float dt);
    void buildOutline();
    void spawnParticle (const juce::Point<float>& at, float upward);

    struct Particle { juce::Point<float> pos, vel; float life = 0.0f, maxLife = 1.0f, size = 1.0f; bool alive = false; };
    struct Droplet { juce::Point<float> pos, vel; float radius = 4.0f, life = 0.0f; bool alive = false; };
    void spawnDroplet();
    void paintLaws (juce::Graphics&, juce::Rectangle<float> bounds);

    static constexpr int numPoints = 44;
    static constexpr int maxParticles = 64;

    std::unique_ptr<juce::VBlankAttachment> vblank;
    double lastTime = -1.0;
    float time = 0.0f;
    float sLow = 0.0f, sMid = 0.0f, sHigh = 0.0f, sLevel = 0.0f;
    float spawnAccumulator = 0.0f;

    std::array<juce::Point<float>, numPoints> points;
    std::array<Particle, maxParticles> particles;
    static constexpr int maxDroplets = 14;
    std::array<Droplet, maxDroplets> droplets;
    int lastHits = -1;
    float flowTime = 0.0f, sway = 0.0f, sPan = 0.0f, sSquash = 0.0f;
    juce::Path outline;
    juce::Point<float> centre;
    float baseRadius = 40.0f;

    Physics physics;
    int focusGroup = -1;
    juce::String focusName;
    juce::Random random { 7 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MatterVisualizer)
};

} // namespace md::ui
