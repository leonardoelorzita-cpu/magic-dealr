#include "PluginEditor.h"
#include "Text.h"
#include "ui/FxColours.h"
#include "ui/DepthPainter.h"
#include "ui/CircuitBoard.h"
#include <melatonin_blur/melatonin_blur.h>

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
    surface.addAndMakeVisible (shadowLayer, 0);   // behind every control: their shadows and glows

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
    dice.getProperties().set ("primary", true);   // the instrument's main action: the accent keycap
    abA.getProperties().set ("led", true);        // A / B latch: lit key + LED while selected
    abB.getProperties().set ("led", true);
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
    boardThroughChassis = {};   // the board's colours belong to the edition
    surface.invalidate();
    repaint();
}

//==============================================================================
void MagicDealrAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::materials().desk);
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
    shadowLayer.setBounds (0, 0, baseWidth, baseHeight);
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
    cardBay = strip.getBounds().toFloat().reduced (3.0f, 3.0f);

    area.removeFromTop (gap - 4);

    // ---------------- Centre band: Matter Chamber + the selected effect
    auto centre = area.removeFromTop (322);
    panels.push_back ({ centre, {} });
    auto inner = centre.reduced (12);
    // The chamber is a display window sunk into the centre module: wall + gasket around the GL surface.
    chamberWindow = inner.removeFromLeft (612).toFloat().reduced (1.0f);
    chamber.setBounds (chamberWindow.reduced (theme::lcd::mainWall + theme::lcd::gasket).toNearestInt());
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

    // Windows cut in the module plates where they carry no controls: the board shows through them.
    {
        using R = juce::Rectangle<float>;
        panels[0].windows.push_back (R::leftTopRightBottom ((float) brandArea.getX() + 110.0f, (float) top.getY() + 7.0f,
                                                            (float) savePreset.getX() - 6.0f, (float) top.getBottom() - 7.0f));
        // The bottom of the effect panel, left of its "más" key: the processors under it.
        {
            const auto p = modulePanel.getBounds().toFloat().reduced (20.0f, 14.0f);
            panels[1].windows.push_back (R::leftTopRightBottom (p.getX() - 4.0f, p.getBottom() - 32.0f, p.getRight() - 104.0f, p.getBottom() + 2.0f));
        }
        // The chain's lights are SMD LEDs on the board: CADENA is a window onto them.
        panels[2].windows.push_back (flow.getBounds().toFloat().withTrimmedTop (24.0f).withTrimmedBottom (1.0f));
    }
}

