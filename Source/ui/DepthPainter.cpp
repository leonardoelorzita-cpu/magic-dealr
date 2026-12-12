#include "DepthPainter.h"
#include "CustomLookAndFeel.h"
#include <melatonin_blur/melatonin_blur.h>

namespace md::ui
{

//==============================================================================
// Materials of each edition
//==============================================================================
namespace theme
{
namespace
{
    juce::Colour c (juce::uint32 argb) { return juce::Colour (argb); }

    Materials current;

    /** One edition of the instrument per skin: the skin's own palette, its display technology and its parts. */
    Materials base (const juce::String& skin)
    {
        Materials m;
        if (skin == "Ultraviolet Ember")
        {
            // Plum moulding, amber backlit displays, black knurled knobs with lilac caps.
            m.desk = c (0xff0d0a12); m.chassis = c (0xff342b48); m.module = c (0xff433857);
            m.print = c (0xfff4eefc); m.printDim = c (0xffc9bedd); m.printFaint = c (0xff9b8fb4);
            m.glass = c (0xff150d07); m.lcdInk = c (0xffffbf73); m.lcdDim = c (0xffb07236); m.lcdFaint = c (0xff4f3219); m.lcdLine = c (0xff8a5527); m.lcdRibbon = c (0xff9c5a22);
            m.knobSkirt = c (0xff17121e); m.knobCap = c (0xffc9bfd9); m.knobInk = c (0xff17121e);
            m.keyCap = c (0xff5e5077); m.keyInk = c (0xfff4eefc);
            m.ivory = c (0xffece6f2); m.ebony = c (0xff1f1828);
            m.acrylic = c (0xfffff1e2); m.pcb = c (0xff31244a); m.pads = c (0xffd2a95e); m.metal = c (0xffb9b3c4);
            m.paper = c (0xfff3e9d8); m.paperInk = c (0xff2a2036);
        }
        else if (skin == "Midnight")
        {
            // Black moulding, ice-white backlit displays, graphite keys, silver caps.
            m.desk = c (0xff060709); m.chassis = c (0xff1b1d25); m.module = c (0xff272a34);
            m.print = c (0xffdfe2ec); m.printDim = c (0xff9ba0b2); m.printFaint = c (0xff666b7e);
            m.glass = c (0xff07080b); m.lcdInk = c (0xffdcf2ff); m.lcdDim = c (0xff7393a8); m.lcdFaint = c (0xff26343e); m.lcdLine = c (0xff4d6b80); m.lcdRibbon = c (0xff2f6585);
            m.knobSkirt = c (0xff0f1014); m.knobCap = c (0xffd3d6dc); m.knobInk = c (0xff15161b);
            m.keyCap = c (0xff383c4a); m.keyInk = c (0xffe3e6ef);
            m.ivory = c (0xffcfd2db); m.ebony = c (0xff131419);
            m.acrylic = c (0xffdfe6f5); m.pcb = c (0xff1b3a2d); m.pads = c (0xffc9a45c); m.metal = c (0xffaeb2ba);
            m.paper = c (0xffe9e6df); m.paperInk = c (0xff1b1d25);
        }
        else if (skin == "Harbor Blue")
        {
            // Blue polycarbonate, positive (dark ink) STN displays, cream keys, navy knobs with cream caps.
            m.desk = c (0xff0d1620); m.chassis = c (0xff355173); m.module = c (0xff446488);   // 3 % darker, as the Harbor Blue skin
            m.print = c (0xfff5ecdc); m.printDim = c (0xffd8cbb2); m.printFaint = c (0xffa9b6c6);
            m.glass = c (0xffb6c09f); m.lcdInk = c (0xff1a2730); m.lcdDim = c (0xff4f5d4a); m.lcdFaint = c (0xff95a084); m.lcdLine = c (0xff4a5847); m.lcdRibbon = c (0xff8a9a7a);
            m.positiveLcd = true;
            m.knobSkirt = c (0xff1d2d42); m.knobCap = c (0xfff3ecdd); m.knobInk = c (0xff1d2d42);
            m.keyCap = c (0xfff0e7d6); m.keyInk = c (0xff23364d);
            m.ivory = c (0xfff2e8d4); m.ebony = c (0xff21324a);
            m.acrylic = c (0xffeaf4ff); m.pcb = c (0xff1e3a2c); m.pads = c (0xffd8b46a); m.metal = c (0xffc2c4c6);
            m.paper = c (0xfff5ecdc); m.paperInk = c (0xff23364d);
        }
        else
        {
            // Graphite Violet (default): the skin's cool grey mouldings, violet backlit displays,
            // graphite knurled knobs with satin silver caps, light keys.
            m.desk = c (0xff17171b); m.chassis = c (0xffb2b3b9); m.module = c (0xffc8c9ce);
            m.print = c (0xff25262c); m.printDim = c (0xff4f5058); m.printFaint = c (0xff75767e);
            m.glass = c (0xff15131c); m.lcdInk = c (0xffe6e0ff); m.lcdDim = c (0xff9089bb); m.lcdFaint = c (0xff3a3754); m.lcdLine = c (0xff6c66a0); m.lcdRibbon = c (0xff4b4290);
            m.knobSkirt = c (0xff2a2b31); m.knobCap = c (0xffd9dade); m.knobInk = c (0xff2a2b31);
            m.keyCap = c (0xffe4e5e9); m.keyInk = c (0xff25262c);
            m.ivory = c (0xfff2f2f4); m.ebony = c (0xff1f2025);
            m.acrylic = c (0xfff5f4fb); m.pcb = c (0xff1e3a2c); m.pads = c (0xffcfa65c); m.metal = c (0xffb8babf);
            m.paper = c (0xfff1ede2); m.paperInk = c (0xff25262c);
        }
        return m;
    }
}

const Materials& materials() { return current; }

void refresh (const juce::String& skinName, juce::Colour accent)
{
    current = base (skinName);
    auto& m = current;
    m.accent = accent;
    m.led = accent.withSaturation (juce::jmin (1.0f, accent.getSaturation() * 1.1f)).withBrightness (juce::jmax (0.85f, accent.getBrightness()));
    m.activeCap = accent;
    m.activeInk = accent.getPerceivedBrightness() > 0.62f ? c (0xff221c14) : c (0xfffbf9ff);
    m.lcdAccent = m.positiveLcd ? accent.withBrightness (0.38f).withSaturation (juce::jmin (1.0f, accent.getSaturation() + 0.25f))
                                : accent.brighter (0.25f);
    m.segment = m.led;
}
} // namespace theme

//==============================================================================
namespace
{
    using theme::Shadow;
    const theme::Materials& mat() { return theme::materials(); }

    float brightness (juce::Colour col) { return col.getPerceivedBrightness(); }
    juce::Colour lift (juce::Colour col, float amount)  { return col.interpolatedWith (juce::Colours::white, amount); }
    juce::Colour sink (juce::Colour col, float amount)  { return col.interpolatedWith (juce::Colours::black, amount); }

    //--------------------------------------------------------------------------
    // Shadow cache: one melatonin shadow per (shape, parameters). melatonin keeps the blurred image and only
    // re-renders when the shape or the scale changes, so moving the same shape around is free.
    // FNV-1a over the shape's geometry (relative to its own origin) and the shadow parameters.
    struct KeyHash
    {
        juce::uint64 h = 1469598103934665603ull;
        void add (juce::uint64 v) { for (int i = 0; i < 8; ++i) { h ^= (v >> (i * 8)) & 0xffu; h *= 1099511628211ull; } }
        void add (float f)        { add ((juce::uint64) (juce::int64) std::lround (f * 64.0f)); }
    };

    void addShape (KeyHash& k, const juce::Path& p)
    {
        const auto b = p.getBounds();
        juce::Path::Iterator it (p);
        while (it.next())
        {
            k.add ((juce::uint64) it.elementType);
            k.add (it.x1 - b.getX()); k.add (it.y1 - b.getY());
            k.add (it.x2 - b.getX()); k.add (it.y2 - b.getY());
            k.add (it.x3 - b.getX()); k.add (it.y3 - b.getY());
        }
    }

