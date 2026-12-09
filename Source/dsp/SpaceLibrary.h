#pragma once

#include <array>
#include <cstddef>

/** The Magic Dealr sound library: impulse responses for the convolution reverb and noise textures for
    Tape+Noise. Nothing here is recorded from someone else's product: every file is synthesised from a
    physical model by tools/SpaceGen.cpp at build time, from the recipes below, and shipped inside the
    plug-in bundle (Contents/Resources/MagicDealrLibrary). This header is the single source of truth:
    the generator renders exactly these entries and the plug-in lists exactly these names.

    Models:
    - room:   shoebox image-source method (specular early reflections per octave band, with scattering),
              then a per-band exponential late tail with Sabine / Eyring decay, air absorption and a
              frequency-dependent inter-channel coherence; two spaced receivers give natural stereo.
    - plate:  modal synthesis of a simply supported thin steel plate (Kirchhoff), tens of thousands of
              modes, driver and two pickups placed on the plate, frequency-dependent damping.
    - spring: parametric spring reverb (Välimäki, Parker & Abel): long cascades of dispersive allpass
              filters in a delay loop give the chirping echoes, several springs in parallel.
    - cloud:  dense, slowly evolving diffuse field (ambient / "hardware" style) built per band.
    - gated / reverse: room fields with a shaped envelope. */
