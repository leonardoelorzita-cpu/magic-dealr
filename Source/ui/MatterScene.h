#pragma once

#include <juce_graphics/juce_graphics.h>
#include <array>

/** The 3D scene of the Matter Chamber, shared by the GPU shader and the CPU fallback renderer.

    The matter is a signed distance field of up to 16 metaballs joined with a smooth minimum (surface
    tension, liquid bridges, droplets that split off and merge again), raymarched and shaded as liquid
    obsidian / dichroic glass. On top of that every effect reshapes the surface (bubbles, ferrofluid
    spikes, facets, pores, laminar flow...), adds bodies (satellite droplets, crystal shards, delay ghosts,
    reverb mist) and pours its own colour into the glass. The physics that moves everything runs on the
    message thread (MatterVisualizer); the scene is just numbers handed to a renderer. */
namespace md::ui::matter
{

constexpr int numBalls = 16;    // see ball:: below; packed before rendering
constexpr int numSparks = 24;
constexpr int numShards = 8;
constexpr int numGhosts = 4;
constexpr int numFx = 10;

namespace ball
{
    // 0-6: the cluster of nuclei (0 = the one nearest the centre), 7-12: bounces droplets, 13: mono-bass core.
    constexpr int core = 0, clusterSize = 7, droplets = 7, numDroplets = 6, monoCore = 13;
}

using Vec4 = std::array<float, 4>;

struct Scene
{
    Scene() { for (auto& shape : ballShape) shape = { 1.0f, 1.0f, 1.0f, 0.0f }; }

    float time = 0.0f;
    float accent[3] { 0.5f, 0.4f, 1.0f };    // linear RGB (base tint when nothing is on)
    float low = 0.0f, mid = 0.0f, high = 0.0f, level = 0.0f;

    // Surface (uSurf): saturation bubbles (tube/tape), ferrofluid spikes (diode/fold), facets (bit), tape pores
    float bubbles = 0.0f, spikes = 0.0f, facets = 0.0f, pores = 0.0f;
    // uSurf2: crystal metric (freeze), frosted normals, enhancer surface tension, tape wow (jelly wobble)
    float crystal = 0.0f, frost = 0.0f, tension = 0.0f, wow = 0.0f;
    // uAir: reverb mist, thin-film iridescence, breaker squash, camera sway
    float fog = 0.0f, iridescence = 0.1f, squash = 0.0f, sway = 0.0f;
    // uFlow: breaker freeze (solid), half-time laminar stretch, reverse twist, reverb freeze (mist crystallised)
    float freeze = 0.0f, laminar = 0.0f, reverse = 0.0f, mistFrozen = 0.0f;
    // uGrav: pitch down (heavy, falls), pitch up (light, nervous), wider liquid bridge radius, delay ghosts
    float heavy = 0.0f, light = 0.0f, bridge = 0.0f, ghostGlow = 0.0f;
    float heat = 0.0f;          // saturation incandescence
    float smoothK = 0.4f;       // smooth-min radius: viscosity
    float quality = 1.0f;       // 1 = full raymarch; lowered automatically when the GPU falls behind
    float brightness = 0.4f;    // spectral brightness: 0 = sub-heavy (obsidian) ... 1 = bright (ghost white)
    float warp = 0.6f;          // strength of the curl-like flow that keeps the cluster amorphous

    // Live entries are packed at the start of each array (the counts below); the core stays in slot 0.
    int ballCount = numBalls, shardCount = numShards, ghostCount = numGhosts, sparkCount = numSparks;
    std::array<Vec4, 2> poles {};             // wider: left and right bodies (bridge ends, spike centres)
    std::array<Vec4, numBalls> balls {};      // x, y, z, radius
    std::array<Vec4, numBalls> ballShape {};  // scale x, y, z (squash and stretch), unused
    std::array<Vec4, numBalls> ballColour {}; // linear rgb, strength (0 = takes the chain's colours)
    std::array<Vec4, numShards> shards {};    // x, y, z, size (sparkless crystals)
    std::array<Vec4, numShards> shardRot {};  // cos a, sin a, cos b, sin b of each shard's spin
    std::array<Vec4, numGhosts> ghosts {};    // x, y, z, radius (delay copies)
    std::array<Vec4, numSparks> sparks {};    // x, y, z, intensity
    std::array<Vec4, numSparks> sparkColour {};
    std::array<Vec4, numFx> fx {};            // each effect's colour (linear rgb) and how strongly it is in the matter
    std::array<float, numFx> fxLayer {};      // its place in the chain, 0 (first, the core) ... 1 (last, the skin)
    float fxMix[3] { 0.0f, 0.0f, 0.0f };      // average colour of the running effects (halo, mist)
    float fxPresence = 0.0f;                  // 0 = no effect colours, 1 = fully coloured
    float ghostColour[3] { 0.3f, 0.6f, 1.0f };
    float mistColour[3] { 0.3f, 0.3f, 1.0f };
    float shardColour[3] { 0.4f, 1.0f, 1.0f };
};

/** GLSL fragment shader (GLSL 1.10 / GLSL ES 1.00 compatible). Uniform names match Scene. */
const char* fragmentShader();
const char* vertexShader();

/** Renders the same scene on the CPU into `image` (any size). Used by the snapshot tool and when
    OpenGL is not available. */
/** For tests and tools: linear luminance summed over the pixels where a ray hits the matter. */
struct MatterStats { double luma = 0.0; long hits = 0; double mean() const { return hits > 0 ? luma / (double) hits : 0.0; } };

void renderCpu (const Scene& scene, juce::Image& image, MatterStats* stats = nullptr);

} // namespace md::ui::matter
