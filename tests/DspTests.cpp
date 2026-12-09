// DSP and state tests for Magic Dealr (console app, run by ctest and in CI).

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"
#include "dsp/FxChain.h"
#include "dsp/Analysis.h"
#include "ui/MatterScene.h"
#include "ui/FxColours.h"
#include "ui/MatterVisualizer.h"
#include "PluginEditor.h"
#include "dsp/Library.h"
#include <iostream>
#include <functional>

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
    // Transparent apart from the latency the plug-in reports (the host compensates it).
    float maxError = 0.0f;
    const int lat = proc.getLatencySamples();
    auto input = [] (int ch, long n) { return n < 0 ? 0.0f : 0.3f * std::sin ((float) n * 0.01f + (float) ch); };
    for (int i = 0; i < 20; ++i)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int s = 0; s < block; ++s)
                b.setSample (ch, s, input (ch, (long) (i * block + s)));
        proc.processBlock (b, midi);
        for (int ch = 0; ch < 2; ++ch)
            for (int s = 0; s < block; ++s)
                maxError = juce::jmax (maxError, std::abs (b.getSample (ch, s) - input (ch, (long) (i * block + s) - lat)));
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

//==============================================================================
namespace
{
    /** Stereo test material: two tones, plucks and a little noise. */
    void fillMaterial (juce::AudioBuffer<float>& b, int offset)
    {
        juce::Random r (1234 + offset);
        for (int s = 0; s < b.getNumSamples(); ++s)
        {
            const double t = (double) (offset + s) / 48000.0;
            const float pluck = (float) std::exp (-std::fmod (t, 0.5) * 9.0);
            b.setSample (0, s, 0.3f * pluck * (float) std::sin (juce::MathConstants<double>::twoPi * 220.0 * t) + 0.02f * (r.nextFloat() - 0.5f));
            b.setSample (1, s, 0.3f * pluck * (float) std::sin (juce::MathConstants<double>::twoPi * 330.0 * t) + 0.02f * (r.nextFloat() - 0.5f));
        }
    }

    void soloModule (MagicDealrAudioProcessor& p, ModuleId id, float amount)
    {
        for (auto& m : moduleTable()) p.setModuleOn (m.id, m.id == id);
        p.setParameterValue (params::amountId (id), amount);
        p.setParameterValue (params::mixId (id), 1.0f);
    }

    struct RunResult { bool finite = true; float peak = 0.0f, diff = 0.0f; std::vector<float> left; };

    RunResult run (MagicDealrAudioProcessor& p, int blocks, bool silenceAfterFirst = false, bool impulse = false)
    {
        RunResult res;
        juce::MidiBuffer midi;
        const int blk = 512;
        juce::AudioBuffer<float> b (2, blk), in (2, blk);
        for (int k = 0; k < blocks; ++k)
        {
            in.clear();
            if (impulse) { if (k == 0) { in.setSample (0, 0, 1.0f); in.setSample (1, 0, 1.0f); } }
            else if (! (silenceAfterFirst && k > 0)) fillMaterial (in, k * blk);
            b.makeCopyOf (in);
            p.processBlock (b, midi);
            for (int ch = 0; ch < 2; ++ch)
                for (int s = 0; s < blk; ++s)
                {
                    const float v = b.getSample (ch, s);
                    if (! std::isfinite (v)) res.finite = false;
                    res.peak = juce::jmax (res.peak, std::abs (v));
                    res.diff += std::abs (v - in.getSample (ch, s));
                }
            for (int s = 0; s < blk; ++s) res.left.push_back (b.getSample (0, s));
        }
        res.diff /= (float) (blocks * blk * 2);
        return res;
    }
}