    void addShadow (KeyHash& k, const Shadow& s, juce::Colour col, float opacity)
    {
        k.add (s.x); k.add (s.y); k.add ((juce::uint64) s.blur); k.add ((juce::uint64) (juce::int64) s.spread);
        k.add ((juce::uint64) col.withMultipliedAlpha (juce::jlimit (0.0f, 1.0f, s.alpha * opacity)).getARGB());
    }

    melatonin::ShadowParametersInt toParams (const Shadow& s, juce::Colour col, float opacity)
    {
        return { col.withMultipliedAlpha (juce::jlimit (0.0f, 1.0f, s.alpha * opacity)), s.blur,
                 { juce::roundToInt (s.x), juce::roundToInt (s.y) }, s.spread };
    }

    template <typename ShadowType>
    using ShadowMap = std::unordered_map<juce::uint64, std::unique_ptr<ShadowType>>;

    template <typename ShadowType>
    ShadowType& cached (ShadowMap<ShadowType>& map, juce::uint64 key, const std::vector<melatonin::ShadowParametersInt>& params)
    {
        if (map.size() > 600) map.clear();   // bounded: a resize or a skin change can leave old shapes behind
        auto& slot = map[key];
        if (slot == nullptr) slot = std::make_unique<ShadowType> (params);
        return *slot;
    }

    /** Everything DepthPainter keeps between paints. Owned by the DepthCacheScopes (one per open editor), never
        by a static: see DepthCacheScope. */
    struct Caches
    {
        ShadowMap<melatonin::DropShadow>  drop;
        ShadowMap<melatonin::InnerShadow> inner;
        juce::Image gridTiles[2], noise;
        std::unordered_map<juce::uint64, juce::Image> knobCaps;
    };

    /** The caches of the open editors, or nothing when no editor is open (then everything is drawn uncached). */
    std::optional<juce::SharedResourcePointer<Caches>> liveCaches()
    {
        return juce::SharedResourcePointer<Caches>::getSharedObjectWithoutCreating();
    }

    template <typename ShadowType>
    void renderShadow (ShadowMap<ShadowType> Caches::* which, juce::uint64 key,
                       const std::vector<melatonin::ShadowParametersInt>& params, juce::Graphics& g, const juce::Path& shape)
    {
        if (const auto live = liveCaches())
            cached (live->get().*which, key, params).render (g, shape);
        else
            ShadowType (params).render (g, shape);   // no editor holds the caches: blur once, keep nothing
    }

    /** 1 px dark line on the right / bottom of each LCD cell, tiled in one fill. */
    juce::Image renderPixelGridTile (bool positive)
    {
        const int n = juce::roundToInt (theme::lcd::pixelPitch);
        juce::Image t (juce::Image::ARGB, n, n, true);
        const auto line = juce::Colours::black.withAlpha (theme::lcd::pixelGrid * (positive ? 1.0f : 1.6f));
        for (int i = 0; i < n; ++i) { t.setPixelAt (n - 1, i, line); t.setPixelAt (i, n - 1, line); }
        return t;
    }

    juce::Image pixelGridTile (bool positive)
    {
        const auto live = liveCaches();
        if (! live.has_value()) return renderPixelGridTile (positive);
        auto& t = live->get().gridTiles[positive ? 1 : 0];
        if (t.isNull()) t = renderPixelGridTile (positive);
        return t;
    }

    //--------------------------------------------------------------------------
    juce::Image renderNoiseTile()
    {
        const int n = theme::grain::tileSize;
        juce::Image img (juce::Image::ARGB, n, n, true);
        juce::Random rng (0x5eed);
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x)
            {
                const auto v = rng.nextBool() ? (juce::uint8) 255 : (juce::uint8) 0;
                img.setPixelAt (x, y, juce::Colour (v, v, v, (juce::uint8) rng.nextInt (256)));
            }
        return img;
    }

    juce::Image noiseTile()
    {
        const auto live = liveCaches();
        if (! live.has_value()) return renderNoiseTile();
        auto& t = live->get().noise;
        if (t.isNull()) t = renderNoiseTile();
        return t;
    }

    /** Strokes the top (or bottom) half of a shape only: bevel lines. */
    void strokeHalf (juce::Graphics& g, const juce::Path& p, juce::Rectangle<float> r, bool top, juce::Colour col, float width)
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion ((top ? r.expanded (4.0f).withHeight (r.getHeight() * 0.5f + 4.0f)
                                 : r.expanded (4.0f).withTrimmedTop (r.getHeight() * 0.5f + 4.0f)).toNearestInt());
        g.setColour (col);
        g.strokePath (p, juce::PathStrokeType (width));
    }

    void drawText (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, const juce::Font& f,
                   juce::Justification just, float spacing)
    {
        if (spacing > 0.0f) CustomLookAndFeel::drawSpacedText (g, text, area, f, spacing, just);
        else { g.setFont (f); g.drawText (text, area, just, false); }
    }
}

juce::Path DepthPainter::rounded (juce::Rectangle<float> r, float radius)
{
    juce::Path p;
    p.addRoundedRectangle (r, juce::jmax (0.0f, juce::jmin (radius, r.getHeight() * 0.5f, r.getWidth() * 0.5f)));
    return p;
}

juce::Path DepthPainter::chamfered (juce::Rectangle<float> r, float k)
{
    k = juce::jmin (k, r.getWidth() * 0.5f, r.getHeight() * 0.5f);
    juce::Path p;
    p.startNewSubPath (r.getX() + k, r.getY());
    p.lineTo (r.getRight() - k, r.getY());
    p.lineTo (r.getRight(), r.getY() + k);
    p.lineTo (r.getRight(), r.getBottom() - k);
    p.lineTo (r.getRight() - k, r.getBottom());
    p.lineTo (r.getX() + k, r.getBottom());
    p.lineTo (r.getX(), r.getBottom() - k);
    p.lineTo (r.getX(), r.getY() + k);
    p.closeSubPath();
    return p;
}

//==============================================================================
// Cache lifetime
//==============================================================================
struct DepthCacheScope::Holder
{
    juce::SharedResourcePointer<Caches> caches;
};

DepthCacheScope::DepthCacheScope() : holder (std::make_unique<Holder>()) {}
DepthCacheScope::~DepthCacheScope() = default;

//==============================================================================
// Shadows
//==============================================================================
void DepthPainter::drawShadow (juce::Graphics& g, const juce::Path& shape, std::initializer_list<Shadow> layers, float opacity)
{
    if (shape.isEmpty() || opacity <= 0.001f) return;
    KeyHash key;
    key.add ((juce::uint64) 1);
    addShape (key, shape);
    std::vector<melatonin::ShadowParametersInt> params;
    for (const auto& s : layers)
    {
        addShadow (key, s, juce::Colours::black, opacity);
        params.push_back (toParams (s, juce::Colours::black, opacity));
    }
    renderShadow (&Caches::drop, key.h, params, g, shape);
}

void DepthPainter::drawShadow (juce::Graphics& g, const juce::Path& shape, Level level, float opacity)
{
    using namespace theme::z;
    switch (level)
    {
        case Level::chassis: drawShadow (g, shape, { chassisDrop }, opacity); break;
        case Level::module:  drawShadow (g, shape, { moduleAmbient, moduleContact }, opacity); break;
        case Level::control: drawShadow (g, shape, { controlAmbient, controlContact }, opacity); break;
        case Level::pressed: drawShadow (g, shape, { pressedAmbient, pressedContact }, opacity); break;
        case Level::recessed: break;
    }
}

