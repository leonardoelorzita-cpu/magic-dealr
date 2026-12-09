#include "PluginEditor.h"
#include "Text.h"
#include "ui/FxColours.h"

using namespace md;
using namespace md::ui;

namespace
{
    constexpr int margin = 16, gap = 10;

    void drawSparkle (juce::Graphics& g, juce::Point<float> c, float r, juce::Colour col)
    {
        juce::Path star;
        star.startNewSubPath (c.x, c.y - r);
        star.quadraticTo (c.x, c.y, c.x + r, c.y);
        star.quadraticTo (c.x, c.y, c.x, c.y + r);
        star.quadraticTo (c.x, c.y, c.x - r, c.y);
        star.quadraticTo (c.x, c.y, c.x, c.y - r);
        star.closeSubPath();
        g.setColour (col);
        g.fillPath (star);
    }
}

//==============================================================================
MagicDealrAudioProcessorEditor::MagicDealrAudioProcessorEditor (MagicDealrAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p), state (p.getState()),
      strip (p), flow (p), modulePanel (p),
      macroColor (p.getState(), params::macros[0], params::macroDisplayNames[0]),
      macroSpace (p.getState(), params::macros[1], params::macroDisplayNames[1]),
      macroMotion (p.getState(), params::macros[2], params::macroDisplayNames[2]),
      macroChaos (p.getState(), params::macros[3], params::macroDisplayNames[3]),
      inputKnob (p.getState(), params::inputGain, "entrada"),
      mixKnob (p.getState(), params::mix, "mezcla"),
      outputKnob (p.getState(), params::outputGain, "salida")
{
    setLookAndFeel (&lnf);
    tooltips.setLookAndFeel (&lnf);
    addAndMakeVisible (surface);

    // --- top bar
    brandMenu.setTooltip ("skins, color de acento, carpeta de presets");
    brandMenu.onClick = [this] { showBrandMenu(); };
    skins::changes().addChangeListener (this);
    presetName.setTooltip ("explorar presets");
    presetName.onClick = [this] { showPresetMenu(); };
    savePreset.onClick = [this] { showSaveDialog(); };
    prevPreset.onClick = [this] { processor.stepPreset (-1); };
    nextPreset.onClick = [this] { processor.stepPreset (+1); };
    dice.onClick = [this] { processor.randomize(); };
    abA.onClick = [this] { processor.selectAB (0); refreshABButtons(); };
    abB.onClick = [this] { processor.selectAB (1); refreshABButtons(); };
    undoBtn.onClick = [this] { processor.getUndoManager().undo(); };
    redoBtn.onClick = [this] { processor.getUndoManager().redo(); };
    for (juce::Component* c : { (juce::Component*) &brandMenu, (juce::Component*) &savePreset, (juce::Component*) &presetName,
                                (juce::Component*) &prevPreset, (juce::Component*) &nextPreset, (juce::Component*) &dice,
                                (juce::Component*) &abA, (juce::Component*) &abB, (juce::Component*) &undoBtn, (juce::Component*) &redoBtn })
        surface.addAndMakeVisible (c);

    // --- cards, chamber, selected effect
    strip.onSelect = [this] (ModuleId id) { selectModule (id); };
    surface.addAndMakeVisible (strip);
    flow.onSelect = [this] (ModuleId id) { selectModule (id); };
    surface.addAndMakeVisible (flow);

    chamber.getInputs = [this]
    {
        auto& a = processor.getAnalysis();
        MatterVisualizer::Inputs in { a.low.load(), a.mid.load(), a.high.load(), a.level.load(), a.levelL.load(), a.levelR.load() };
        in.inLow = a.inLow.load(); in.inMid = a.inMid.load(); in.inHigh = a.inHigh.load(); in.inLevel = a.inLevel.load();
        return in;
    };
    surface.addAndMakeVisible (chamber);
    surface.addAndMakeVisible (modulePanel);

    // --- macro bar
    macroColor.getSlider().setTooltip ("color: saturation, tape+noise y enhancer");
    macroSpace.getSlider().setTooltip ("espacio: sparkless, delay, reverb y wider");
    macroMotion.getSlider().setTooltip ("movimiento: bounces, breaker y pitch");
    macroChaos.getSlider().setTooltip ("caos: más azar en bounces, sparkless, tape+noise y breaker"_u);
    for (auto* k : { &macroColor, &macroSpace, &macroMotion, &macroChaos, &inputKnob, &mixKnob, &outputKnob })
    {
        surface.addAndMakeVisible (k);
        k->enableValueReadout (&surface);
    }
    limiterBtn.attach (state, params::limiter);
    surface.addAndMakeVisible (limiterBtn);
    meter.setTooltip ("nivel de entrada y salida; el punto se enciende cuando actúa el limitador de seguridad"_u);
    surface.addAndMakeVisible (meter);

    // --- size & scaling (75% to 200%, fixed aspect ratio)
    constrainer = std::make_unique<juce::ComponentBoundsConstrainer>();
    constrainer->setFixedAspectRatio ((double) baseWidth / (double) baseHeight);
    constrainer->setSizeLimits (baseWidth * 3 / 4, baseHeight * 3 / 4, baseWidth * 2, baseHeight * 2);
    setConstrainer (constrainer.get());
    setResizable (true, true);

    surface.setBounds (0, 0, baseWidth, baseHeight);
    layout();
    setSize (baseWidth, baseHeight);

    processor.addChangeListener (this);
    shownOrder = processor.getOrder();
    strip.setOrder (shownOrder, false);
    selectModule (ModuleId::rebotes);
    refreshAll();
    lastPresetIndex = processor.getPresets().getCurrentIndex();
    startTimerHz (30);
}

