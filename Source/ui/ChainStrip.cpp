#include "ChainStrip.h"
#include "../Text.h"
#include "Widgets.h"
#include "FxColours.h"
#include "DepthPainter.h"

namespace md::ui
{

namespace
{
    constexpr int shadowPad = 8;   // room around each card for its shadow (the cards cast their own: they move)

    juce::Font cardFont (juce::Component& c, float h, CustomLookAndFeel::Weight w)
    {
        if (auto* l = dynamic_cast<CustomLookAndFeel*> (&c.getLookAndFeel())) return l->font (h, w);
        return juce::Font (juce::FontOptions (h));
    }
}

//==============================================================================
ModuleCard::ModuleCard (MagicDealrAudioProcessor& p, ModuleId moduleId)
    : processor (p), id (moduleId)
{
    amount.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    amount.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    amount.setRotaryParameters (-2.35f, 2.35f, true);
    amount.setMouseDragSensitivity (180);
    amount.setTooltip ("cantidad");
    amount.getProperties().set ("tint", true);   // the mini knob's ring takes the effect's colour
    addAndMakeVisible (amount);
    amountAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processor.getState(), params::amountId (id), amount);
    if (auto* param = processor.getState().getParameter (params::amountId (id)))
        amount.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    // The macro ring is recomputed with the knob, in the same repaint: it never trails behind.
    amount.onValueChange = [this] { updateModRing(); };

    setTooltip (utf8 (info (id).description) + "\nclic: abrir  ·  mantén y arrastra: reordenar  ·  luz: encender/apagar  ·  clic derecho: más"_u);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    refresh();
}

juce::Rectangle<float> ModuleCard::ledArea() const
{
    auto r = getLocalBounds().toFloat().reduced ((float) shadowPad);
    return juce::Rectangle<float> (12.0f, 12.0f).withCentre ({ r.getX() + 20.0f, r.getCentreY() });
}

void ModuleCard::resized()
{
    auto r = getLocalBounds().reduced (shadowPad);
    amount.setBounds (r.removeFromRight (54).withSizeKeepingCentre (54, 54).translated (2, 0));
}

void ModuleCard::updateModRing()
{
    const float knob = (float) amount.getValue();
    const float target = processor.isModuleOn (id) ? processor.computeEffectiveAmount (id, knob) : knob;
    auto& props = amount.getProperties();
    if (! props.contains ("mod") || std::abs ((float) props["mod"] - target) > 1.0e-4f)
    {
        props.set ("mod", target);
        amount.repaint();
    }
}

void ModuleCard::refresh()
{
    const bool nowOn = processor.isModuleOn (id);
    const bool nowLocked = processor.isLocked (id);
    const float eff = processor.getEffectiveAmount (id);
    if (std::abs (eff - shownAmount) > 0.01f) { shownAmount = eff; repaint(); }
    amount.getProperties().set ("tintColour", (juce::int64) fxcolours::glow (id).getARGB());   // light: always the luminous tone

    updateModRing();   // macros may have moved

    if (! isShowing())   // off screen (snapshot tool): no animation, show the final state
    {
        glow = nowOn ? 1.0f : 0.0f;
        selGlow = selected ? 1.0f : 0.0f;
        updateKnobDepth();
    }

    if (nowOn != on || nowLocked != locked)
    {
        if (nowOn != on) pop();
        on = nowOn;
        locked = nowLocked;
        repaint();
    }
}

