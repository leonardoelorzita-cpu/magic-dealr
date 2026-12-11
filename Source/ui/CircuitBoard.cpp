#include "CircuitBoard.h"

namespace md::ui
{

namespace
{
    juce::Point<float> pt (float x, float y) { return { x, y }; }

    /** A polyline with its corners cut at 45 degrees (how a board router draws a trace). */
    juce::Path chamferedPolyline (const std::vector<juce::Point<float>>& p, float cut)
    {
        juce::Path path;
        if (p.size() < 2) return path;
        path.startNewSubPath (p.front());
        for (size_t i = 1; i + 1 < p.size(); ++i)
        {
            const auto a = p[i - 1], b = p[i], c = p[i + 1];
            const float la = a.getDistanceFrom (b), lc = c.getDistanceFrom (b);
            const float k = juce::jmin (cut, la * 0.5f, lc * 0.5f);
            if (k < 0.01f) { path.lineTo (b); continue; }
            path.lineTo (b + (a - b) * (k / la));
            path.lineTo (b + (c - b) * (k / lc));
        }
        path.lineTo (p.back());
        return path;
    }
}

//==============================================================================
juce::Point<float> CircuitBoard::Package::lead (int side, int i) const
{
    const int n = juce::jmax (1, leads[side]);
    const float offset = ((float) i - (float) (n - 1) * 0.5f) * pitch;
    switch (side)
    {
        case 0:  return { body.getCentreX() + offset, body.getY() - leadLength };
        case 1:  return { body.getRight() + leadLength, body.getCentreY() + offset };
        case 2:  return { body.getCentreX() + offset, body.getBottom() + leadLength };
        default: return { body.getX() - leadLength, body.getCentreY() + offset };
    }
}

void CircuitBoard::addPadRect (juce::Rectangle<float> r)
{
    pads.addRectangle (r);
}

CircuitBoard::Package CircuitBoard::addPackage (Package pk, const juce::String& marking, const juce::String& ref, bool wideLeads)
{
    const auto& b = pk.body;
    const float leadW = pk.pitch * (wideLeads ? 0.62f : 0.45f), padW = pk.pitch * (wideLeads ? 0.8f : 0.62f);
    for (int side = 0; side < 4; ++side)
        for (int i = 0; i < pk.leads[side]; ++i)
        {
            const auto tip = pk.lead (side, i);
            const bool vertical = side == 0 || side == 2;
            const float inner = side == 0 ? b.getY() : side == 1 ? b.getRight() : side == 2 ? b.getBottom() : b.getX();
            juce::Rectangle<float> lead, pad;
            if (vertical)
            {
                lead = juce::Rectangle<float>::leftTopRightBottom (tip.x - leadW * 0.5f, juce::jmin (inner, tip.y), tip.x + leadW * 0.5f, juce::jmax (inner, tip.y));
                pad = lead.withWidth (padW).withCentre (lead.getCentre()).expanded (0.0f, 0.6f).withTrimmedTop (side == 2 ? 0.8f : 0.0f).withTrimmedBottom (side == 0 ? 0.8f : 0.0f);
            }
            else
            {
                lead = juce::Rectangle<float>::leftTopRightBottom (juce::jmin (inner, tip.x), tip.y - leadW * 0.5f, juce::jmax (inner, tip.x), tip.y + leadW * 0.5f);
                pad = lead.withHeight (padW).withCentre (lead.getCentre()).expanded (0.6f, 0.0f).withTrimmedLeft (side == 1 ? 0.8f : 0.0f).withTrimmedRight (side == 3 ? 0.8f : 0.0f);
            }
            addPadRect (pad);
            leads.addRectangle (lead);
        }

    Body body;
    body.shape.addRoundedRectangle (b, 0.8f);
    body.kind = Body::Kind::epoxy;
    body.marking = marking;
    body.markArea = b.reduced (1.5f);
    body.angle = b.getHeight() > b.getWidth() * 1.4f ? -juce::MathConstants<float>::halfPi : 0.0f;
    bodies.push_back (body);

    // Pin-1 dimple, then the reference beside the part.
    Body dot;
    dot.shape.addEllipse (juce::Rectangle<float> (1.6f, 1.6f).withCentre (b.getTopLeft().translated (2.4f, 2.4f)));
    dot.kind = Body::Kind::metal;
    bodies.push_back (dot);
    silk.addEllipse (juce::Rectangle<float> (1.2f, 1.2f).withCentre (pk.lead (pk.leads[3] > 0 ? 3 : 0, 0).translated (pk.leads[3] > 0 ? -2.2f : -2.2f, pk.leads[3] > 0 ? -1.6f : -1.0f)));
    if (ref.isNotEmpty())
        silkText (ref, juce::Rectangle<float> (b.getX(), b.getY() - pk.leadLength - 8.0f, 30.0f, 6.0f), juce::Justification::bottomLeft, 5.5f);
    return pk;
}

CircuitBoard::Package CircuitBoard::soic (juce::Point<float> c, int pins, bool horizontal, const juce::String& marking, const juce::String& ref)
{
    Package pk;
    pk.pitch = 3.4f;
    pk.leadLength = 3.0f;
    const float len = (float) (pins / 2) * pk.pitch + 1.4f, wid = 11.0f;
    pk.body = (horizontal ? juce::Rectangle<float> (len, wid) : juce::Rectangle<float> (wid, len)).withCentre (c);
    if (horizontal) { pk.leads[0] = pk.leads[2] = pins / 2; }
    else            { pk.leads[1] = pk.leads[3] = pins / 2; }
    return addPackage (pk, marking, ref, false);
}

CircuitBoard::Package CircuitBoard::tssop (juce::Point<float> c, int pins, bool horizontal, const juce::String& marking, const juce::String& ref)
{
    Package pk;
    pk.pitch = 1.9f;
    pk.leadLength = 2.4f;
    const float len = (float) (pins / 2) * pk.pitch + 2.4f, wid = 11.0f;
    pk.body = (horizontal ? juce::Rectangle<float> (len, wid) : juce::Rectangle<float> (wid, len)).withCentre (c);
    if (horizontal) { pk.leads[0] = pk.leads[2] = pins / 2; }
    else            { pk.leads[1] = pk.leads[3] = pins / 2; }
    return addPackage (pk, marking, ref, false);
}

CircuitBoard::Package CircuitBoard::qfp (juce::Point<float> c, float size, int perSide, const juce::String& marking, const juce::String& ref)
{
    Package pk;
    pk.body = juce::Rectangle<float> (size, size).withCentre (c);
    pk.pitch = (size - 5.0f) / (float) juce::jmax (1, perSide - 1);
    pk.leadLength = 2.8f;
    for (auto& n : pk.leads) n = perSide;
    return addPackage (pk, marking, ref, false);
}

CircuitBoard::Package CircuitBoard::sot223 (juce::Point<float> c, const juce::String& marking, const juce::String& ref)
{
    Package pk;
    pk.body = juce::Rectangle<float> (15.0f, 8.0f).withCentre (c);
    pk.pitch = 5.0f;
    pk.leadLength = 3.2f;
    pk.leads[2] = 3;
    // The wide tab on top, soldered to its own copper plane.
    const auto tab = juce::Rectangle<float> (8.0f, 4.0f).withCentre ({ c.x, pk.body.getY() - 1.6f });
    pads.addRectangle (tab.expanded (2.5f, 1.5f).translated (0.0f, -1.2f));
    leads.addRectangle (tab);
    return addPackage (pk, marking, ref, true);
}

//==============================================================================
std::array<juce::Point<float>, 3> CircuitBoard::pot (juce::Point<float> c, float r, const juce::String& ref)
{
    // The pot's outline is a little wider than the knob, so its silk peeks out all round.
    silk.addEllipse (juce::Rectangle<float> (2.0f * (r + 4.0f), 2.0f * (r + 4.0f)).withCentre (c));

    // Metal can and mounting tabs (soldered slots) left and right.
    Body can;
    can.shape.addRoundedRectangle (juce::Rectangle<float> (r * 1.5f, r * 1.5f).withCentre (c), 2.0f);
    can.kind = Body::Kind::metal;
    bodies.push_back (can);
    for (float s : { -1.0f, 1.0f })
    {
        const auto slot = juce::Rectangle<float> (4.0f, 8.0f).withCentre (c.translated (s * (r + 1.0f), 0.0f));
        pads.addRoundedRectangle (slot.expanded (1.6f), 2.6f);
        holes.addRoundedRectangle (slot.reduced (0.6f, 1.2f), 1.2f);
    }

    std::array<juce::Point<float>, 3> legs;
    for (int i = 0; i < 3; ++i)
    {
        legs[(size_t) i] = c.translated ((float) (i - 1) * 7.0f, r + 8.0f);
        auto pad = juce::Rectangle<float> (4.4f, 4.4f).withCentre (legs[(size_t) i]);
        if (i == 0) pads.addRectangle (pad); else pads.addEllipse (pad);
        holes.addEllipse (pad.reduced (1.3f));
    }
    silkText (ref, juce::Rectangle<float> (30.0f, 6.0f).withCentre (c.translated (r + 14.0f, r + 1.0f)), juce::Justification::centredLeft, 5.5f);
    return legs;
}

juce::Point<float> CircuitBoard::tactSwitch (juce::Rectangle<float> key, const juce::String& ref, bool led)
{
    const auto c = key.getCentre();
    const auto sw = juce::Rectangle<float> (15.0f, 15.0f).withCentre (c);
    Body body;
    body.shape.addRectangle (sw.reduced (1.5f));
    body.kind = Body::Kind::tactSwitch;
    bodies.push_back (body);
    for (auto p : { sw.getTopLeft(), sw.getTopRight(), sw.getBottomLeft(), sw.getBottomRight() })
        pads.addRectangle (juce::Rectangle<float> (3.6f, 2.6f).withCentre (p));
    silkRect (sw.expanded (1.5f));
    if (led)
    {
        const auto l = juce::Rectangle<float> (4.0f, 2.6f).withCentre (c.translated (key.getWidth() * 0.5f - 9.0f, -key.getHeight() * 0.5f + 6.0f));
        pads.addRectangle (l.withWidth (1.2f));
        pads.addRectangle (l.withTrimmedLeft (2.8f));
        Body b;
        b.shape.addRectangle (l.reduced (1.0f, 0.2f));
        b.kind = Body::Kind::led;
        bodies.push_back (b);
    }
    // The reference sits just under the key's lower edge, where the gap between keys shows it.
    silkText (ref, juce::Rectangle<float> (key.getX() + 2.0f, key.getBottom() + 0.8f, 24.0f, 5.0f), juce::Justification::topLeft, 4.8f);
    return sw.getBottomRight().translated (0.0f, 1.3f);
}

std::vector<juce::Point<float>> CircuitBoard::header (juce::Point<float> start, int n, float pitch, bool horizontal, const juce::String& ref)
{
    std::vector<juce::Point<float>> out;
    for (int i = 0; i < n; ++i)
    {
        const auto p = horizontal ? start.translated ((float) i * pitch, 0.0f) : start.translated (0.0f, (float) i * pitch);
        const auto pad = juce::Rectangle<float> (pitch * 0.72f, pitch * 0.72f).withCentre (p);
        if (i == 0) pads.addRectangle (pad); else pads.addEllipse (pad);
        holes.addEllipse (pad.reduced (pitch * 0.2f));
        out.push_back (p);
    }
    const auto last = out.back();
    auto outline = juce::Rectangle<float> (start, last).expanded (pitch * 0.55f);
    silkRect (outline);
    if (ref.isNotEmpty())
        silkText (ref, horizontal ? juce::Rectangle<float> (outline.getRight() + 2.0f, outline.getY() - 1.0f, 20.0f, 6.0f)
                                  : juce::Rectangle<float> (outline.getX() - 1.0f, outline.getBottom() + 1.0f, 20.0f, 6.0f),
                  juce::Justification::centredLeft, 5.2f);
    return out;
}

void CircuitBoard::flexCable (juce::Rectangle<float> cable, int conductors, const juce::String& ref)
{
    Body ribbon;
    ribbon.shape.addRectangle (cable);
    ribbon.kind = Body::Kind::ribbon;
    ribbon.marking = juce::String (conductors);
    ribbon.markArea = cable;
    bodies.push_back (ribbon);

    // The ZIF connector at the top end of the ribbon, with its darker latch.
    const auto conn = juce::Rectangle<float> (cable.getWidth() + 8.0f, 7.0f).withCentre ({ cable.getCentreX(), cable.getY() + 1.0f });
    for (float s : { -1.0f, 1.0f })
        pads.addRectangle (juce::Rectangle<float> (3.0f, 5.0f).withCentre ({ conn.getCentreX() + s * (conn.getWidth() * 0.5f + 1.0f), conn.getCentreY() }));
    Body c;
    c.shape.addRectangle (conn);
    c.kind = Body::Kind::connector;
    bodies.push_back (c);
    silkText (ref, juce::Rectangle<float> (conn.getRight() + 4.0f, conn.getY(), 20.0f, 6.0f), juce::Justification::centredLeft, 5.2f);
}

//==============================================================================
void CircuitBoard::chipPassive (juce::Point<float> c, bool horizontal, bool capacitor, const juce::String& ref)
{
    auto r = horizontal ? juce::Rectangle<float> (6.4f, 3.2f).withCentre (c) : juce::Rectangle<float> (3.2f, 6.4f).withCentre (c);
    if (horizontal) { pads.addRectangle (r.withWidth (2.0f).expanded (0.3f)); pads.addRectangle (r.withTrimmedLeft (4.4f).expanded (0.3f)); }
    else            { pads.addRectangle (r.withHeight (2.0f).expanded (0.3f)); pads.addRectangle (r.withTrimmedTop (4.4f).expanded (0.3f)); }
    Body b;
    b.shape.addRectangle (horizontal ? r.reduced (1.7f, 0.0f) : r.reduced (0.0f, 1.7f));
    b.kind = capacitor ? Body::Kind::ceramic : Body::Kind::resistor;
    bodies.push_back (b);
    if (ref.isNotEmpty())
        silkText (ref, horizontal ? r.translated (0.0f, -5.0f).withHeight (5.0f) : r.translated (4.0f, 0.0f).withWidth (14.0f),
                  horizontal ? juce::Justification::centred : juce::Justification::centredLeft, 4.6f);
}

void CircuitBoard::electrolytic (juce::Point<float> c, float d, const juce::String& ref)
{
    const auto box = juce::Rectangle<float> (d + 2.0f, d + 2.0f).withCentre (c);
    pads.addRectangle (juce::Rectangle<float> (3.0f, d * 0.4f).withCentre ({ box.getX() - 0.5f, c.y }));
    pads.addRectangle (juce::Rectangle<float> (3.0f, d * 0.4f).withCentre ({ box.getRight() + 0.5f, c.y }));
    juce::Path base;   // the plastic base with two cut corners, then the can
    base.addPolygon (c, 8, (d + 2.0f) * 0.62f, juce::MathConstants<float>::pi / 8.0f);
    Body plinth;
    plinth.shape = base;
    plinth.kind = Body::Kind::connector;
    bodies.push_back (plinth);
    Body can;
    can.shape.addEllipse (juce::Rectangle<float> (d, d).withCentre (c));
    can.kind = Body::Kind::electrolytic;
    bodies.push_back (can);
    silkText ("+", juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ box.getX() - 4.0f, box.getY() }), juce::Justification::centred, 6.0f);
    silkText (ref, juce::Rectangle<float> (box.getX(), box.getBottom() + 1.0f, 24.0f, 6.0f), juce::Justification::topLeft, 5.0f);
}