void DepthPainter::drawInnerShadow (juce::Graphics& g, const juce::Path& shape, Shadow s, juce::Colour colour)
{
    if (shape.isEmpty() || s.alpha <= 0.001f) return;
    KeyHash key;
    key.add ((juce::uint64) 2);
    addShape (key, shape);
    addShadow (key, s, colour, 1.0f);
    renderShadow (&Caches::inner, key.h, { toParams (s, colour, 1.0f) }, g, shape);
}

void DepthPainter::drawGlow (juce::Graphics& g, const juce::Path& shape, juce::Colour colour, float strength)
{
    if (strength <= 0.001f) return;
    const Shadow glow { 0.0f, 0.0f, theme::z::glowBlur, theme::z::glowAlpha, 1 };
    KeyHash key;
    key.add ((juce::uint64) 3);
    addShape (key, shape);
    addShadow (key, glow, colour, strength);
    renderShadow (&Caches::drop, key.h, { toParams (glow, colour, strength) }, g, shape);
}

void DepthPainter::applyGrain (juce::Graphics& g, const juce::Path& area, float amount)
{
    if (amount <= 0.0f) return;
    juce::Graphics::ScopedSaveState s (g);
    g.setTiledImageFill (noiseTile(), 0, 0, juce::jlimit (0.0f, 1.0f, amount * 2.0f));   // the tile averages 50 % alpha
    g.fillPath (area);
}

//==============================================================================
// Levels
//==============================================================================
void DepthPainter::fillTranslucent (juce::Graphics& g, const juce::Path& p, juce::Rectangle<float> r,
                                    juce::Colour top, juce::Colour bottom, const SeeThrough& st)
{
    juce::Graphics::ScopedSaveState s (g);
    g.reduceClipRegion (p);
    if (st.below != nullptr && st.below->isValid())
    {
        g.setOpacity (1.0f);   // drawImage takes the current colour's alpha
        g.drawImageTransformed (*st.below, juce::AffineTransform::scale (1.0f / st.scale));
    }
    if (st.smoke > 0.0f)
    {
        g.setColour (juce::Colours::black.withAlpha (st.smoke));
        g.fillRect (r);
    }
    g.setGradientFill (juce::ColourGradient (top.withMultipliedAlpha (st.tint), 0, r.getY(), bottom.withMultipliedAlpha (st.tint), 0, r.getBottom(), false));
    g.fillRect (r);
    if (st.gloss > 0.0f)
    {
        // Clear moulding: a broad sheen from the top left and a narrow diagonal band.
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (st.gloss), r.getX(), r.getY(),
                                                 juce::Colours::white.withAlpha (0.0f), r.getX() + r.getWidth() * 0.45f, r.getY() + r.getHeight() * 0.9f, false));
        g.fillRect (r);
    }

    // Frosted (bead-blasted) plates: a fine speckle of pores; clear mouldings stay smooth. Light piped along the edge.
    if (st.gloss <= 0.0f)
        applyGrain (g, p, theme::smoke::pores);
    g.setColour (juce::Colours::white.withAlpha (theme::smoke::edgeGlow));
    g.strokePath (p, juce::PathStrokeType (3.0f));
    g.setColour (juce::Colours::white.withAlpha (theme::smoke::edgeGlow * 0.5f));
    g.strokePath (p, juce::PathStrokeType (7.0f));
}

void DepthPainter::drawWindow (juce::Graphics& g, juce::Rectangle<float> r, float radius, const SeeThrough& st)
{
    const auto& m = mat();
    const auto p = rounded (r, radius);
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (p);
        if (st.below != nullptr && st.below->isValid())
        {
        g.setOpacity (1.0f);   // drawImage takes the current colour's alpha
        g.drawImageTransformed (*st.below, juce::AffineTransform::scale (1.0f / st.scale));
    }
        g.setColour (juce::Colours::black.withAlpha (st.smoke));
        g.fillRect (r);
        g.setColour (m.chassis.withAlpha (st.tint));
        g.fillRect (r);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (st.gloss * 1.4f), r.getX(), r.getY(),
                                                 juce::Colours::white.withAlpha (0.0f), r.getX() + r.getWidth() * 0.5f, r.getBottom(), false));
        g.fillRect (r);
    }
    drawInnerShadow (g, p, theme::smoke::windowWall);

    // The cut edge of the plate: dark parting line, lit lower lip.
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.strokePath (rounded (r.expanded (0.5f), radius + 0.5f), juce::PathStrokeType (1.0f));
    juce::Graphics::ScopedSaveState s (g);
    g.reduceClipRegion (r.withTrimmedTop (r.getHeight() * 0.5f).expanded (2.0f, 2.0f).toNearestInt());
    g.setColour (juce::Colours::white.withAlpha (theme::z::recessLip));
    g.strokePath (rounded (r.expanded (1.5f), radius + 1.5f), juce::PathStrokeType (1.0f));
}

void DepthPainter::drawChassis (juce::Graphics& g, juce::Rectangle<float> window, const SeeThrough* st)
{
    using namespace theme::z;
    const auto& m = mat();

    // The desk / window behind the instrument: dark, a soft pool of light from above.
    juce::ColourGradient desk (lift (m.desk, 0.06f), window.getCentreX(), window.getY(),
                               sink (m.desk, 0.35f), window.getCentreX(), window.getBottom() + window.getHeight() * 0.4f, true);
    g.setGradientFill (desk);
    g.fillRect (window);

    const auto r = window.reduced (chassisInset);
    const auto p = rounded (r, chassisRadius);
    drawShadow (g, p, Level::chassis);

    if (st != nullptr)
        fillTranslucent (g, p, r, lift (m.chassis, chassisGradient), sink (m.chassis, chassisGradient), *st);
    else
    {
        g.setGradientFill (juce::ColourGradient (lift (m.chassis, chassisGradient), 0, r.getY(), sink (m.chassis, chassisGradient), 0, r.getBottom(), false));
        g.fillPath (p);
        applyGrain (g, p, theme::grain::chassis);
    }

    // Outer bevel: 1 px light on top, 1 px dark at the bottom, a fine dark parting line all round.
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.strokePath (p, juce::PathStrokeType (1.0f));
    const auto bevel = rounded (r.reduced (1.0f), chassisRadius - 1.0f);
    strokeHalf (g, bevel, r, true, juce::Colours::white.withAlpha (chassisBevelLight), 1.0f);
    strokeHalf (g, bevel, r, false, juce::Colours::black.withAlpha (chassisBevelDark), 1.0f);
}

void DepthPainter::drawRaised (juce::Graphics& g, juce::Rectangle<float> r, float radius, Level level, juce::Colour surface, bool shadow,
                               const SeeThrough* st)
{
    using namespace theme::z;
    const auto p = rounded (r, radius);
    if (shadow) drawShadow (g, p, level);

    const bool dark = brightness (surface) < 0.4f;
    if (st != nullptr)
        fillTranslucent (g, p, r, lift (surface, moduleGradient), sink (surface, moduleGradient * 0.7f), *st);
    else
    {
        g.setGradientFill (juce::ColourGradient (lift (surface, moduleGradient), 0, r.getY(), sink (surface, moduleGradient * 0.7f), 0, r.getBottom(), false));
        g.fillPath (p);
    }
    applyGrain (g, p, theme::grain::module);

    // Edge definition, then the 1 px highlight along the top (and, fainter, the left) and the dark bottom line.
    g.setColour (juce::Colours::black.withAlpha (dark ? 0.45f : 0.16f));
    g.strokePath (p, juce::PathStrokeType (1.0f));
    const float rr = juce::jmin (radius, r.getHeight() * 0.5f);
    g.setColour (juce::Colours::white.withAlpha (moduleTopHighlight * (dark ? 0.45f : 1.0f)));
    g.fillRect (juce::Rectangle<float> (r.getX() + rr, r.getY() + 0.5f, r.getWidth() - 2.0f * rr, 1.0f));
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (moduleTopHighlight * (dark ? 0.25f : 0.5f)), 0, r.getY() + rr,
                                             juce::Colours::white.withAlpha (0.0f), 0, r.getBottom() - rr, false));
    g.fillRect (juce::Rectangle<float> (r.getX() + 0.5f, r.getY() + rr, 1.0f, r.getHeight() - 2.0f * rr));
    g.setColour (juce::Colours::black.withAlpha (moduleBottomLine * (dark ? 1.4f : 1.0f)));
    g.fillRect (juce::Rectangle<float> (r.getX() + rr, r.getBottom() - 1.5f, r.getWidth() - 2.0f * rr, 1.0f));
}