static void testEffects()
{
    section ("effects");

    {   // Transparency: with every effect off the plug-in hands back exactly what it gets (a null test).
        MagicDealrAudioProcessor p;
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        p.prepareToPlay (48000.0, 512);
        for (auto& m : moduleTable()) p.setModuleOn (m.id, false);
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> b (2, 512);
        juce::Random rnd (11);
        float worst = 0.0f;
        const int lat = p.getLatencySamples();   // fixed latency of saturation and tape+noise
        std::vector<float> history[2];
        for (int blk = 0; blk < 100; ++blk)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int s = 0; s < 512; ++s)
                {
                    const float v = (rnd.nextFloat() * 2.0f - 1.0f) * 0.7f;
                    b.setSample (ch, s, v);
                    history[ch].push_back (v);
                }
            p.processBlock (b, midi);
            if (blk > 10)
                for (int ch = 0; ch < 2; ++ch)
                    for (int s = 0; s < 512; ++s)
                        worst = juce::jmax (worst, std::abs (b.getSample (ch, s) - history[ch][(size_t) (blk * 512 + s - lat)]));
        }
        expect (worst < 1.0e-6f, "everything off nulls against the input (max diff " + juce::String (worst, 9) + ")");
    }
    for (auto& m : moduleTable())
    {
        MagicDealrAudioProcessor p;
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        p.prepareToPlay (48000.0, 512);
        soloModule (p, m.id, 0.8f);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        auto r = run (p, 200);   // ~2.1 s
        const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
        const juce::String name (m.name);
        expect (r.finite, name + ": output is finite");
        expect (r.peak < 4.0f, name + ": stays under +12 dB (peak " + juce::String (r.peak, 3) + ")");
        expect (r.diff > 1.0e-3f, name + ": really changes the sound (mean diff " + juce::String (r.diff, 5) + ")");
        std::cout << "    " << m.name << ": diff " << r.diff << ", peak " << r.peak << ", " << juce::String (ms / 2133.0 * 100.0, 1)
                  << "% of real time, latency " << p.getLatencySamples() << std::endl;
    }

    {   // Pitch reports its latency; turning it off removes it.
        MagicDealrAudioProcessor p;
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        p.prepareToPlay (48000.0, 512);
        soloModule (p, ModuleId::pitch, 1.0f);
        const int fixedLatency = p.getLatencySamples();   // saturation + tape+noise, always reported
        run (p, 4);
        expect (p.getLatencySamples() > fixedLatency + 1000, "pitch reports its latency (" + juce::String (p.getLatencySamples()) + ")");
        p.setModuleOn (ModuleId::pitch, false);
        run (p, 20);
        expect (p.getLatencySamples() == fixedLatency, "latency goes back to the fixed " + juce::String (fixedLatency) + " when pitch is off");
    }

    {   // Pitch really transposes: a steady 220 Hz sine comes out near 440 Hz (+12 semitones).
        MagicDealrAudioProcessor p;
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        p.prepareToPlay (48000.0, 512);
        soloModule (p, ModuleId::pitch, 1.0f);
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> b (2, 512);
        std::vector<float> out;
        for (int k = 0; k < 120; ++k)
        {
            for (int s = 0; s < 512; ++s)
                for (int ch = 0; ch < 2; ++ch)
                    b.setSample (ch, s, 0.4f * (float) std::sin (juce::MathConstants<double>::twoPi * 220.0 * (k * 512 + s) / 48000.0));
            p.processBlock (b, midi);
            for (int s = 0; s < 512; ++s) out.push_back (b.getSample (0, s));
        }
        int crossings = 0;
        for (size_t s = 36000; s < 60000; ++s) crossings += (out[s - 1] < 0.0f) != (out[s] < 0.0f) ? 1 : 0;
        const double hz = crossings / 2.0 / (24000.0 / 48000.0);
        expect (hz > 420.0 && hz < 460.0, "pitch +12 gives ~440 Hz (" + juce::String (hz, 1) + " Hz)");
    }

    {   // Reverb keeps ringing after the input stops.
        MagicDealrAudioProcessor p;
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        p.prepareToPlay (48000.0, 512);
        soloModule (p, ModuleId::reverb, 1.0f);
        auto r = run (p, 140, true);
        float tail = 0.0f;
        for (size_t s = 48000; s < 52000; ++s) tail = juce::jmax (tail, std::abs (r.left[s]));
        expect (tail > 1.0e-4f, "reverb tail after 1 s (" + juce::String (tail, 6) + ")");
    }

    {   // Saturation is clean: with a 4987 Hz sine driven hard, almost nothing audible (< 20 kHz) lands between
        // the harmonics (what folds back from just above Nyquist stays in the half-band transition, > 22 kHz).
        for (int satMode : { 0, 2, 3 })
        {
            MagicDealrAudioProcessor p;
            p.setPlayConfigDetails (2, 2, 48000.0, 512);
            p.prepareToPlay (48000.0, 512);
            soloModule (p, ModuleId::saturation, 0.75f);
            p.setParameterValue ("sat_mode", (float) satMode);
            p.setParameterValue ("sat_autogain", 0.0f);
            juce::MidiBuffer midi;
            juce::AudioBuffer<float> b (2, 512);
            std::vector<float> out;
            const double f0 = 4987.0;
            for (int k = 0; k < 80; ++k)
            {
                for (int s = 0; s < 512; ++s)
                    for (int ch = 0; ch < 2; ++ch)
                        b.setSample (ch, s, 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * f0 * (k * 512 + s) / 48000.0));
                p.processBlock (b, midi);
                for (int s = 0; s < 512; ++s) out.push_back (b.getSample (0, s));
            }
            constexpr int order = 15, size = 1 << order;
            juce::dsp::FFT fft (order);
            std::vector<float> data ((size_t) size * 2, 0.0f);
            for (int i = 0; i < size; ++i)
            {
                // 4-term Blackman-Harris (-92 dB sidelobes): the window itself must not look like aliasing.
                const double x = juce::MathConstants<double>::twoPi * i / size;
                const double w = 0.35875 - 0.48829 * std::cos (x) + 0.14128 * std::cos (2 * x) - 0.01168 * std::cos (3 * x);
                data[(size_t) i] = out[out.size() - (size_t) size + (size_t) i] * (float) w;
            }
            fft.performFrequencyOnlyForwardTransform (data.data());
            double harmonic = 0.0, other = 0.0;
            for (int k = 3; k < size / 2; ++k)
            {
                const double f = k * 48000.0 / size;
                if (f > 20000.0) break;                                   // what can be heard
                const double nearest = std::round (f / f0) * f0;
                const bool isHarmonic = nearest > 0.0 && std::abs (f - nearest) < 6.0 * 48000.0 / size;
                const double e = (double) data[(size_t) k] * data[(size_t) k];
                (isHarmonic ? harmonic : other) += e;
            }
            const double aliasDb = 10.0 * std::log10 (other / juce::jmax (1.0e-30, harmonic));
            std::cout << "    saturation mode " << satMode << ": aliasing " << juce::String (aliasDb, 1) << " dB below the harmonics" << std::endl;
            expect (aliasDb < -60.0, "saturation mode " + juce::String (satMode) + " keeps aliasing under -60 dB (" + juce::String (aliasDb, 1) + " dB)");
        }
    }

    {   // Tape magnetisation: quiet material keeps its level, loud material gains odd harmonics.
        MagicDealrAudioProcessor p;
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        p.prepareToPlay (48000.0, 512);
        soloModule (p, ModuleId::tape, 0.8f);
        for (auto id : { "tap_wow", "tap_flutter", "tap_noise" }) p.setParameterValue (id, 0.0f);
        auto level = [&p] (float amp)
        {
            juce::MidiBuffer midi;
            juce::AudioBuffer<float> b (2, 512);
            double inE = 0.0, outE = 0.0;
            for (int k = 0; k < 60; ++k)
            {
                for (int s = 0; s < 512; ++s)
                    for (int ch = 0; ch < 2; ++ch)
                        b.setSample (ch, s, amp * (float) std::sin (juce::MathConstants<double>::twoPi * 500.0 * (k * 512 + s) / 48000.0));
                if (k >= 30) for (int s = 0; s < 512; ++s) inE += (double) b.getSample (0, s) * b.getSample (0, s);
                p.processBlock (b, midi);
                if (k >= 30) for (int s = 0; s < 512; ++s) outE += (double) b.getSample (0, s) * b.getSample (0, s);
            }
            return 10.0 * std::log10 (outE / inE);
        };
        const double quiet = level (0.01f), loud = level (0.9f);
        std::cout << "    tape gain: quiet " << juce::String (quiet, 2) << " dB, loud " << juce::String (loud, 2) << " dB" << std::endl;
        expect (std::abs (quiet) < 4.0, "tape keeps quiet material near unity (" + juce::String (quiet, 2) + " dB)");
        expect (loud < quiet - 0.5, "tape compresses loud material (" + juce::String (loud - quiet, 2) + " dB)");
    }

    if (md::library::available())
    {   // The library is stored as lossless FLAC and reads back at 48 kHz.
        juce::AudioBuffer<float> ir, tex;
        double irRate = 0.0, texRate = 0.0;
        expect (md::library::impulseFile (0).hasFileExtension ("flac") && md::library::readStereo (md::library::impulseFile (0), ir, irRate)
                    && irRate == 48000.0 && ir.getNumSamples() > 1000,
                "library impulse responses are FLAC and load (" + juce::String (ir.getNumSamples()) + " samples)");
        expect (md::library::textureFile (0).hasFileExtension ("flac") && md::library::readStereo (md::library::textureFile (0), tex, texRate)
                    && texRate == 48000.0 && tex.getNumSamples() > 48000,
                "library textures are FLAC and load (" + juce::String (tex.getNumSamples()) + " samples)");
    }

    if (md::library::available())
    {   // Convolution reverb: the library space loads in the background, rings, and sits near the algorithmic level.
        float diffs[2] {}, tails[2] {};
        for (int engineIndex = 0; engineIndex < 2; ++engineIndex)
        {
            MagicDealrAudioProcessor p;
            p.setPlayConfigDetails (2, 2, 48000.0, 512);
            p.prepareToPlay (48000.0, 512);
            soloModule (p, ModuleId::reverb, 1.0f);
            p.setParameterValue ("rev_engine", (float) engineIndex);
            run (p, 4);
            juce::Thread::sleep (900);                     // the IR loader works off the audio thread
            run (p, 4);
            diffs[engineIndex] = run (p, 200).diff;
            auto r = run (p, 140, true);
            for (size_t s = 48000; s < 52000; ++s) tails[engineIndex] = juce::jmax (tails[engineIndex], std::abs (r.left[s]));
        }
        const float ratio = diffs[1] / juce::jmax (1.0e-9f, diffs[0]);
        expect (tails[1] > 1.0e-4f, "convolution reverb rings after 1 s (" + juce::String (tails[1], 6) + ")");
        expect (ratio > 0.5f && ratio < 2.0f, "convolution level close to the algorithmic one (x" + juce::String (ratio, 2) + ")");
        std::cout << "    convolution / algorithmic level: x" << ratio << std::endl;
    }
    else
        std::cout << "    (sound library not found next to the tests: convolution checks skipped)" << std::endl;

    {   // Delay: an impulse comes back after 1/8 dotted at 120 bpm (375 ms).
        MagicDealrAudioProcessor p;
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        p.prepareToPlay (48000.0, 512);
        soloModule (p, ModuleId::delay, 1.0f);
        auto r = run (p, 60, false, true);
        float echo = 0.0f, before = 0.0f;
        for (size_t s = 17000; s < 18500; ++s) echo = juce::jmax (echo, std::abs (r.left[s]));
        for (size_t s = 2000; s < 16000; ++s) before = juce::jmax (before, std::abs (r.left[s]));
        expect (echo > 0.05f && before < 0.01f, "delay echo at 375 ms (" + juce::String (echo, 4) + ", before " + juce::String (before, 4) + ")");
    }

    {   // Every delay mode returns the echo on time, at a sane level, and stays bounded.
        for (int delayMode = 0; delayMode < 6; ++delayMode)
        {
            MagicDealrAudioProcessor p;
            p.setPlayConfigDetails (2, 2, 48000.0, 512);
            p.prepareToPlay (48000.0, 512);
            soloModule (p, ModuleId::delay, 1.0f);
            p.setParameterValue ("dly_mode", (float) delayMode);
            auto r = run (p, 120, false, true);
            float echo = 0.0f, peak = 0.0f;
            for (size_t s = 16500; s < 19500; ++s) echo = juce::jmax (echo, std::abs (r.left[s]));
            for (auto v : r.left) peak = juce::jmax (peak, std::abs (v));
            std::cout << "    delay mode " << delayMode << ": first echo " << juce::String (echo, 3) << ", peak " << juce::String (peak, 3) << std::endl;
            expect (r.finite && peak < 2.0f, "delay mode " + juce::String (delayMode) + " stays bounded");
            expect (echo > 0.02f, "delay mode " + juce::String (delayMode) + " gives an echo at 375 ms (" + juce::String (echo, 3) + ")");
        }
    }

    {   // The BBD compander is transparent in level: a 250 Hz burst comes back near the clean echo's level.
        double levels[2] {};
        for (int k = 0; k < 2; ++k)
        {
            MagicDealrAudioProcessor p;
            p.setPlayConfigDetails (2, 2, 48000.0, 512);
            p.prepareToPlay (48000.0, 512);
            soloModule (p, ModuleId::delay, 1.0f);
            p.setParameterValue ("dly_mode", k == 0 ? 0.0f : 4.0f);
            p.setParameterValue ("dly_feedback", 0.0f);
            juce::MidiBuffer midi;
            juce::AudioBuffer<float> b (2, 512);
            double e = 0.0;
            for (int blk = 0; blk < 60; ++blk)
            {
                for (int s = 0; s < 512; ++s)
                {
                    const int t = blk * 512 + s;
                    const float v = t < 9600 ? 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * 250.0 * t / 48000.0) : 0.0f;
                    b.setSample (0, s, v); b.setSample (1, s, v);
                }
                p.processBlock (b, midi);
                for (int s = 0; s < 512; ++s)
                {
                    const int t = blk * 512 + s;
                    if (t > 18000 + 2400 && t < 18000 + 8000) e += (double) b.getSample (0, s) * b.getSample (0, s);
                }
            }
            levels[k] = 10.0 * std::log10 (e + 1.0e-20);
        }
        const double diffDb = levels[1] - levels[0];
        std::cout << "    BBD echo vs clean echo: " << juce::String (diffDb, 1) << " dB" << std::endl;
        expect (std::abs (diffDb) < 6.0, "BBD echo level within 6 dB of the clean one (" + juce::String (diffDb, 1) + " dB)");
    }

    {   // Rebotes with the seed lock: two runs give the same bounces.
        std::vector<float> outs[2];
        for (int k = 0; k < 2; ++k)
        {
            MagicDealrAudioProcessor p;
            p.setPlayConfigDetails (2, 2, 48000.0, 512);
            p.prepareToPlay (48000.0, 512);
            soloModule (p, ModuleId::rebotes, 0.9f);
            p.setParameterValue ("rbt_lock", 1.0f);
            outs[k] = run (p, 150).left;
        }
        float maxDiff = 0.0f;
        for (size_t s = 0; s < outs[0].size(); ++s) maxDiff = juce::jmax (maxDiff, std::abs (outs[0][s] - outs[1][s]));
        expect (maxDiff < 1.0e-6f, "seed lock repeats the same bounces (diff " + juce::String (maxDiff, 7) + ")");
    }

    {   // Every factory preset makes finite, bounded sound.
        MagicDealrAudioProcessor p;
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        p.prepareToPlay (48000.0, 512);
        p.getPresets().refresh();
        const int n = (int) p.getPresets().getEntries().size();
        expect (n >= 20, "at least 20 factory presets (" + juce::String (n) + ")");
        for (int i = 0; i < n; ++i)
        {
            p.loadPreset (i);
            auto r = run (p, 60);
            expect (r.finite && r.peak < 4.0f, "preset " + p.getPresets().getCurrentName() + " is finite and bounded (peak " + juce::String (r.peak, 3) + ")");
        }
    }

    {   // Everything on at once stays finite and under control.
        MagicDealrAudioProcessor p;
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        p.prepareToPlay (48000.0, 512);
        for (auto& m : moduleTable()) { p.setModuleOn (m.id, true); p.setParameterValue (params::amountId (m.id), 0.7f); }
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        auto r = run (p, 200);
        const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
        expect (r.finite && r.peak < 4.0f, "full chain finite and bounded (peak " + juce::String (r.peak, 3) + ")");
        std::cout << "    full chain: " << juce::String (ms / 2133.0 * 100.0, 1) << "% of real time, latency "
                  << p.getLatencySamples() << std::endl;
    }
}

