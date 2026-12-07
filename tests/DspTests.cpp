// DSP and state tests for Magic Dealr (console app, run by ctest and in CI).

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "dsp/FxChain.h"
#include "dsp/Analysis.h"
#include <iostream>

using namespace md;

namespace
{
    int failures = 0, checks = 0;

    void expect (bool condition, const juce::String& what)
    {
        ++checks;
        if (! condition)
        {
            ++failures;
            std::cout << "  FAIL: " << what << std::endl;
        }
    }

    void section (const char* name) { std::cout << "- " << name << std::endl; }

    /** Test modules: one scales, one adds an offset (so the order is audible). */
    struct GainModule : FxModule
    {
        float gain;
        explicit GainModule (float g) : gain (g) {}
        void process (juce::AudioBuffer<float>& b, int n, const BlockContext&, float) override
        {
            for (int ch = 0; ch < b.getNumChannels(); ++ch) b.applyGain (ch, 0, n, gain);
        }
    };
    struct OffsetModule : FxModule
    {
        float offset;
        explicit OffsetModule (float o) : offset (o) {}
        void process (juce::AudioBuffer<float>& b, int n, const BlockContext&, float) override
        {
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
                for (int i = 0; i < n; ++i) b.addSample (ch, i, offset);
        }
    };

    void fill (juce::AudioBuffer<float>& b, float value)
    {
        for (int ch = 0; ch < b.getNumChannels(); ++ch) juce::FloatVectorOperations::fill (b.getWritePointer (ch), value, b.getNumSamples());
    }

    std::array<FxChain::ModuleControls, numModules> allOff()
    {
        std::array<FxChain::ModuleControls, numModules> c {};
        for (auto& m : c) { m.on = false; m.amount = 0.5f; m.mix = 1.0f; }
        return c;
    }

    constexpr double sr = 48000.0;
    constexpr int block = 256;

    float runConstant (FxChain& chain, const std::array<FxChain::ModuleControls, numModules>& controls, float input, int blocks)
    {
        juce::AudioBuffer<float> b (2, block);
        BlockContext ctx;
        for (int i = 0; i < blocks; ++i)
        {
            fill (b, input);
            chain.process (b, block, ctx, controls);
        }
        return b.getSample (0, block - 1);
    }
}

static void testOrder()
{
    section ("chain order");
    const auto def = defaultOrder();
    expect (isValidOrder (def), "default order is valid");
    expect (orderFromString (orderToString (def)) == def, "order text round trip");
    expect (orderFromString ("1,2,3") == def, "short text falls back to default");
    expect (orderFromString ("0,0,1,2,3,4,5,6,7,8") == def, "duplicates fall back to default");
    expect (orderFromString ("a,1,2,3,4,5,6,7,8,9") == def, "garbage falls back to default");

    const auto moved = moveInOrder (def, 0, 9);
    expect (moved[9] == 0 && moved[0] == 1 && isValidOrder (moved), "move first to last");
    const auto back = moveInOrder (moved, 9, 0);
    expect (back == def, "move back restores the order");
    expect (unpackOrder (packOrder (moved)) == moved, "pack / unpack");
}

