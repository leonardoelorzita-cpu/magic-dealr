#include "Panels.h"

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
ModulePanel::ModulePanel (MagicDealrAudioProcessor& p) : processor (p)
{
    addAndMakeVisible (onButton);
    addAndMakeVisible (moreButton);
    moreButton.setEnabled (false);
}

void ModulePanel::setModule (ModuleId id, juce::Component* readoutParent)
{
    current = id;
    auto& state = processor.getState();
    amountKnob = std::make_unique<Knob> (state, params::amountId (id), "amount");
    mixKnob = std::make_unique<Knob> (state, params::mixId (id), "mix");
    for (auto* k : { amountKnob.get(), mixKnob.get() })
    {
        addAndMakeVisible (*k);
        if (readoutParent != nullptr) k->enableValueReadout (readoutParent);
    }
    amountKnob->getSlider().setTooltip ("how much of the effect (the macros add to it: accent ring)");
    mixKnob->getSlider().setTooltip ("dry / wet of this effect alone");
    onButton.attach (state, params::onId (id));
    moreButton.setTooltip ("all of " + juce::String (info (id).name) + "'s controls arrive in build phase " + juce::String (info (id).phase));
    resized();
    repaint();
}

void ModulePanel::resized()
{
    auto r = getLocalBounds().reduced (22, 16);
    auto header = r.removeFromTop (92);
    onButton.setBounds (header.removeFromRight (78).removeFromTop (44));

    auto bottom = r.removeFromBottom (44);
    moreButton.setBounds (bottom.removeFromRight (96));

    auto knobs = r.withSizeKeepingCentre (2 * 104, 112);
    if (amountKnob != nullptr) amountKnob->setBounds (knobs.removeFromLeft (104));
    if (mixKnob != nullptr) mixKnob->setBounds (knobs.removeFromLeft (104));
}

void ModulePanel::paint (juce::Graphics& g)
{
    const auto& mod = info (current);
    auto r = getLocalBounds().toFloat().reduced (22.0f, 16.0f);
    auto header = r.removeFromTop (92.0f).withTrimmedRight (90.0f);

    g.setColour (colours::text);
    g.setFont (panelFont (*this, 26.0f));
    g.drawText (mod.name, header.removeFromTop (36.0f), juce::Justification::centredLeft, true);

    // Group tag
    {
        const auto tag = juce::String (groupName (mod.group)).toUpperCase();
        const auto f = panelFont (*this, 10.5f, CustomLookAndFeel::Weight::Medium);
        auto pill = header.removeFromTop (22.0f).withWidth (juce::GlyphArrangement::getStringWidth (f, tag) + 1.6f * (float) tag.length() + 20.0f);
        g.setColour (colours::accent.withAlpha (0.14f));
        g.fillRoundedRectangle (pill, pill.getHeight() * 0.5f);
        g.setColour (colours::accent);
        CustomLookAndFeel::drawSpacedText (g, tag, pill.reduced (10.0f, 0.0f), f, 1.6f, juce::Justification::centredLeft);
    }

    header.removeFromTop (8.0f);
    g.setColour (colours::textDim);
    g.setFont (panelFont (*this, 13.0f));
    g.drawFittedText (mod.description, header.toNearestInt(), juce::Justification::topLeft, 2, 0.9f);

    // Bottom note: where the full controls come from.
    auto bottom = r.removeFromBottom (44.0f).withTrimmedRight (104.0f);
    g.setColour (colours::textFaint);
    g.setFont (panelFont (*this, 11.5f));
    g.drawText ("sound engine arrives in phase " + juce::String (mod.phase),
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
        g.drawText (pair == 0 ? "in" : "out", juce::Rectangle<float> (x - 2.0f * (barW + gap) - 4.0f, captions.getY(), 2.0f * (barW + gap) + 4.0f, 14.0f),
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
