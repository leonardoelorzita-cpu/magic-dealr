#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_opengl/juce_opengl.h>
#include "MatterScene.h"
#include <array>
#include <functional>

namespace md::ui
{

/** "La Cámara de Materia": one unified visualizer. A dark containment chamber where a mass of liquid
    obsidian / iridescent glass / ferrofluid floats and changes state with the audio:
      - lows  = radius and inertia of the core (slow, heavy fusion),
      - mids  = organic waves across the surface,
      - highs = fine vibration of the edges and bright micro-droplets that break off.
    Every running effect bends one physical law (see Physics).

    Rendering: a GLSL fragment shader raymarches a 3D signed distance field of up to 10 metaballs
    joined with a smooth minimum (MatterScene). OpenGL is attached to this component only, so the
    neumorphic UI around it is untouched; the GPU does the work, never the audio thread.
    The physics (ball positions, droplets, sparks) runs on the message thread at the display rate.
    Without OpenGL (snapshot tool, or a machine where the shader cannot run) the same scene is
    raymarched on the CPU at a lower resolution. */
class MatterVisualizer : public juce::Component,
                         private juce::OpenGLRenderer
{
public:
    struct Inputs { float low = 0.0f, mid = 0.0f, high = 0.0f, level = 0.0f; };

    /** Laws of the chamber. All 0 = neutral. Filled from the running modules by the editor. */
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
        float layers = 0.0f;      // enhancer: thin-film iridescence
        // Space
        float sparkle = 0.0f;     // sparkless: luminous grains
        float ghosts = 0.0f;      // delay: halo and reflections drifting away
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

    /** True once the GPU shader is drawing the chamber. */
    bool isUsingGpu() const noexcept { return gpuRunning.load(); }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    // OpenGL thread
    void newOpenGLContextCreated() override;
    void renderOpenGL() override;
    void openGLContextClosing() override;

    void tick (double now);
    void step (float dt);
    void buildScene();
    void spawnDroplet();
    void spawnSpark (int kind);
    void paintOverlay (juce::Graphics&);

    struct Ball { float x = 0.0f, y = 0.0f, z = 0.0f, vx = 0.0f, vy = 0.0f, vz = 0.0f, r = 0.0f, life = 0.0f; bool alive = false; };
    struct Spark { float x = 0.0f, y = 0.0f, z = 0.0f, vx = 0.0f, vy = 0.0f, vz = 0.0f, life = 0.0f, maxLife = 1.0f, power = 1.0f; int kind = 0; bool alive = false; };

    static constexpr int maxDroplets = 4;

    std::unique_ptr<juce::VBlankAttachment> vblank;
    double lastTime = -1.0;
    float time = 0.0f, flowRate = 1.0f;
    float sLow = 0.0f, sMid = 0.0f, sHigh = 0.0f, sLevel = 0.0f;
    float sPan = 0.0f, sSquash = 0.0f, sPolarity = 0.0f, sDensity = 0.0f;
    float coreX = 0.0f, coreY = 0.0f, coreVX = 0.0f, coreVY = 0.0f;
    float sparkAccumulator = 0.0f, dustAccumulator = 0.0f;
    int lastHits = -1;
    std::array<Ball, maxDroplets> droplets;
    std::array<Spark, matter::numSparks> sparks;
    matter::Scene scene;

    Physics physics;
    int focusGroup = -1;
    juce::String focusName;
    juce::Random random { 7 };

    // GPU
    juce::OpenGLContext glContext;
    std::unique_ptr<juce::OpenGLShaderProgram> shader;
    juce::uint32 vertexBuffer = 0;
    juce::SpinLock sceneLock;
    matter::Scene renderScene;          // copy read by the GL thread
    std::atomic<bool> gpuRunning { false }, gpuFailed { false };

    // CPU fallback
    juce::Image cpuImage;
    int cpuFrame = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MatterVisualizer)
};

} // namespace md::ui
