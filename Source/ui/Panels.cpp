#include "Panels.h"
#include "../Text.h"
#include "FxColours.h"
#include "DepthPainter.h"
#include "../dsp/Library.h"

namespace md::ui
{

namespace
{
    juce::Font panelFont (juce::Component& c, float h, CustomLookAndFeel::Weight w = CustomLookAndFeel::Weight::Light)
    {
        if (auto* l = dynamic_cast<CustomLookAndFeel*> (&c.getLookAndFeel())) return l->font (h, w);
        return juce::Font (juce::FontOptions (h));
    }
}

//==============================================================================
void ModulePanel::addSpaceMenu (juce::ComboBox& box, const juce::StringArray& names)
{
    // The 100 spaces of the library, grouped (the catalogue is already in this order, so the item
    // positions still match the parameter's choices).
    struct Group { const char* prefix; const char* title; };
    static const Group groups[] {
        { "room_", "cuartos y estudios" }, { "chamber_", "cámaras" }, { "hall_", "salas" },
        { "church_", "iglesias y grandes espacios" }, { "space_", "iglesias y grandes espacios" },
        { "plate_", "placas" }, { "spring_", "resortes" }, { "cloud_", "nubes" }, { "fx_", "efectos" } };
    auto* root = box.getRootMenu();
    juce::String currentTitle;
    juce::PopupMenu sub;
    auto flush = [&]
    {
        if (currentTitle.isNotEmpty()) root->addSubMenu (currentTitle, sub);
        sub = juce::PopupMenu();
    };
    for (int i = 0; i < names.size(); ++i)
    {
        const juce::String file (md::library::spaces[(size_t) (i / md::library::numMicPositions)].file);
        juce::String title = "otros";
        for (auto& g : groups) if (file.startsWith (g.prefix)) title = utf8 (g.title);
        if (title != currentTitle) { flush(); currentTitle = title; }
        sub.addItem (i + 1, names[i]);
    }
    flush();
}

ModulePanel::ModulePanel (MagicDealrAudioProcessor& p) : processor (p)
{
    addAndMakeVisible (shadowLayer, 0);   // behind the panel's controls: their shadows
    addAndMakeVisible (onButton);
    addAndMakeVisible (moreButton);
    moreButton.onClick = [this] { showPage (! showingMore); };
}

void ModulePanel::addKnob (const juce::String& id, const juce::String& label, const juce::String& tooltip,
                           bool advanced, juce::Component* readoutParent)
{
    auto knob = std::make_unique<Knob> (processor.getState(), id, label);
    knob->getSlider().setTooltip (tooltip);
    if (readoutParent != nullptr) knob->enableValueReadout (readoutParent);
    Control c;
    c.component = std::move (knob);
    c.kind = Control::Kind::knob;
    c.advanced = advanced;
    addChildComponent (*c.component);
    controls.push_back (std::move (c));
}

void ModulePanel::setModule (ModuleId id, juce::Component* readoutParent)
{
    current = id;
    auto& state = processor.getState();
    controls.clear();

    addKnob (params::amountId (id), "cantidad", "cuánto del efecto (las macros le suman: anillo de color)"_u, false, readoutParent);
    addKnob (params::mixId (id), "mezcla", "seco / húmedo de este efecto solo"_u, false, readoutParent);

    for (const auto& spec : params::controlsFor (id))
    {
        auto* parameter = state.getParameter (spec.id);
        if (parameter == nullptr) continue;

        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (parameter))
        {
            auto combo = std::make_unique<LabeledCombo> (utf8 (spec.label));
            if (juce::String (spec.id) == "rev_space")
                addSpaceMenu (combo->combo(), choice->choices);
            else
                combo->combo().addItemList (choice->choices, 1);
            combo->combo().setTooltip (utf8 (spec.tooltip));
            Control c;
            c.comboAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (state, spec.id, combo->combo());
            c.component = std::move (combo);
            c.kind = Control::Kind::combo;
            c.advanced = spec.advanced;
            addChildComponent (*c.component);
            controls.push_back (std::move (c));
        }
        else if (dynamic_cast<juce::AudioParameterBool*> (parameter) != nullptr)
        {
            auto pill = std::make_unique<PillButton> (utf8 (spec.label), utf8 (spec.tooltip));
            pill->attach (state, spec.id);
            Control c;
            c.component = std::move (pill);
            c.kind = Control::Kind::toggle;
            c.advanced = spec.advanced;
            addChildComponent (*c.component);
            controls.push_back (std::move (c));
        }
        else
        {
            addKnob (spec.id, utf8 (spec.label), utf8 (spec.tooltip), spec.advanced, readoutParent);
        }
    }

    onButton.attach (state, params::onId (id));
    moreButton.setVisible (countControls (true) > 0);
    showPage (false);
}

void ModulePanel::refresh()
{
    if (processor.isModuleOn (current) != shownOn) repaint();
}

