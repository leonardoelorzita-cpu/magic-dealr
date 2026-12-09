#include "ChainStrip.h"
#include "../Text.h"
#include "Widgets.h"
#include "FxColours.h"

namespace md::ui
{

namespace
{
    constexpr int shadowPad = 8;   // room around each card for its neumorphic shadow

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
    amount.getProperties().set ("tintColour", (juce::int64) fxcolours::forSkin (id).getARGB());

    updateModRing();   // macros may have moved

    if (! isShowing())   // off screen (snapshot tool): no animation, show the final state
    {
        glow = nowOn ? 1.0f : 0.0f;
        selGlow = selected ? 1.0f : 0.0f;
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

    if (moving) repaint();
    return moving;
}

void ModuleCard::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced ((float) shadowPad);
    const float radius = 14.0f;
    const bool lightSkin = fxcolours::isLightSkin();
    const auto hue = fxcolours::forSkin (id);                              // readable tone: light, label
    const auto edgeHue = lightSkin ? fxcolours::ink (id) : fxcolours::glow (id);

    // ON only drives the colour glow (by how hard the effect works); SELECTED has its own, neutral language
    // (pressed-in card, focus ring, tab), so an unselected card never looks "more open" than the open one.
    const float lit = juce::jlimit (0.0f, 1.0f, glow * (0.62f + 0.38f * juce::jlimit (0.0f, 1.0f, shownAmount)));

    // Selected: a focus ring around the card (drawn before it, in the shadow margin).
    if (selGlow > 0.01f)
    {
        g.setColour (colours::text.withAlpha (0.55f * selGlow));
        g.drawRoundedRectangle (r.expanded (3.5f), radius + 3.5f, 1.4f);
    }

    if (selGlow > 0.5f && ! dragging) CustomLookAndFeel::drawInset (g, r, radius);
    else CustomLookAndFeel::drawRaised (g, r, radius, dragging ? 0.9f : 0.5f);

    if (glow > 0.01f)
    {
        // A breath of the hue inside the card, from the light towards the name.
        juce::ColourGradient wash (hue.withAlpha ((lightSkin ? 0.10f : 0.13f) * glow), r.getX(), r.getCentreY(),
                                   hue.withAlpha (0.0f), r.getX() + r.getWidth() * 0.75f, r.getCentreY(), false);
        g.setGradientFill (wash);
        g.fillRoundedRectangle (r, radius);
    }

    drawGlossyEdge (g, r, radius, edgeHue, lit, lightSkin);

    // On / off light
    const auto led = ledArea();
    const float grow = 1.0f + 0.45f * popAmount * (2.0f - popAmount);
    const auto dot = juce::Rectangle<float> (8.0f * grow, 8.0f * grow).withCentre (led.getCentre());
    if (on)
    {
        const auto ledHue = lightSkin ? hue : fxcolours::glow (id);
        g.setGradientFill (juce::ColourGradient (ledHue.withAlpha ((lightSkin ? 0.22f : 0.38f) * glow), dot.getCentreX(), dot.getCentreY(),
                                                 ledHue.withAlpha (0.0f), dot.getCentreX() + dot.getWidth() * 1.6f, dot.getCentreY(), true));
        g.fillEllipse (dot.expanded (dot.getWidth() * 1.2f));
        g.setColour (ledHue);
        g.fillEllipse (dot);
        g.setColour (juce::Colours::white.withAlpha (0.55f));   // specular glint on the light
        g.fillEllipse (juce::Rectangle<float> (dot.getWidth() * 0.34f, dot.getHeight() * 0.3f)
                           .withCentre (dot.getCentre().translated (-dot.getWidth() * 0.16f, -dot.getHeight() * 0.18f)));
    }
    else
    {
        g.setColour (fxcolours::dormant (id).withAlpha (0.9f));
        g.drawEllipse (dot.reduced (0.5f), 1.2f);
    }

    // Name and group
    auto textArea = r.withTrimmedLeft (36.0f).withTrimmedRight (58.0f);
    const auto nameColour = on ? colours::textDim.interpolatedWith (hue, juce::jlimit (0.0f, 1.0f, 0.35f + 0.65f * lit))
                               : colours::textDim.interpolatedWith (colours::text, 0.6f * selGlow);
    g.setColour (nameColour);
    g.setFont (cardFont (*this, 15.0f, on ? CustomLookAndFeel::Weight::Medium : CustomLookAndFeel::Weight::Regular));
    g.drawText (info (id).name, textArea.withY (r.getY() + 9.0f).withHeight (20.0f), juce::Justification::centredLeft, true);
    g.setColour (colours::textFaint);
    g.setFont (cardFont (*this, 11.0f, CustomLookAndFeel::Weight::Light));
    g.drawText (groupName (info (id).group), textArea.withY (r.getY() + 30.0f).withHeight (15.0f), juce::Justification::centredLeft, true);