void DepthPainter::drawRecessed (juce::Graphics& g, juce::Rectangle<float> r, float radius, juce::Colour floor)
{
    using namespace theme::z;
    const auto p = rounded (r, radius);

    // Dark bevel cut around the opening (heavier on the shaded top edge).
    {
        const float b = recessBevel;
        const auto bevel = rounded (r.expanded (b * 0.5f), radius + b * 0.5f);
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (recessBevelAlpha), 0, r.getY(),
                                                 juce::Colours::black.withAlpha (recessBevelAlpha * 0.35f), 0, r.getBottom(), false));
        g.strokePath (bevel, juce::PathStrokeType (b));
    }

    g.setGradientFill (juce::ColourGradient (sink (floor, 0.06f), 0, r.getY(), floor, 0, r.getBottom(), false));
    g.fillPath (p);
    drawInnerShadow (g, p, recessInner);

    // The lit lip of the lower edge.
    juce::Graphics::ScopedSaveState s (g);
    g.reduceClipRegion (r.withTrimmedTop (r.getHeight() * 0.5f).expanded (2.0f, 0.0f).toNearestInt());
    g.setColour (juce::Colours::white.withAlpha (recessLip * (brightness (floor) < 0.3f ? 0.6f : 1.0f)));
    g.strokePath (rounded (r.reduced (0.5f), radius), juce::PathStrokeType (1.0f));
}

//==============================================================================
// Displays
//==============================================================================
juce::Rectangle<float> DepthPainter::drawLCD (juce::Graphics& g, juce::Rectangle<float> window, float radius, float wall)
{
    using namespace theme::z;
    // The window is sunk into the surface: a sloped wall all round (in shade at the top, lit at the bottom),
    // a dark bevel where it meets the surface, then the black gasket and the backlit panel.
    if (wall > 0.0f)
    {
        const auto outer = window.expanded (wall);
        juce::Path ring = rounded (outer, radius + wall);
        ring.addPath (rounded (window, radius));
        ring.setUsingNonZeroWinding (false);
        juce::ColourGradient slope (juce::Colours::black.withAlpha (0.42f), 0, outer.getY(), juce::Colours::black.withAlpha (0.10f), 0, outer.getBottom(), false);
        slope.addColour (0.55, juce::Colours::black.withAlpha (0.22f));
        g.setGradientFill (slope);
        g.fillPath (ring);
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (outer.withTrimmedTop (outer.getHeight() * 0.5f).toNearestInt());
        g.setColour (juce::Colours::white.withAlpha (recessLip));
        g.strokePath (rounded (outer.reduced (0.5f), radius + wall - 0.5f), juce::PathStrokeType (1.0f));
    }
    {
        const auto outer = window.expanded (wall);
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (recessBevelAlpha * 1.3f), 0, outer.getY(),
                                                 juce::Colours::black.withAlpha (recessBevelAlpha * 0.4f), 0, outer.getBottom(), false));
        g.strokePath (rounded (outer.expanded (0.5f), radius + wall + 0.5f), juce::PathStrokeType (1.0f));
    }
    g.setColour (juce::Colour (0xff060608));
    g.fillPath (rounded (window, radius));
    const auto panel = window.reduced (theme::lcd::gasket);
    drawLCDPanel (g, panel, juce::jmax (1.0f, radius - theme::lcd::gasket));
    return panel;
}

void DepthPainter::drawLCDPanel (juce::Graphics& g, juce::Rectangle<float> panel, float radius)
{
    const auto& m = mat();
    const auto p = rounded (panel, radius);
    const float bl = theme::lcd::backlight;
    // Backlight diffuser: brightest in the middle, falling off towards the frame.
    const auto centre = m.positiveLcd ? lift (m.glass, bl * 0.35f) : m.glass.interpolatedWith (m.lcdRibbon, bl * 1.4f);
    const auto edge   = m.positiveLcd ? sink (m.glass, bl * 0.55f) : sink (m.glass, 0.45f);
    juce::ColourGradient lit (centre, panel.getCentreX(), panel.getCentreY() - panel.getHeight() * 0.08f,
                              edge, panel.getX() - panel.getWidth() * 0.05f, panel.getBottom(), true);
    g.setGradientFill (lit);
    g.fillPath (p);
}

void DepthPainter::drawLCDGlass (juce::Graphics& g, juce::Rectangle<float> panel, float radius)
{
    using namespace theme;
    const auto& m = mat();
    const auto p = rounded (panel, radius);
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (p);

        // Pixel grid: the dark gaps between the cells, over the content (one tiled fill).
        g.setTiledImageFill (pixelGridTile (m.positiveLcd), juce::roundToInt (panel.getX()), juce::roundToInt (panel.getY()), 1.0f);
        g.fillRect (panel);

        // Cover glass: one diagonal reflection band from the softbox above-left, and a faint sheen at the top.
        juce::Path band;
        const float h = panel.getHeight(), w = juce::jmax (h * 0.9f, panel.getWidth() * 0.16f);
        const float x0 = panel.getX() + panel.getWidth() * 0.10f;
        band.addQuadrilateral (x0, panel.getY(), x0 + w, panel.getY(), x0 + w - h * 0.8f, panel.getBottom(), x0 - h * 0.8f, panel.getBottom());
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (lcd::reflection), x0, panel.getY(),
                                                 juce::Colours::white.withAlpha (lcd::reflection * 0.25f), x0 - h * 0.5f, panel.getBottom(), false));
        g.fillPath (band);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (lcd::reflection * 0.6f), 0, panel.getY(),
                                                 juce::Colours::white.withAlpha (0.0f), 0, panel.getY() + juce::jmin (14.0f, h * 0.35f), false));
        g.fillRect (panel);
    }
    // The frame's shadow falls onto the panel under the glass; the polished glass edge; the lit lip below.
    drawInnerShadow (g, p, z::recessInner);
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.strokePath (rounded (panel.reduced (0.5f), radius), juce::PathStrokeType (0.8f));

    const auto window = panel.expanded (lcd::gasket);
    juce::Graphics::ScopedSaveState s (g);
    g.reduceClipRegion (window.expanded (2.0f).withTrimmedTop (window.getHeight() * 0.5f + 2.0f).toNearestInt());
    g.setColour (juce::Colours::white.withAlpha (z::recessLip));
    g.strokePath (rounded (window.expanded (0.5f).translated (0.0f, 0.5f), radius + lcd::gasket), juce::PathStrokeType (1.0f));
}

void DepthPainter::drawLCDText (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, const juce::Font& f,
                                juce::Colour colour, juce::Justification just, float minimumScale)
{
    g.setFont (f);
    const auto r = area.toNearestInt();
    if (! mat().positiveLcd)
    {
        // Backlit segments bleed a little light around themselves.
        g.setColour (colour.withAlpha (theme::lcd::textGlow * 0.32f));
        for (auto o : { juce::Point<int> (-1, 0), juce::Point<int> (1, 0), juce::Point<int> (0, -1), juce::Point<int> (0, 1) })
            g.drawFittedText (text, r + o, just, 1, minimumScale);
    }
    g.setColour (colour);
    g.drawFittedText (text, r, just, 1, minimumScale);
}

