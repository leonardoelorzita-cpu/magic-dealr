#include "Library.h"

namespace md::library
{

namespace
{
    bool isLibrary (const juce::File& dir)
    {
        return dir.isDirectory() && dir.getChildFile ("version.txt").loadFileAsString().trim().getIntValue() == version;
    }

    juce::File locate()
    {
        // The plug-in binary lives in <bundle>/Contents/<arch>/; the standalone app next to its folder.
        auto here = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
        for (int up = 0; up < 5 && here.exists(); ++up)
        {
            here = here.getParentDirectory();
            for (auto candidate : { here.getChildFile ("Resources").getChildFile (folderName),
                                    here.getChildFile (folderName),
                                    here.getChildFile ("Contents").getChildFile ("Resources").getChildFile (folderName) })
                if (isLibrary (candidate)) return candidate;
        }
        const auto user = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                              .getChildFile ("w Dealr").getChildFile ("Magic Dealr").getChildFile ("Library");
        return isLibrary (user) ? user : juce::File();
    }
}

juce::File folder()
{
    static const juce::File found = locate();
    return found;
}

bool available() { return folder() != juce::File(); }

juce::String impulseName (int index)
{
    index = juce::jlimit (0, numImpulseResponses - 1, index);
    const auto& s = spaces[(size_t) (index / numMicPositions)];
    return juce::String::fromUTF8 (s.name) + juce::String::fromUTF8 (" \xc2\xb7 ") + micName[index % numMicPositions];
}

juce::File impulseFile (int index)
{
    index = juce::jlimit (0, numImpulseResponses - 1, index);
    return folder().getChildFile (juce::String (spaces[(size_t) (index / numMicPositions)].file) + micSuffix[index % numMicPositions] + ".flac");
}

float impulseDecay (int index)
{
    const auto& s = spaces[(size_t) juce::jlimit (0, (int) spaces.size() - 1, index / numMicPositions)];
    return s.rt > 0.0f ? s.rt : 1.0f;
}

juce::File textureFile (int index)
{
    return folder().getChildFile (juce::String (textures[(size_t) juce::jlimit (0, (int) textures.size() - 1, index)].file) + ".flac");
}

bool readStereo (const juce::File& file, juce::AudioBuffer<float>& out, double& fileSampleRate)
{
    if (! file.existsAsFile()) return false;
    juce::FlacAudioFormat flac;   // lossless; decoded on the loader thread, never on the audio thread
    std::unique_ptr<juce::AudioFormatReader> reader (flac.createReaderFor (file.createInputStream().release(), true));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->lengthInSamples > (juce::int64) (60 * 192000)) return false;
    const int n = (int) reader->lengthInSamples;
    out.setSize (2, n, false, true, false);
    reader->read (&out, 0, n, 0, true, true);
    if (reader->numChannels == 1) out.copyFrom (1, 0, out, 0, 0, n);
    fileSampleRate = reader->sampleRate;
    return true;
}

//==============================================================================
AssetLoader::AssetLoader (const juce::String& threadName, Producer producer)
    : juce::Thread (threadName), produce (std::move (producer)) {}

AssetLoader::~AssetLoader() { stopThread (4000); }

void AssetLoader::start()
{
    if (! isThreadRunning()) startThread (juce::Thread::Priority::low);
}

bool AssetLoader::collect (juce::AudioBuffer<float>& dest, int& key, double& sampleRate) noexcept
{
    if (! ready.load (std::memory_order_acquire)) return false;
    std::swap (dest, handoff);           // move-only swap: nothing is freed here
    key = handoffKey;
    sampleRate = handoffRate;
    delivered.store (handoffKey);
    ready.store (false, std::memory_order_release);
    return true;
}

void AssetLoader::run()
{
    int built = -1;
    while (! threadShouldExit())
    {
        const int want = requested.load (std::memory_order_acquire);
        if (want >= 0 && want != built && ! ready.load (std::memory_order_acquire))
        {
            // Let the request settle (knob being turned), then build it here, off the audio thread.
            wait (120);
            if (threadShouldExit()) break;
            if (requested.load() != want) continue;
            juce::AudioBuffer<float> fresh;
            double rate = 48000.0;
            if (produce (want, fresh, rate))
            {
                handoff = std::move (fresh);     // frees the buffer the audio thread swapped out, on this thread
                handoffKey = want;
                handoffRate = rate;
                ready.store (true, std::memory_order_release);
            }
            built = want;
            continue;
        }
        wait (40);
    }
}

} // namespace md::library