bool ModuleCard::animate (float dt)
{
    bool moving = false;

    if (popAmount > 0.0f)
    {
        popAmount = juce::jmax (0.0f, popAmount - dt * 4.0f);
        moving = true;
    }

    const float glowTarget = on ? 1.0f : 0.0f;
    if (std::abs (glow - glowTarget) > 0.002f)
    {
        glow += (glowTarget - glow) * (1.0f - std::exp (-dt * 10.0f));
        moving = true;
    }

    const float selTarget = selected ? 1.0f : 0.0f;
    if (std::abs (selGlow - selTarget) > 0.002f)
    {
        selGlow += (selTarget - selGlow) * (1.0f - std::exp (-dt * 12.0f));
        moving = true;
    }

    if (flipping)
    {
        if (flipDelay > 0.0f) flipDelay -= dt;
        else flipPhase += dt / 0.42f;

        if (flipPhase >= 1.0f)
        {
            flipping = false;
            flipPhase = 1.0f;
            setTransform ({});
        }
        else
        {
            const float sx = juce::jmax (0.03f, std::abs (std::cos (juce::MathConstants<float>::pi * flipPhase)));
            const auto c = getBounds().toFloat().getCentre();
            setTransform (juce::AffineTransform::scale (sx, 1.0f, c.x, c.y));
        }
        moving = true;
    }

    updateKnobDepth();
    if (moving) repaint();
    return moving;
}

// The card is an effect cartridge standing in the bay: a moulded keycap (Z2) with the effect's light pipe on its
// left edge, its on/off LED, the name printed on the cap and the amount knob in its light ring.
// ON = the LED and the light pipe light up in the effect's colour (brighter the harder it works).
// SELECTED (open in the panel) = the cartridge is pressed in (Z3: it drops, its shadow shrinks) and the tab
// under it lights. Dragging lifts it off the bay (bigger, softer shadow).
float ModuleCard::travel() const
{
    return dragging ? 0.0f : juce::jlimit (0.0f, 1.0f, selGlow);
}

void ModuleCard::updateKnobDepth()
{
    // The knob is mounted on the cap: it goes down with it.
    const float y = travel() * theme::keycap::travel;
    if (std::abs (y - knobDepth) > 0.05f)
    {
        knobDepth = y;
        amount.setTransform (juce::AffineTransform::translation (0.0f, y));
    }
}