void DepthPainter::drawSevenSegment (juce::Graphics& g, const juce::String& digits, juce::Rectangle<float> area, juce::Colour on)
{
    static const int masks[10] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f };   // gfedcba
    const auto off = on.withAlpha (theme::lcd::ghost);
    const int n = juce::jmax (1, digits.length());
    const float cellW = area.getWidth() / (float) n;
    const float h = area.getHeight(), w = juce::jmin (cellW * 0.78f, h * 0.55f), t = juce::jmax (1.6f, h * 0.12f);
    const float skew = 0.10f;

    for (int i = 0; i < n; ++i)
    {
        const auto ch = digits[i];
        const int mask = (ch >= '0' && ch <= '9') ? masks[ch - '0'] : 0;
        const float x0 = area.getX() + cellW * (float) i + (cellW - w) * 0.5f, y0 = area.getY();

        auto seg = [&] (int bit, float x, float y, bool horizontal)
        {
            const float len = (horizontal ? w : h * 0.5f) - t * 0.9f;
            juce::Path p;
            if (horizontal)
            {
                p.startNewSubPath (x, y); p.lineTo (x + t * 0.5f, y - t * 0.5f); p.lineTo (x + len - t * 0.5f, y - t * 0.5f);
                p.lineTo (x + len, y); p.lineTo (x + len - t * 0.5f, y + t * 0.5f); p.lineTo (x + t * 0.5f, y + t * 0.5f);
            }
            else
            {
                p.startNewSubPath (x, y); p.lineTo (x + t * 0.5f, y + t * 0.5f); p.lineTo (x + t * 0.5f, y + len - t * 0.5f);
                p.lineTo (x, y + len); p.lineTo (x - t * 0.5f, y + len - t * 0.5f); p.lineTo (x - t * 0.5f, y + t * 0.5f);
            }
            p.closeSubPath();
            p.applyTransform (juce::AffineTransform::shear (-skew, 0.0f).translated (skew * (y0 + h), 0.0f));
            const bool lit = (mask >> bit) & 1;
            if (lit)
            {
                g.setColour (on.withAlpha (theme::lcd::textGlow));
                g.strokePath (p, juce::PathStrokeType (2.0f));
            }
            g.setColour (lit ? on : off);
            g.fillPath (p);
        };

        const float gx = t * 0.45f;
        seg (0, x0 + gx, y0 + t * 0.5f, true);
        seg (1, x0 + w, y0 + gx, false);
        seg (2, x0 + w, y0 + h * 0.5f + gx * 0.5f, false);
        seg (3, x0 + gx, y0 + h - t * 0.5f, true);
        seg (4, x0, y0 + h * 0.5f + gx * 0.5f, false);
        seg (5, x0, y0 + gx, false);
        seg (6, x0 + gx, y0 + h * 0.5f, true);
    }
}

//==============================================================================
// Keys
//==============================================================================
juce::Rectangle<float> DepthPainter::keycapBody (juce::Rectangle<float> b)
{
    return b.reduced (3.0f, 3.5f);
}

juce::Rectangle<float> DepthPainter::keycapFace (juce::Rectangle<float> body, float travel)
{
    using namespace theme::keycap;
    travel = juce::jlimit (0.0f, 1.0f, travel);
    return { body.getX() + chamferSide, body.getY() + chamferTop + travel * theme::keycap::travel,
             body.getWidth() - 2.0f * chamferSide, body.getHeight() - chamferTop - chamferFront };
}

void DepthPainter::drawKeycap (juce::Graphics& g, juce::Rectangle<float> body, float radius, const Key& key)
{
    using namespace theme::keycap;
    const auto& m = mat();
    auto cap = key.cap;
    if (! key.enabled) cap = cap.withMultipliedSaturation (0.4f).interpolatedWith (m.module, 0.45f);
    const bool darkCap = brightness (cap) < 0.4f;

    // The moulded body: its chamfers are lit at the top / left and fall into shade at the front / right.
    const auto bodyPath = rounded (body, radius);
    g.setGradientFill (juce::ColourGradient (sink (cap, sideDarken * (darkCap ? 0.5f : 1.0f)), body.getX(), body.getY(),
                                             sink (cap, frontDarken), body.getRight(), body.getBottom(), false));
    g.fillPath (bodyPath);

    // Top face: the lightest part, a vertical gradient, a 1 px lit edge.
    const auto face = keycapFace (body, key.travel);
    const float fr = juce::jmax (1.5f, radius - 1.6f);
    const auto facePath = rounded (face, fr);
    const auto top = key.hover && key.enabled ? lift (cap, 0.05f) : cap;
    g.setGradientFill (juce::ColourGradient (lift (top, faceGradient), 0, face.getY(), sink (top, faceGradient * 0.6f), 0, face.getBottom(), false));
    g.fillPath (facePath);
    if (theme::grain::keycap > 0.0f) applyGrain (g, facePath, theme::grain::keycap);
    g.setColour (juce::Colours::white.withAlpha (topHighlight * (darkCap ? 0.4f : 1.0f)));
    g.fillRect (juce::Rectangle<float> (face.getX() + fr * 0.7f, face.getY() + 0.3f, face.getWidth() - fr * 1.4f, 1.0f));
    g.setColour (sink (cap, 0.25f).withAlpha (0.45f));
    g.strokePath (facePath, juce::PathStrokeType (0.6f));

    // Bottomed out / latched: the face sits under the frame's lip -> inner shadow.
    if (key.travel > 0.01f)
    {
        auto s = theme::z::pressedInner;
        s.alpha *= juce::jlimit (0.0f, 1.0f, key.travel * 1.4f);
        drawInnerShadow (g, facePath, s);
    }

    g.setColour (juce::Colours::black.withAlpha (outline * (darkCap ? 1.4f : 1.0f)));
    g.strokePath (bodyPath, juce::PathStrokeType (0.8f));
}

//==============================================================================
// Knobs
//==============================================================================
namespace
{
    juce::Image renderKnobCap (float rc, juce::Colour cap, float scale)
    {
        using namespace theme::knob;
        using juce::MathConstants;
        const int size = juce::jmax (1, (int) std::ceil (rc * 2.0f * scale));
        juce::Image img (juce::Image::ARGB, size, size, true);
        juce::Graphics g (img);
        g.addTransform (juce::AffineTransform::scale (scale));
        const auto c = juce::Point<float> (rc, rc);
        const auto capR = juce::Rectangle<float> (rc * 2.0f, rc * 2.0f);
        const float la = theme::lightAngle;
        const auto lightDir = juce::Point<float> (std::sin (la), -std::cos (la));
        g.setGradientFill (juce::ColourGradient (lift (cap, 0.20f), c + lightDir * rc, sink (cap, 0.28f), c - lightDir * rc, false));
        g.fillEllipse (capR);
        const int n = 64;
        for (int i = 0; i < n; ++i)
        {
            const float a0 = (float) i * MathConstants<float>::twoPi / (float) n;
            const float a1 = a0 + MathConstants<float>::twoPi / (float) n + 0.012f;
            const float da = 0.5f * (a0 + a1) - la;
            const float bright = std::pow (std::abs (std::cos (da)), 6.0f);
            const float dark = std::pow (std::abs (std::sin (da)), 8.0f);
            juce::Path seg;
            seg.addPieSegment (capR, a0, a1, 0.0f);
            if (bright > 0.02f) { g.setColour (juce::Colours::white.withAlpha (capConic * bright)); g.fillPath (seg); }
            if (dark > 0.02f)   { g.setColour (juce::Colours::black.withAlpha (capConic * 0.45f * dark)); g.fillPath (seg); }
        }
        for (int i = 1; i <= 5; ++i)
        {
            g.setColour ((i & 1 ? juce::Colours::black : juce::Colours::white).withAlpha (0.05f));
            g.drawEllipse (capR.reduced (rc * 0.16f * (float) i), 0.5f);
        }
        return img;
    }

