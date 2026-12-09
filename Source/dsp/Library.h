#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include "SpaceLibrary.h"
#include <atomic>
#include <functional>

/** Finding and loading the sound library (impulse responses and textures) without ever blocking or
    allocating on the audio thread. */
namespace md::library
{

/** The library folder: inside the VST3 bundle (Contents/Resources/MagicDealrLibrary), next to the
    standalone app, or in Documents/w Dealr/Magic Dealr/Library. Invalid if none has the current version. */
juce::File folder();
bool available();

/** Display name of impulse response `index` (space x microphone), e.g. "Sala de conciertos · lejos". */
juce::String impulseName (int index);
juce::File impulseFile (int index);
/** Nominal mid-band decay of the space behind impulse response `index` (seconds). */
float impulseDecay (int index);
juce::File textureFile (int index);

/** Reads a library file (FLAC) into a stereo buffer (mono is doubled). Returns false if the file is missing or broken. */
bool readStereo (const juce::File& file, juce::AudioBuffer<float>& out, double& fileSampleRate);

/** Prepares buffers on a background thread and hands them to the audio thread wait-free.
    The audio thread calls request() with a key whenever it wants something else, and collect() to
    swap in the newest buffer (a swap, so no memory is freed on the audio thread). */
class AssetLoader : private juce::Thread
{
public:
    /** Builds the buffer for `key` (background thread). Returns false if it cannot. */
    using Producer = std::function<bool (int key, juce::AudioBuffer<float>& out, double& sampleRate)>;

    AssetLoader (const juce::String& threadName, Producer producer);
    ~AssetLoader() override;

    void start();
    void request (int key) noexcept { requested.store (key, std::memory_order_release); }
    /** Swaps the newest ready buffer into `dest` (audio thread). Returns true when something arrived. */
    bool collect (juce::AudioBuffer<float>& dest, int& key, double& sampleRate) noexcept;
    int loadedKey() const noexcept { return delivered.load(); }

private:
    void run() override;

    Producer produce;
    juce::AudioBuffer<float> handoff;
    double handoffRate = 48000.0;
    int handoffKey = -1;
    std::atomic<bool> ready { false };
    std::atomic<int> requested { -1 }, delivered { -1 };
};

} // namespace md::library
