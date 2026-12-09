#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "MagicDealrData.h"
#include "dsp/Effects.h"

using namespace md;

namespace
{
    const juce::Identifier chainId ("chain"), orderId ("order"), locksId ("locks"), presetId ("preset");
}

//==============================================================================
MagicDealrAudioProcessor::MagicDealrAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, &undoManager, "MagicDealr", params::createLayout())
{
    inGainParam = state.getRawParameterValue (params::inputGain);
    outGainParam = state.getRawParameterValue (params::outputGain);
    mixParam = state.getRawParameterValue (params::mix);
    limiterParam = state.getRawParameterValue (params::limiter);
    lowCutParam = state.getRawParameterValue (params::lowCut);
    highCutParam = state.getRawParameterValue (params::highCut);
    for (size_t m = 0; m < params::macros.size(); ++m)
        macroParams[m] = state.getRawParameterValue (params::macros[m]);
    for (auto& mod : moduleTable())
    {
        onParams[(size_t) mod.id] = state.getRawParameterValue (params::onId (mod.id));
        amountParams[(size_t) mod.id] = state.getRawParameterValue (params::amountId (mod.id));
        mixParams[(size_t) mod.id] = state.getRawParameterValue (params::mixId (mod.id));
    }

    // The ten engines. Each one caches its own parameters and publishes to the Matter Chamber.
    chain.setModule (ModuleId::rebotes,    std::make_unique<fx::Rebotes>());
    chain.setModule (ModuleId::breaker,    std::make_unique<fx::Breaker>());
    chain.setModule (ModuleId::pitch,      std::make_unique<fx::Pitch>());
    chain.setModule (ModuleId::saturation, std::make_unique<fx::Saturation>());
    chain.setModule (ModuleId::tape,       std::make_unique<fx::Tape>());
    chain.setModule (ModuleId::enhancer,   std::make_unique<fx::Enhancer>());
    chain.setModule (ModuleId::sparkless,  std::make_unique<fx::Sparkless>());
    chain.setModule (ModuleId::delay,      std::make_unique<fx::Delay>());
    chain.setModule (ModuleId::reverb,     std::make_unique<fx::Reverb>());
    chain.setModule (ModuleId::wider,      std::make_unique<fx::Wider>());
    for (auto& mod : moduleTable())
    {
        chain.getModule (mod.id).bind (state);
        chain.getModule (mod.id).setAnalysis (&analysis);
    }

    macroMap.load (juce::String::fromUTF8 (MagicDealrData::macros_json, MagicDealrData::macros_jsonSize));
    presets.loadFactory (juce::String::fromUTF8 (MagicDealrData::presets_json, MagicDealrData::presets_jsonSize));

    chainTree();   // creates the chain node with the default order
    state.state.addListener (this);
    syncFromTree();
}

MagicDealrAudioProcessor::~MagicDealrAudioProcessor()
{
    state.state.removeListener (this);
}

//==============================================================================
bool MagicDealrAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void MagicDealrAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const int channels = juce::jmax (getTotalNumInputChannels(), getTotalNumOutputChannels());
    chain.prepare (sampleRate, samplesPerBlock, channels);
    globalDry.setSize (channels, samplesPerBlock);
    for (auto& d : globalDryDelay) { d.setMaxDelay (samplesPerBlock + chain.getMaxLatencySamples() + 8); d.reset(); }
    dryLatency = dryLatencyOld = chain.getLatencySamples();
    dryLatencyFade.reset (sampleRate, 0.020);
    dryLatencyFade.setCurrentAndTargetValue (1.0f);
    bands.prepare (sampleRate);
    inputBands.prepare (sampleRate);
    limiter.prepare (sampleRate);

    inGain.reset (sampleRate, 0.03);
    outGain.reset (sampleRate, 0.03);
    globalMix.reset (sampleRate, 0.03);
    inGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (inGainParam->load()));
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outGainParam->load()));
    globalMix.setCurrentAndTargetValue (mixParam->load());
    for (auto& f : masterHp) f.reset();
    for (auto& f : masterLp) f.reset();
    lastLowCut = lastHighCut = -1.0f;

    reportedLatency = chain.getLatencySamples();
    setLatencySamples (reportedLatency);
}

void MagicDealrAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int channels = juce::jmin (buffer.getNumChannels(), globalDry.getNumChannels());
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);
    if (numSamples == 0 || channels == 0) return;

    if (numSamples > globalDry.getNumSamples())
    {
        // Hosts should never exceed the prepared size; stay safe if one does (rare, not real-time critical).
        prepareToPlay (getSampleRate(), numSamples);
    }

    // Host tempo and position (FL Studio gives both).
    BlockContext ctx;
    ctx.sampleRate = getSampleRate();
    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
        {
            if (auto bpm = pos->getBpm()) ctx.bpm = *bpm;
            if (auto ppq = pos->getPpqPosition()) ctx.ppqPosition = *ppq;
            ctx.hostPlaying = pos->getIsPlaying();
        }
    analysis.bpm.store (ctx.bpm);
    analysis.ppq.store (ctx.ppqPosition);
    analysis.playing.store (ctx.hostPlaying);

    // Input gain + meter
    inGain.setTargetValue (juce::Decibels::decibelsToGain (inGainParam->load()));
    if (inGain.isSmoothing())
        for (int i = 0; i < numSamples; ++i)
        {
            const float g = inGain.getNextValue();
            for (int ch = 0; ch < channels; ++ch) buffer.setSample (ch, i, buffer.getSample (ch, i) * g);
        }
    else
        buffer.applyGain (inGain.getCurrentValue());

    auto storePeak = [] (std::atomic<float>& a, float v) { if (v > a.load()) a.store (v); };
    storePeak (analysis.inPeakL, buffer.getMagnitude (0, 0, numSamples));
    storePeak (analysis.inPeakR, buffer.getMagnitude (juce::jmin (1, channels - 1), 0, numSamples));
    inputBands.process (buffer, numSamples);
    inputBands.publishInput (analysis);

    // Global dry copy for the mix knob
    globalMix.setTargetValue (mixParam->load());
    const bool needDry = globalMix.isSmoothing() || globalMix.getCurrentValue() < 0.999f;
    // Always fed (cheap), so the delay line holds the past when the mix leaves 100 %.
    for (int ch = 0; ch < juce::jmin (channels, 2); ++ch)
    {
        const float* x = buffer.getReadPointer (ch);
        for (int i = 0; i < numSamples; ++i) globalDryDelay[(size_t) ch].push (x[i]);
    }

    // The chain, with macros applied to each module's amount
    std::array<float, params::numMacros> macroValues {};
    for (size_t m = 0; m < macroValues.size(); ++m) macroValues[m] = macroParams[m]->load();

    std::array<FxChain::ModuleControls, numModules> controls {};
    for (int id = 0; id < numModules; ++id)
    {
        auto& c = controls[(size_t) id];
        c.on = onParams[(size_t) id]->load() > 0.5f;
        c.amount = macroMap.apply ((ModuleId) id, amountParams[(size_t) id]->load(), macroValues);
        c.mix = mixParams[(size_t) id]->load();
        effectiveAmount[(size_t) id].store (c.amount);
    }
    chain.process (buffer, numSamples, ctx, controls);

    // Latency follows the modules that are running (Pitch and the oversampled Saturation add some).
    const int latency = chain.getLatencySamples();
    if (latency != reportedLatency)
    {
        reportedLatency = latency;
        setLatencySamples (latency);
    }

    // Master low / high cut on the processed signal (12 dB/oct), bypassed at the ends of their ranges.
    const float lowCut = lowCutParam->load(), highCut = highCutParam->load();
    const double sr = getSampleRate();
    if (! juce::exactlyEqual (lowCut, lastLowCut))
    {
        for (auto& f : masterHp) f.set (dsp::Biquad::Type::highpass, sr, lowCut, 0.707);
        lastLowCut = lowCut;
    }
    if (! juce::exactlyEqual (highCut, lastHighCut))
    {
        for (auto& f : masterLp) f.set (dsp::Biquad::Type::lowpass, sr, juce::jmin ((double) highCut, sr * 0.45), 0.707);
        lastHighCut = highCut;
    }
    const bool useHp = lowCut > 20.5f, useLp = highCut < 19900.0f;
    if (useHp || useLp)
        for (int ch = 0; ch < juce::jmin (channels, 2); ++ch)
        {
            float* d = buffer.getWritePointer (ch);
            for (int i = 0; i < numSamples; ++i)
            {
                float v = d[i];
                if (useHp) v = masterHp[(size_t) ch].process (v);
                if (useLp) v = masterLp[(size_t) ch].process (v);
                d[i] = v;
            }
        }

    // The dry is read as late as the chain now is; a latency change crossfades between the two times.
    if (latency != dryLatency)
    {
        dryLatencyOld = dryLatency;
        dryLatency = latency;
        dryLatencyFade.setCurrentAndTargetValue (0.0f);
        dryLatencyFade.setTargetValue (1.0f);
    }
    if (needDry)
        for (int i = 0; i < numSamples; ++i)
        {
            const float fade = dryLatencyFade.getNextValue();
            for (int ch = 0; ch < juce::jmin (channels, 2); ++ch)
            {
                const auto& line = globalDryDelay[(size_t) ch];
                const int back = numSamples - i;   // sample i was pushed this many samples ago
                const float now = line.readInt (back + dryLatency);
                globalDry.setSample (ch, i, fade >= 1.0f ? now : line.readInt (back + dryLatencyOld) + (now - line.readInt (back + dryLatencyOld)) * fade);
            }
        }
    else
        dryLatencyFade.setCurrentAndTargetValue (1.0f);

    if (needDry)
        for (int i = 0; i < numSamples; ++i)
        {
            const float w = globalMix.getNextValue();
            for (int ch = 0; ch < channels; ++ch)
            {
                const float d = globalDry.getSample (ch, i);
                buffer.setSample (ch, i, d + (buffer.getSample (ch, i) - d) * w);
            }
        }

    // Output gain, safety limiter, analysis
    outGain.setTargetValue (juce::Decibels::decibelsToGain (outGainParam->load()));
    if (outGain.isSmoothing())
        for (int i = 0; i < numSamples; ++i)
        {
            const float g = outGain.getNextValue();
            for (int ch = 0; ch < channels; ++ch) buffer.setSample (ch, i, buffer.getSample (ch, i) * g);
        }
    else
        buffer.applyGain (outGain.getCurrentValue());

    if (limiterParam->load() > 0.5f)
    {
        limiter.process (buffer, numSamples);
        analysis.limiterReduction.store (limiter.getBlockMinGain());
    }
    else
    {
        analysis.limiterReduction.store (1.0f);
    }

    bands.process (buffer, numSamples);
    bands.publish (analysis);
    storePeak (analysis.outPeakL, buffer.getMagnitude (0, 0, numSamples));
    storePeak (analysis.outPeakR, buffer.getMagnitude (juce::jmin (1, channels - 1), 0, numSamples));
}