void CircuitBoard::crystal (juce::Point<float> c, bool horizontal, const juce::String& ref)
{
    const auto r = horizontal ? juce::Rectangle<float> (13.0f, 5.4f).withCentre (c) : juce::Rectangle<float> (5.4f, 13.0f).withCentre (c);
    if (horizontal) { pads.addRectangle (juce::Rectangle<float> (3.0f, 4.0f).withCentre ({ r.getX() - 0.5f, c.y })); pads.addRectangle (juce::Rectangle<float> (3.0f, 4.0f).withCentre ({ r.getRight() + 0.5f, c.y })); }
    else            { pads.addRectangle (juce::Rectangle<float> (4.0f, 3.0f).withCentre ({ c.x, r.getY() - 0.5f })); pads.addRectangle (juce::Rectangle<float> (4.0f, 3.0f).withCentre ({ c.x, r.getBottom() + 0.5f })); }
    Body b;
    b.shape.addRoundedRectangle (r, 2.6f);
    b.kind = Body::Kind::metal;
    bodies.push_back (b);
    silkText (ref, juce::Rectangle<float> (r.getRight() + 2.0f, r.getY(), 14.0f, 6.0f), juce::Justification::centredLeft, 5.0f);
}

void CircuitBoard::diode (juce::Point<float> c, bool horizontal)
{
    const auto r = horizontal ? juce::Rectangle<float> (6.0f, 3.0f).withCentre (c) : juce::Rectangle<float> (3.0f, 6.0f).withCentre (c);
    if (horizontal) { pads.addRectangle (juce::Rectangle<float> (1.8f, 2.6f).withCentre ({ r.getX(), c.y })); pads.addRectangle (juce::Rectangle<float> (1.8f, 2.6f).withCentre ({ r.getRight(), c.y })); }
    else            { pads.addRectangle (juce::Rectangle<float> (2.6f, 1.8f).withCentre ({ c.x, r.getY() })); pads.addRectangle (juce::Rectangle<float> (2.6f, 1.8f).withCentre ({ c.x, r.getBottom() })); }
    Body b;
    b.shape.addRectangle (horizontal ? r.reduced (1.0f, 0.0f) : r.reduced (0.0f, 1.0f));
    b.kind = Body::Kind::epoxy;
    b.marking = "|";
    b.markArea = horizontal ? r.withWidth (2.6f).translated (1.0f, 0.0f) : r.withHeight (2.6f).translated (0.0f, 1.0f);
    bodies.push_back (b);
}