void ModuleCard::paint (juce::Graphics& g)
{
    const auto& m = theme::materials();
    using DP = DepthPainter;
    const auto body = getLocalBounds().toFloat().reduced ((float) shadowPad);
    const float radius = theme::keycap::radius + 3.0f;
    const auto shape = DP::rounded (body, radius);
    const float t = travel();
    const auto hue = fxcolours::glow (id);   // emitted light: the luminous tone on every edition

    // How hard the effect works, as light.
    const float lit = juce::jlimit (0.0f, 1.0f, glow * (0.62f + 0.38f * juce::jlimit (0.0f, 1.0f, shownAmount)));

    // Shadow on the bay floor (inside the card's own margin).
    if (dragging)       DP::drawShadow (g, shape, { theme::card::liftedAmbient, theme::card::liftedContact });
    else if (t > 0.5f)  DP::drawShadow (g, shape, { theme::z::pressedAmbient, theme::z::pressedContact });
    else                DP::drawShadow (g, shape, { theme::card::ambient, theme::card::contact }, hovered ? theme::z::hoverLift : 1.0f);
    if (lit > 0.01f)    DP::drawGlow (g, shape, hue, 0.35f * lit);

    DP::drawKeycap (g, body, radius, { m.keyCap, t, hovered, true });
    const auto face = DP::keycapFace (body, t);

    // The light pipe: a clear rod set in the cap's left edge, lit from inside.
    {
        const auto pipe = juce::Rectangle<float> (face.getX() + 4.0f, face.getY() + 7.0f, 3.6f, face.getHeight() - 14.0f);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (pipe.expanded (1.0f), 2.4f);
        const auto dark = fxcolours::dormant (id).withMultipliedBrightness (0.7f);
        g.setGradientFill (juce::ColourGradient (dark.interpolatedWith (hue.interpolatedWith (juce::Colours::white, 0.45f), lit), pipe.getX(), pipe.getY(),
                                                 dark.interpolatedWith (hue, lit), pipe.getX(), pipe.getBottom(), false));
        g.fillRoundedRectangle (pipe, 1.8f);
        g.setColour (juce::Colours::white.withAlpha (0.35f + 0.3f * lit));
        g.fillRect (pipe.withWidth (1.0f).reduced (0.0f, 2.0f).translated (0.8f, 0.0f));
    }

    // On / off LED (it is also the switch: click it).
    {
        const float grow = 1.0f + 0.3f * popAmount * (2.0f - popAmount);
        DP::drawLED (g, ledArea().getCentre().translated (0.0f, t * theme::keycap::travel), 7.0f * grow, hue, on ? juce::jmax (0.35f, lit) : 0.0f);
    }

    // The amount knob's shadow on the cap.
    {
        const auto sb = amount.getBounds().toFloat();
        const float d = juce::jmin (sb.getWidth(), sb.getHeight()) - CustomLookAndFeel::knobMargin;
        juce::Path k;
        k.addEllipse (juce::Rectangle<float> (d, d).withCentre (sb.getCentre().translated (0.0f, knobDepth)));
        DP::drawShadow (g, k, { theme::drop (2.5f, 4, 0.40f), theme::drop (1.0f, 1, 0.45f) });
    }

    // Print on the cap: name, group, place in the chain, the dice lock.
    auto textArea = face.withTrimmedLeft (34.0f).withTrimmedRight (56.0f);
    const auto ink = m.keyInk;
    DP::drawPrint (g, info (id).name, textArea.withY (face.getY() + 7.0f).withHeight (20.0f),
                   cardFont (*this, 15.0f, on ? CustomLookAndFeel::Weight::Medium : CustomLookAndFeel::Weight::Regular),
                   on ? ink : ink.withAlpha (0.72f), juce::Justification::centredLeft);
    DP::drawPrint (g, groupName (info (id).group), textArea.withY (face.getY() + 27.0f).withHeight (14.0f),
                   cardFont (*this, 10.5f, CustomLookAndFeel::Weight::Regular), ink.withAlpha (0.55f), juce::Justification::centredLeft);
    if (slot >= 0)
        DP::drawPrint (g, juce::String (slot + 1).paddedLeft ('0', 2), juce::Rectangle<float> (22.0f, 10.0f).withPosition (face.getX() + 13.0f, face.getY() + 2.5f),
                       cardFont (*this, 8.5f, CustomLookAndFeel::Weight::Medium), selected ? m.accent.interpolatedWith (ink, 0.3f) : ink.withAlpha (0.6f),
                       juce::Justification::centredLeft);
    if (locked)
        glyphs::lock (g, juce::Rectangle<float> (9.0f, 11.0f).withCentre ({ face.getRight() - 62.0f, face.getCentreY() }), true, ink.withAlpha (0.75f));

    // Moulded grip ridges on the cap's lower left (hold and drag to reorder): they catch the light on hover.
    {
        const float a = hovered || dragging ? 1.0f : 0.55f;
        for (int i = 0; i < 3; ++i)
        {
            const float x = face.getX() + 14.0f + (float) i * 4.0f, y = face.getBottom() - 7.0f;
            g.setColour (juce::Colours::black.withAlpha (0.22f * a));
            g.fillRect (juce::Rectangle<float> (x, y - 3.0f, 1.0f, 6.0f));
            g.setColour (juce::Colours::white.withAlpha (0.45f * a));
            g.fillRect (juce::Rectangle<float> (x + 1.0f, y - 3.0f, 0.8f, 6.0f));
        }
    }

    // Selected: the tab under the cartridge lights in the effect's colour (it points at the panel).
    if (selGlow > 0.01f)
    {
        const auto tab = juce::Rectangle<float> (30.0f * selGlow, 2.6f).withCentre ({ body.getCentreX(), body.getBottom() + 4.6f });
        g.setColour (hue.withAlpha (0.35f * selGlow));
        g.fillRoundedRectangle (tab.expanded (2.5f, 1.8f), 2.5f);
        g.setColour (hue.interpolatedWith (juce::Colours::white, 0.3f).withAlpha (selGlow));
        g.fillRoundedRectangle (tab, 1.3f);
    }
}