    juce::Image knobCapImage (float rc, juce::Colour cap, float scale)
    {
        const auto live = liveCaches();
        if (! live.has_value()) return renderKnobCap (rc, cap, scale);
        auto& cache = live->get().knobCaps;
        KeyHash k;
        k.add (rc); k.add (scale); k.add ((juce::uint64) cap.getARGB());
        if (cache.size() > 64) cache.clear();
        auto& img = cache[k.h];
        if (img.isNull()) img = renderKnobCap (rc, cap, scale);
        return img;
    }
}
void DepthPainter::drawKnobScale (juce::Graphics& g, juce::Point<float> c, float knobRadius, float start, float end, int ticks, bool dots,
                                  const juce::String& minText, const juce::String& maxText, const juce::Font& f)
{
    using namespace theme::knob;
    const auto& m = mat();
    const auto ink = m.print;
    const float r0 = knobRadius + scaleGap, r1 = r0 + scaleLength;
    ticks = juce::jmax (2, ticks);
    for (int i = 0; i < ticks; ++i)
    {
        const float a = start + (end - start) * (float) i / (float) (ticks - 1);
        const bool major = i == 0 || i == ticks - 1 || (ticks % 2 == 1 && i == ticks / 2);
        if (dots)
        {
            const float d = major ? 3.0f : 2.4f;
            g.setColour (ink.withAlpha (major ? 0.9f : 0.7f));
            g.fillEllipse (juce::Rectangle<float> (d, d).withCentre (c.getPointOnCircumference (r0 + 1.5f, a)));
        }
        else
        {
            g.setColour (ink.withAlpha (major ? 0.85f : 0.5f));
            g.drawLine (juce::Line<float> (c.getPointOnCircumference (r0, a), c.getPointOnCircumference (major ? r1 : r1 - 1.5f, a)), major ? 1.2f : 0.9f);
        }
    }

    // Min / max printed at the ends of the scale.
    auto label = [&] (const juce::String& t, float a, bool left)
    {
        if (t.isEmpty()) return;
        const auto p = c.getPointOnCircumference (r1 + 3.0f, a).translated (left ? -1.0f : 1.0f, 5.0f);
        const auto area = juce::Rectangle<float> (18.0f, 9.0f).withCentre (p);
        drawPrint (g, t, area, f, m.printDim, juce::Justification::centred);
    };
    label (minText, start, true);
    label (maxText, end, false);
}

void DepthPainter::drawKnob (juce::Graphics& g, juce::Point<float> c, float d, float angle, KnobStyle style, bool main)
{
    using namespace theme::knob;
    using juce::MathConstants;
    const auto& m = mat();
    const float r = d * 0.5f, rc = r * capRatio;
    const float la = theme::lightAngle;
    const auto lightDir = juce::Point<float> (std::sin (la), -std::cos (la));   // unit vector towards the light
    const auto skirt = m.knobSkirt;

    // 1. Skirt body: linear gradient, light upper-left -> dark lower-right.
    const auto body = juce::Rectangle<float> (d, d).withCentre (c);
    g.setGradientFill (juce::ColourGradient (lift (skirt, bodyGradient * 0.45f), c + lightDir * r, sink (skirt, bodyGradient), c - lightDir * r, false));
    g.fillEllipse (body);

    // 2. Knurl: radial lines alternating light / dark, turning with the knob, brighter on the lit side.
    for (int i = 0; i < skirtLines; ++i)
    {
        const float a = angle + (float) i * MathConstants<float>::twoPi / (float) skirtLines;
        const float facing = std::cos (a - la);
        const auto p0 = c.getPointOnCircumference (rc + 2.6f, a), p1 = c.getPointOnCircumference (r - 0.9f, a);
        if ((i & 1) == 0)
            g.setColour (juce::Colours::white.withAlpha (skirtLineLight * (0.35f + 0.65f * juce::jmax (0.0f, facing))));
        else
            g.setColour (juce::Colours::black.withAlpha (skirtLineDark * (0.55f + 0.45f * juce::jmax (0.0f, -facing))));
        g.drawLine (juce::Line<float> (p0, p1), 0.9f);
    }

    // Outer rim: dark edge, lit on the upper left.
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawEllipse (body.reduced (0.3f), 0.8f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.32f), c + lightDir * r, juce::Colours::white.withAlpha (0.0f), c, false));
    g.drawEllipse (body.reduced (1.0f), 1.0f);

    // 3. Step up to the cap: a shaded wall with a 1 px bevel ring that catches the light.
    const auto wall = juce::Rectangle<float> ((rc + 2.0f) * 2.0f, (rc + 2.0f) * 2.0f).withCentre (c);
    g.setGradientFill (juce::ColourGradient (sink (skirt, 0.55f), c + lightDir * rc, lift (skirt, 0.10f), c - lightDir * rc, false));
    g.fillEllipse (wall);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawEllipse (wall, 0.6f);

    const auto capR = juce::Rectangle<float> (rc * 2.0f, rc * 2.0f).withCentre (c);
    if (style == KnobStyle::continuous)
    {
        // 4. Machined cap: base gradient + conic brushed-metal sheen + turning rings. The sheen follows the light,
        //    not the knob, so the cap is rendered once per size / colour / scale and blitted.
        const float scale = juce::jmax (1.0f, (float) g.getInternalContext().getPhysicalPixelScaleFactor());
        g.drawImageTransformed (knobCapImage (rc, m.knobCap, scale),
                                juce::AffineTransform::scale (1.0f / scale).translated (capR.getX(), capR.getY()));
        // 5. Bevel ring of the cap edge: lit upper-left, dark lower-right.
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.85f), c + lightDir * rc,
                                                 juce::Colours::black.withAlpha (0.45f), c - lightDir * rc, false));
        g.drawEllipse (capR.reduced (bevelRing * 0.5f), bevelRing);

        // 7. Indicator: engraved line filled with paint, with its own micro shadow; and a notch in the skirt.
        const auto ink = main ? m.accent : m.knobInk;
        const auto a = c.getPointOnCircumference (rc * 0.22f, angle), b = c.getPointOnCircumference (rc * 0.90f, angle);
        g.setColour (juce::Colours::black.withAlpha (indicatorShadow));
        const juce::Point<float> o (0.5f, 0.9f);
        g.drawLine (juce::Line<float> (a + o, b + o), 2.6f);
        g.setColour (ink);
        g.drawLine (juce::Line<float> (a, b), 1.9f);
        g.setColour (main ? m.accent : juce::Colours::white.withAlpha (0.85f));
        g.drawLine (juce::Line<float> (c.getPointOnCircumference (rc + 3.0f, angle), c.getPointOnCircumference (r - 1.2f, angle)), 1.6f);
    }
    else
    {
        // 4. Selector: a dark domed cap in the skirt's material ...
        g.setGradientFill (juce::ColourGradient (lift (skirt, 0.28f), c + lightDir * rc * 0.8f, sink (skirt, 0.30f), c - lightDir * rc, true));
        g.fillEllipse (capR);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.45f), c + lightDir * rc,
                                                 juce::Colours::black.withAlpha (0.5f), c - lightDir * rc, false));
        g.drawEllipse (capR.reduced (bevelRing * 0.5f), bevelRing);

        // ... with a moulded pointer bar in the cap colour, standing on it and casting a micro shadow.
        juce::Path bar;
        const float len = rc * 1.86f, w = rc * 0.46f;
        bar.addRoundedRectangle (c.x - w * 0.5f, c.y - len * 0.5f, w, len, w * 0.5f);
        const auto rot = juce::AffineTransform::rotation (angle, c.x, c.y);
        g.setColour (juce::Colours::black.withAlpha (indicatorShadow));
        g.fillPath (bar, rot.translated (0.7f, 1.6f));
        const auto bb = bar.getBoundsTransformed (rot);
        g.setGradientFill (juce::ColourGradient (lift (m.knobCap, 0.18f), bb.getX(), bb.getY(), sink (m.knobCap, 0.22f), bb.getRight(), bb.getBottom(), false));
        g.fillPath (bar, rot);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.strokePath (bar, juce::PathStrokeType (0.6f), rot);

        const auto ink = main ? m.accent : m.knobInk;
        g.setColour (ink);
        g.drawLine (juce::Line<float> (c.getPointOnCircumference (rc * 0.20f, angle), c.getPointOnCircumference (len * 0.5f - w * 0.35f, angle)), 1.7f);
    }

    // 6. Specular: a blurred elliptical highlight on the upper left of the knob.
    {
        const auto sc = c + lightDir * (r * 0.42f);
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (rounded (body, r));
        g.addTransform (juce::AffineTransform::rotation (la + MathConstants<float>::halfPi, sc.x, sc.y));
        const auto ell = juce::Rectangle<float> (r * 1.05f, r * 0.55f).withCentre (sc);
        juce::ColourGradient spec (juce::Colours::white.withAlpha (specular), sc.x, sc.y, juce::Colours::white.withAlpha (0.0f), ell.getRight(), sc.y, true);
        spec.addColour (0.45, juce::Colours::white.withAlpha (specular * 0.35f));
        g.setGradientFill (spec);
        g.fillEllipse (ell);
    }
}