void CircuitBoard::standoff (juce::Point<float> c, float d)
{
    pads.addEllipse (juce::Rectangle<float> (d, d).withCentre (c));
    holes.addEllipse (juce::Rectangle<float> (d * 0.48f, d * 0.48f).withCentre (c));
    for (int i = 0; i < 8; ++i)   // stitching vias round the plated hole
    {
        const float a = (float) i * juce::MathConstants<float>::twoPi / 8.0f;
        holes.addEllipse (juce::Rectangle<float> (0.9f, 0.9f).withCentre (c.translated (std::cos (a) * d * 0.36f, std::sin (a) * d * 0.36f)));
    }
}

void CircuitBoard::via (juce::Point<float> c)
{
    pads.addEllipse (juce::Rectangle<float> (2.8f, 2.8f).withCentre (c));
    holes.addEllipse (juce::Rectangle<float> (1.1f, 1.1f).withCentre (c));
}

void CircuitBoard::testPoint (juce::Point<float> c, const juce::String& label)
{
    pads.addEllipse (juce::Rectangle<float> (4.0f, 4.0f).withCentre (c));
    silk.addEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre (c));
    silkText (label, juce::Rectangle<float> (c.x + 4.5f, c.y - 3.0f, 24.0f, 6.0f), juce::Justification::centredLeft, 5.0f);
}