void ModuleCard::mouseDown (const juce::MouseEvent& e)
{
    dragStarted = false;
    if (e.mods.isPopupMenu()) { pressedOnLed = false; showMenu(); return; }
    pressedOnLed = ledArea().expanded (8.0f).contains (e.position);
    grabOffset = e.getPosition();
}

void ModuleCard::mouseDrag (const juce::MouseEvent& e)
{
    if (pressedOnLed || e.mods.isPopupMenu()) return;
    if (! dragStarted && e.getDistanceFromDragStart() > 5)
    {
        dragStarted = true;
        dragging = true;
        toFront (false);
        if (onDragStart) onDragStart (*this);
        repaint();
    }
    if (dragStarted && onDragMove)
        onDragMove (*this, e.getEventRelativeTo (getParentComponent()).getPosition() - grabOffset);
}

void ModuleCard::mouseUp (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    if (dragStarted)
    {
        dragging = false;
        dragStarted = false;
        if (onDragEnd) onDragEnd (*this);
        repaint();
        return;
    }
    if (pressedOnLed)
    {
        if (ledArea().expanded (8.0f).contains (e.position))
        {
            processor.getUndoManager().beginNewTransaction ("switch");
            processor.setModuleOn (id, ! processor.isModuleOn (id));
            refresh();
        }
        return;
    }
    if (onSelect) onSelect (id);
}

void ModuleCard::showMenu()
{
    juce::PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());
    const bool isOn = processor.isModuleOn (id);
    menu.addSectionHeader (info (id).name);
    menu.addItem (1, isOn ? "apagar" : "encender");
    menu.addItem (2, "proteger de los dados", true, processor.isLocked (id));
    menu.addItem (3, "restablecer");

    juce::Component::SafePointer<ModuleCard> safe (this);
    menu.showMenuAsync (CustomLookAndFeel::menuOptionsFor (*this), [safe] (int result)
    {
        if (safe == nullptr || result == 0) return;
        auto& proc = safe->processor;
        const auto moduleId = safe->id;
        proc.getUndoManager().beginNewTransaction ("card");
        if (result == 1) proc.setModuleOn (moduleId, ! proc.isModuleOn (moduleId));
        if (result == 2) proc.setLocked (moduleId, ! proc.isLocked (moduleId));
        if (result == 3)
        {
            for (auto paramId : { params::amountId (moduleId), params::mixId (moduleId) })
                if (auto* param = proc.getState().getParameter (paramId))
                    proc.setParameterValue (paramId, param->convertFrom0to1 (param->getDefaultValue()));
        }
        safe->refresh();
    });
}

//==============================================================================
ChainStrip::ChainStrip (MagicDealrAudioProcessor& p) : processor (p)
{
    for (auto& mod : moduleTable())
    {
        auto c = std::make_unique<ModuleCard> (processor, mod.id);
        c->onSelect = [this] (ModuleId id) { if (onSelect) onSelect (id); };
        c->onDragStart = [this] (ModuleCard& card)
        {
            for (int s = 0; s < numModules; ++s)
                if (order[(size_t) s] == (int) card.getId()) dragFromSlot = s;
            dragHoverSlot = dragFromSlot;
            preview = order;
        };
        c->onDragMove = [this] (ModuleCard& card, juce::Point<int> topLeft)
        {
            card.setTopLeftPosition (topLeft);
            card.animPos = topLeft.toFloat();
            const int hover = slotAt (card.getBounds().getCentre());
            if (hover >= 0 && hover != dragHoverSlot && dragFromSlot >= 0)
            {
                dragHoverSlot = hover;
                preview = moveInOrder (order, dragFromSlot, hover);
                layoutTargets (preview);
            }
        };
        c->onDragEnd = [this] (ModuleCard&)
        {
            const auto newOrder = preview;
            dragFromSlot = dragHoverSlot = -1;
            layoutTargets (newOrder);
            if (newOrder != order)
            {
                order = newOrder;
                processor.setOrder (newOrder);
            }
        };
        addAndMakeVisible (*c);
        cards[(size_t) mod.id] = std::move (c);
    }
    order = preview = processor.getOrder();
    vblank = std::make_unique<juce::VBlankAttachment> (this, [this] (double t) { tick (t); });
}