//==============================================================================
// Hardware details
//==============================================================================
void DepthPainter::drawScrew (juce::Graphics& g, juce::Point<float> c, float d, float rotation)
{
    // Phillips pan-head screw: shadow in its seat, domed head lit from the upper left, cross recess.
    const auto& m = mat();
    const auto head = juce::Rectangle<float> (d, d).withCentre (c);
    g.setColour (juce::Colours::black.withAlpha (0.22f));
    g.fillEllipse (head.expanded (1.6f).translated (0.6f, 1.2f));
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (head.expanded (0.6f).translated (0.3f, 0.6f));

    g.setGradientFill (juce::ColourGradient (lift (m.metal, 0.55f), head.getX() + d * 0.28f, head.getY() + d * 0.22f,
                                             sink (m.metal, 0.50f), head.getRight(), head.getBottom(), true));
    g.fillEllipse (head);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawEllipse (head, 0.6f);

    // Cross recess: dark slots, their lower-right walls catching the light.
    for (int i = 0; i < 2; ++i)
    {
        juce::Path slot;
        const float len = d * 0.62f, w = juce::jmax (0.9f, d * 0.15f);
        slot.addRectangle (c.x - len * 0.5f, c.y - w * 0.5f, len, w);
        const auto rot = juce::AffineTransform::rotation (rotation + (float) i * juce::MathConstants<float>::halfPi, c.x, c.y);
        g.setColour (juce::Colours::white.withAlpha (0.40f));
        g.fillPath (slot, rot.translated (0.35f, 0.4f));
        g.setColour (juce::Colours::black.withAlpha (0.80f));
        g.fillPath (slot, rot);
    }
    g.setColour (juce::Colours::white.withAlpha (0.65f));
    g.fillEllipse (juce::Rectangle<float> (d * 0.28f, d * 0.18f).withCentre (c.translated (-d * 0.2f, -d * 0.26f)));
}

