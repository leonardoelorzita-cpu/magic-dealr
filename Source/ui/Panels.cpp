#include "Panels.h"
#include "../Text.h"
#include "FxColours.h"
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
    const auto& mod = info (current);
    auto r = getLocalBounds().toFloat().reduced (20.0f, 14.0f);
    auto header = r.removeFromTop (84.0f).withTrimmedRight (86.0f);

    const auto hue = fxcolours::forSkin (current);
    const bool isOn = processor.isModuleOn (current);
    shownOn = isOn;

    // Name: lit in the effect's colour while it runs, with a soft glow behind the letters.
    auto titleArea = header.removeFromTop (34.0f);
    const auto titleFont = panelFont (*this, 26.0f, isOn ? CustomLookAndFeel::Weight::Regular : CustomLookAndFeel::Weight::Light);
    if (isOn && ! fxcolours::isLightSkin())
    {
        juce::GlyphArrangement glyphs;
        glyphs.addLineOfText (titleFont, mod.name, titleArea.getX(), titleArea.getCentreY() + titleFont.getAscent() * 0.38f);
        juce::Path letters;
        glyphs.createPath (letters);
        juce::DropShadow (fxcolours::glow (current).withAlpha (0.55f), 14, {}).drawForPath (g, letters);
    }
    g.setColour (isOn ? hue : colours::text);
    g.setFont (titleFont);
    g.drawText (mod.name, titleArea, juce::Justification::centredLeft, true);

    // Group tag, in the effect's colour
    {
        const auto tag = juce::String (groupName (mod.group)).toUpperCase();
        const auto f = panelFont (*this, 10.5f, CustomLookAndFeel::Weight::Medium);
        auto pill = header.removeFromTop (20.0f).withWidth (juce::GlyphArrangement::getStringWidth (f, tag) + 1.6f * (float) tag.length() + 20.0f);
        g.setColour (hue.withAlpha (isOn ? 0.18f : 0.10f));
        g.fillRoundedRectangle (pill, pill.getHeight() * 0.5f);
        g.setColour (hue.withAlpha (isOn ? 0.9f : 0.45f));
        g.drawRoundedRectangle (pill.reduced (0.5f), pill.getHeight() * 0.5f, 1.0f);
        g.setColour (isOn ? hue : hue.interpolatedWith (colours::textDim, 0.4f));
        CustomLookAndFeel::drawSpacedText (g, tag, pill.reduced (10.0f, 0.0f), f, 1.6f, juce::Justification::centredLeft);
    }

    header.removeFromTop (6.0f);
    g.setColour (colours::textDim);
    g.setFont (panelFont (*this, 12.5f));
    g.drawFittedText (utf8 (mod.description), header.toNearestInt(), juce::Justification::topLeft, 2, 0.9f);

    if (current == ModuleId::reverb && ! md::library::available())
    {
        g.setColour (colours::textFaint);
        g.setFont (panelFont (*this, 11.0f));
        g.drawText (utf8 ("biblioteca de espacios no encontrada: la convolución usa el motor algorítmico"),
                    r.removeFromBottom (16.0f).translated (0.0f, -30.0f), juce::Justification::centredLeft, true);
    }

    // Which page is showing.
    auto bottom = r.removeFromBottom (32.0f).withTrimmedRight (100.0f);
    g.setColour (colours::textFaint);
    g.setFont (panelFont (*this, 11.5f));
    const int extra = countControls (true);
    g.drawText (showingMore ? "ajuste fino" : (extra > 0 ? juce::String (extra) + (extra == 1 ? " control más en «más»"_u : " controles más en «más»"_u) : juce::String()),
                bottom, juce::Justification::centredLeft, true);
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
    auto r = getLocalBounds().toFloat().reduced (2.0f, 4.0f);
    const float barW = 5.0f, gap = 3.0f, groupGap = 9.0f;
    auto captions = r.removeFromBottom (14.0f);
    float x = r.getX();

    for (int pair = 0; pair < 2; ++pair)
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto bar = juce::Rectangle<float> (x, r.getY(), barW, r.getHeight());
            g.setColour (colours::insetTop);
            g.fillRoundedRectangle (bar, barW * 0.5f);
            const float v = levels[(size_t) (pair * 2 + ch)];
            const auto fill = bar.withTop (bar.getBottom() - bar.getHeight() * v);
            g.setColour (v > 0.97f ? colours::accent.brighter (0.4f) : colours::accent.withAlpha (0.85f));
            g.fillRoundedRectangle (fill, barW * 0.5f);
            x += barW + gap;
        }
        g.setColour (colours::textFaint);
        g.setFont (juce::FontOptions (9.5f));
        g.drawText (pair == 0 ? "ent" : "sal", juce::Rectangle<float> (x - 2.0f * (barW + gap) - 4.0f, captions.getY(), 2.0f * (barW + gap) + 4.0f, 14.0f),
                    juce::Justification::centred);
        x += groupGap - gap;
    }

    if (reduction > 0.01f)
    {
        g.setColour (colours::accent.withAlpha (juce::jlimit (0.2f, 1.0f, reduction * 6.0f)));
        g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ r.getRight() - 3.0f, r.getY() + 3.0f }));
    }
}

} // namespace md::ui