//==============================================================================
juce::ValueTree MagicDealrAudioProcessor::chainTree()
{
    auto node = state.state.getChildWithName (chainId);
    if (! node.isValid())
    {
        node = juce::ValueTree (chainId);
        node.setProperty (orderId, orderToString (defaultOrder()), nullptr);
        node.setProperty (locksId, "", nullptr);
        state.state.appendChild (node, nullptr);
    }
    return node;
}

void MagicDealrAudioProcessor::syncFromTree()
{
    chain.setOrder (getOrder());
    sendChangeMessage();
}

void MagicDealrAudioProcessor::valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& property)
{
    if (tree.hasType (chainId) && (property == orderId || property == locksId))
    {
        if (property == orderId) chain.setOrder (getOrder());
        sendChangeMessage();
    }
}

std::array<int, numModules> MagicDealrAudioProcessor::getOrder() const
{
    return orderFromString (state.state.getChildWithName (chainId).getProperty (orderId).toString());
}

void MagicDealrAudioProcessor::setOrder (const std::array<int, numModules>& order)
{
    if (! isValidOrder (order) || order == getOrder()) return;
    undoManager.beginNewTransaction ("reorder");
    chainTree().setProperty (orderId, orderToString (order), &undoManager);
}

void MagicDealrAudioProcessor::moveModule (int fromSlot, int toSlot)
{
    setOrder (moveInOrder (getOrder(), fromSlot, toSlot));
}

bool MagicDealrAudioProcessor::isLocked (ModuleId id) const
{
    const auto locks = juce::StringArray::fromTokens (state.state.getChildWithName (chainId).getProperty (locksId).toString(), ",", {});
    return locks.contains (juce::String ((int) id));
}

void MagicDealrAudioProcessor::setLocked (ModuleId id, bool locked)
{
    auto node = chainTree();
    auto locks = juce::StringArray::fromTokens (node.getProperty (locksId).toString(), ",", {});
    locks.removeEmptyStrings();
    locks.removeString (juce::String ((int) id));
    if (locked) locks.add (juce::String ((int) id));
    node.setProperty (locksId, locks.joinIntoString (","), nullptr);
}

