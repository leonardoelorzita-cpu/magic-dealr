#include "FxChain.h"

namespace md
{

FxChain::FxChain()
{
    for (auto& m : modules) m = std::make_unique<PassThroughModule>();
    pendingOrder.store (packOrder (defaultOrder()));
    activeOrder.store (pendingOrder.load());
    swapGain.setCurrentAndTargetValue (1.0f);
}

void FxChain::setModule (ModuleId id, std::unique_ptr<FxModule> module)
{
    if (module != nullptr) modules[(size_t) id] = std::move (module);
}

void FxChain::prepare (double sr, int maxBlockSize, int numChannels)
{
    sampleRate = sr;
    dry.setSize (juce::jmax (1, numChannels), juce::jmax (1, maxBlockSize));
    chainInput.setSize (juce::jmax (1, numChannels), juce::jmax (1, maxBlockSize));

    for (int i = 0; i < numModules; ++i)
    {
        modules[(size_t) i]->prepare (sr, maxBlockSize);
        latency[(size_t) i] = modules[(size_t) i]->getLatencySamples();
        for (auto& d : dryDelay[(size_t) i]) d.setMaxDelay (juce::jmax (4, latency[(size_t) i] + 4));
        onGain[(size_t) i].reset (sr, 0.020);
        mixGain[(size_t) i].reset (sr, 0.030);
    }
    swapGain.reset (sr, 0.006);
    reset();
}

void FxChain::reset()
{
    for (int i = 0; i < numModules; ++i)
    {
        modules[(size_t) i]->reset();
        for (auto& d : dryDelay[(size_t) i]) d.reset();
        onGain[(size_t) i].setCurrentAndTargetValue (0.0f);
        running[(size_t) i] = false;
    }
    activeOrder.store (pendingOrder.load());
    swapGain.setCurrentAndTargetValue (1.0f);
    swapping = false;
}

void FxChain::runModule (int id, juce::AudioBuffer<float>& buffer, int numSamples, const BlockContext& context,
                         const ModuleControls& c)
{
    auto& on = onGain[(size_t) id];
    auto& mix = mixGain[(size_t) id];
    on.setTargetValue (c.on ? 1.0f : 0.0f);
    mix.setTargetValue (juce::jlimit (0.0f, 1.0f, c.mix));

    // Saturation and Tape+Noise always add their latency, on or off, so the host never has to
    // re-compensate when they are switched (FL Studio does not while playing). Off, they are a plain delay.
    const bool fixedLatency = latency[(size_t) id] > 0 && id != (int) ModuleId::pitch;

    if (! c.on && ! on.isSmoothing() && on.getCurrentValue() <= 0.0f)
    {
        if (running[(size_t) id]) running[(size_t) id] = false;
        mix.setCurrentAndTargetValue (mix.getTargetValue());
        if (fixedLatency)
            for (int ch = 0; ch < juce::jmin (2, buffer.getNumChannels()); ++ch)
            {
                auto& line = dryDelay[(size_t) id][(size_t) ch];
                float* x = buffer.getWritePointer (ch);
                for (int i = 0; i < numSamples; ++i) { line.push (x[i]); x[i] = line.readInt (latency[(size_t) id] + 1); }
            }
        return;   // off: skipped (only a delay line when its latency is fixed)
    }

    if (! running[(size_t) id])
    {
        modules[(size_t) id]->reset();   // starts clean every time it is switched on
        if (! fixedLatency)
            for (auto& d : dryDelay[(size_t) id]) d.reset();
        running[(size_t) id] = true;
    }

    const int channels = juce::jmin (buffer.getNumChannels(), dry.getNumChannels());
    const int lat = latency[(size_t) id];
    for (int ch = 0; ch < channels; ++ch)
    {
        if (lat > 0 && ch < 2)
        {
            auto& line = dryDelay[(size_t) id][(size_t) ch];
            const float* in = buffer.getReadPointer (ch);
            float* out = dry.getWritePointer (ch);
            for (int i = 0; i < numSamples; ++i) { line.push (in[i]); out[i] = line.readInt (lat + 1); }
        }
        else
        {
            dry.copyFrom (ch, 0, buffer, ch, 0, numSamples);
        }
    }

    modules[(size_t) id]->process (buffer, numSamples, context, juce::jlimit (0.0f, 1.0f, c.amount));

    // out = dry + (wet - dry) * on * mix
    if (! on.isSmoothing() && ! mix.isSmoothing() && juce::exactlyEqual (on.getCurrentValue() * mix.getCurrentValue(), 1.0f))
        return;

    for (int i = 0; i < numSamples; ++i)
    {
        const float g = on.getNextValue() * mix.getNextValue();
        for (int ch = 0; ch < channels; ++ch)
        {
            const float d = dry.getSample (ch, i);
            buffer.setSample (ch, i, d + (buffer.getSample (ch, i) - d) * g);
        }
    }
}

void FxChain::process (juce::AudioBuffer<float>& buffer, int numSamples, const BlockContext& context,
                       const std::array<ModuleControls, numModules>& controls)
{
    numSamples = juce::jmin (numSamples, dry.getNumSamples());
    const int channels = juce::jmin (buffer.getNumChannels(), dry.getNumChannels());

    // A new order: fade the chain out through the dry signal, swap at silence, fade back in.
    if (! swapping && pendingOrder.load() != activeOrder.load())
    {
        swapping = true;
        swapGain.setTargetValue (0.0f);
    }

    const bool crossfade = swapping || swapGain.isSmoothing();
    if (crossfade)
        for (int ch = 0; ch < channels; ++ch)
            chainInput.copyFrom (ch, 0, buffer, ch, 0, numSamples);

    const auto order = unpackOrder (activeOrder.load());
    for (int slot = 0; slot < numModules; ++slot)
    {
        const int id = order[(size_t) slot];
        runModule (id, buffer, numSamples, context, controls[(size_t) id]);
    }

    if (crossfade)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float g = swapGain.getNextValue();
            for (int ch = 0; ch < channels; ++ch)
            {
                const float in = chainInput.getSample (ch, i);
                buffer.setSample (ch, i, in + (buffer.getSample (ch, i) - in) * g);
            }
        }

        if (swapping && ! swapGain.isSmoothing())
        {
            activeOrder.store (pendingOrder.load());
            swapGain.setTargetValue (1.0f);
            swapping = false;
        }
    }
}

int FxChain::getLatencySamples() const
{
    int total = 0;
    for (int i = 0; i < numModules; ++i)
        if (running[(size_t) i] || (latency[(size_t) i] > 0 && i != (int) ModuleId::pitch)) total += latency[(size_t) i];
    return total;
}

double FxChain::getTailSeconds() const
{
    double tail = 0.0;
    for (auto& m : modules) tail += m->getTailSeconds();
    return juce::jmin (tail, 30.0);
}

} // namespace md