//==============================================================================
void CircuitBoard::trace (std::initializer_list<juce::Point<float>> points, float width)
{
    trace (std::vector<juce::Point<float>> (points), width);
}

void CircuitBoard::trace (const std::vector<juce::Point<float>>& points, float width)
{
    traces.push_back (chamferedPolyline (points, 3.5f + width));
    traceWidths.push_back (width);
}

void CircuitBoard::route (juce::Point<float> from, juce::Point<float> to, float channelY, float width)
{
    trace ({ from, pt (from.x, channelY), pt (to.x, channelY), to }, width);
}

void CircuitBoard::routeH (juce::Point<float> from, juce::Point<float> to, float channelX, float width)
{
    trace ({ from, pt (channelX, from.y), pt (channelX, to.y), to }, width);
}

void CircuitBoard::pour (juce::Rectangle<float> area)
{
    pourArea.addRoundedRectangle (area, 3.0f);
}

void CircuitBoard::silkText (const juce::String& t, juce::Rectangle<float> area, juce::Justification j, float height)
{
    texts.push_back ({ t, area, j, height, {} });
}

void CircuitBoard::silkRect (juce::Rectangle<float> r, float corner)
{
    if (corner > 0.0f) silk.addRoundedRectangle (r, corner);
    else               silk.addRectangle (r);
}