static void testChamber()
{
    section ("matter chamber (cpu raymarch)");
    md::ui::matter::Scene scene;
    scene.balls[0] = { 0.0f, 0.0f, 0.0f, 0.6f };
    juce::Image img (juce::Image::RGB, 96, 48, true);
    md::ui::matter::renderCpu (scene, img);
    auto bright = [&img] (int x, int y) { return img.getPixelAt (x, y).getPerceivedBrightness(); };
    float maxCentre = 0.0f;
    for (int y = 14; y < 34; ++y) for (int x = 34; x < 62; ++x) maxCentre = juce::jmax (maxCentre, bright (x, y));
    expect (maxCentre > 0.5f, "the mass catches bright highlights (" + juce::String (maxCentre, 3) + ")");
    expect (bright (1, 1) < 0.08f, "the chamber background stays near black (" + juce::String (bright (1, 1), 3) + ")");

    // Every law really reshapes the matter: each one alone changes the picture visibly.
    auto render = [] (const md::ui::matter::Scene& sc)
    {
        juce::Image im (juce::Image::RGB, 192, 96, true);
        md::ui::matter::renderCpu (sc, im);
        return im;
    };
    auto difference = [] (const juce::Image& a, const juce::Image& b)
    {
        double sum = 0.0;
        for (int y = 0; y < a.getHeight(); ++y)
            for (int x = 0; x < a.getWidth(); ++x)
            {
                const auto p = a.getPixelAt (x, y), q = b.getPixelAt (x, y);
                sum += std::abs (p.getFloatRed() - q.getFloatRed()) + std::abs (p.getFloatGreen() - q.getFloatGreen()) + std::abs (p.getFloatBlue() - q.getFloatBlue());
            }
        return (float) (sum / (3.0 * a.getWidth() * a.getHeight()));
    };
    md::ui::matter::Scene neutral;
    neutral.time = 1.3f;   // the boil is mid-cycle
    neutral.balls[0] = { 0.0f, 0.0f, 0.0f, 0.6f };
    neutral.balls[1] = { 0.45f, 0.1f, 0.1f, 0.3f };
    const auto base = render (neutral);
    const std::pair<const char*, std::function<void (md::ui::matter::Scene&)>> laws[] {
        { "saturation bubbles", [] (auto& sc) { sc.bubbles = 1.0f; sc.heat = 1.0f; } },
        { "saturation spikes",  [] (auto& sc) { sc.spikes = 1.0f; sc.heat = 1.0f; } },
        { "saturation facets",  [] (auto& sc) { sc.facets = 0.9f; sc.heat = 1.0f; } },
        { "tape pores",         [] (auto& sc) { sc.pores = 1.0f; } },
        { "tape wow",           [] (auto& sc) { sc.wow = 1.0f; } },
        { "breaker freeze",     [] (auto& sc) { sc.freeze = 1.0f; sc.crystal = 0.55f; } },
        { "breaker half-time",  [] (auto& sc) { sc.laminar = 1.0f; } },
        { "pitch down",         [] (auto& sc) { sc.heavy = 1.0f; } },
        { "reverb mist",        [] (auto& sc) { sc.fog = 1.0f; } },
        { "delay ghosts",       [] (auto& sc) { sc.ghostGlow = 1.0f; sc.ghosts[0] = { 0.5f, 0.1f, 0.5f, 0.5f }; } },
        { "sparkless shards",   [] (auto& sc) { sc.shards[0] = { 1.2f, 0.3f, 0.0f, 0.25f }; sc.shardRot[0] = { 1.0f, 0.0f, 1.0f, 0.0f }; } },
        { "wider bridge",       [] (auto& sc) { sc.poles[0] = { -1.0f, 0.0f, 0.0f, 0.4f }; sc.poles[1] = { 1.0f, 0.0f, 0.0f, 0.4f };
                                                sc.balls[2] = sc.poles[0]; sc.balls[3] = sc.poles[1]; sc.bridge = 0.12f; } },
    };
    for (auto& [name, apply] : laws)
    {
        auto sc = neutral;
        apply (sc);
        const float d = difference (base, render (sc));
        std::cout << "    " << name << ": " << juce::String (d, 4) << std::endl;
        expect (d > 0.003f, juce::String (name) + " changes the matter (" + juce::String (d, 4) + ")");
    }

    // An effect's colour goes into the glass: a red effect makes the mass redder than blue.
    auto coloured = neutral;
    coloured.fx[1] = { 1.0f, 0.05f, 0.05f, 1.0f };
    coloured.fxMix[0] = 1.0f; coloured.fxMix[1] = 0.05f; coloured.fxMix[2] = 0.05f;
    coloured.fxPresence = 1.0f;
    const auto red = render (coloured);
    float r = 0.0f, b = 0.0f;
    for (int y = 28; y < 68; ++y) for (int x = 68; x < 124; ++x) { r += red.getPixelAt (x, y).getFloatRed(); b += red.getPixelAt (x, y).getFloatBlue(); }
    expect (r > b * 1.3f, "the effect's colour tints the matter (red " + juce::String (r, 1) + ", blue " + juce::String (b, 1) + ")");

    // The living mass: the spectrum decides its material and weight, the level its volume.
    {
        auto run = [] (md::ui::MatterVisualizer::Inputs in, float fragment = 0.0f)
        {
            auto v = std::make_unique<md::ui::MatterVisualizer>();
            v->setSize (600, 300);
            v->getInputs = [in] { return in; };
            md::ui::MatterVisualizer::Physics ph;
            ph.fragment = fragment;
            v->setPhysics (ph);
            v->advance (4.0, 240);
            const auto& sc = v->getScene();
            float y = 0.0f, r = 0.0f, spread = 0.0f;
            for (int i = 0; i < md::ui::matter::ball::clusterSize; ++i) { y += sc.balls[(size_t) i][1]; r += sc.balls[(size_t) i][3]; }
            y /= md::ui::matter::ball::clusterSize; r /= md::ui::matter::ball::clusterSize;
            for (int i = 0; i < md::ui::matter::ball::clusterSize; ++i)
                spread = juce::jmax (spread, std::abs (sc.balls[(size_t) i][0]) + std::abs (sc.balls[(size_t) i][2]));
            struct R { float brightness, y, radius, spread; };
            return R { sc.brightness, y, r, spread };
        };
        const auto sub = run ({ 0.8f, 0.2f, 0.02f, 0.6f, 0.6f, 0.6f });
        const auto hiss = run ({ 0.05f, 0.25f, 0.6f, 0.6f, 0.6f, 0.6f });
        const auto quiet = run ({ 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f });
        const auto broken = run ({ 0.3f, 0.4f, 0.2f, 0.6f, 0.6f, 0.6f }, 1.0f);
        const auto whole = run ({ 0.3f, 0.4f, 0.2f, 0.6f, 0.6f, 0.6f }, 0.0f);
        expect (sub.brightness < 0.25f && hiss.brightness > 0.75f, "sub turns the matter to obsidian, air to ghost white ("
                + juce::String (sub.brightness, 2) + " / " + juce::String (hiss.brightness, 2) + ")");
        expect (sub.y < hiss.y - 0.2f, "sub-heavy matter sinks, bright matter floats (" + juce::String (sub.y, 2) + " / " + juce::String (hiss.y, 2) + ")");
        expect (quiet.radius < sub.radius * 0.6f, "silence contracts the mass (" + juce::String (quiet.radius, 2) + " vs " + juce::String (sub.radius, 2) + ")");
        expect (broken.spread > whole.spread * 1.4f, "fragmentation pulls the cluster apart (" + juce::String (broken.spread, 2) + " vs " + juce::String (whole.spread, 2) + ")");
    }

    // The material follows the input: with saturation, delay, reverb and wider on, the difference
    // between a sub and a bright sound keeps at least 70 % of what it is without effects.
    // Measured on the matter pixels only, averaged over 10 frames (the matter moves).
    {
        using In = md::ui::MatterVisualizer::Inputs;
        auto measure = [] (In in, bool effects)
        {
            auto v = std::make_unique<md::ui::MatterVisualizer>();
            v->setSize (600, 300);
            v->getInputs = [in] { return in; };
            md::ui::MatterVisualizer::Physics ph;
            if (effects)   // the four effects at their defaults, as the editor maps them
            {
                ph.heat = 0.5f; ph.ghosts = 0.6f; ph.echoes = 0.4f; ph.fog = 0.6f; ph.polarity = 0.5f;
                for (auto id : { ModuleId::saturation, ModuleId::delay, ModuleId::reverb, ModuleId::wider })
                    ph.colourAmount[(size_t) id] = 0.5f;
                ph.slot[(size_t) ModuleId::delay] = 1; ph.slot[(size_t) ModuleId::reverb] = 2; ph.slot[(size_t) ModuleId::wider] = 3;
            }
            v->setPhysics (ph);
            v->advance (3.0, 180);
            double sum = 0.0;
            for (int frame = 0; frame < 10; ++frame)
            {
                v->advance (0.3, 18);
                juce::Image im (juce::Image::RGB, 160, 80, true);
                md::ui::matter::MatterStats stats;
                md::ui::matter::renderCpu (v->getScene(), im, &stats);
                sum += stats.mean();
            }
            return sum / 10.0;
        };
        // Bands measured on the snapshot tool's test signals: clean, and after the four effects.
        auto with = [] (std::array<float, 4> out, std::array<float, 4> input)
        {
            In in { out[0], out[1], out[2], out[3], out[3], out[3] };
            in.inLow = input[0]; in.inMid = input[1]; in.inHigh = input[2]; in.inLevel = input[3];
            return in;
        };
        const std::array<float, 4> subClean { 0.72f, 0.41f, 0.02f, 0.65f }, brightClean { 0.09f, 0.32f, 0.46f, 0.28f };
        const std::array<float, 4> subFx { 0.83f, 0.83f, 0.10f, 0.83f }, brightFx { 0.21f, 0.48f, 0.66f, 0.44f };
        const double clean = measure (with (brightClean, brightClean), false) - measure (with (subClean, subClean), false);
        const double fx = measure (with (brightFx, brightClean), true) - measure (with (subFx, subClean), true);
        const double kept = clean > 0.0 ? fx / clean : 0.0;
        std::cout << "    sub / bright difference kept with four effects: " << juce::String (kept * 100.0, 0) << "%" << std::endl;
        expect (kept >= 0.7, "with four effects a sub stays darker than a bright sound (" + juce::String (kept * 100.0, 0) + "% of the clean difference, need 70 %)");
    }

    // Ten distinct colours (contrast on every skin is checked by tools/palette_check.py).
    for (int i = 0; i < md::numModules; ++i)
        for (int j = i + 1; j < md::numModules; ++j)
            expect (md::ui::fxcolours::glow ((md::ModuleId) i) != md::ui::fxcolours::glow ((md::ModuleId) j), "each effect has its own colour");
}