bool MagicDealrAudioProcessor::isModuleOn (ModuleId id) const
{
    return onParams[(size_t) id]->load() > 0.5f;
}

void MagicDealrAudioProcessor::setModuleOn (ModuleId id, bool on)
{
    setParameterValue (params::onId (id), on ? 1.0f : 0.0f);
}

void MagicDealrAudioProcessor::setParameterValue (const juce::String& id, float plainValue)
{
    if (auto* p = state.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (plainValue));
        p->endChangeGesture();
    }
}

//==============================================================================
void MagicDealrAudioProcessor::randomize()
{
    undoManager.beginNewTransaction ("dice");
    for (auto& mod : moduleTable())
    {
        if (! isModuleOn (mod.id) || isLocked (mod.id)) continue;

        // Musical ranges: never fully off, never slammed. Space effects keep a moderate mix.
        setParameterValue (params::amountId (mod.id), 0.2f + random.nextFloat() * 0.65f);
        if (mod.group == Group::space)
            setParameterValue (params::mixId (mod.id), 0.25f + random.nextFloat() * 0.45f);
    }
}

void MagicDealrAudioProcessor::selectAB (int slot)
{
    slot = juce::jlimit (0, 1, slot);
    if (slot == abSlot) return;

    abStates[(size_t) abSlot] = state.copyState();
    if (! abStates[(size_t) slot].isValid())
        abStates[(size_t) slot] = state.copyState();   // B starts as a copy of A
    abSlot = slot;
    state.replaceState (abStates[(size_t) slot].createCopy());
    sendChangeMessage();
}

//==============================================================================
void MagicDealrAudioProcessor::resetToDefaults()
{
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (rp->getParameterID() != params::inputGain && rp->getParameterID() != params::outputGain)
            {
                rp->beginChangeGesture();
                rp->setValueNotifyingHost (rp->getDefaultValue());
                rp->endChangeGesture();
            }
}

void MagicDealrAudioProcessor::loadPreset (int entryIndex)
{
    presets.refresh();
    const auto& entries = presets.getEntries();
    if (entryIndex < 0 || entryIndex >= (int) entries.size()) return;
    const auto& entry = entries[(size_t) entryIndex];

    undoManager.beginNewTransaction ("preset");
    if (entry.isFactory)
    {
        const auto& fp = presets.getFactory (entry.factoryIndex);
        resetToDefaults();
        for (auto& p : fp.params)
            setParameterValue (p.name.toString(), (float) (double) p.value);
        chainTree().setProperty (orderId, orderToString (orderFromString (fp.order)), &undoManager);
    }
    else
    {
        if (auto xml = juce::parseXML (entry.file))
            if (xml->hasTagName (state.state.getType()))
                state.replaceState (juce::ValueTree::fromXml (*xml));
    }
    presets.setCurrentIndex (entryIndex);
    sendChangeMessage();
}

void MagicDealrAudioProcessor::stepPreset (int delta)
{
    presets.refresh();
    const int n = (int) presets.getEntries().size();
    if (n == 0) return;
    const int current = presets.getCurrentIndex();
    loadPreset (((current < 0 ? (delta > 0 ? -1 : 0) : current) + delta + n) % n);
}

bool MagicDealrAudioProcessor::saveUserPreset (const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim());
    if (clean.isEmpty()) return false;

    const auto file = PresetManager::userFolder().getChildFile (clean + PresetManager::extension);
    auto copy = state.copyState();
    if (auto xml = copy.createXml())
        if (xml->writeTo (file))
        {
            presets.refresh();
            presets.setCurrentIndex (presets.indexOfUserFile (file));
            sendChangeMessage();
            return true;
        }
    return false;
}

//==============================================================================
void MagicDealrAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto copy = state.copyState();
    copy.setProperty (presetId, presets.getCurrentName(), nullptr);
    if (auto xml = copy.createXml())
        copyXmlToBinary (*xml, destData);
}

void MagicDealrAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (state.state.getType()))
        {
            state.replaceState (juce::ValueTree::fromXml (*xml));
            chainTree();
            syncFromTree();
        }
}

//==============================================================================
juce::AudioProcessorEditor* MagicDealrAudioProcessor::createEditor()
{
    return new MagicDealrAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MagicDealrAudioProcessor();
}