//==============================================================================
void MagicDealrAudioProcessorEditor::renderBoard (float scale)
{
    // Capped at 1.5x: under the plastic the board is soft anyway, and a 2x board costs twice the time to draw.
    const float target = juce::jmin (1.5f, std::ceil (scale * 2.0f - 0.01f) * 0.5f);
    if (boardThroughChassis.isValid() && target <= boardScale + 0.01f && target >= boardScale * 0.6f)
        return;
    boardScale = scale = target;

    using Pt = juce::Point<float>;
    using R = juce::Rectangle<float>;
    using Package = md::ui::CircuitBoard::Package;
    const auto& m = theme::materials();
    md::ui::CircuitBoard b (lnf.font (6.0f, CustomLookAndFeel::Weight::Medium));

    auto rectOf = [this] (juce::Component& c) { return surface.getLocalArea (&c, c.getLocalBounds()).toFloat(); };
    auto keyOf = [&] (juce::Component& c) { return DepthPainter::keycapBody (rectOf (c)); };
    auto lit = [] (juce::Button& k) { return k.getClickingTogglesState() || (bool) k.getProperties()["led"]; };

    const float W = (float) baseWidth, H = (float) baseHeight;
    int nextRef = 6, nextSw = 1, nextRv = 1, nextJ = 4, nextC = 3, nextD = 1;
    auto ref = [] (const char* p, int& n) { return juce::String (p) + juce::String (n++); };

    const auto topBar = panels[0].bounds.toFloat();
    const auto centre = panels[1].bounds.toFloat();
    const auto macros = panels[2].bounds.toFloat();
    // The chassis channels between the modules, where the buses run (seen through the smoked chassis).
    const float chTop = (topBar.getBottom() + cardBay.getY()) * 0.5f;      // top bar | card bay
    const float chMid = (cardBay.getBottom() + centre.getY()) * 0.5f;      // card bay | centre band
    const float chLow = (centre.getBottom() + macros.getY()) * 0.5f;       // centre band | macros
    const float rightX = W - 9.0f;                                          // right margin

    // Standoffs under every module screw.
    for (const auto& p : panels)
    {
        const auto r = p.bounds.toFloat();
        const float k = theme::screw::inset;
        for (auto c : { r.getTopLeft().translated (k, k), r.getTopRight().translated (-k, k), r.getBottomLeft().translated (k, -k), r.getBottomRight().translated (-k, -k) })
            b.standoff (c, 12.0f);
    }

    // ---------------- Power: the regulator in the window beside the brand, the rails down the left margin and along the bottom.
    const auto regWin = panels[0].windows.front();
    const auto reg = b.sot223 ({ regWin.getX() + 17.0f, regWin.getY() + 9.0f }, "1117 3V3", "U1");
    b.electrolytic ({ regWin.getRight() - 10.0f, regWin.getCentreY() + 3.0f }, 9.0f, "C1");
    b.chipPassive ({ regWin.getX() + 7.0f, regWin.getBottom() - 8.0f }, false, true, "C2");
    b.chipPassive ({ regWin.getX() + 27.0f, regWin.getBottom() - 8.0f }, false, true);
    const float gndX = 7.0f, vccX = 10.5f;
    b.trace ({ reg.lead (2, 0), Pt (reg.lead (2, 0).x, chTop - 1.0f), Pt (vccX, chTop - 1.0f), Pt (vccX, H - 9.0f), Pt (W - 60.0f, H - 9.0f) }, 1.8f);
    b.trace ({ reg.lead (2, 1), Pt (reg.lead (2, 1).x, chTop + 1.0f), Pt (gndX + 5.0f, chTop + 1.0f), Pt (gndX, chTop + 6.0f), Pt (gndX, H - 6.0f), Pt (W - 60.0f, H - 6.0f) }, 2.2f);
    b.trace ({ reg.lead (2, 2), Pt (reg.lead (2, 2).x, topBar.getBottom() - 6.0f), Pt (regWin.getRight() - 10.0f, topBar.getBottom() - 6.0f),
               Pt (regWin.getRight() - 10.0f, regWin.getCentreY() + 7.0f) }, 1.6f);
    b.testPoint ({ 24.0f, chMid }, "3V3");

    // ---------------- The processors, under the centre band (seen as ghosts through the frosted plate):
    // the DSP that runs the chain, the MCU that scans the panel, the codec and the output op-amp.
    // The window cut under the effect panel's controls: the processors.
    const auto procWin = panels[1].windows.front();
    const Pt dspC { procWin.getX() + 26.0f, procWin.getCentreY() };
    const auto dsp = b.qfp (dspC, 19.0f, 6, "MD\nDSP", "U2");
    const auto mcu = b.qfp ({ dspC.x + 44.0f, dspC.y }, 15.0f, 5, "MD32", "U3");
    b.crystal ({ mcu.body.getRight() + 13.0f, dspC.y - 5.0f }, false, "Y1");
    b.chipPassive ({ mcu.body.getRight() + 13.0f, dspC.y + 7.0f }, false, true, ref ("C", nextC));
    for (int i = 0; i < 4; ++i)   // DSP <-> MCU (SPI, I2S word clock)
    {
        const auto a = dsp.lead (1, 1 + i), z = mcu.lead (3, i);
        b.trace ({ a, Pt (a.x + 3.0f, a.y), Pt (z.x - 3.0f, z.y), z }, 0.6f);
    }
    const auto codec = b.tssop ({ mcu.body.getRight() + 52.0f, dspC.y }, 20, true, "AK4556", "U4");
    const auto opamp = b.soic ({ codec.body.getRight() + 26.0f, dspC.y }, 8, true, "1612", "U5");
    b.electrolytic ({ opamp.body.getRight() + 12.0f, dspC.y }, 10.0f, ref ("C", nextC));
    b.electrolytic ({ opamp.body.getRight() + 25.0f, dspC.y }, 10.0f, {});
    for (int i = 0; i < 3; ++i)   // DSP -> codec (I2S), codec -> op-amp -> output caps
    {
        const auto d0 = dsp.lead (2, 1 + i), c0 = codec.lead (2, 2 + i);
        const float y = procWin.getBottom() - 2.0f - (float) i * 1.5f;
        b.trace ({ d0, Pt (d0.x, y), Pt (c0.x, y), c0 }, 0.6f);
    }
    {
        const auto a = codec.lead (0, codec.leads[0] - 1), z = opamp.lead (0, 0);
        b.trace ({ a, Pt (a.x, a.y - 3.0f), Pt (z.x, a.y - 3.0f), z }, 0.8f);
        const auto o = opamp.lead (0, 3);
        b.trace ({ o, Pt (o.x, o.y - 3.0f), Pt (opamp.body.getRight() + 12.0f, o.y - 3.0f), Pt (opamp.body.getRight() + 12.0f, dspC.y - 5.0f) }, 0.8f);
    }
    b.silkText ("DSP  MCU  CODEC  OUT", R (procWin.getX() + 6.0f, procWin.getY() + 1.0f, 120.0f, 6.0f), juce::Justification::centredLeft, 5.0f);

    // ---------------- Top bar: a tact switch under every key into a shift register between the preset and edit keys.
    {
        const float sx = (nextPreset.getRight() + dice.getX()) * 0.5f;
        const auto sr = b.soic ({ sx, topBar.getCentreY() }, 16, false, "HC165", ref ("U", nextRef));
        std::vector<juce::Button*> keys { &savePreset, &prevPreset, &nextPreset, &dice, &abA, &abB, &undoBtn, &redoBtn };
        int left = 0, right = 0;
        for (auto* k : keys)
        {
            const auto body = keyOf (*k);
            const auto exit = b.tactSwitch (body, ref ("SW", nextSw), lit (*k));
            const bool isLeft = body.getCentreX() < sx;
            const int n = isLeft ? left++ : right++;
            const float ch = topBar.getBottom() - 5.0f + (float) n * 1.6f;
            const auto z = sr.lead (isLeft ? 3 : 1, n);
            const float cx = isLeft ? z.x - 4.0f - (float) n * 1.8f : z.x + 4.0f + (float) n * 1.8f;
            b.trace ({ exit, Pt (exit.x, ch), Pt (cx, ch), Pt (cx, z.y), z }, 0.8f);
        }
        // The preset display on its header.
        const auto pd = rectOf (presetName).reduced (3.0f, 6.0f);
        const auto pins = b.header ({ pd.getX() + 14.0f, pd.getBottom() + 3.0f }, 10, 2.6f, true, ref ("J", nextJ));
        // Serial lines down the right margin to the MCU.
        for (int j = 0; j < 3; ++j)
        {
            const auto out = sr.lead (1, 7 - j);
            const float y = chTop - 1.5f + (float) j * 1.6f, x = rightX - (float) j * 1.8f;
            b.trace ({ out, Pt (out.x + 3.0f + (float) j * 1.6f, out.y), Pt (out.x + 3.0f + (float) j * 1.6f, y), Pt (x, y), Pt (x, chLow + (float) j * 1.6f),
                       Pt (mcu.lead (2, 2 + j).x, chLow + (float) j * 1.6f), mcu.lead (2, 2 + j) }, 0.8f);
        }
        b.trace ({ pins.back(), Pt (pins.back().x + 4.0f, pins.back().y), Pt (pins.back().x + 4.0f, chTop + 1.5f), Pt (rightX - 6.0f, chTop + 1.5f) }, 0.8f);
    }

    // ---------------- The cartridge bay: under every card slot its edge connector (a header along the slot's
    // inner edge), a decoupling cap in the gap beside it, and a line into the slot bus that runs along the row gap.
    {
        const auto strip0 = strip.getBounds().toFloat().getPosition();
        const auto inner = strip.getLocalBounds().reduced (8).toFloat();
        const float w = (inner.getWidth() - (float) ((ChainStrip::columns - 1) * ChainStrip::columnGap)) / (float) ChainStrip::columns;
        const float busY = inner.getY() + (float) ChainStrip::cardHeight + (float) ChainStrip::rowGap * 0.5f + strip0.y;
        for (int s = 0; s < numModules; ++s)
        {
            const int row = s / ChainStrip::columns, col = s % ChainStrip::columns;
            const auto slotR = R (inner.getX() + (float) col * (w + (float) ChainStrip::columnGap), inner.getY() + (float) row * (float) (ChainStrip::cardHeight + ChainStrip::rowGap),
                                  w, (float) ChainStrip::cardHeight) + strip0;
            b.silkRect (slotR.expanded (2.5f), 6.0f);
            const float edgeY = row == 0 ? slotR.getBottom() - 6.0f : slotR.getY() + 6.0f;
            const auto pins = b.header ({ slotR.getX() + 24.0f, edgeY }, 16, 2.6f, true, {});
            for (int i = 0; i < 3; ++i)
            {
                const auto p = pins[(size_t) (2 + i * 5)];
                b.trace ({ p, Pt (p.x, busY - 1.8f + (float) i * 1.8f) }, 0.8f);
            }
            if (col < ChainStrip::columns - 1)
            {
                const float gx = slotR.getRight() + (float) ChainStrip::columnGap * 0.5f;
                b.chipPassive ({ gx, slotR.getCentreY() - 6.0f }, false, true, row == 0 ? ref ("C", nextC) : juce::String());
                b.via ({ gx, slotR.getCentreY() + 7.0f });
            }
            b.silkText (juce::String (s + 1).paddedLeft ('0', 2), R (slotR.getRight() - 16.0f, row == 0 ? slotR.getY() - 8.5f : slotR.getBottom() + 2.5f, 14.0f, 6.0f),
                        juce::Justification::centredRight, 5.0f);
        }
        for (int i = 0; i < 3; ++i)
        {
            const float y = busY - 1.8f + (float) i * 1.8f, x = rightX - 6.0f - (float) i * 1.8f;
            b.trace ({ Pt (inner.getX() + strip0.x + 10.0f, y), Pt (x, y), Pt (x, chLow - 4.0f - (float) i * 1.6f), Pt (mcu.lead (0, 2 + i).x, chLow - 4.0f - (float) i * 1.6f) }, 0.8f);
        }
        b.silkText ("SLOT BUS  SDA  SCL  INT", R (inner.getX() + strip0.x + 14.0f, busY + 3.5f, 120.0f, 6.0f), juce::Justification::centredLeft, 5.0f);

        // The chamber's display hangs on a flex that comes down through the column gap of the bay to its connector.
        const float fx = inner.getX() + strip0.x + 2.0f * (w + (float) ChainStrip::columnGap) - (float) ChainStrip::columnGap * 0.5f;
        b.flexCable (R (fx - 7.0f, busY + 4.0f, 14.0f, chamberWindow.getY() - busY + 4.0f), 8, "J2");
    }

    // ---------------- Centre band: the chamber window on its connector.
    {
        const auto cw = chamberWindow;
        const auto pins = b.header ({ cw.getX() + 30.0f, cw.getBottom() + 4.0f }, 20, 2.6f, true, ref ("J", nextJ));
        b.trace ({ pins.back(), Pt (pins.back().x + 6.0f, pins.back().y), Pt (dsp.body.getX() - 14.0f, pins.back().y), Pt (dsp.body.getX() - 14.0f, dsp.lead (3, 2).y), dsp.lead (3, 2) }, 0.9f);

    }

    // ---------------- Macro bar: pots into a multiplexer, the limiter key, the meter's LEDs, the chain's lights.
    {
        std::vector<md::ui::Knob*> knobs { &macroColor, &macroSpace, &macroMotion, &macroChaos, &inputKnob, &mixKnob, &outputKnob };
        std::vector<std::array<Pt, 3>> legs;
        for (auto* k : knobs)
        {
            const auto circle = surface.getLocalArea (k, k->getKnobCircle());
            legs.push_back (b.pot (circle.getCentre(), circle.getWidth() * 0.5f, ref ("RV", nextRv)));
        }
        const float x0 = (float) macroChaos.getRight() + 10.0f;
        const auto mux = b.soic ({ x0, macros.getCentreY() + 12.0f }, 16, false, "HC4051", ref ("U", nextRef));
        const float gnd = legs.front()[0].y + 5.5f, vcc = legs.front()[0].y + 8.5f;
        for (size_t i = 0; i < legs.size(); ++i)
        {
            const auto& l = legs[i];
            b.trace ({ l[0], Pt (l[0].x, gnd) }, 1.2f);
            b.trace ({ l[2], Pt (l[2].x, vcc) }, 1.2f);
            const bool left = l[1].x < x0;
            const auto z = mux.lead (left ? 3 : 1, (int) (left ? i : i - 4));
            const float ch = l[1].y + 12.0f + (float) (left ? i : i - 4) * 1.6f;
            const float cx = left ? z.x - 3.0f - (float) i * 1.6f : z.x + 3.0f + (float) (i - 4) * 1.6f;
            b.trace ({ l[1], Pt (l[1].x, ch), Pt (cx, ch), Pt (cx, z.y), z }, 0.8f);
        }
        b.trace ({ Pt (legs.front()[0].x - 4.0f, gnd), Pt (legs.back()[2].x + 4.0f, gnd) }, 1.4f);
        b.trace ({ Pt (legs.front()[0].x - 8.0f, vcc), Pt (legs.back()[2].x + 8.0f, vcc) }, 1.4f);

        const auto e = b.tactSwitch (keyOf (limiterBtn), ref ("SW", nextSw), true);
        b.trace ({ e, Pt (e.x, chLow + 5.0f), Pt (mcu.lead (0, 6).x, chLow + 5.0f), mcu.lead (0, 6) }, 0.8f);
        const auto mr = rectOf (meter);
        const auto mp = b.header ({ mr.getX() + 8.0f, mr.getY() - 3.0f }, 8, 2.6f, true, ref ("J", nextJ));
        b.trace ({ mp.front(), Pt (mp.front().x, chLow + 3.0f), Pt (mcu.lead (0, 5).x, chLow + 3.0f), mcu.lead (0, 5) }, 0.8f);

        // CADENA: the ten lights are SMD LEDs on the main signal trace, each with its resistor, driven by two
        // shift registers under the plate. The flow component lights them; the board carries them.
        const auto origin = rectOf (flow).getPosition();
        const auto line = flow.getLine() + origin;
        b.trace ({ Pt (line.getX() - 4.0f, line.getCentreY()), Pt (line.getRight() - 6.0f, line.getCentreY()) }, 1.6f);
        Package drv1 = b.tssop ({ line.getX() + line.getWidth() * 0.28f, line.getBottom() + 22.0f }, 16, true, "HC595", ref ("U", nextRef));
        Package drv2 = b.tssop ({ line.getX() + line.getWidth() * 0.72f, line.getBottom() + 22.0f }, 16, true, "HC595", ref ("U", nextRef));
        for (int s = 0; s < numModules; ++s)
        {
            const auto c = flow.ledCentre (s) + origin;
            b.chipPassive (c.translated (0.0f, 11.0f), false, false, s == 0 ? ref ("R", nextD) : juce::String());
            const auto& drv = s < 5 ? drv1 : drv2;
            const auto z = drv.lead (0, juce::jmin (drv.leads[0] - 1, 1 + (s % 5)));
            b.trace ({ c.translated (0.0f, 14.0f), Pt (c.x, z.y - 3.0f - (float) (s % 5) * 0.0f), Pt (z.x, z.y - 3.0f), z }, 0.7f);
        }
    }

    // A pour on the quiet margins, a few stitching vias, the board's name.
    b.pour (R (2.0f, 2.0f, W - 4.0f, 8.0f));
    b.pour (R (2.0f, H - 10.0f, W - 4.0f, 8.0f));
    {
        juce::Random rng (0x2626);
        for (int i = 0; i < 70; ++i)
            b.via ({ 20.0f + rng.nextFloat() * (W - 40.0f), 20.0f + rng.nextFloat() * (H - 40.0f) });
    }
    b.silkText ("MAGIC DEALR  MD-1  MAIN  REV A", R (centre.getX() + 22.0f, chLow - 3.0f, 160.0f, 6.0f), juce::Justification::centredLeft, 5.5f);
    b.silkText ("w Dealr  2026", R (regWin.getX() + 2.0f, regWin.getY() + 1.0f, 60.0f, 6.0f), juce::Justification::centredLeft, 5.0f);

    // Render at the cache's scale, then the two views: through the chassis and through the module plates.
    juce::Image board (juce::Image::ARGB, juce::roundToInt (W * scale), juce::roundToInt (H * scale), true);
    {
        juce::Graphics g (board);
        g.addTransform (juce::AffineTransform::scale (scale));
        b.paint (g, R (0.0f, 0.0f, W, H), m.pcb, m.pads);
    }
    melatonin::CachedBlur chassisBlur ((size_t) juce::jmax (1, juce::roundToInt (theme::smoke::chassisBlur * scale)));
    melatonin::CachedBlur moduleBlur ((size_t) juce::jmax (1, juce::roundToInt (theme::smoke::moduleBlur * scale)));
    boardThroughChassis = chassisBlur.render (board).createCopy();
    boardThroughModules = moduleBlur.render (board).createCopy();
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
        owner.drawBackground (cg, scale);
    }
    g.drawImageTransformed (cache, juce::AffineTransform::scale (1.0f / cacheScale));
}