static void testGlobalMixLatency()
{
    section ("global mix stays aligned with the chain latency");
    // A module with latency and its own mix at 0 only delays the signal; with the global mix at 50 %,
    // any frequency where dry and wet are out of phase would cancel if the dry were not delayed too.
    struct Case { const char* key; double lat; };
    for (auto c : { Case { "sat", 65.0 }, Case { "tap", 349.0 } })
        for (int block : { 512, 1000 })
            for (double mult : { 0.5, 1.0, 1.5 })
            {
                const double f = mult * 48000.0 / c.lat;
                auto level = [&] (float mix)
                {
                    MagicDealrAudioProcessor p;
                    p.setPlayConfigDetails (2, 2, 48000.0, block);
                    p.prepareToPlay (48000.0, block);
                    p.setParameterValue (juce::String (c.key) + "_on", 1.0f);
                    p.setParameterValue (juce::String (c.key) + "_mix", 0.0f);
                    if (juce::String (c.key) == "tap") p.setParameterValue ("tap_noise", 0.0f);
                    p.setParameterValue (params::limiter, 0.0f);
                    p.setParameterValue (params::mix, mix);
                    juce::AudioBuffer<float> b (2, block);
                    juce::MidiBuffer midi;
                    double acc = 0.0; long n = 0, count = 0;
                    for (int k = 0; k < 96000 / block; ++k)
                    {
                        for (int i = 0; i < block; ++i, ++n)
                        {
                            const float v = (float) (0.2 * std::sin (juce::MathConstants<double>::twoPi * f * (double) n / 48000.0));
                            b.setSample (0, i, v); b.setSample (1, i, v);
                        }
                        p.processBlock (b, midi);
                        if (k > 48000 / block)
                            for (int i = 0; i < block; ++i) { acc += (double) b.getSample (0, i) * b.getSample (0, i); ++count; }
                    }
                    return std::sqrt (acc / (double) count);
                };
                const double db = 20.0 * std::log10 (level (0.5f) / level (1.0f) + 1.0e-12);
                expect (std::abs (db) < 0.1, juce::String (c.key) + " at " + juce::String (f, 1) + " Hz, block " + juce::String (block)
                                                + ": mix 50 % within 0.1 dB of 100 % (" + juce::String (db, 3) + " dB)");
            }
}

