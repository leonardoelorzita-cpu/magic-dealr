#include "ShadowLayer.h"
#include "DepthPainter.h"
#include "CustomLookAndFeel.h"
#include "Widgets.h"

namespace md::ui
{

namespace
{
    // How far a shadow / glow reaches past its control.
    juce::Rectangle<int> reach (juce::Rectangle<int> r)
    {
        const int m = theme::z::glowBlur + 4;
        return r.expanded (m).withTrimmedTop (-2).withTrimmedRight (-4);
    }
}

ShadowLayer::ShadowLayer()
{
    setComponentID (id);
    setInterceptsMouseClicks (false, false);
    setOpaque (false);
}

void ShadowLayer::refreshKey (juce::Component& key)
{
    if (auto* parent = key.getParentComponent())
        if (auto* layer = parent->findChildWithID (id))
            layer->repaint (reach (key.getBounds()) - layer->getPosition());
}

void ShadowLayer::paint (juce::Graphics& g)
{
    auto* parent = getParentComponent();
    if (parent == nullptr) return;
    const auto& m = theme::materials();
    const auto clip = g.getClipBounds() + getPosition();
    const auto origin = getPosition().toFloat();

    for (auto* child : parent->getChildren())
    {
        if (child == this || ! child->isVisible() || ! reach (child->getBounds()).intersects (clip)) continue;

        if (auto* key = dynamic_cast<juce::TextButton*> (child))
        {
            const auto body = DepthPainter::keycapBody (key->getBounds().toFloat() - origin);
            const auto shape = DepthPainter::rounded (body, theme::keycap::radius);
            const float travel = CustomLookAndFeel::keyTravel (*key);
            const bool active = CustomLookAndFeel::keyIsActive (*key);
            const float opacity = ! key->isEnabled() ? 0.6f : (key->isOver() ? theme::z::hoverLift : 1.0f);
            if (active) DepthPainter::drawGlow (g, shape, m.accent);
            DepthPainter::drawShadow (g, shape, travel > 0.01f ? DepthPainter::Level::pressed : DepthPainter::Level::control, opacity);
        }
        else if (auto* knob = dynamic_cast<Knob*> (child))
        {
            juce::Path shape;
            shape.addEllipse (knob->getKnobCircle() + knob->getPosition().toFloat() - origin);
            DepthPainter::drawShadow (g, shape, DepthPainter::Level::control);
        }
    }
}

} // namespace md::ui
