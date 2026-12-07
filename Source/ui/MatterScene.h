#pragma once

#include <juce_graphics/juce_graphics.h>
#include <array>

/** The 3D scene of the Matter Chamber, shared by the GPU shader and the CPU fallback renderer.

    The matter is a signed distance field of up to 10 metaballs joined with a smooth minimum (surface
    tension, liquid bridges, droplets that split off and merge again), raymarched and shaded as liquid
    obsidian / dichroic glass: deep glassy interior, strong Fresnel, sharp white speculars, thin-film
    iridescence, frosting, a volumetric halo and floating sparks. The physics that moves the balls runs
    on the message thread (MatterVisualizer); the scene is just numbers handed to a renderer. */
namespace md::ui::matter
{

constexpr int numBalls = 10;
constexpr int numSparks = 16;

struct Scene
{
    float time = 0.0f;
    float accent[3] { 0.5f, 0.4f, 1.0f };    // linear RGB
    float low = 0.0f, mid = 0.0f, high = 0.0f, level = 0.0f;
    float heat = 0.0f;          // saturation: incandescence and boiling
    float fold = 0.0f;          // sharp crests (saturation fold)
    float crystal = 0.0f;       // cubic, crystalline metric (saturation bit / reverb freeze)
    float frost = 0.0f;         // frosted / sandblasted glass (tape, sparkless, reverb)
    float fog = 0.0f;           // volumetric halo (reverb, delay)
    float iridescence = 0.1f;   // thin-film colours over the accent
    float squash = 0.0f;        // breaker volume: flattened mass
    float sway = 0.0f;          // tape wow: the chamber's gravity tilts
    float smoothK = 0.4f;       // smooth-min radius: viscosity
    std::array<std::array<float, 4>, numBalls> balls {};   // x, y, z, radius (radius 0 = absent)
    std::array<std::array<float, 4>, numSparks> sparks {}; // x, y, z, intensity
};

/** GLSL fragment shader (GLSL 1.10 / GLSL ES 1.00 compatible). Uniform names match Scene. */
const char* fragmentShader();
const char* vertexShader();

/** Renders the same scene on the CPU into `image` (any size). Used by the snapshot tool and when
    OpenGL is not available. */
void renderCpu (const Scene& scene, juce::Image& image);

} // namespace md::ui::matter