void MagicDealrAudioProcessorEditor::drawBackground (juce::Graphics& g, float scale)
{
    // Painted once per size and edition into the surface cache: the Z0 chassis over the board, the cartridge bay,
    // the Z1 modules with their windows, screws and print, and the chamber's display window.
    // Controls, cards, displays and their shadows are drawn by themselves.
    const auto& m = theme::materials();
    using DP = DepthPainter;

    renderBoard (scale);
    // A dark moulding is already dark: it takes less smoke and less of its own colour, or the board would vanish.
    const float light = juce::jlimit (0.25f, 1.0f, m.chassis.getPerceivedBrightness() / 0.7f);
    const DP::SeeThrough throughChassis { &boardThroughChassis, boardScale, theme::smoke::chassisSmoke * light, theme::smoke::chassisTint * light, theme::smoke::chassisGloss };
    const DP::SeeThrough throughModule { &boardThroughModules, boardScale, theme::smoke::moduleSmoke, theme::smoke::moduleTint, 0.0f };
    DP::drawChassis (g, juce::Rectangle<float> (0.0f, 0.0f, (float) baseWidth, (float) baseHeight), &throughChassis);

    // The cartridge bay: a cut in the chassis onto the board, the cards stand in it on their edge connectors.
    DP::drawWindow (g, cardBay, theme::smoke::windowRadius + 4.0f, throughChassis);

    for (size_t i = 0; i < panels.size(); ++i)
    {
        const auto& p = panels[i];
        const auto r = p.bounds.toFloat();
        DP::drawRaised (g, r, theme::z::moduleRadius, DP::Level::module, m.module, true, &throughModule);
        for (auto w : p.windows)
            DP::drawWindow (g, w, theme::smoke::windowRadius, throughChassis);

        const float k = theme::screw::inset;
        int n = 0;
        for (auto c : { r.getTopLeft().translated (k, k), r.getTopRight().translated (-k, k),
                        r.getBottomLeft().translated (k, -k), r.getBottomRight().translated (-k, -k) })
            DP::drawScrew (g, c, theme::screw::diameter, 0.35f + 0.6f * (float) (n++) + (float) i * 0.37f);

        if (p.title.isNotEmpty())
        {
            DP::drawPrint (g, p.title, juce::Rectangle<float> (r.getX() + 22.0f, r.getY() + 8.0f, r.getWidth() - 44.0f, 20.0f),
                           lnf.titleFont (12.5f), m.print, juce::Justification::centredLeft, 2.0f);
            g.setColour (m.print.withAlpha (0.35f));
            g.fillRect (juce::Rectangle<float> (r.getX() + 22.0f, r.getY() + 31.0f, r.getWidth() - 44.0f, 1.0f));
            g.setColour (juce::Colours::white.withAlpha (0.25f));
            g.fillRect (juce::Rectangle<float> (r.getX() + 22.0f, r.getY() + 32.0f, r.getWidth() - 44.0f, 0.6f));

            // Divider between the macros and the gain stage: a moulded rib.
            const float x = (float) macroChaos.getRight() + 10.0f;
            g.setColour (juce::Colours::black.withAlpha (0.22f));
            g.fillRect (juce::Rectangle<float> (x - 0.5f, r.getY() + 42.0f, 1.0f, r.getHeight() - 54.0f));
            g.setColour (juce::Colours::white.withAlpha (0.35f));
            g.fillRect (juce::Rectangle<float> (x + 0.5f, r.getY() + 42.0f, 0.8f, r.getHeight() - 54.0f));
        }
    }

    // The chamber's display window in the centre module: sloped wall and gasket around the GL surface,
    // which shows the chamber itself (and its glass, see MatterVisualizer::paintOverlay).
    DP::drawLCD (g, chamberWindow, 12.0f, theme::lcd::mainWall);

    // Brand "w Dealr" (left) with the menu mark, and the "magic dealr" mark (right), screen-printed.
    auto brand = brandArea.toFloat();
    g.setColour (m.print);
    for (int i = 0; i < 3; ++i)
        g.fillRoundedRectangle (brand.getX() + 2.0f, brand.getCentreY() - 6.0f + (float) i * 5.0f, 12.0f, 1.4f, 0.6f);
    DP::drawPrint (g, "w Dealr", brand.withTrimmedLeft (24.0f), lnf.font (16.0f, CustomLookAndFeel::Weight::Regular), m.print,
                   juce::Justification::centredLeft, 1.4f);

    auto mark = markArea.toFloat();
    auto sparkArea = mark.removeFromRight (30.0f);
    drawSparkle (g, { sparkArea.getCentreX() + 0.5f, sparkArea.getCentreY() + 0.5f }, 9.0f, juce::Colours::white.withAlpha (theme::print::lift));
    drawSparkle (g, { sparkArea.getCentreX(), sparkArea.getCentreY() }, 9.0f, m.print);
    DP::drawLED (g, { sparkArea.getCentreX() + 9.0f, sparkArea.getCentreY() - 10.0f }, 4.5f, m.led, 1.0f);
    DP::drawPrint (g, "magic dealr", mark.withTrimmedRight (6.0f), lnf.font (20.0f, CustomLookAndFeel::Weight::Light), m.print,
                   juce::Justification::centredRight);
}