    if (locked)
        glyphs::lock (g, juce::Rectangle<float> (10.0f, 12.0f).withCentre ({ r.getRight() - 64.0f, r.getCentreY() }), true, colours::textDim);

    // Place in the chain, and a grip that appears on hover (hold and drag to reorder).
    if (slot >= 0)
    {
        g.setColour ((selected ? colours::text : colours::textFaint).withAlpha (selected ? 0.9f : 0.75f));
        g.setFont (cardFont (*this, 9.5f, CustomLookAndFeel::Weight::Medium));
        g.drawText (juce::String (slot + 1).paddedLeft ('0', 2), juce::Rectangle<float> (24.0f, 12.0f).withPosition (r.getX() + 9.0f, r.getY() + 4.0f),
                    juce::Justification::centredLeft, false);
    }
    if (hovered || dragging)
    {
        g.setColour (colours::textDim.withAlpha (dragging ? 0.9f : 0.6f));
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 2; ++col)
                g.fillEllipse (r.getX() + 4.0f + (float) col * 3.6f, r.getBottom() - 19.0f + (float) row * 4.2f, 2.0f, 2.0f);
    }

    // Selected: a short tab in the effect's colour under the card.
    if (selGlow > 0.01f)
    {
        const auto tab = juce::Rectangle<float> (28.0f * selGlow, 3.0f).withCentre ({ r.getCentreX(), r.getBottom() + 5.5f });
        g.setColour (hue.withAlpha (0.9f * selGlow));
        g.fillRoundedRectangle (tab, 1.5f);
    }
}

void ModuleCard::drawGlossyEdge (juce::Graphics& g, juce::Rectangle<float> r, float radius, juce::Colour hue, float lit, bool lightSkin)
{
    const auto edge = r.reduced (0.75f);
    juce::Path outline;
    outline.addRoundedRectangle (edge, radius - 0.75f);

    // Bloom: a soft halo of the hue that spreads past the edge (weaker on the light skin).
    if (lit > 0.01f)
    {
        const float bloom = lit * (lightSkin ? 0.8f : 1.0f);
        const float widths[] { 13.0f, 9.0f, 5.5f, 3.0f };
        const float alphas[] { 0.035f, 0.06f, 0.11f, 0.22f };
        for (int i = 0; i < 4; ++i)
        {
            g.setColour (hue.withAlpha (alphas[i] * bloom));
            g.strokePath (outline, juce::PathStrokeType (widths[i]));
        }
    }

    // The 1.5 px border itself: a specular gradient around the hue, from a white-hot top-left
    // to a deeper bottom-right, like light running along a glass rim.
    const auto dormant = fxcolours::dormant (id);
    const auto hot = hue.interpolatedWith (juce::Colours::white, lightSkin ? 0.2f : 0.6f);
    const auto deep = hue.darker (lightSkin ? 0.15f : 0.45f);
    auto mixLit = [lit, dormant] (juce::Colour c, float offAlpha) { return dormant.withAlpha (offAlpha).interpolatedWith (c, lit); };
    juce::ColourGradient rim (mixLit (hot, 0.30f), edge.getX(), edge.getY(),
                              mixLit (deep, 0.12f), edge.getRight(), edge.getBottom(), false);
    rim.addColour (0.45, mixLit (hue, 0.2f));
    g.setGradientFill (rim);
    g.strokePath (outline, juce::PathStrokeType (1.5f));

    // Hot core of the lit rim: a thinner, brighter line riding on the border.
    if (lit > 0.01f && ! lightSkin)
    {
        g.setColour (hot.withAlpha (0.45f * lit));
        g.strokePath (outline, juce::PathStrokeType (0.6f));
    }

    // Gloss: a thin white glint along the upper rim that fades towards the middle of the card.
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (edge.withHeight (edge.getHeight() * 0.55f).toNearestInt());
        juce::ColourGradient glint (juce::Colours::white.withAlpha (0.07f + 0.45f * lit), edge.getX(), edge.getY(),
                                    juce::Colours::white.withAlpha (0.0f), edge.getX(), edge.getY() + edge.getHeight() * 0.55f, false);
        g.setGradientFill (glint);
        juce::Path inner;
        inner.addRoundedRectangle (edge.reduced (1.2f), radius - 2.0f);
        g.strokePath (inner, juce::PathStrokeType (0.8f));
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