static void testChain()
{
    section ("chain: on/off, mix, reorder");
    FxChain chain;
    chain.setModule (ModuleId::saturation, std::make_unique<GainModule> (0.5f));
    chain.setModule (ModuleId::tape, std::make_unique<OffsetModule> (0.1f));
    chain.prepare (sr, block, 2);

    auto c = allOff();
    expect (std::abs (runConstant (chain, c, 0.4f, 10) - 0.4f) < 1.0e-6f, "all off is a perfect pass-through");

    c[(size_t) ModuleId::saturation].on = true;
    expect (std::abs (runConstant (chain, c, 0.4f, 20) - 0.2f) < 1.0e-5f, "module on after its fade");

    c[(size_t) ModuleId::saturation].mix = 0.5f;
    expect (std::abs (runConstant (chain, c, 0.4f, 20) - 0.3f) < 1.0e-5f, "per-module mix 50%");
    c[(size_t) ModuleId::saturation].mix = 1.0f;

    // Order matters: gain then offset = 0.4*0.5+0.1 = 0.3; offset then gain = (0.4+0.1)*0.5 = 0.25.
    c[(size_t) ModuleId::tape].on = true;
    expect (std::abs (runConstant (chain, c, 0.4f, 20) - 0.3f) < 1.0e-5f, "default order: saturation before tape");

    auto swapped = defaultOrder();
    std::swap (swapped[(size_t) ModuleId::saturation], swapped[(size_t) ModuleId::tape]);
    chain.setOrder (swapped);
    expect (std::abs (runConstant (chain, c, 0.4f, 20) - 0.25f) < 1.0e-5f, "new order applied");
    expect (chain.getActiveOrder() == swapped, "active order reported");

    // The swap never jumps: with a constant input the output moves through the dry signal smoothly.
    chain.setOrder (defaultOrder());
    juce::AudioBuffer<float> b (2, block);
    BlockContext ctx;
    float previous = 0.25f, biggestStep = 0.0f;
    for (int i = 0; i < 10; ++i)
    {
        fill (b, 0.4f);
        chain.process (b, block, ctx, c);
        for (int s = 0; s < block; ++s)
        {
            const float v = b.getSample (0, s);
            expect (std::isfinite (v), "finite output during reorder");
            biggestStep = juce::jmax (biggestStep, std::abs (v - previous));
            previous = v;
        }
    }
    expect (biggestStep < 0.002f, "reorder crossfade has no click (largest step " + juce::String (biggestStep, 5) + ")");
    expect (std::abs (previous - 0.3f) < 1.0e-5f, "back to the default order");

    c[(size_t) ModuleId::saturation].on = false;
    c[(size_t) ModuleId::tape].on = false;
    runConstant (chain, c, 0.4f, 20);
    expect (! chain.isModuleRunning (ModuleId::saturation), "a module that is off stops running after its fade");
}

static void testLimiterAndBands()
{
    section ("safety limiter and band follower");
    SafetyLimiter limiter;
    limiter.prepare (sr);
    juce::AudioBuffer<float> b (2, block);
    float peak = 0.0f;
    for (int i = 0; i < 40; ++i)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int s = 0; s < block; ++s)
                b.setSample (ch, s, 4.0f * std::sin ((float) (i * block + s) * 0.05f));
        limiter.process (b, block);
        peak = juce::jmax (peak, b.getMagnitude (0, block));
    }
    expect (peak <= SafetyLimiter::ceiling + 1.0e-6f, "limiter never exceeds -0.3 dBFS");

    auto bandsFor = [] (double hz)
    {
        BandFollower f;
        f.prepare (sr);
        juce::AudioBuffer<float> buf (2, block);
        for (int i = 0; i < 200; ++i)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int s = 0; s < block; ++s)
                    buf.setSample (ch, s, 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * hz * (i * block + s) / sr));
            f.process (buf, block);
        }
        return std::array<float, 3> { f.getLow(), f.getMid(), f.getHigh() };
    };
    const auto bass = bandsFor (60.0), mid = bandsFor (1000.0), air = bandsFor (9000.0);
    expect (bass[0] > bass[2] * 4.0f, "60 Hz lands in the lows");
    expect (mid[1] > mid[0] && mid[1] > mid[2], "1 kHz lands in the mids");
    expect (air[2] > air[0] * 4.0f, "9 kHz lands in the highs");
}

