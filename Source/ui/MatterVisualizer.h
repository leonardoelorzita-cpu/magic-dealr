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
    Every running effect bends physical laws (see Physics) and pours its own colour into the matter.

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
    struct Inputs
    {
        float low = 0.0f, mid = 0.0f, high = 0.0f, level = 0.0f, levelL = 0.0f, levelR = 0.0f;   // the output
        float inLow = -1.0f, inMid = 0.0f, inHigh = 0.0f, inLevel = 0.0f;   // the input (-1: not given, use the output)
    };

    /** Laws of the chamber. All 0 = neutral. Filled from the running modules by the editor. */
    struct Physics
    {
        // Movement
        float density = 0.0f;     // pitch: -1 heavy, large, slow, falls to the floor ... +1 light, floating, nervous
        float flow = 1.0f;        // breaker time lane: 1 normal, 0.5 half-time, 0 stopped, -1 reversed
        float freeze = 0.0f;      // breaker gate / tape stop: the matter freezes solid at once
        float laminar = 0.0f;     // breaker half-time: stretched into sliding sheets
        float reverse = 0.0f;     // breaker reverse: the flow twists back and the mass is thrown upwards
        float squash = 0.0f;      // breaker volume lane: how much the mass is pressed down
        float pan = 0.0f;         // breaker pan lane: pushes the mass sideways
        float satellites = 0.0f;  // rebotes: size of the droplets that break off
        float bounce = 0.5f;      // rebotes bounce: how elastic the walls are
        float fall = 0.5f;        // rebotes fall: low = droplets come home, high = they dissolve
        int hits = 0;             // rebotes: running count of hits (each new one throws a droplet)
        // Color
        float heat = 0.0f;        // saturation drive
        int heatMode = 0;         // 0 tube/tape (boiling blisters), 1 diode/fold (ferrofluid spikes), 2 bit (facets)
        float wow = 0.0f;         // tape wow: slow, heavy wobble
        float flutter = 0.0f;     // tape flutter: fast tremor
        float pores = 0.0f;       // tape: eroded, porous, granular skin
        float dust = 0.0f;        // tape noise: suspended specks
        float tension = 0.0f;     // enhancer: crisp surface tension, dense bright core
        // Space
        float sparkle = 0.0f;     // sparkless: shards of crystal levitating in the stereo field
        float ghosts = 0.0f;      // delay: ghost copies chasing the mass
        float echoes = 0.4f;      // delay feedback: how many ghosts
        bool pingPong = false;    // delay ping-pong: ghosts alternate sides
        float fog = 0.0f;         // reverb: edges dissolve into dense mist
        bool frozen = false;      // reverb freeze: the mist crystallises in the air
        // Output
        float polarity = 0.0f;    // wider: the mass divides into two bodies, left and right
        float monoBass = 0.0f;    // wider mono bass: a heavy centre and a tense bridge hold the bodies
        float fragment = 0.0f;    // bounces, chaos, sparkless: the cluster loosens and breaks into separate blobs
        float brightShift = 0.0f; // pitch, sparkless, enhancer, master high cut: lighter (+) or darker (-) material

        /** How much of each effect's colour goes into the matter (amount x mix, 0 when off) and its
            position in the chain (0 = first). */
        std::array<float, 10> colourAmount {};
        std::array<int, 10> slot {};
    };

    MatterVisualizer();
    ~MatterVisualizer() override;

    std::function<Inputs()> getInputs;
    void setPhysics (const Physics& p) { physics = p; }

    /** Detail view: names the law of the focused group in the chamber (-1 = global view). */
    void setFocus (int groupIndex, const juce::String& moduleName, juce::Colour moduleColour);

    /** Advances the simulation by `seconds` without a display (snapshot tool / tests). */
    void advance (double seconds, int steps = 30);

    /** The scene as last built (snapshot tool: hands it to an external GPU check). */
    const matter::Scene& getScene() const noexcept { return scene; }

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
    void spawnShard();
    void recordTrail (float dt);
    juce::Point<float> trailAt (float secondsAgo, float& z) const;
    void paintOverlay (juce::Graphics&);

    struct Ball
    {
        float x = 0.0f, y = 0.0f, z = 0.0f, vx = 0.0f, vy = 0.0f, vz = 0.0f, r = 0.0f, life = 0.0f;
        float sq[3] {}, sqv[3] {};     // squash per axis (impact) and its spring velocity: a jelly wobble
        bool alive = false, dissolves = false;
    };
    struct Shard { float x = 0.0f, y = 0.0f, z = 0.0f, tx = 0.0f, ty = 0.0f, size = 0.0f, life = 0.0f, maxLife = 1.0f; bool alive = false; };
    struct TrailPoint { float x = 0.0f, y = 0.0f, z = 0.0f, t = -100.0f; };
    struct Spark { float x = 0.0f, y = 0.0f, z = 0.0f, vx = 0.0f, vy = 0.0f, vz = 0.0f, life = 0.0f, maxLife = 1.0f, power = 1.0f; int kind = 0; bool alive = false; };

    static constexpr int maxDroplets = matter::ball::numDroplets;

    std::unique_ptr<juce::VBlankAttachment> vblank;
    double lastTime = -1.0;
    float time = 0.0f, flowRate = 1.0f;
    float sLow = 0.0f, sMid = 0.0f, sHigh = 0.0f, sLevel = 0.0f;
    float sPan = 0.0f, sSquash = 0.0f, sPolarity = 0.0f, sDensity = 0.0f;
    float sLevelL = 0.0f, sLevelR = 0.0f, sFreeze = 0.0f, sLaminar = 0.0f, sReverse = 0.0f, sTension = 0.0f;
    float sWow = 0.0f, sFlutter = 0.0f, sPores = 0.0f, sHeat = 0.0f, sMono = 0.0f, sFog = 0.0f, sGhosts = 0.0f;
    float orbit = 0.0f, realTime = 0.0f, shardAccumulator = 0.0f;
    // The mass: a cluster of similar nuclei carried by a curl flow, its overall volume on a spring
    // (shrinks in silence, blows up on hits), its material from the spectrum (obsidian ... ghost white).
    struct Nucleus { float x = 0.0f, y = 0.0f, z = 0.0f, vx = 0.0f, vy = 0.0f, vz = 0.0f, size = 1.0f, phase = 0.0f; };
    std::array<Nucleus, matter::ball::clusterSize> nuclei;
    float sBright = 0.4f, massScale = 0.4f, massVel = 0.0f, levelFast = 0.0f, levelSlow = 0.0f;
    float sFragment = 0.0f, density = 0.0f, massRadius = 0.5f;
    std::array<float, 10> sColour {};
    float coreX = 0.0f, coreY = 0.0f, coreVX = 0.0f, coreVY = 0.0f;
    float sparkAccumulator = 0.0f, dustAccumulator = 0.0f;
    int lastHits = -1;
    bool wasReversed = false;
    std::array<Ball, maxDroplets> droplets;
    std::array<Spark, matter::numSparks> sparks;
    std::array<Shard, matter::numShards> shards;
    std::array<TrailPoint, 128> trail;
    int trailHead = 0;
    float trailAccumulator = 0.0f;
    matter::Scene scene;

    Physics physics;
    int focusGroup = -1;
    juce::String focusName;
    juce::Colour focusColour;
    juce::Random random { 7 };

    // GPU
    juce::OpenGLContext glContext;
    std::unique_ptr<juce::OpenGLShaderProgram> shader;
    juce::uint32 vertexBuffer = 0;
    juce::SpinLock sceneLock;
    matter::Scene renderScene;          // copy read by the GL thread
    std::atomic<bool> gpuRunning { false }, gpuFailed { false };
    double lastFrameMs = 0.0, frameMs = 16.7;   // GL thread only
    float gpuQuality = 1.0f;

    // CPU fallback
    juce::Image cpuImage;
    int cpuFrame = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MatterVisualizer)
};

} // namespace md::ui