void CircuitBoard::silkLine (juce::Point<float> a, juce::Point<float> b)
{
    juce::Path p;
    p.addLineSegment ({ a, b }, 0.6f);
    silk.addPath (p);
}

//==============================================================================
void CircuitBoard::paint (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour mask, juce::Colour padColour) const
{
    // Solder mask over the laminate, lit from the top left.
    g.setGradientFill (juce::ColourGradient (mask.brighter (0.16f), area.getX(), area.getY(), mask.darker (0.30f), area.getRight(), area.getBottom(), false));
    g.fillRect (area);

    // The glass weave of the laminate shows faintly through the mask.
    {
        juce::Graphics::ScopedSaveState s (g);
        g.setColour (juce::Colours::black.withAlpha (0.05f));
        for (float y = area.getY(); y < area.getBottom(); y += 3.0f)
            g.fillRect (area.getX(), y, area.getWidth(), 1.0f);
    }

    const auto copper = mask.brighter (0.95f).withMultipliedSaturation (1.15f);

    // Ground pours: copper under the mask, cross-hatched.
    if (! pourArea.isEmpty())
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (pourArea);
        g.setColour (copper.withAlpha (0.16f));
        g.fillPath (pourArea);
        g.setColour (copper.withAlpha (0.20f));
        const auto b = pourArea.getBounds();
        for (float x = b.getX() - b.getHeight(); x < b.getRight(); x += 4.0f)
        {
            g.drawLine (x, b.getBottom(), x + b.getHeight(), b.getY(), 0.8f);
            g.drawLine (x, b.getY(), x + b.getHeight(), b.getBottom(), 0.8f);
        }
    }

    // Traces: copper under the mask reads lighter than the bare mask, with a lit upper edge.
    for (size_t i = 0; i < traces.size(); ++i)
    {
        const float w = traceWidths[i];
        g.setColour (mask.darker (0.4f).withAlpha (0.55f));
        g.strokePath (traces[i], juce::PathStrokeType (w + 0.8f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded),
                      juce::AffineTransform::translation (0.3f, 0.5f));
        g.setColour (copper.withAlpha (0.85f));
        g.strokePath (traces[i], juce::PathStrokeType (juce::jmax (1.0f, w), juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
    }

    // Exposed pads (gold), then the drilled holes.
    {
        const auto b = area;
        g.setGradientFill (juce::ColourGradient (padColour.brighter (0.25f), b.getX(), b.getY(), padColour.darker (0.15f), b.getRight(), b.getBottom(), false));
        g.fillPath (pads);
        g.setColour (juce::Colour (0xff0b0c0b));
        g.fillPath (holes);
    }

    // The parts.
    for (const auto& body : bodies)
    {
        const auto r = body.shape.getBounds();
        switch (body.kind)
        {
            case Body::Kind::epoxy:
            {
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2a2b2e), r.getX(), r.getY(), juce::Colour (0xff111214), r.getRight(), r.getBottom(), false));
                g.fillPath (body.shape);
                g.setColour (juce::Colours::white.withAlpha (0.10f));
                g.strokePath (body.shape, juce::PathStrokeType (0.6f));
                if (body.marking == "|")
                {
                    g.setColour (juce::Colour (0xffb8b8b8));
                    g.fillRect (body.markArea.reduced (0.6f, 0.0f));
                }
                else if (body.marking.isNotEmpty() && r.getWidth() > 8.0f)
                {
                    juce::Graphics::ScopedSaveState s (g);
                    const auto c = body.markArea.getCentre();
                    auto box = body.markArea;
                    if (std::abs (body.angle) > 0.001f)
                    {
                        g.addTransform (juce::AffineTransform::rotation (body.angle, c.x, c.y));
                        box = juce::Rectangle<float> (box.getHeight(), box.getWidth()).withCentre (c);
                    }
                    g.setColour (juce::Colour (0xffcfd1d4).withAlpha (0.55f));
                    g.setFont (font.withHeight (juce::jlimit (3.6f, 6.5f, box.getHeight() * 0.34f)));
                    g.drawFittedText (body.marking, box.toNearestInt(), juce::Justification::centred, 3, 0.6f);
                }
                break;
            }
            case Body::Kind::metal:
            {
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xffe3e5e8), r.getX(), r.getY(), juce::Colour (0xff8a8d92), r.getRight(), r.getBottom(), false));
                g.fillPath (body.shape);
                g.setColour (juce::Colours::black.withAlpha (0.35f));
                g.strokePath (body.shape, juce::PathStrokeType (0.5f));
                break;
            }
            case Body::Kind::ceramic:
                g.setColour (juce::Colour (0xffb79a72));
                g.fillPath (body.shape);
                break;
            case Body::Kind::resistor:
                g.setColour (juce::Colour (0xff141414));
                g.fillPath (body.shape);
                break;
            case Body::Kind::led:
                g.setColour (juce::Colour (0xffe8e4d0).withAlpha (0.9f));
                g.fillPath (body.shape);
                g.setColour (juce::Colour (0xffd9b44a));
                g.fillEllipse (juce::Rectangle<float> (1.0f, 1.0f).withCentre (r.getCentre()));
                break;
            case Body::Kind::tactSwitch:
            {
                g.setColour (juce::Colour (0xff1a1a1c));
                g.fillPath (body.shape);
                g.setColour (juce::Colour (0xff3a3b40));
                g.fillEllipse (r.reduced (r.getWidth() * 0.22f));
                g.setColour (juce::Colours::white.withAlpha (0.10f));
                g.drawEllipse (r.reduced (r.getWidth() * 0.22f), 0.6f);
                break;
            }
            case Body::Kind::connector:
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3833), r.getX(), r.getY(), juce::Colour (0xff17161a), r.getX(), r.getBottom(), false));
                g.fillPath (body.shape);
                break;
            case Body::Kind::electrolytic:
            {
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff0f2f4), r.getX(), r.getY(), juce::Colour (0xff8c9096), r.getRight(), r.getBottom(), true));
                g.fillPath (body.shape);
                juce::Graphics::ScopedSaveState s (g);   // the dark sleeve quadrant (negative side)
                g.reduceClipRegion (body.shape);
                g.setColour (juce::Colour (0xff1c1c22));
                g.fillRect (r.withTrimmedLeft (r.getWidth() * 0.72f));
                g.setColour (juce::Colours::black.withAlpha (0.45f));   // the vent cross
                g.drawLine (r.getCentreX() - r.getWidth() * 0.22f, r.getCentreY(), r.getCentreX() + r.getWidth() * 0.22f, r.getCentreY(), 0.6f);
                g.drawLine (r.getCentreX(), r.getCentreY() - r.getHeight() * 0.22f, r.getCentreX(), r.getCentreY() + r.getHeight() * 0.22f, 0.6f);
                break;
            }
            case Body::Kind::ribbon:
            {
                g.setColour (juce::Colour (0xffc7801f).withAlpha (0.82f));
                g.fillPath (body.shape);
                const int n = body.marking.getIntValue();
                g.setColour (juce::Colour (0xffe6b264).withAlpha (0.75f));
                for (int i = 0; i < n; ++i)
                {
                    const float x = r.getX() + 2.0f + (r.getWidth() - 4.0f) * ((float) i + 0.5f) / (float) n;
                    g.fillRect (x - 0.3f, r.getY(), 0.6f, r.getHeight());
                }
                g.setColour (juce::Colours::black.withAlpha (0.25f));
                g.strokePath (body.shape, juce::PathStrokeType (0.6f));
                break;
            }
        }
    }

    // Leads (tinned) over the pads, then the silkscreen.
    g.setColour (juce::Colour (0xffc4c7cb));
    g.fillPath (leads);

    const auto silkColour = juce::Colour (0xfff2f2ec).withAlpha (0.78f);
    g.setColour (silkColour);
    g.strokePath (silk, juce::PathStrokeType (0.6f));
    for (const auto& t : texts)
    {
        g.setFont (font.withHeight (t.height));
        g.drawText (t.text, t.area, t.just, false);
    }
}

} // namespace md::ui