static void testProcessor()
{
    section ("processor: pass-through, macros, state");
    MagicDealrAudioProcessor proc;
    proc.setPlayConfigDetails (2, 2, sr, block);
    proc.prepareToPlay (sr, block);

    juce::AudioBuffer<float> b (2, block);
    juce::MidiBuffer midi;
    float maxError = 0.0f;
    for (int i = 0; i < 20; ++i)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int s = 0; s < block; ++s)
                b.setSample (ch, s, 0.3f * std::sin ((float) (i * block + s) * 0.01f + (float) ch));
        juce::AudioBuffer<float> in (b);
        proc.processBlock (b, midi);
        for (int ch = 0; ch < 2; ++ch)
            for (int s = 0; s < block; ++s)
                maxError = juce::jmax (maxError, std::abs (b.getSample (ch, s) - in.getSample (ch, s)));
    }
    expect (maxError < 1.0e-5f, "default state is transparent (error " + juce::String (maxError, 7) + ")");

    // Macros add to the amount of the modules they drive.
    proc.setParameterValue (params::amountId (ModuleId::reverb), 0.2f);
    proc.setParameterValue (params::macros[1], 1.0f);   // space
    proc.processBlock (b, midi);
    const float eff = proc.getEffectiveAmount (ModuleId::reverb);
    expect (eff > 0.75f && eff <= 1.0f, "space macro raises the reverb amount (" + juce::String (eff, 3) + ")");

    // State: order, switches and locks survive save / load.
    auto order = defaultOrder();
    order = moveInOrder (order, 8, 0);
    proc.setOrder (order);
    proc.setModuleOn (ModuleId::delay, true);
    proc.setLocked (ModuleId::delay, true);

    juce::MemoryBlock saved;
    proc.getStateInformation (saved);

    MagicDealrAudioProcessor other;
    other.setStateInformation (saved.getData(), (int) saved.getSize());
    expect (other.getOrder() == order, "order restored");
    expect (other.isModuleOn (ModuleId::delay), "switch restored");
    expect (other.isLocked (ModuleId::delay), "lock restored");
    expect (std::abs (other.getState().getRawParameterValue (params::macros[1])->load() - 1.0f) < 1.0e-6f, "macro restored");

    // Undo brings the previous order back.
    proc.getUndoManager().beginNewTransaction();
    proc.moveModule (0, 5);
    expect (proc.getOrder() != order, "move applied");
    proc.getUndoManager().undo();
    expect (proc.getOrder() == order, "undo restores the order");

    // Factory presets load and set the chain.
    proc.getPresets().refresh();
    expect (proc.getPresets().getEntries().size() >= 4, "factory presets present");
    for (int i = 0; i < (int) proc.getPresets().getEntries().size(); ++i)
        if (proc.getPresets().getEntries()[(size_t) i].name == "Bouncing Cloud") proc.loadPreset (i);
    expect (proc.getOrder()[1] == (int) ModuleId::reverb, "preset order applied");
    expect (proc.isModuleOn (ModuleId::rebotes) && ! proc.isModuleOn (ModuleId::delay), "preset switches applied");

    // Dice keep locked cards as they are.
    proc.setLocked (ModuleId::reverb, true);
    const float before = proc.getState().getRawParameterValue (params::amountId (ModuleId::reverb))->load();
    for (int i = 0; i < 5; ++i) proc.randomize();
    expect (juce::exactlyEqual (before, proc.getState().getRawParameterValue (params::amountId (ModuleId::reverb))->load()),
            "dice leave locked cards alone");

    // A/B: B starts as a copy, changes there do not touch A.
    proc.selectAB (1);
    proc.setModuleOn (ModuleId::wider, true);
    proc.selectAB (0);
    expect (! proc.isModuleOn (ModuleId::wider), "A keeps its own settings");
    proc.selectAB (1);
    expect (proc.isModuleOn (ModuleId::wider), "B keeps its own settings");
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    std::cout << "Magic Dealr DSP tests" << std::endl;
    testOrder();
    testChain();
    testLimiterAndBands();
    testProcessor();
    std::cout << checks - failures << " / " << checks << " checks passed" << std::endl;
    return failures == 0 ? 0 : 1;
}
