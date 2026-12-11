#include "SignalFlow.h"
#include "FxColours.h"
#include "DepthPainter.h"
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
    // CADENA is a window in the macro plate onto the main board: the chain's lights are SMD LEDs on the signal
    // trace (their pads, resistors and drivers are on the board, see the editor's renderBoard). This component
    // prints the legend on the plate, draws the "orden" key, and lights the LEDs.
    const auto& m = theme::materials();
    using DP = DepthPainter;
    const auto r = getLocalBounds().toFloat();

    DP::drawPrint (g, "CADENA", r.withHeight (22.0f).withTrimmedLeft (2.0f), flowFont (*this, 10.5f, CustomLookAndFeel::Weight::Medium), m.print,
                   juce::Justification::centredLeft, 1.6f);

    // The "orden" key (a small keycap with its menu arrow).
    {
        const bool hover = button.contains (getMouseXYRelative().toFloat()) && isMouseOver();
        const auto body = button.reduced (1.0f, 0.5f);
        const auto shape = DP::rounded (body, 4.0f);
        DP::drawShadow (g, shape, DP::Level::control, hover ? theme::z::hoverLift : 1.0f);
        DP::drawKeycap (g, body, 4.0f, { m.keyCap, 0.0f, hover, true });
        const auto face = DP::keycapFace (body, 0.0f);
        g.setColour (m.keyInk);
        g.setFont (flowFont (*this, 10.5f, CustomLookAndFeel::Weight::Medium));
        g.drawText ("orden"_u, face.withTrimmedRight (12.0f), juce::Justification::centred, false);
        juce::Path arrow;
        const float ax = face.getRight() - 9.0f, ay = face.getCentreY() + 0.5f;
        arrow.addTriangle (ax - 3.0f, ay - 1.8f, ax + 3.0f, ay - 1.8f, ax, ay + 1.8f);
        g.fillPath (arrow);
    }

    // Silkscreen on the board: input and output of the trace, the direction of the signal.
    const float y = line.getCentreY();
    const auto silk = juce::Colours::white.withAlpha (0.62f);
    {
        juce::Path arrow;
        arrow.addTriangle (line.getRight(), y, line.getRight() - 6.0f, y - 3.2f, line.getRight() - 6.0f, y + 3.2f);
        g.setColour (m.pads.withAlpha (0.9f));
        g.fillPath (arrow);
    }
    g.setFont (flowFont (*this, 8.5f, CustomLookAndFeel::Weight::Medium));
    g.setColour (silk);
    g.drawText ("ENT", juce::Rectangle<float> (line.getX() - 2.0f, y + 15.0f, 30.0f, 10.0f), juce::Justification::centredLeft, false);
    g.drawText ("SAL", juce::Rectangle<float> (line.getRight() - 28.0f, y + 15.0f, 30.0f, 10.0f), juce::Justification::centredRight, false);

    for (int s = 0; s < numModules; ++s)
    {
        const auto id = (ModuleId) shownOrder[(size_t) s];
        const bool isOn = on[(size_t) id];
        const bool isDragged = dragSlot >= 0 && s == dropSlot;
        const auto hue = fxcolours::glow (id);
        const auto c = juce::Point<float> (slotX (s), y);

        if (isDragged)
        {
            // The slot being moved: its LED is dark, its light rides with the hand above the board.
            DP::drawLED (g, c, 8.0f, hue, 0.0f);
            const auto lifted = juce::Point<float> (dragX, y - 2.0f);
            DP::drawLED (g, lifted, 11.0f, hue, 1.0f);
            continue;
        }

        DP::drawLED (g, c, s == hoverSlot ? 9.5f : 8.0f, hue, isOn ? 1.0f : 0.0f);
        if (id == selected)
        {
            // The open effect: a lit ring printed round its LED (a light guide around the lens).
            g.setColour (juce::Colours::white.withAlpha (0.85f));
            g.drawEllipse (juce::Rectangle<float> (15.0f, 15.0f).withCentre (c), 1.1f);
            g.setColour (hue.withAlpha (0.5f));
            g.drawEllipse (juce::Rectangle<float> (17.5f, 17.5f).withCentre (c), 0.8f);
        }
        if (s == hoverSlot && dragSlot < 0)
        {
            // Name of the hovered effect, in silkscreen above the trace.
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            g.setFont (flowFont (*this, 10.0f, CustomLookAndFeel::Weight::Medium));
            g.drawText (juce::String (s + 1).paddedLeft ('0', 2) + "  " + info (id).name,
                        juce::Rectangle<float> (110.0f, 13.0f).withCentre ({ juce::jlimit (line.getX() + 55.0f, line.getRight() - 55.0f, c.x), y - 15.0f }),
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