static void testFixedLatency()
{
    section ("saturation and tape+noise keep a fixed latency");
    // Switching them on or off while a tone plays must not change the latency nor jump in time.
    for (const char* key : { "sat", "tap" })
    {
        MagicDealrAudioProcessor p;
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        p.prepareToPlay (48000.0, 512);
        p.setParameterValue (juce::String (key) + "_mix", 0.0f);
        p.setParameterValue ("tap_noise", 0.0f);
        p.setParameterValue (params::limiter, 0.0f);
        const int before = p.getLatencySamples();
        juce::AudioBuffer<float> b (2, 512);
        juce::MidiBuffer midi;
        long n = 0; float prev = 0.0f, steady = 0.0f, switching = 0.0f; int during = -1;
        for (int k = 0; k < 400; ++k)
        {
            if (k == 150) p.setParameterValue (juce::String (key) + "_on", 1.0f);
            if (k == 300) p.setParameterValue (juce::String (key) + "_on", 0.0f);
            for (int i = 0; i < 512; ++i, ++n)
            {
                const float v = (float) (0.5 * std::sin (juce::MathConstants<double>::twoPi * 97.0 * (double) n / 48000.0));
                b.setSample (0, i, v); b.setSample (1, i, v);
            }
            p.processBlock (b, midi);
            if (k == 200) during = p.getLatencySamples();
            for (int i = 0; i < 512; ++i)
            {
                const float d = std::abs (b.getSample (0, i) - prev);
                prev = b.getSample (0, i);
                if (k > 20 && k < 140) steady = juce::jmax (steady, d);
                else if (k >= 150) switching = juce::jmax (switching, d);
            }
        }
        expect (before == during && during == p.getLatencySamples(), juce::String (key) + ": latency stays " + juce::String (before)
                                                                    + " (on: " + juce::String (during) + ")");
        expect (switching < steady * 1.05f, juce::String (key) + ": no jump when switched (" + juce::String (switching, 4) + " vs " + juce::String (steady, 4) + ")");
    }
}