void DepthPainter::drawLightRing (juce::Graphics& g, juce::Point<float> c, float radius, float start, float end, float value,
                                 juce::Colour colour, float mod, bool compact)
{
    using namespace theme::ring;
    const auto& m = mat();
    const float w = compact ? width * 0.75f : width;
    value = juce::jlimit (0.0f, 1.0f, value);
    auto arc = [&] (float rad, float from, float to)
    {
        juce::Path p;
        p.addCentredArc (c.x, c.y, rad, rad, 0.0f, start + from * (end - start), start + to * (end - start), true);
        return p;
    };
    const juce::PathStrokeType groove (w + 1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    const juce::PathStrokeType pipe (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    // The groove moulded in the plate (Z-1): dark floor, its upper wall shading it, a lit lip on the lower edge.
    juce::Path track;
    groove.createStrokedPath (track, arc (radius, 0.0f, 1.0f));
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillPath (track);
    drawInnerShadow (g, track, theme::drop (1.0f, 2, 0.6f));
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (juce::Rectangle<float> (c.x - radius - 6.0f, c.y, radius * 2.0f + 12.0f, radius + 6.0f).toNearestInt());
        g.setColour (juce::Colours::white.withAlpha (0.22f));
        g.strokePath (arc (radius + w * 0.5f + 0.9f, 0.0f, 1.0f), juce::PathStrokeType (0.7f));
    }

    // The diffused pipe in it: faintly the colour when dark, lit up to the value.
    g.setColour (colour.withMultipliedBrightness (0.55f).withAlpha (unlit + 0.08f));
    g.strokePath (arc (radius, 0.0f, 1.0f), pipe);
    if (value > 0.0005f)
    {
        const auto lit = arc (radius, 0.0f, value);
        juce::Path litShape;
        pipe.createStrokedPath (litShape, lit);
        // Light spilling out of the groove (layered strokes: the shape changes with every value, so it is not cached).
        for (int i = 3; i >= 1; --i)
        {
            g.setColour (colour.withAlpha (glowAlpha * (compact ? 0.10f : 0.14f) * (float) (4 - i)));
            g.strokePath (lit, juce::PathStrokeType (w + (float) i * (compact ? 2.0f : 2.8f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        const auto hot = colour.interpolatedWith (juce::Colours::white, m.positiveLcd ? 0.25f : 0.38f);
        g.setColour (colour);
        g.fillPath (litShape);
        g.setColour (hot.withAlpha (0.85f));
        g.strokePath (lit, juce::PathStrokeType (w * 0.38f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Cell dividers: the LEDs behind the diffuser, as thin dark walls across the pipe.
    const int cells = compact ? (int) (segments * 0.5f) : (int) segments;
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    for (int i = 1; i < cells; ++i)
    {
        const float a = start + (float) i / (float) cells * (end - start);
        g.drawLine (juce::Line<float> (c.getPointOnCircumference (radius - w * 0.5f, a), c.getPointOnCircumference (radius + w * 0.5f, a)), 0.7f);
    }

    // The macro ring: a thin second pipe just outside, between the knob's value and what the effect gets.
    if (mod >= 0.0f && std::abs (mod - value) > 1.0e-4f)
    {
        const float rr = radius + w * 0.5f + modGap * (compact ? 0.8f : 1.0f);
        const auto seg = arc (rr, juce::jmin (value, mod), juce::jmax (value, mod));
        juce::Path segShape;
        juce::PathStrokeType (modWidth + 1.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (segShape, seg);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillPath (segShape);
        g.setColour (colour.withAlpha (0.75f));
        g.strokePath (seg, juce::PathStrokeType (modWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

void DepthPainter::drawLED (juce::Graphics& g, juce::Point<float> c, float d, juce::Colour colour, float level)
{
    level = juce::jlimit (0.0f, 1.0f, level);
    const auto lens = juce::Rectangle<float> (d, d).withCentre (c);

    // Bezel socket the lens is pressed into.
    g.setColour (juce::Colours::black.withAlpha (0.75f));
    g.fillEllipse (lens.expanded (1.4f));
    g.setColour (juce::Colours::white.withAlpha (0.22f));
    g.drawEllipse (lens.expanded (1.6f).translated (0.0f, 0.5f), 0.6f);

    // Diffuse halo on the surrounding surface.
    if (level > 0.01f)
    {
        const float rr = d * 2.6f;
        juce::ColourGradient halo (colour.withAlpha (0.55f * level), c.x, c.y, colour.withAlpha (0.0f), c.x + rr, c.y, true);
        halo.addColour (0.30, colour.withAlpha (0.26f * level));
        g.setGradientFill (halo);
        g.fillEllipse (juce::Rectangle<float> (rr * 2.0f, rr * 2.0f).withCentre (c));
    }

    // Tinted lens: deep when off, a hot core in a saturated ring when on.
    const auto off = colour.withMultipliedSaturation (0.55f).withMultipliedBrightness (0.30f);
    const auto edge = off.interpolatedWith (colour.withMultipliedSaturation (1.2f), level);
    const auto core = off.brighter (0.4f).interpolatedWith (colour.interpolatedWith (juce::Colours::white, 0.92f), level);
    juce::ColourGradient lensFill (core, c.x, c.y, edge, c.x + d * 0.5f, c.y, true);
    lensFill.addColour (0.45, core.interpolatedWith (edge, 0.35f));
    g.setGradientFill (lensFill);
    g.fillEllipse (lens);
    g.setColour (juce::Colours::black.withAlpha (0.4f - 0.25f * level));
    g.drawEllipse (lens, 0.5f);
    // Point reflection of the dome.
    g.setColour (juce::Colours::white.withAlpha (0.75f));
    g.fillEllipse (juce::Rectangle<float> (d * 0.30f, d * 0.22f).withCentre (c.translated (-d * 0.17f, -d * 0.22f)));
}

void DepthPainter::drawPrint (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, const juce::Font& f,
                              juce::Colour ink, juce::Justification just, float spacing)
{
    // Ink sits on top of the surface: a lit edge below-right on light inks' dark mouldings is a dark one.
    const bool lightInk = brightness (ink) > 0.55f;
    const float o = theme::print::offset;
    g.setColour (lightInk ? juce::Colours::black.withAlpha (0.35f) : juce::Colours::white.withAlpha (theme::print::lift));
    drawText (g, text, area.translated (o, o), f, just, spacing);
    g.setColour (ink);
    drawText (g, text, area, f, just, spacing);
}

void DepthPainter::drawSticker (juce::Graphics& g, juce::Rectangle<float> r, float angle,
                                const std::function<void (juce::Graphics&, juce::Rectangle<float>)>& printOn)
{
    const auto& m = mat();
    juce::Graphics::ScopedSaveState s (g);
    g.addTransform (juce::AffineTransform::rotation (angle, r.getCentreX(), r.getCentreY()));
    const auto p = rounded (r, 1.5f);
    drawShadow (g, p, { theme::sticker::shadow });
    g.setGradientFill (juce::ColourGradient (lift (m.paper, 0.05f), 0, r.getY(), sink (m.paper, 0.05f), 0, r.getBottom(), false));
    g.fillPath (p);
    applyGrain (g, p, 0.02f);
    g.setColour (juce::Colours::black.withAlpha (0.14f));
    g.strokePath (p, juce::PathStrokeType (0.6f));
    if (printOn) printOn (g, r);
    // Satin film catching the light.
    juce::Path sheen;
    sheen.addQuadrilateral (r.getX(), r.getY(), r.getX() + r.getWidth() * 0.45f, r.getY(),
                            r.getX() + r.getWidth() * 0.25f, r.getBottom(), r.getX(), r.getBottom());
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.fillPath (sheen);
}

void DepthPainter::drawAcrylic (juce::Graphics& g, juce::Rectangle<float> area, float k, const juce::Image& blurredBelow)
{
    using namespace theme::acrylic;
    const auto p = chamfered (area, k);
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (p);
        if (blurredBelow.isValid())
            g.drawImage (blurredBelow, area, juce::RectanglePlacement::stretchToFit);
        // Frosted clear acrylic.
        g.setGradientFill (juce::ColourGradient (mat().acrylic.withAlpha (fill * 1.1f), area.getX(), area.getY(),
                                                 mat().acrylic.withAlpha (fill * 0.85f), area.getRight(), area.getBottom(), false));
        g.fillPath (p);

        // One diagonal specular streak.
        juce::Path band;
        const float x0 = area.getX() + area.getWidth() * 0.55f, w = area.getWidth() * 0.22f;
        band.addQuadrilateral (x0, area.getY(), x0 + w, area.getY(), x0 + w - area.getHeight() * 0.55f, area.getBottom(),
                               x0 - area.getHeight() * 0.55f, area.getBottom());
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (streak), x0, area.getY(),
                                                 juce::Colours::white.withAlpha (streak * 0.2f), x0 - area.getHeight() * 0.4f, area.getBottom(), false));
        g.fillPath (band);
    }

    // The thick polished edge (bright gradient), and a second edge inside it that shows the sheet's thickness.
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (edgeAlpha), area.getX(), area.getY(),
                                             juce::Colours::white.withAlpha (edgeAlpha * 0.22f), area.getRight(), area.getBottom(), false));
    g.strokePath (chamfered (area.reduced (edge * 0.5f), k - edge * 0.2f), juce::PathStrokeType (edge));
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.18f), area.getRight(), area.getBottom(),
                                             juce::Colours::white.withAlpha (0.42f), area.getX(), area.getY(), false));
    g.strokePath (chamfered (area.reduced (innerEdge + edge * 0.5f), juce::jmax (1.0f, k - innerEdge * 0.4f)), juce::PathStrokeType (1.0f));
    g.setColour (juce::Colours::black.withAlpha (0.40f));
    g.strokePath (p, juce::PathStrokeType (0.8f));

    // The chamfered corners catch the light (brightest facing it).
    const float kk = juce::jmin (k, area.getWidth() * 0.5f, area.getHeight() * 0.5f);
    auto corner = [&] (juce::Point<float> a, juce::Point<float> b, float alpha)
    {
        g.setColour (juce::Colours::white.withAlpha (alpha));
        g.drawLine (juce::Line<float> (a, b), 1.6f);
    };
    corner ({ area.getX() + 0.8f, area.getY() + kk }, { area.getX() + kk, area.getY() + 0.8f }, 0.95f);
    corner ({ area.getRight() - kk, area.getY() + 0.8f }, { area.getRight() - 0.8f, area.getY() + kk }, 0.55f);
    corner ({ area.getX() + 0.8f, area.getBottom() - kk }, { area.getX() + kk, area.getBottom() - 0.8f }, 0.45f);
    corner ({ area.getRight() - kk, area.getBottom() - 0.8f }, { area.getRight() - 0.8f, area.getBottom() - kk }, 0.20f);
}

//==============================================================================
ScopedDisplayColours::ScopedDisplayColours()
{
    using namespace colours;
    const auto& m = mat();
    saved = { background, face, faceLight, raised, stroke, strokeDark, text, textDim, textFaint, accent, accentSoft,
              shadow, highlight, insetTop, insetBottom, knobTop, knobBottom, knobDot, ribbon, ribbonFade };

    const bool pos = m.positiveLcd;
    background = face = m.glass;
    faceLight = pos ? m.glass.darker (0.06f) : m.glass.brighter (0.35f);
    raised = pos ? m.glass.darker (0.10f) : m.glass.brighter (0.6f);
    stroke = m.lcdFaint;
    strokeDark = m.lcdLine;
    text = m.lcdInk;
    textDim = m.lcdDim;
    textFaint = pos ? m.lcdLine.interpolatedWith (m.glass, 0.25f) : m.lcdFaint.brighter (0.55f);
    accent = m.lcdAccent;
    accentSoft = m.lcdAccent.interpolatedWith (m.glass, 0.5f);
    shadow = juce::Colours::black;
    highlight = m.lcdInk.withAlpha (0.25f);
    insetTop = m.glass.darker (0.3f);
    insetBottom = m.glass;
    knobTop = m.lcdInk;
    knobBottom = m.lcdDim;
    knobDot = m.glass;
    ribbon = m.lcdRibbon;
    ribbonFade = m.glass;
}

ScopedDisplayColours::~ScopedDisplayColours()
{
    using namespace colours;
    size_t i = 0;
    for (auto* col : { &background, &face, &faceLight, &raised, &stroke, &strokeDark, &text, &textDim, &textFaint, &accent, &accentSoft,
                       &shadow, &highlight, &insetTop, &insetBottom, &knobTop, &knobBottom, &knobDot, &ribbon, &ribbonFade })
        *col = saved[i++];
}

} // namespace md::ui
