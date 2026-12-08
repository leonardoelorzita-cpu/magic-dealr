// Developer tool: renders the Magic Dealr editor to PNG, headlessly, with audio flowing so the Matter Chamber moves.
// Usage: MagicDealrSnapshot <out.png> [--skin N] [--preset N] [--select N] [--quiet] [--scale S] [--more]
//                            [--set paramId=value ...]   (real values, e.g. --set sat_on=1 --set sat_mode=3)
//                            [--chamber]                 (writes only the Matter Chamber)
//                            [--scene file.json]         (also writes the chamber's shader uniforms)
//                            [--tone sub|bright]         (test signal: 808-like sub hits, or hats and air)

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <iostream>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;

    juce::StringArray args;
    for (int i = 1; i < argc; ++i) args.add (argv[i]);
    auto argValue = [&args] (const juce::String& flag) { const int i = args.indexOf (flag); return i >= 0 && i + 1 < args.size() ? args[i + 1] : juce::String(); };

    const auto out = juce::File::getCurrentWorkingDirectory().getChildFile (args.isEmpty() ? "snapshot.png" : args[0]);
    if (argValue ("--skin").isNotEmpty()) md::ui::skins::apply (argValue ("--skin").getIntValue());

    MagicDealrAudioProcessor proc;
    proc.setPlayConfigDetails (2, 2, 48000.0, 512);
    proc.prepareToPlay (48000.0, 512);
    if (argValue ("--preset").isNotEmpty()) proc.loadPreset (argValue ("--preset").getIntValue());
    for (int i = 0; i + 1 < args.size(); ++i)
    {
        if (args[i] != "--set") continue;
        const auto id = args[i + 1].upToFirstOccurrenceOf ("=", false, false);
        const float v = args[i + 1].fromFirstOccurrenceOf ("=", false, false).getFloatValue();
        if (auto* param = proc.getState().getParameter (id)) param->setValueNotifyingHost (param->convertTo0to1 (v));
        else std::cout << "unknown parameter " << id << std::endl;
    }
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);

    // A bass note, a mid chord and some air, so every band of the chamber has something to show.
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    juce::Random rnd (3);
    const bool quiet = args.contains ("--quiet");
    const juce::String tone = argValue ("--tone");      // "", "sub" or "bright"
    double hp = 0.0, prevNoise = 0.0;
    for (int b = 0; b < 60; ++b)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 512; ++i)
            {
                const double t = (b * 512 + i) / 48000.0;
                const float v = quiet ? 0.0f
                                      : (float) (0.45 * std::sin (juce::MathConstants<double>::twoPi * 55.0 * t)
                                                 + 0.18 * std::sin (juce::MathConstants<double>::twoPi * 440.0 * t)
                                                 + 0.12 * std::sin (juce::MathConstants<double>::twoPi * 660.0 * t)
                                                 + 0.10 * (rnd.nextFloat() * 2.0f - 1.0f));
                buf.setSample (ch, i, v);
            }
        proc.processBlock (buf, midi);
    }

    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    auto* editor = dynamic_cast<MagicDealrAudioProcessorEditor*> (ed.get());
    if (editor == nullptr) { std::cout << "no editor" << std::endl; return 1; }

    const float scale = argValue ("--scale").isNotEmpty() ? argValue ("--scale").getFloatValue() : 1.0f;
    editor->setSize (juce::roundToInt (MagicDealrAudioProcessorEditor::baseWidth * scale),
                     juce::roundToInt (MagicDealrAudioProcessorEditor::baseHeight * scale));
    if (argValue ("--select").isNotEmpty()) editor->selectModule ((md::ModuleId) argValue ("--select").getIntValue());
    editor->refreshAll();
    if (args.contains ("--more")) editor->getModulePanel().setMorePage (true);
    // Keep the audio running while the chamber's physics moves, so droplets and sparks are caught mid-flight.
    for (int k = 0; k < 50; ++k)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 512; ++i)
            {
                const double t = ((60 + k) * 512 + i) / 48000.0;
                const double stereo = ch == 0 ? 1.0 : 0.55 + 0.45 * std::sin (t * 3.0);   // left and right differ
                double v = 0.4 * std::sin (juce::MathConstants<double>::twoPi * 55.0 * t) * std::exp (-std::fmod (t, 0.25) * 6.0)
                         + 0.18 * std::sin (juce::MathConstants<double>::twoPi * 440.0 * t) + 0.08 * (rnd.nextFloat() * 2.0f - 1.0f);
                if (tone == "sub")         // 808-like sub hits
                    v = 0.8 * std::sin (juce::MathConstants<double>::twoPi * 45.0 * t) * std::exp (-std::fmod (t, 0.5) * 3.0);
                else if (tone == "bright") // hats and air
                {
                    hp = 0.6 * hp + 0.6 * (rnd.nextFloat() * 2.0f - 1.0f) - 0.6 * prevNoise;
                    prevNoise = rnd.nextFloat() * 2.0f - 1.0f;
                    v = 0.5 * hp * std::exp (-std::fmod (t, 0.125) * 18.0) + 0.06 * std::sin (juce::MathConstants<double>::twoPi * 7000.0 * t);
                }
                buf.setSample (ch, i, quiet ? 0.0f : (float) (stereo * v));
            }
        proc.processBlock (buf, midi);
        editor->updatePhysics();
        editor->getChamber().advance (0.05, 3);
    }

    auto& chamber = editor->getChamber();
    if (argValue ("--scene").isNotEmpty())
    {
        // The chamber's uniforms as JSON, to render the GLSL shader elsewhere and compare it with the CPU.
        const auto& sc = chamber.getScene();
        auto arr = [] (const float* v, int n) { juce::Array<juce::var> a; for (int i = 0; i < n; ++i) a.add (v[i]); return juce::var (a); };
        auto vecs = [&arr] (const auto& list) { juce::Array<juce::var> a; for (auto& v : list) a.add (arr (v.data(), 4)); return juce::var (a); };
        auto* o = new juce::DynamicObject();
        o->setProperty ("w", chamber.getWidth() * 2); o->setProperty ("h", chamber.getHeight() * 2);
        o->setProperty ("uTime", sc.time);
        o->setProperty ("uAccent", arr (sc.accent, 3));
        const float bands[] { sc.low, sc.mid, sc.high, sc.level }, surf[] { sc.bubbles, sc.spikes, sc.facets, sc.pores },
                    surf2[] { sc.crystal, sc.frost, sc.tension, sc.wow }, air[] { sc.fog, sc.iridescence, sc.squash, sc.sway },
                    flow[] { sc.freeze, sc.laminar, sc.reverse, sc.mistFrozen }, grav[] { sc.heavy, sc.light, sc.bridge, sc.ghostGlow },
                    fxMix[] { sc.fxMix[0], sc.fxMix[1], sc.fxMix[2], sc.fxPresence };
        o->setProperty ("uBands", arr (bands, 4)); o->setProperty ("uSurf", arr (surf, 4)); o->setProperty ("uSurf2", arr (surf2, 4));
        o->setProperty ("uAir", arr (air, 4)); o->setProperty ("uFlow", arr (flow, 4)); o->setProperty ("uGrav", arr (grav, 4));
        const float counts[] { (float) sc.ballCount, (float) sc.shardCount, (float) sc.ghostCount, (float) sc.sparkCount };
        o->setProperty ("uCounts", arr (counts, 4)); o->setProperty ("uPoles", vecs (sc.poles));
        o->setProperty ("uHeat", sc.heat); o->setProperty ("uQuality", sc.quality);
        const float matterU[] { sc.brightness, sc.warp, 0.0f, 0.0f };
        o->setProperty ("uMatter", arr (matterU, 4)); o->setProperty ("uK", sc.smoothK);
        o->setProperty ("uBalls", vecs (sc.balls)); o->setProperty ("uBallShape", vecs (sc.ballShape)); o->setProperty ("uBallCol", vecs (sc.ballColour));
        o->setProperty ("uShards", vecs (sc.shards)); o->setProperty ("uShardRot", vecs (sc.shardRot)); o->setProperty ("uGhosts", vecs (sc.ghosts));
        o->setProperty ("uSparks", vecs (sc.sparks)); o->setProperty ("uSparkCol", vecs (sc.sparkColour));
        o->setProperty ("uFx", vecs (sc.fx)); o->setProperty ("uFxLayer", arr (sc.fxLayer.data(), md::ui::matter::numFx));
        o->setProperty ("uFxMix", arr (fxMix, 4));
        o->setProperty ("uGhostCol", arr (sc.ghostColour, 3)); o->setProperty ("uMistCol", arr (sc.mistColour, 3)); o->setProperty ("uShardCol", arr (sc.shardColour, 3));
        o->setProperty ("shader", juce::String (md::ui::matter::fragmentShader()));
        juce::File::getCurrentWorkingDirectory().getChildFile (argValue ("--scene")).replaceWithText (juce::JSON::toString (juce::var (o)));
    }
    auto image = args.contains ("--chamber") ? chamber.createComponentSnapshot (chamber.getLocalBounds(), true, 2.0f)
                                             : editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
    out.deleteFile();
    juce::FileOutputStream stream (out);
    juce::PNGImageFormat png;
    if (! stream.openedOk() || ! png.writeImageToStream (image, stream)) { std::cout << "could not write " << out.getFullPathName() << std::endl; return 1; }
    std::cout << "wrote " << out.getFullPathName() << std::endl;
    return 0;
}