namespace md::library
{

enum class Model { room, plate, spring, cloud, gated, reverse };

struct Space
{
    const char* file;        // file name inside the library folder
    const char* name;        // shown in the plug-in (Spanish UI)
    Model model;
    // room / gated / reverse / cloud: dimensions in metres (x, y, z), mean absorption at 125 Hz and 4 kHz
    // (its frequency shape), the mid-band RT60 in seconds (the absorption is scaled to give it, like the
    // audience and furnishing of a real space), and the source-receiver distance (metres).
    float a = 0, b = 0, c = 0, absLow = 0, absHigh = 0, rt = 0, distance = 0;
};

/** Every space comes with a close and a far microphone position (the "_c" / "_l" files). */
inline constexpr std::array<Space, 50> spaces { {
    // ---------------------------------------------------------------- rooms and studios
    { "room_booth",        "Cabina vocal",              Model::room,   2.2f, 1.8f, 2.4f, 0.35f, 0.70f, 0.25f, 1.0f },
    { "room_small_wood",   "Cuarto de madera",          Model::room,   4.0f, 3.2f, 2.7f, 0.18f, 0.25f, 0.45f, 1.5f },
    { "room_studio_a",     "Estudio A",                 Model::room,   9.0f, 7.0f, 4.0f, 0.22f, 0.35f, 0.60f, 3.0f },
    { "room_studio_b",     "Estudio B (vivo)",          Model::room,  11.0f, 8.0f, 5.0f, 0.10f, 0.18f, 0.90f, 3.5f },
    { "room_drum",         "Sala de batería",           Model::room,   6.5f, 5.0f, 3.4f, 0.12f, 0.20f, 0.70f, 2.0f },
    { "room_living",       "Sala de estar",             Model::room,   5.5f, 4.5f, 2.6f, 0.25f, 0.45f, 0.50f, 2.0f },
    { "room_bathroom",     "Baño de azulejo",           Model::room,   3.0f, 2.4f, 2.5f, 0.02f, 0.04f, 1.10f, 1.2f },
    { "room_garage",       "Cochera de concreto",       Model::room,   6.0f, 5.5f, 3.0f, 0.03f, 0.06f, 1.60f, 2.5f },
    { "room_classroom",    "Salón de clases",           Model::room,  10.0f, 7.5f, 3.2f, 0.10f, 0.22f, 0.90f, 3.5f },
    { "room_club",         "Club",                      Model::room,  16.0f, 12.0f, 5.0f, 0.20f, 0.35f, 1.20f, 5.0f },
    // ---------------------------------------------------------------- chambers
    { "chamber_echo",      "Cámara de eco",             Model::room,   7.0f, 4.5f, 3.5f, 0.03f, 0.05f, 2.20f, 3.0f },
    { "chamber_stone",     "Cámara de piedra",          Model::room,  12.0f, 6.0f, 6.0f, 0.02f, 0.05f, 3.00f, 4.0f },
    { "chamber_tunnel",    "Túnel",                     Model::room,  40.0f, 3.5f, 3.0f, 0.03f, 0.06f, 3.50f, 8.0f },
    { "chamber_stairwell", "Cubo de escaleras",         Model::room,   4.0f, 4.0f, 18.0f, 0.03f, 0.05f, 3.50f, 6.0f },
    { "chamber_tank",      "Tanque de agua",            Model::room,   8.0f, 8.0f, 8.0f, 0.01f, 0.02f, 6.00f, 3.0f },
    // ---------------------------------------------------------------- halls
    { "hall_small",        "Sala de recitales",         Model::room,  20.0f, 14.0f, 9.0f, 0.12f, 0.22f, 1.60f, 7.0f },
    { "hall_concert",      "Sala de conciertos",        Model::room,  40.0f, 24.0f, 16.0f, 0.10f, 0.20f, 2.10f, 12.0f },
    { "hall_large",        "Gran auditorio",            Model::room,  55.0f, 32.0f, 20.0f, 0.08f, 0.18f, 2.60f, 16.0f },
    { "hall_opera",        "Teatro de ópera",           Model::room,  35.0f, 28.0f, 18.0f, 0.16f, 0.28f, 1.50f, 12.0f },
    { "hall_gym",          "Gimnasio",                  Model::room,  32.0f, 20.0f, 9.0f, 0.06f, 0.10f, 2.80f, 10.0f },
    { "hall_warehouse",    "Bodega industrial",         Model::room,  50.0f, 30.0f, 12.0f, 0.04f, 0.10f, 3.50f, 14.0f },
    { "hall_arena",        "Arena",                     Model::room,  90.0f, 70.0f, 30.0f, 0.10f, 0.20f, 4.00f, 25.0f },
    // ---------------------------------------------------------------- churches and big spaces
    { "church_chapel",     "Capilla",                   Model::room,  16.0f, 9.0f, 10.0f, 0.05f, 0.10f, 2.50f, 6.0f },
    { "church_parish",     "Parroquia",                 Model::room,  30.0f, 16.0f, 15.0f, 0.04f, 0.09f, 3.80f, 10.0f },
    { "church_cathedral",  "Catedral",                  Model::room,  90.0f, 35.0f, 30.0f, 0.03f, 0.08f, 7.50f, 20.0f },
    { "church_dome",       "Cúpula de piedra",          Model::room,  28.0f, 28.0f, 32.0f, 0.02f, 0.06f, 6.00f, 10.0f },
    { "space_canyon",      "Cañón",                     Model::room, 300.0f, 60.0f, 80.0f, 0.15f, 0.35f, 3.50f, 40.0f },
    { "space_cistern",     "Cisterna",                  Model::room,  60.0f, 40.0f, 10.0f, 0.02f, 0.05f, 9.00f, 18.0f },
    // ---------------------------------------------------------------- plates (x, y = plate size, c = thickness in mm,
    //                                                                    absHigh = high-frequency damping, rt = decay at 500 Hz)
    { "plate_classic",     "Placa clásica",             Model::plate,  2.0f, 1.0f, 0.5f, 0.0f, 0.5f, 3.5f, 0.0f },
    { "plate_bright",      "Placa brillante",           Model::plate,  2.0f, 1.0f, 0.5f, 0.0f, 0.22f, 2.2f, 0.0f },
    { "plate_dark",        "Placa oscura",              Model::plate,  2.0f, 1.0f, 0.5f, 0.0f, 1.3f, 4.5f, 0.0f },
    { "plate_small",       "Placa pequeña",             Model::plate,  1.2f, 0.7f, 0.4f, 0.0f, 0.5f, 1.6f, 0.0f },
    { "plate_large",       "Placa grande",              Model::plate,  2.8f, 1.4f, 0.6f, 0.0f, 0.6f, 5.5f, 0.0f },
    { "plate_gold",        "Placa de oro",              Model::plate,  1.0f, 0.6f, 0.25f, 0.0f, 0.35f, 2.8f, 0.0f },
    // ---------------------------------------------------------------- springs (a = springs, b = transit ms, rt = decay)
    { "spring_amp",        "Resorte de amplificador",   Model::spring, 2.0f, 34.0f, 0.0f, 0.0f, 0.0f, 2.2f, 0.0f },
    { "spring_long",       "Resorte largo",             Model::spring, 3.0f, 52.0f, 0.0f, 0.0f, 0.0f, 3.2f, 0.0f },
    { "spring_short",      "Resorte corto",             Model::spring, 2.0f, 22.0f, 0.0f, 0.0f, 0.0f, 1.4f, 0.0f },
    { "spring_tank",       "Tanque de resortes",        Model::spring, 3.0f, 41.0f, 0.0f, 0.0f, 0.0f, 4.0f, 0.0f },
    { "spring_surf",       "Resorte surf",              Model::spring, 2.0f, 29.0f, 0.0f, 0.0f, 0.0f, 2.8f, 0.0f },
    // ---------------------------------------------------------------- clouds and effects
    { "cloud_air",         "Nube de aire",              Model::cloud,  0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 6.0f, 0.0f },
    { "cloud_infinite",    "Nube infinita",             Model::cloud,  0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 14.0f, 0.0f },
    { "cloud_dark",        "Nube oscura",               Model::cloud,  0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 9.0f, 0.0f },
    { "cloud_shimmer",     "Nube brillante",            Model::cloud,  0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 8.0f, 0.0f },
    { "cloud_vintage",     "Digital vintage",           Model::cloud,  0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 3.0f, 0.0f },
    { "fx_gated",          "Reverb con compuerta",      Model::gated, 20.0f, 14.0f, 8.0f, 0.04f, 0.08f, 0.35f, 6.0f },
    { "fx_gated_short",    "Compuerta corta",           Model::gated, 12.0f, 9.0f, 5.0f, 0.04f, 0.08f, 0.18f, 4.0f },
    { "fx_reverse",        "Reversa",                   Model::reverse, 25.0f, 16.0f, 10.0f, 0.05f, 0.10f, 1.2f, 8.0f },
    { "fx_reverse_long",   "Reversa larga",             Model::reverse, 40.0f, 25.0f, 15.0f, 0.04f, 0.09f, 2.4f, 12.0f },
    { "fx_slap",           "Rebote de muro",            Model::room,  30.0f, 4.0f, 3.0f, 0.30f, 0.50f, 0.80f, 2.0f },
    { "fx_bloom",          "Florecer",                  Model::cloud,  0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 5.0f, 0.0f },
} };

inline constexpr int numMicPositions = 2;
inline constexpr const char* micSuffix[numMicPositions] { "_c", "_l" };
inline constexpr const char* micName[numMicPositions] { "cerca", "lejos" };
inline constexpr int numImpulseResponses = (int) spaces.size() * numMicPositions;

/** Noise textures for Tape+Noise. Index = tap_noisetype - 4 (0..3 are the live generators). */
struct Texture { const char* file; const char* name; };
inline constexpr std::array<Texture, 8> textures { {
    { "tex_tape15",    "cinta 15 ips" },
    { "tex_cassette",  "casete" },
    { "tex_vinyl",     "vinilo" },
    { "tex_vinyl_dust","vinilo polvoso" },
    { "tex_vinyl_worn","vinilo gastado" },
    { "tex_shellac",   "shellac 78 rpm" },
    { "tex_hum50",     "zumbido 50 Hz" },
    { "tex_radio",     "radio AM" },
} };

inline constexpr const char* folderName = "MagicDealrLibrary";
inline constexpr double sampleRate = 48000.0;
/** Bump when a model changes: the generator re-renders files with an older version. */
inline constexpr int version = 2;   // 2: files stored as lossless 24-bit FLAC

} // namespace md::library