int ModulePanel::countControls (bool advanced) const
{
    int n = 0;
    for (auto& c : controls) n += c.advanced == advanced ? 1 : 0;
    return n;
}

void ModulePanel::showPage (bool more)
{
    showingMore = more;
    moreButton.setToggleState (more, juce::dontSendNotification);
    moreButton.setButtonText (more ? "atrás"_u : "más"_u);
    for (auto& c : controls) c.component->setVisible (c.advanced == more);
    resized();
    repaint();
}

void ModulePanel::resized()
{
    shadowLayer.setBounds (getLocalBounds());
    auto r = getLocalBounds().reduced (20, 14);
    auto header = r.removeFromTop (84);
    onButton.setBounds (header.removeFromRight (74).removeFromTop (40));

    auto bottom = r.removeFromBottom (32);
    moreButton.setBounds (bottom.removeFromRight (90));

    // Grid of up to 5 x 2 cells for the visible page.
    r.removeFromTop (4);
    const int columns = 5;
    const int visible = countControls (showingMore);
    const int rows = juce::jmax (1, (visible + columns - 1) / columns);
    const int cellW = r.getWidth() / columns;
    const int rowH = juce::jmin (84, r.getHeight() / rows);
    auto grid = r.withHeight (rowH * rows).withY (r.getY() + (r.getHeight() - rowH * rows) / 2);

    int index = 0;
    for (auto& c : controls)
    {
        if (c.advanced != showingMore) continue;
        const int row = index / columns, col = index % columns;
        const int inRow = juce::jmin (columns, visible - row * columns);
        const int rowX = grid.getX() + (grid.getWidth() - inRow * cellW) / 2;   // centre short rows
        auto cell = juce::Rectangle<int> (rowX + col * cellW, grid.getY() + row * rowH, cellW, rowH);
        switch (c.kind)
        {
            case Control::Kind::knob:   c.component->setBounds (cell.reduced (2, 0)); break;
            case Control::Kind::combo:  c.component->setBounds (cell.reduced (3, 0).withHeight (17 + 36).withTrimmedTop (0)); break;
            case Control::Kind::toggle: c.component->setBounds (cell.withSizeKeepingCentre (cellW - 10, 30)); break;
        }
        ++index;
    }
}

void ModulePanel::paint (juce::Graphics& g)
{
    // The selected effect comes up on the panel's display (Z-1 window, backlit): its name, its group tag in the
    // effect's colour, and what it does. Its controls stand on the plate below; the page note is printed.
    const auto& m = theme::materials();
    using DP = DepthPainter;
    const auto& mod = info (current);
    auto r = getLocalBounds().toFloat().reduced (20.0f, 14.0f);
    auto header = r.removeFromTop (84.0f).withTrimmedRight (86.0f);

    const bool isOn = processor.isModuleOn (current);
    shownOn = isOn;

    const auto panel = DP::drawLCD (g, header.withTrimmedBottom (6.0f).withTrimmedLeft (-6.0f), 6.0f);
    auto content = panel.reduced (12.0f, 6.0f);

    // Group tag: an inverted block in the effect's colour, right-aligned on the first line.
    auto line1 = content.removeFromTop (25.0f);
    {
        const auto tag = juce::String (groupName (mod.group)).toUpperCase();
        const auto f = panelFont (*this, 9.5f, CustomLookAndFeel::Weight::Medium);
        const float tw = juce::GlyphArrangement::getStringWidth (f, tag) + 1.4f * (float) tag.length() + 14.0f;
        const auto block = line1.removeFromRight (tw).withSizeKeepingCentre (tw, 15.0f);
        const auto hue = m.positiveLcd ? fxcolours::ink (current) : fxcolours::glow (current);
        g.setColour (hue.withAlpha (isOn ? 0.92f : 0.35f));
        g.fillRect (block);
        g.setColour (m.glass);
        CustomLookAndFeel::drawSpacedText (g, tag, block.reduced (7.0f, 0.0f), f, 1.4f, juce::Justification::centredLeft);

        // Which page is showing, beside the tag.
        const int extra = countControls (true);
        const auto note = showingMore ? juce::String ("ajuste fino") : (extra > 0 ? "+" + juce::String (extra) + " en «más»"_u : juce::String());
        g.setColour (m.lcdDim);
        g.setFont (panelFont (*this, 10.0f, CustomLookAndFeel::Weight::Regular));
        g.drawText (note, line1.removeFromRight (90.0f).withTrimmedRight (8.0f), juce::Justification::centredRight, true);
    }
    DP::drawLCDText (g, mod.name, line1, panelFont (*this, 21.0f, CustomLookAndFeel::Weight::Regular), isOn ? m.lcdInk : m.lcdDim,
                     juce::Justification::centredLeft);

    content.removeFromTop (2.0f);
    g.setColour (isOn ? m.lcdDim.interpolatedWith (m.lcdInk, 0.35f) : m.lcdDim);
    g.setFont (panelFont (*this, 11.5f, CustomLookAndFeel::Weight::Regular));
    g.drawFittedText (utf8 (mod.description), content.toNearestInt(), juce::Justification::topLeft, 2, 0.9f);

    DP::drawLCDGlass (g, panel, 4.5f);

    if (current == ModuleId::reverb && ! md::library::available())
        DP::drawPrint (g, utf8 ("biblioteca de espacios no encontrada: la convolución usa el motor algorítmico"),
                       r.removeFromBottom (16.0f).translated (0.0f, -30.0f), panelFont (*this, 11.0f, CustomLookAndFeel::Weight::Regular),
                       m.printDim, juce::Justification::centredLeft);

}

