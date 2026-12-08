#include "SignalFlow.h"
#include "FxColours.h"
#include "../Text.h"

namespace md::ui
{

namespace
{
    juce::Font flowFont (juce::Component& c, float h, CustomLookAndFeel::Weight w = CustomLookAndFeel::Weight::Regular)
    {
        if (auto* l = dynamic_cast<CustomLookAndFeel*> (&c.getLookAndFeel())) return l->font (h, w);
        return juce::Font (juce::FontOptions (h));
    }
}

SignalFlow::SignalFlow (MagicDealrAudioProcessor& p) : processor (p)
{
    order = shownOrder = processor.getOrder();
    setTooltip ("cadena de señal: arrastra un punto para moverlo, clic para abrirlo"_u);
}

std::array<int, numModules> SignalFlow::orderForGroups (const std::array<int, numModules>& current, const std::array<Group, 3>& groups)
{
    // The three groups in the order asked for (each keeps its own internal order), output last.
    std::array<int, numModules> result {};
    int n = 0;
    for (auto g : groups)
        for (int id : current)
            if (info ((ModuleId) id).group == g) result[(size_t) n++] = id;
    for (int id : current)
        if (info ((ModuleId) id).group == Group::output) result[(size_t) n++] = id;
    return result;
}

void SignalFlow::refresh()
{
    const auto o = processor.getOrder();
    bool changed = o != order;
    order = o;
    if (dragSlot < 0) shownOrder = order;
    for (int i = 0; i < numModules; ++i)
    {
        const bool now = processor.isModuleOn ((ModuleId) i);
        changed |= now != on[(size_t) i];
        on[(size_t) i] = now;
    }
    if (changed) repaint();
}

void SignalFlow::resized()
{
    auto r = getLocalBounds().toFloat();
    button = r.removeFromTop (22.0f).removeFromRight (64.0f).reduced (0.0f, 1.0f);
    line = r.withSizeKeepingCentre (r.getWidth() - 16.0f, 22.0f).translated (0.0f, -4.0f);
}

float SignalFlow::slotX (int slot) const
{
    const float step = (line.getWidth() - 20.0f) / (float) (numModules - 1);
    return line.getX() + 10.0f + step * (float) slot;
}

int SignalFlow::slotAt (float x) const
{
    int best = 0;
    for (int s = 1; s < numModules; ++s)
        if (std::abs (slotX (s) - x) < std::abs (slotX (best) - x)) best = s;
    return best;
}

void SignalFlow::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();

    // Title and the order button.
    g.setColour (colours::textDim);
    CustomLookAndFeel::drawSpacedText (g, "CADENA", r.withHeight (22.0f).withTrimmedLeft (2.0f), flowFont (*this, 10.5f, CustomLookAndFeel::Weight::Medium),
                                       1.6f, juce::Justification::centredLeft);
    CustomLookAndFeel::drawExtruded (g, button, button.getHeight() * 0.5f, button.contains (getMouseXYRelative().toFloat()) && isMouseOver());
    g.setColour (colours::text);
    g.setFont (flowFont (*this, 11.0f));
    g.drawText ("orden"_u, button.withTrimmedRight (12.0f), juce::Justification::centred, false);
    {
        juce::Path chevron;
        const float cx = button.getRight() - 14.0f, cy = button.getCentreY();
        chevron.startNewSubPath (cx - 3.0f, cy - 1.5f);
        chevron.lineTo (cx, cy + 1.5f);
        chevron.lineTo (cx + 3.0f, cy - 1.5f);
        g.strokePath (chevron, juce::PathStrokeType (1.2f));
    }

    // The line from input to output, with a small arrow at the end.
    const float y = line.getCentreY();
    g.setColour (colours::stroke.brighter (0.3f));
    g.drawLine (line.getX(), y, line.getRight() - 4.0f, y, 1.2f);
    juce::Path arrow;
    arrow.addTriangle (line.getRight(), y, line.getRight() - 6.0f, y - 3.5f, line.getRight() - 6.0f, y + 3.5f);
    g.fillPath (arrow);
    g.setFont (flowFont (*this, 9.0f));
    g.setColour (colours::textFaint);
    g.drawText ("ent", juce::Rectangle<float> (line.getX() - 2.0f, y + 12.0f, 30.0f, 12.0f), juce::Justification::centredLeft, false);
    g.drawText ("sal", juce::Rectangle<float> (line.getRight() - 28.0f, y + 12.0f, 30.0f, 12.0f), juce::Justification::centredRight, false);

