#pragma once

#include "../PluginProcessor.h"
#include "CustomLookAndFeel.h"

namespace md::ui
{

/** The signal flow at a glance: ten dots in chain order on a line from input to output, each in its
    effect's colour (lit when on), the open one ringed. Drag a dot sideways to move that effect in the
    chain, click it to open it, and the "orden" button applies ready-made orders of the groups
    (movement / color / space; wider always closes the chain). */
class SignalFlow : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit SignalFlow (MagicDealrAudioProcessor& processor);

    void refresh();                       // 30 Hz from the editor
    void setSelected (ModuleId id) { if (id != selected) { selected = id; repaint(); } }
    std::function<void (ModuleId)> onSelect;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    /** The ready-made group orders (also used by the tests). */
    static std::array<int, numModules> orderForGroups (const std::array<int, numModules>& current, const std::array<Group, 3>& groups);

private:
    float slotX (int slot) const;
    int slotAt (float x) const;
    void showOrderMenu();

    MagicDealrAudioProcessor& processor;
    std::array<int, numModules> order {}, shownOrder {};
    std::array<bool, numModules> on {};
    ModuleId selected = ModuleId::rebotes;
    juce::Rectangle<float> line, button;
    int hoverSlot = -1, dragSlot = -1, dropSlot = -1;
    float dragX = 0.0f;
    bool dragMoved = false;
};

} // namespace md::ui