//==============================================================================
void LevelMeter::push (float inL, float inR, float outL, float outR, float limiterGain)
{
    const std::array<float, 4> fresh { inL, inR, outL, outR };
    for (size_t i = 0; i < levels.size(); ++i)
    {
        const float db = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (fresh[i], -60.0f) + 60.0f) / 60.0f);
        levels[i] = juce::jmax (db, levels[i] - 0.035f);   // falls ~30 dB per second at 30 Hz
    }
    reduction = juce::jmax (1.0f - limiterGain, reduction * 0.85f);
    repaint();
}

void LevelMeter::paint (juce::Graphics& g)
{
    // Four LED ladders (input L R, output L R) behind a smoked window sunk into the plate, and the limiter's LED.
    const auto& m = theme::materials();
    using DP = DepthPainter;
    auto r = getLocalBounds().toFloat().reduced (2.0f, 4.0f);
    auto captions = r.removeFromBottom (14.0f);
    const auto window = r.withTrimmedTop (8.0f);
    DP::drawRecessed (g, window, 4.0f, juce::Colour (0xff0b0b0e));

    auto inner = window.reduced (5.0f, 5.0f);
    const int segments = 16;
    const float colW = 5.0f, gap = 2.5f, groupGap = 7.0f;
    const float totalW = 4.0f * colW + 2.0f * gap + groupGap;
    float x = inner.getCentreX() - totalW * 0.5f;
    const float segH = (inner.getHeight() - (float) (segments - 1) * 1.4f) / (float) segments;
    const auto led = m.led;
    const auto hot = juce::Colour (0xffff4a3a);

    for (int col = 0; col < 4; ++col)
    {
        const float v = levels[(size_t) col];
        for (int i = 0; i < segments; ++i)
        {
            const auto seg = juce::Rectangle<float> (x, inner.getBottom() - (float) (i + 1) * segH - (float) i * 1.4f, colW, segH);
            const float threshold = (float) i / (float) segments;
            const float on = juce::jlimit (0.0f, 1.0f, (v - threshold) * (float) segments);   // the top segment fades in
            const auto colour = i >= segments - 2 ? hot : (i >= segments - 5 ? led.interpolatedWith (juce::Colours::white, 0.35f) : led);
            g.setColour (colour.withMultipliedBrightness (0.45f).withAlpha (0.45f));
            g.fillRect (seg);
            if (on > 0.0f)
            {
                g.setColour (colour.withAlpha (0.25f * on));
                g.fillRect (seg.expanded (1.2f));
                g.setColour (colour.interpolatedWith (juce::Colours::white, 0.25f).withAlpha (on));
                g.fillRect (seg);
            }
        }
        x += colW + (col == 1 ? groupGap : gap);
    }
    // The smoked lens over the ladders: a sheen on its upper half.
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.10f), window.getX(), window.getY(),
                                             juce::Colours::white.withAlpha (0.0f), window.getX(), window.getCentreY(), false));
    g.fillRoundedRectangle (window.reduced (1.5f), 3.0f);

    // Captions printed under the window, the limiter LED above it.
    auto* l = dynamic_cast<CustomLookAndFeel*> (&getLookAndFeel());
    const auto f = l != nullptr ? l->font (9.0f, CustomLookAndFeel::Weight::Regular) : juce::Font (juce::FontOptions (9.0f));
    DP::drawPrint (g, "ent", captions.withWidth (captions.getWidth() * 0.5f), f, m.printDim, juce::Justification::centred);
    DP::drawPrint (g, "sal", captions.withTrimmedLeft (captions.getWidth() * 0.5f), f, m.printDim, juce::Justification::centred);
    DP::drawLED (g, { window.getRight() - 3.5f, r.getY() + 1.5f }, 4.0f, hot, juce::jlimit (0.0f, 1.0f, reduction * 6.0f));
    DP::drawPrint (g, "lim", juce::Rectangle<float> (window.getRight() - 30.0f, r.getY() - 4.0f, 22.0f, 11.0f), f.withHeight (8.0f), m.printDim,
                   juce::Justification::centredRight);
}

} // namespace md::ui
