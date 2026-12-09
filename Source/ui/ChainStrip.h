#pragma once

#include "../PluginProcessor.h"
#include "CustomLookAndFeel.h"

namespace md::ui
{

/** One effect card, framed by a glossy 1.5 px rim in the effect's own colour: on/off light, name and group, a mini amount knob (with the macro ring),
    a lock glyph when the dice can't touch it, its place in the chain (01..10) and a grip on hover.
    Two separate signals: ON = the rim glows in the effect's colour and the light is lit;
    SELECTED (open in the panel) = the card is pressed in, framed by a neutral focus ring, with a tab
    underneath pointing to the panel. Click selects, hold and drag reorders. */
class ModuleCard : public juce::Component, public juce::SettableTooltipClient
{
public:
    ModuleCard (MagicDealrAudioProcessor& processor, ModuleId id);

    ModuleId getId() const noexcept { return id; }
    void setSelected (bool s) { if (s != selected) { selected = s; if (! isShowing()) selGlow = s ? 1.0f : 0.0f; repaint(); } }
    bool isSelected() const noexcept { return selected; }
    void refresh();                 // on state / lock / effective amount (30 Hz from the editor)
    void updateModRing();           // the macro ring, from the knob and the macros, without lag
    void pop() { popAmount = 1.0f; }
    void startFlip (float delaySeconds) { flipDelay = delaySeconds; flipPhase = 0.0f; flipping = true; }
    bool animate (float dt);        // returns true while something moves

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { hovered = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hovered = false; repaint(); }

    /** Position in the chain (0 = first): shown as 01..10 on the card. */
    void setSlot (int s) { if (s != slot) { slot = s; repaint(); } }

    std::function<void (ModuleId)> onSelect;
    std::function<void (ModuleCard&)> onDragStart;
    std::function<void (ModuleCard&, juce::Point<int> posInParent)> onDragMove;
    std::function<void (ModuleCard&)> onDragEnd;

    // Animated position, driven by the strip.
    juce::Point<float> animPos, targetPos;
    bool dragging = false;

private:
    juce::Rectangle<float> ledArea() const;
    void drawGlossyEdge (juce::Graphics&, juce::Rectangle<float> r, float radius, juce::Colour hue, float lit, bool lightSkin);
    void showMenu();

    MagicDealrAudioProcessor& processor;
    const ModuleId id;
    juce::Slider amount;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> amountAttachment;

    bool selected = false, on = false, locked = false, pressedOnLed = false, dragStarted = false, hovered = false;
    int slot = -1;
    float popAmount = 0.0f, glow = 0.0f, selGlow = 0.0f, shownAmount = 0.0f;
    float flipPhase = 1.0f, flipDelay = 0.0f;
    bool flipping = false;
    juce::Point<int> grabOffset;
};

/** The ten cards in two rows of five, in chain order. Cards slide when the order changes and
    make room while one is dragged; dropping a card commits the new order to the processor. */
class ChainStrip : public juce::Component
{
public:
    explicit ChainStrip (MagicDealrAudioProcessor& processor);
    ~ChainStrip() override;

    void setOrder (const std::array<int, numModules>& order, bool animate = true);
    void setSelected (ModuleId id);
    void refresh();
    /** 3D flip of every card, left to right (preset change). */
    void flipAll();
    ModuleCard& card (ModuleId id) { return *cards[(size_t) id]; }

    void resized() override;

    std::function<void (ModuleId)> onSelect;

    static constexpr int columns = 5, cardHeight = 56, rowGap = 10, columnGap = 16;

private:
    juce::Rectangle<int> slotBounds (int slot) const;
    int slotAt (juce::Point<int> p) const;
    void layoutTargets (const std::array<int, numModules>& order);
    void tick (double now);

    MagicDealrAudioProcessor& processor;
    std::array<std::unique_ptr<ModuleCard>, numModules> cards;
    std::array<int, numModules> order {};
    std::array<int, numModules> preview {};
    int dragFromSlot = -1, dragHoverSlot = -1;
    std::unique_ptr<juce::VBlankAttachment> vblank;
    double lastTime = -1.0;
    bool placed = false;
};

} // namespace md::ui