ChainStrip::~ChainStrip() = default;

juce::Rectangle<int> ChainStrip::slotBounds (int slot) const
{
    auto inner = getLocalBounds().reduced (shadowPad);
    const int w = (inner.getWidth() - (columns - 1) * columnGap) / columns;
    const int row = slot / columns, col = slot % columns;
    return { inner.getX() + col * (w + columnGap), inner.getY() + row * (cardHeight + rowGap), w, cardHeight };
}

int ChainStrip::slotAt (juce::Point<int> p) const
{
    int best = -1;
    float bestDistance = std::numeric_limits<float>::max();
    for (int s = 0; s < numModules; ++s)
    {
        const float d = slotBounds (s).getCentre().toFloat().getDistanceFrom (p.toFloat());
        if (d < bestDistance) { bestDistance = d; best = s; }
    }
    return best;
}

void ChainStrip::layoutTargets (const std::array<int, numModules>& o)
{
    for (int s = 0; s < numModules; ++s)
    {
        auto& c = *cards[(size_t) o[(size_t) s]];
        c.targetPos = slotBounds (s).expanded (shadowPad).getPosition().toFloat();
        c.setSlot (s);   // numbers follow the preview while a card is dragged
    }
}

void ChainStrip::setOrder (const std::array<int, numModules>& o, bool animate)
{
    if (dragFromSlot >= 0) return;   // never yank a card out of the user's hand
    order = preview = o;
    layoutTargets (order);
    if (! animate || ! placed)
        for (auto& c : cards)
        {
            c->animPos = c->targetPos;
            c->setTopLeftPosition (c->animPos.toInt());
        }
}

void ChainStrip::setSelected (ModuleId id)
{
    for (auto& c : cards) c->setSelected (c->getId() == id);
}

void ChainStrip::refresh()
{
    for (auto& c : cards) c->refresh();
}

void ChainStrip::flipAll()
{
    for (int s = 0; s < numModules; ++s)
        cards[(size_t) order[(size_t) s]]->startFlip ((float) s * 0.045f);
}

void ChainStrip::resized()
{
    const auto size = slotBounds (0).expanded (shadowPad);
    for (auto& c : cards) c->setSize (size.getWidth(), size.getHeight());
    layoutTargets (dragFromSlot >= 0 ? preview : order);
    for (auto& c : cards)
    {
        c->animPos = c->targetPos;
        c->setTopLeftPosition (c->animPos.toInt());
    }
    placed = getWidth() > 0;
}

void ChainStrip::tick (double now)
{
    const float dt = lastTime < 0.0 ? 1.0f / 60.0f : (float) juce::jlimit (0.0, 0.1, now - lastTime);
    lastTime = now;

    const float k = 1.0f - std::exp (-dt * 14.0f);
    for (auto& c : cards)
    {
        c->animate (dt);
        if (c->dragging) continue;
        const auto delta = c->targetPos - c->animPos;
        if (std::abs (delta.x) < 0.3f && std::abs (delta.y) < 0.3f)
        {
            if (c->animPos != c->targetPos) { c->animPos = c->targetPos; c->setTopLeftPosition (c->animPos.toInt()); }
            continue;
        }
        c->animPos += delta * k;
        c->setTopLeftPosition (c->animPos.toInt());
    }
}

} // namespace md::ui
