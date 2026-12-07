#include "ChainStrip.h"
#include "Widgets.h"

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
    amount.setTooltip ("amount");
    addAndMakeVisible (amount);
    amountAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processor.getState(), params::amountId (id), amount);
    if (auto* param = processor.getState().getParameter (params::amountId (id)))
        amount.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));

    setTooltip (juce::String (info (id).description) + "\nclick: open  ·  hold and drag: reorder  ·  light: on/off  ·  right-click: more");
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

void ModuleCard::refresh()
{
    const bool nowOn = processor.isModuleOn (id);
    const bool nowLocked = processor.isLocked (id);
    const float eff = processor.getEffectiveAmount (id);

    auto& props = amount.getProperties();
    const float shownMod = props.contains ("mod") ? (float) props["mod"] : -1.0f;
    if (std::abs (shownMod - eff) > 0.002f)
    {
        props.set ("mod", nowOn ? eff : (float) amount.getValue());
        amount.repaint();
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

    CustomLookAndFeel::drawRaised (g, r, radius, dragging ? 0.9f : 0.5f);

    if (glow > 0.01f)
    {
        juce::ColourGradient wash (colours::accent.withAlpha (0.13f * glow), r.getX(), r.getCentreY(),
                                   colours::accent.withAlpha (0.0f), r.getX() + r.getWidth() * 0.7f, r.getCentreY(), false);
        g.setGradientFill (wash);
        g.fillRoundedRectangle (r, radius);
    }

    if (selected)
    {
        g.setColour (colours::accent);
        g.drawRoundedRectangle (r.reduced (0.75f), radius, 1.6f);
    }

    // On / off light
    const auto led = ledArea();
    const float grow = 1.0f + 0.45f * popAmount * (2.0f - popAmount);
    const auto dot = juce::Rectangle<float> (8.0f * grow, 8.0f * grow).withCentre (led.getCentre());
    if (on)
    {
        g.setColour (colours::accent.withAlpha (0.25f * glow));
        g.fillEllipse (dot.expanded (5.0f));
        g.setColour (colours::accent);
        g.fillEllipse (dot);
    }
    else
    {
        g.setColour (colours::textFaint);
        g.drawEllipse (dot.reduced (0.5f), 1.2f);
    }

    // Name and group
    auto textArea = r.withTrimmedLeft (36.0f).withTrimmedRight (58.0f);
    g.setColour (on ? colours::text : colours::textDim);
    g.setFont (cardFont (*this, 15.0f, CustomLookAndFeel::Weight::Regular));
    g.drawText (info (id).name, textArea.withY (r.getY() + 9.0f).withHeight (20.0f), juce::Justification::centredLeft, true);
    g.setColour (colours::textFaint);
    g.setFont (cardFont (*this, 11.0f, CustomLookAndFeel::Weight::Light));
    g.drawText (groupName (info (id).group), textArea.withY (r.getY() + 30.0f).withHeight (15.0f), juce::Justification::centredLeft, true);

    if (locked)
        glyphs::lock (g, juce::Rectangle<float> (10.0f, 12.0f).withCentre ({ r.getRight() - 64.0f, r.getCentreY() }), true, colours::textDim);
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
    menu.addItem (1, isOn ? "switch off" : "switch on");
    menu.addItem (2, "lock from dice", true, processor.isLocked (id));
    menu.addItem (3, "reset");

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

void ChainStrip::paint (juce::Graphics& g)
{
    // Quiet chevrons between cards: the signal reads left to right, row by row.
    g.setColour (colours::textFaint.withAlpha (0.7f));
    for (int s = 0; s < numModules - 1; ++s)
    {
        if ((s + 1) % columns == 0) continue;
        const auto a = slotBounds (s), b = slotBounds (s + 1);
        const float x = (float) (a.getRight() + b.getX()) * 0.5f, y = (float) a.getCentreY();
        juce::Path chevron;
        chevron.startNewSubPath (x - 2.0f, y - 3.5f);
        chevron.lineTo (x + 2.0f, y);
        chevron.lineTo (x - 2.0f, y + 3.5f);
        g.strokePath (chevron, juce::PathStrokeType (1.2f));
    }
}

} // namespace md::ui