    const bool light = fxcolours::isLightSkin();
    for (int s = 0; s < numModules; ++s)
    {
        const auto id = (ModuleId) shownOrder[(size_t) s];
        const bool isOn = on[(size_t) id];
        const bool isDragged = dragSlot >= 0 && s == dropSlot;
        const float x = isDragged ? dragX : slotX (s);
        const float size = (s == hoverSlot || isDragged) ? 15.0f : 12.0f;
        const auto dot = juce::Rectangle<float> (size, size).withCentre ({ x, y });
        const auto hue = light ? fxcolours::forSkin (id) : fxcolours::glow (id);

        if (isOn)
        {
            if (! light)
            {
                g.setColour (hue.withAlpha (0.22f));
                g.fillEllipse (dot.expanded (4.0f));
            }
            g.setColour (hue);
            g.fillEllipse (dot);
        }
        else
        {
            g.setColour (colours::face);
            g.fillEllipse (dot);
            g.setColour (fxcolours::dormant (id));
            g.drawEllipse (dot.reduced (0.6f), 1.2f);
        }
        if (id == selected)
        {
            g.setColour (colours::text.withAlpha (0.8f));
            g.drawEllipse (dot.expanded (3.5f), 1.2f);
        }
        if (s == hoverSlot && dragSlot < 0)
        {
            // Name of the hovered effect above the line.
            g.setColour (colours::text);
            g.setFont (flowFont (*this, 10.5f));
            g.drawText (juce::String (s + 1).paddedLeft ('0', 2) + "  " + info (id).name, juce::Rectangle<float> (110.0f, 14.0f).withCentre ({ juce::jlimit (line.getX() + 55.0f, line.getRight() - 55.0f, x), y - 17.0f }),
                        juce::Justification::centred, false);
        }
    }
}

void SignalFlow::mouseMove (const juce::MouseEvent& e)
{
    const int h = std::abs (e.position.y - line.getCentreY()) < 14.0f ? slotAt (e.position.x) : -1;
    const int hovered = h >= 0 && std::abs (slotX (h) - e.position.x) < 12.0f ? h : -1;
    if (hovered != hoverSlot) { hoverSlot = hovered; repaint(); }
    setMouseCursor (hoverSlot >= 0 || button.contains (e.position) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void SignalFlow::mouseExit (const juce::MouseEvent&)
{
    hoverSlot = -1;
    repaint();
}

void SignalFlow::mouseDown (const juce::MouseEvent& e)
{
    if (button.contains (e.position)) { showOrderMenu(); return; }
    mouseMove (e);
    dragSlot = dropSlot = hoverSlot;
    dragX = e.position.x;
    dragMoved = false;
    shownOrder = order;
}

void SignalFlow::mouseDrag (const juce::MouseEvent& e)
{
    if (dragSlot < 0) return;
    if (e.getDistanceFromDragStart() > 3) dragMoved = true;
    dragX = juce::jlimit (line.getX() + 6.0f, line.getRight() - 10.0f, e.position.x);
    const int target = slotAt (dragX);
    if (target != dropSlot)
    {
        dropSlot = target;
        shownOrder = moveInOrder (order, dragSlot, target);
    }
    repaint();
}

void SignalFlow::mouseUp (const juce::MouseEvent&)
{
    if (dragSlot < 0) return;
    const auto id = (ModuleId) order[(size_t) dragSlot];
    if (dragMoved && dropSlot != dragSlot) processor.moveModule (dragSlot, dropSlot);
    else if (onSelect) onSelect (id);
    dragSlot = dropSlot = -1;
    shownOrder = order = processor.getOrder();
    repaint();
}

void SignalFlow::showOrderMenu()
{
    struct Preset { const char* name; std::array<Group, 3> groups; };
    static const Preset presets[] {
        { "movimiento → color → espacio",  { Group::movement, Group::color, Group::space } },
        { "color → movimiento → espacio",  { Group::color, Group::movement, Group::space } },
        { "color → espacio → movimiento",  { Group::color, Group::space, Group::movement } },
        { "movimiento → espacio → color",  { Group::movement, Group::space, Group::color } },
        { "espacio → movimiento → color",  { Group::space, Group::movement, Group::color } },
        { "espacio → color → movimiento",  { Group::space, Group::color, Group::movement } },
    };
    juce::PopupMenu menu;
    menu.addSectionHeader ("orden de la cadena (wider siempre al final)");
    const auto current = processor.getOrder();
    for (int i = 0; i < (int) std::size (presets); ++i)
    {
        const auto o = orderForGroups (current, presets[i].groups);
        menu.addItem (i + 1, utf8 (presets[i].name), true, o == current);
    }
    menu.addSeparator();
    menu.addItem (100, "orden de fábrica"_u);

    juce::Component::SafePointer<SignalFlow> safe (this);
    menu.showMenuAsync (CustomLookAndFeel::menuOptionsFor (*this).withMinimumWidth (240), [safe] (int result)
    {
        if (safe == nullptr || result == 0) return;
        auto& proc = safe->processor;
        std::array<int, numModules> o {};
        if (result == 100) { for (int i = 0; i < numModules; ++i) o[(size_t) i] = i; }
        else o = orderForGroups (proc.getOrder(), presets[result - 1].groups);
        proc.setOrder (o);
        safe->refresh();
    });
}

} // namespace md::ui