static void testCardOnStates()
{
    section ("selecting an effect never switches another one on or off");
    // The panel's "activo" button is re-attached to the selected effect's on parameter. The old
    // attachment must be gone before the new one pushes its value into the button, or it writes
    // that value into the previously selected effect.
    MagicDealrAudioProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    for (int i = 0; i < numModules; ++i) p.setModuleOn ((ModuleId) i, false);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    auto* editor = dynamic_cast<MagicDealrAudioProcessorEditor*> (ed.get());
    expect (editor != nullptr, "the editor opens");
    if (editor == nullptr) return;
    const auto a = ModuleId::saturation, b = ModuleId::delay;

    // Case 1: A selected, B switched on, then B selected: A must stay off.
    editor->selectModule (a);
    p.setModuleOn (b, true);
    editor->selectModule (b);
    expect (! p.isModuleOn (a), "selecting an effect that is on leaves the previous one off");
    expect (p.isModuleOn (b), "the selected effect keeps its own state (on)");

    // Case 2: A selected and switched on, then B (off) selected: A must stay on.
    p.setModuleOn (b, false);
    editor->selectModule (a);
    p.setModuleOn (a, true);
    editor->selectModule (b);
    expect (p.isModuleOn (a), "selecting an effect that is off leaves the previous one on");
    expect (! p.isModuleOn (b), "the selected effect keeps its own state (off)");

    // Every pair, both ways: nothing but the clicked effect ever changes.
    for (int i = 0; i < numModules; ++i)
        for (int j = 0; j < numModules; ++j)
        {
            if (i == j) continue;
            for (int k = 0; k < numModules; ++k) p.setModuleOn ((ModuleId) k, k % 3 == 0);
            editor->selectModule ((ModuleId) i);
            editor->selectModule ((ModuleId) j);
            bool same = true;
            for (int k = 0; k < numModules; ++k) same = same && p.isModuleOn ((ModuleId) k) == (k % 3 == 0);
            expect (same, "selecting " + juce::String (i) + " then " + juce::String (j) + " changes no on/off state");
        }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    std::cout << "Magic Dealr DSP tests" << std::endl;
    testOrder();
    testChain();
    testLimiterAndBands();
    testProcessor();
    testEffects();
    testGlobalMixLatency();
    testFixedLatency();
    testCardOnStates();
    testChamber();
    std::cout << checks - failures << " / " << checks << " checks passed" << std::endl;
    return failures == 0 ? 0 : 1;
}
