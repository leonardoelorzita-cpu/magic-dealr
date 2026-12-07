// Developer tool: renders the Magic Dealr editor to PNG, headlessly, with audio flowing so the Matter Chamber moves.
// Usage: MagicDealrSnapshot <out.png> [--skin N] [--preset N] [--select N] [--quiet] [--scale S] [--more]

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
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);

    // A bass note, a mid chord and some air, so every band of the chamber has something to show.
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    juce::Random rnd (3);
    const bool quiet = args.contains ("--quiet");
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
                buf.setSample (ch, i, quiet ? 0.0f : (float) (0.4 * std::sin (juce::MathConstants<double>::twoPi * 55.0 * t) * std::exp (-std::fmod (t, 0.25) * 6.0)
                                                             + 0.18 * std::sin (juce::MathConstants<double>::twoPi * 440.0 * t)
                                                             + 0.08 * (rnd.nextFloat() * 2.0f - 1.0f)));
            }
        proc.processBlock (buf, midi);
        editor->updatePhysics();
        editor->getChamber().advance (0.05, 3);
    }

    auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
    out.deleteFile();
    juce::FileOutputStream stream (out);
    juce::PNGImageFormat png;
    if (! stream.openedOk() || ! png.writeImageToStream (image, stream)) { std::cout << "could not write " << out.getFullPathName() << std::endl; return 1; }
    std::cout << "wrote " << out.getFullPathName() << std::endl;
    return 0;
}