MagicDealrAudioProcessorEditor::~MagicDealrAudioProcessorEditor()
{
    stopTimer();
    skins::changes().removeChangeListener (this);
    processor.removeChangeListener (this);
    saveWindow.reset();
    tooltips.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

//==============================================================================
void MagicDealrAudioProcessorEditor::selectModule (ModuleId id)
{
    strip.setSelected (id);
    flow.setSelected (id);
    modulePanel.setModule (id, &surface);
    chamber.setFocus ((int) info (id).group, info (id).name, fxcolours::glow (id));
}

void MagicDealrAudioProcessorEditor::refreshAll()
{
    strip.refresh();
    flow.refresh();
    modulePanel.refresh();
    updatePhysics();
    refreshPresetName();
    refreshABButtons();
    undoBtn.setEnabled (processor.getUndoManager().canUndo());
    redoBtn.setEnabled (processor.getUndoManager().canRedo());
}

void MagicDealrAudioProcessorEditor::updatePhysics()
{
    // Every running module bends the laws of the Matter Chamber, by how hard it works,
    // and pours its colour into the matter.
    auto& a = processor.getAnalysis();
    auto& apvts = processor.getState();
    auto amountOf = [this] (ModuleId id) { return processor.isModuleOn (id) ? processor.getEffectiveAmount (id) : 0.0f; };
    auto value = [&apvts] (const juce::String& id) { auto* v = apvts.getRawParameterValue (id); return v != nullptr ? v->load() : 0.0f; };
    auto choice = [&value] (const char* id) { return juce::roundToInt (value (id)); };

    md::ui::MatterVisualizer::Physics p;

    // Movement
    p.density = amountOf (ModuleId::pitch) * juce::jlimit (-1.0f, 1.0f, value ("pit_semis") / 12.0f);
    if (processor.isModuleOn (ModuleId::breaker))
    {
        const float breakerFlow = a.breakerFlow.load();
        const float gain = a.breakerGain.load();
        const int volLane = choice ("brk_vol"), timeLane = choice ("brk_time");
        const bool gate = volLane == 4 || volLane == 6 || volLane == 7;     // trance, stutter end, chop
        p.flow = breakerFlow;
        p.squash = gate ? 0.0f : 1.0f - gain;
        p.pan = a.breakerPan.load();
        p.freeze = gate ? juce::jlimit (0.0f, 1.0f, (0.85f - gain) * 4.0f) : 0.0f;          // gate closed: frozen solid
        if (timeLane == 3) p.freeze = juce::jmax (p.freeze, juce::jlimit (0.0f, 1.0f, 1.0f - breakerFlow * 1.6f));   // tape stop
        p.laminar = timeLane == 1 && std::abs (breakerFlow - 0.5f) < 0.1f ? 1.0f : 0.0f;
        p.reverse = breakerFlow < -0.5f ? 1.0f : 0.0f;
    }
    p.satellites = amountOf (ModuleId::rebotes);
    p.hits = a.rebotesHits.load();
    p.bounce = value ("rbt_bounce");
    p.fall = value ("rbt_fall");

    // Color
    p.heat = amountOf (ModuleId::saturation);
    const int satMode = choice ("sat_mode");                    // tube, tape, diode, fold, bit
    p.heatMode = satMode <= 1 ? 0 : (satMode <= 3 ? 1 : 2);
    const float tape = amountOf (ModuleId::tape);
    p.wow = tape * juce::jlimit (0.0f, 1.0f, 0.25f + value ("tap_wow"));
    p.flutter = tape * value ("tap_flutter");
    p.pores = tape * juce::jlimit (0.0f, 1.0f, 0.35f + 0.65f * value ("tap_noise"));
    p.dust = tape * juce::jlimit (0.0f, 1.0f, value ("tap_noise") * 2.0f + 0.15f);
    p.tension = amountOf (ModuleId::enhancer);

    // Space
    p.sparkle = amountOf (ModuleId::sparkless) > 0.0f ? juce::jlimit (0.15f, 1.0f, (float) a.activeGrains.load() / 24.0f) * amountOf (ModuleId::sparkless) : 0.0f;
    p.ghosts = amountOf (ModuleId::delay) > 0.0f ? juce::jlimit (0.0f, 1.0f, 0.3f + a.delayEcho.load() * 8.0f) * juce::jmin (1.0f, amountOf (ModuleId::delay) * 1.5f) : 0.0f;
    p.echoes = value ("dly_feedback");
    p.pingPong = choice ("dly_mode") == 2;
    p.fog = amountOf (ModuleId::reverb) > 0.0f ? juce::jlimit (0.0f, 1.0f, 0.25f + a.reverbLevel.load() * 8.0f) * juce::jmin (1.0f, amountOf (ModuleId::reverb) * 1.5f) : 0.0f;
    p.frozen = processor.isModuleOn (ModuleId::reverb) && value ("rev_freeze") > 0.5f;

    // Output
    p.polarity = amountOf (ModuleId::wider);
    p.monoBass = juce::jlimit (0.0f, 1.0f, (value ("wid_monobass") - 20.0f) / 200.0f);
    // Fragmentation: bounces throws pieces off, chaos loosens everything, sparkless breaks off crystals.
    p.fragment = juce::jlimit (0.0f, 1.0f, 0.55f * amountOf (ModuleId::rebotes) + 0.35f * value (params::macros[3]) + 0.3f * p.sparkle);

    // Brightness laws: the material follows the input, and only these effects lighten or darken it,
    // by how much they are heard (amount x mix) and in which direction they move the spectrum.
    {
        auto heard = [&] (ModuleId id) { return amountOf (id) * value (params::mixId (id)); };
        float shift = 0.0f;
        shift += 0.5f * heard (ModuleId::pitch) * juce::jlimit (-1.0f, 1.0f, value ("pit_semis") / 24.0f);
        shift += 0.3f * heard (ModuleId::sparkless) * juce::jlimit (-1.0f, 1.0f, value ("spk_pitch") / 24.0f);
        shift += 0.25f * heard (ModuleId::enhancer) * 0.5f * (value ("enh_air") + value ("enh_presence"));
        const float highCut = value (params::highCut);
        if (highCut > 0.0f && highCut < 19900.0f)   // octaves below 20 kHz, 4 octaves = fully darkened
            shift -= 0.5f * juce::jlimit (0.0f, 1.0f, std::log2 (20000.0f / highCut) / 4.0f);
        p.brightShift = shift;
    }

    // Colours: amount x mix of each running effect, and its place in the chain.
    const auto order = processor.getOrder();
    for (int slot = 0; slot < md::numModules; ++slot)
    {
        const auto id = (ModuleId) order[(size_t) slot];
        p.slot[(size_t) id] = slot;
        p.colourAmount[(size_t) id] = amountOf (id) * value (params::mixId (id));
    }
    chamber.setPhysics (p);
}

void MagicDealrAudioProcessorEditor::refreshPresetName()
{
    presetName.setButtonText (processor.getPresets().getCurrentName());
}

void MagicDealrAudioProcessorEditor::refreshABButtons()
{
    abA.setToggleState (processor.getABSlot() == 0, juce::dontSendNotification);
    abB.setToggleState (processor.getABSlot() == 1, juce::dontSendNotification);
}

void MagicDealrAudioProcessorEditor::changeListenerCallback (juce::ChangeBroadcaster* source)
{
    if (source == &skins::changes())
    {
        applySkinChange();
        return;
    }

    const auto order = processor.getOrder();
    if (order != shownOrder)
    {
        shownOrder = order;
        strip.setOrder (order, true);
    }

    const int presetIndex = processor.getPresets().getCurrentIndex();
    if (presetIndex != lastPresetIndex)
    {
        lastPresetIndex = presetIndex;
        strip.flipAll();
    }
    refreshAll();
}

void MagicDealrAudioProcessorEditor::timerCallback()
{
    auto& a = processor.getAnalysis();
    meter.push (a.inPeakL.exchange (0.0f), a.inPeakR.exchange (0.0f), a.outPeakL.exchange (0.0f), a.outPeakR.exchange (0.0f),
                a.limiterReduction.load());
    strip.refresh();
    flow.refresh();
    modulePanel.refresh();
    updatePhysics();

    // One undo step per gesture: a new transaction whenever no mouse button is held.
    auto& undo = processor.getUndoManager();
    if (! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
        undo.beginNewTransaction();
    undoBtn.setEnabled (undo.canUndo());
    redoBtn.setEnabled (undo.canRedo());
}

//==============================================================================
void MagicDealrAudioProcessorEditor::showBrandMenu()
{
    juce::PopupMenu menu;
    menu.setLookAndFeel (&lnf);
    menu.addSectionHeader ("skins");
    const auto& list = skins::all();
    for (size_t i = 0; i < list.size(); ++i)
        menu.addItem ((int) i + 1, list[i].name.toLowerCase(), true, (int) i == skins::current());

    juce::PopupMenu accentMenu;
    accentMenu.setLookAndFeel (&lnf);
    const auto custom = skins::customAccent();
    accentMenu.addItem (2000, "el del skin", true, custom.isTransparent());
    const auto& accents = skins::accentChoices();
    for (size_t i = 0; i < accents.size(); ++i)
        accentMenu.addItem (2001 + (int) i, accents[i].first, true, custom == accents[i].second);
    menu.addSubMenu ("color de acento", accentMenu);

    menu.addSectionHeader ("presets");
    menu.addItem (3001, "abrir carpeta de presets");
    menu.addSeparator();
    menu.addItem (3002, "magic dealr " + juce::String (JucePlugin_VersionString) + "  ·  w Dealr"_u, false);

    juce::Component::SafePointer<MagicDealrAudioProcessorEditor> safe (this);
    menu.showMenuAsync (CustomLookAndFeel::menuOptionsFor (brandMenu).withMinimumWidth (200), [safe] (int result)
    {
        if (safe == nullptr || result == 0) return;
        if (result >= 1 && result <= (int) skins::all().size()) skins::apply (result - 1);
        else if (result == 2000) skins::setCustomAccent (juce::Colours::transparentBlack);
        else if (result > 2000 && result < 3000) skins::setCustomAccent (skins::accentChoices()[(size_t) (result - 2001)].second);
        else if (result == 3001) PresetManager::userFolder().startAsProcess();
    });
}

void MagicDealrAudioProcessorEditor::showPresetMenu()
{
    auto& presets = processor.getPresets();
    presets.refresh();
    const auto& entries = presets.getEntries();

    // One folder per use (vocals, melodies, glitch...) and one for your own presets.
    juce::PopupMenu menu;
    menu.setLookAndFeel (&lnf);
    juce::StringArray categories;
    for (auto& e : entries) categories.addIfNotAlreadyThere (e.isFactory ? e.category : juce::String ("mis presets"));
    for (auto& category : categories)
    {
        juce::PopupMenu folder;
        folder.setLookAndFeel (&lnf);
        bool holdsCurrent = false;
        for (size_t i = 0; i < entries.size(); ++i)
        {
            if ((entries[i].isFactory ? entries[i].category : juce::String ("mis presets")) != category) continue;
            const bool current = (int) i == presets.getCurrentIndex();
            holdsCurrent = holdsCurrent || current;
            folder.addItem ((int) i + 1, entries[i].name.toLowerCase(), true, current);
        }
        menu.addSubMenu (category.toLowerCase(), folder, true, nullptr, holdsCurrent);
    }
    menu.addSeparator();
    menu.addItem (100000, "abrir carpeta de presets");

    juce::Component::SafePointer<MagicDealrAudioProcessorEditor> safe (this);
    menu.showMenuAsync (CustomLookAndFeel::menuOptionsFor (presetName).withMinimumWidth (220), [safe] (int result)
    {
        if (safe == nullptr || result == 0) return;
        if (result == 100000) { PresetManager::userFolder().startAsProcess(); return; }
        safe->processor.loadPreset (result - 1);
    });
}

void MagicDealrAudioProcessorEditor::showSaveDialog()
{
    saveWindow = std::make_unique<juce::AlertWindow> ("Guardar preset", "Ponle nombre a tu preset (se guarda en Documentos/w Dealr/Magic Dealr/Presets)",
                                                      juce::MessageBoxIconType::NoIcon, this);
    saveWindow->setLookAndFeel (&lnf);
    const auto current = processor.getPresets().getCurrentName();
    saveWindow->addTextEditor ("name", current == PresetManager::noPresetName ? juce::String ("Mi sonido") : current);
    saveWindow->addButton ("guardar", 1, juce::KeyPress (juce::KeyPress::returnKey));
    saveWindow->addButton ("cancelar", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<MagicDealrAudioProcessorEditor> safe (this);
    saveWindow->enterModalState (true, juce::ModalCallbackFunction::create ([safe] (int result)
    {
        if (safe == nullptr || safe->saveWindow == nullptr) return;
        const auto name = safe->saveWindow->getTextEditorContents ("name").trim();
        if (result == 1 && name.isNotEmpty())
            safe->processor.saveUserPreset (name);
        safe->saveWindow->setVisible (false);
    }), false);
}

void MagicDealrAudioProcessorEditor::applySkinChange()
{
    lnf.refreshColours();
    sendLookAndFeelChange();
    surface.invalidate();
    repaint();
}

//==============================================================================
void MagicDealrAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
}

void MagicDealrAudioProcessorEditor::resized()
{
    const float scale = (float) getWidth() / (float) baseWidth;
    surface.setTransform (juce::AffineTransform::scale (scale));
    surface.invalidate();
}

void MagicDealrAudioProcessorEditor::layout()
{
    panels.clear();
    auto area = juce::Rectangle<int> (0, 0, baseWidth, baseHeight).reduced (margin, 12);

    // ---------------- Top bar
    auto top = area.removeFromTop (50);
    panels.push_back ({ top, {} });
    auto bar = top.reduced (14, 4);
    brandArea = bar.removeFromLeft (150);
    brandMenu.setBounds (brandArea.withTrimmedRight (36));
    markArea = bar.removeFromRight (180);
    bar.removeFromRight (10);
    redoBtn.setBounds (bar.removeFromRight (80));
    undoBtn.setBounds (bar.removeFromRight (86));
    bar.removeFromRight (10);
    abB.setBounds (bar.removeFromRight (44));
    abA.setBounds (bar.removeFromRight (44));
    bar.removeFromRight (6);
    dice.setBounds (bar.removeFromRight (76));
    bar.removeFromRight (18);

    bar.removeFromLeft (20);
    savePreset.setBounds (bar.removeFromLeft (84));
    bar.removeFromLeft (6);
    nextPreset.setBounds (bar.removeFromRight (40));
    prevPreset.setBounds (bar.removeFromRight (40));
    bar.removeFromRight (4);
    presetName.setBounds (bar);

    area.removeFromTop (gap - 8);

    // ---------------- Effect cards (the strip draws its own padding for the card shadows)
    const int stripH = 2 * ChainStrip::cardHeight + ChainStrip::rowGap + 16;
    strip.setBounds (area.removeFromTop (stripH).expanded (8, 0));

    area.removeFromTop (gap - 4);

    // ---------------- Centre band: Matter Chamber + the selected effect
    auto centre = area.removeFromTop (322);
    panels.push_back ({ centre, {} });
    auto inner = centre.reduced (12);
    chamber.setBounds (inner.removeFromLeft (612));
    inner.removeFromLeft (4);
    modulePanel.setBounds (inner);

    area.removeFromTop (gap);

    // ---------------- Macro bar
    auto macros = area;
    panels.push_back ({ macros, "MACROS" });
    auto row = macros.withTrimmedTop (30).reduced (14, 0).withTrimmedBottom (2);
    const int knobW = 92;
    for (auto* k : { &macroColor, &macroSpace, &macroMotion, &macroChaos })
        k->setBounds (row.removeFromLeft (knobW));

    meter.setBounds (row.removeFromRight (64).reduced (2, 4));
    row.removeFromRight (8);
    limiterBtn.setBounds (row.removeFromRight (76).withSizeKeepingCentre (76, 40));
    row.removeFromRight (8);
    for (auto* k : { &outputKnob, &mixKnob, &inputKnob })
        k->setBounds (row.removeFromRight (84));

    // Signal flow in the space between the macros and the gain stage.
    row.removeFromLeft (22);
    row.removeFromRight (14);
    flow.setBounds (row.withTrimmedTop (4).withTrimmedBottom (6));
}

//==============================================================================
void MagicDealrAudioProcessorEditor::Surface::paint (juce::Graphics& g)
{
    const float scale = juce::jmax (1.0f, owner.getWidth() / (float) baseWidth
                                          * (float) g.getInternalContext().getPhysicalPixelScaleFactor());
    if (! cache.isValid() || std::abs (scale - cacheScale) > 0.01f)
    {
        cacheScale = scale;
        cache = juce::Image (juce::Image::ARGB, juce::roundToInt (baseWidth * scale), juce::roundToInt (baseHeight * scale), true);
        juce::Graphics cg (cache);
        cg.addTransform (juce::AffineTransform::scale (scale));
        owner.drawBackground (cg);
    }
    g.drawImageTransformed (cache, juce::AffineTransform::scale (1.0f / cacheScale));
}

void MagicDealrAudioProcessorEditor::drawBackground (juce::Graphics& g)
{
    g.fillAll (colours::background);

    for (auto& p : panels)
    {
        const auto r = p.bounds.toFloat();
        CustomLookAndFeel::drawRaised (g, r, 16.0f, 1.0f);

        if (p.title.isNotEmpty())
        {
            g.setColour (colours::text);
            auto titleArea = juce::Rectangle<float> (r.getX() + 16.0f, r.getY() + 8.0f, r.getWidth() - 32.0f, 20.0f);
            CustomLookAndFeel::drawSpacedText (g, p.title, titleArea, lnf.titleFont (13.0f), 2.0f, juce::Justification::centredLeft);
            g.setColour (colours::stroke);
            g.drawHorizontalLine (juce::roundToInt (r.getY() + 31.0f), r.getX() + 16.0f, r.getRight() - 16.0f);

            // Divider between the macros and the gain stage.
            const float x = (float) macroChaos.getRight() + 10.0f;
            g.drawVerticalLine (juce::roundToInt (x), r.getY() + 42.0f, r.getBottom() - 12.0f);
        }
    }

    // Brand "w Dealr" (left) with a menu glyph, and the "magic dealr" mark (right).
    auto brand = brandArea.toFloat();
    g.setColour (colours::text);
    for (int i = 0; i < 3; ++i)
        g.fillRoundedRectangle (brand.getX() + 2.0f, brand.getCentreY() - 6.0f + (float) i * 5.0f, 12.0f, 1.3f, 0.6f);
    CustomLookAndFeel::drawSpacedText (g, "w Dealr", brand.withTrimmedLeft (24.0f), lnf.font (16.0f, CustomLookAndFeel::Weight::Regular), 1.4f,
                                       juce::Justification::centredLeft);

    auto mark = markArea.toFloat();
    auto sparkArea = mark.removeFromRight (30.0f);
    drawSparkle (g, { sparkArea.getCentreX(), sparkArea.getCentreY() }, 9.0f, colours::text);
    drawSparkle (g, { sparkArea.getCentreX() + 8.0f, sparkArea.getCentreY() - 9.0f }, 3.5f, colours::accent);
    g.setColour (colours::text);
    g.setFont (lnf.font (20.0f, CustomLookAndFeel::Weight::Light));
    g.drawText ("magic dealr", mark.withTrimmedRight (6.0f), juce::Justification::centredRight);

    // Inset well behind the preset name
    auto presetWell = presetName.getBounds().toFloat().reduced (2.0f, 5.0f);
    CustomLookAndFeel::drawInset (g, presetWell, presetWell.getHeight() * 0.5f);
}
