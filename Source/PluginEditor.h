#pragma once

#include "PluginProcessor.h"
#include "Text.h"
#include "ui/CustomLookAndFeel.h"
#include "ui/Widgets.h"
#include "ui/ChainStrip.h"
#include "ui/SignalFlow.h"
#include "ui/MatterVisualizer.h"
#include "ui/Panels.h"
#include "ui/ShadowLayer.h"

/** Magic Dealr editor - "w Dealr" hardware: a smoked polycarbonate chassis over the main board, frosted module plates
    (top bar, centre band, macro bar) and a cartridge bay for the effect cards, in three bands:
    top bar (brand menu, presets, dice, A/B, undo, mark), the ten effect cards (drag to reorder),
    the centre band (Matter Chamber + the selected effect) and the macro bar (4 macros, input / mix / output). */
class MagicDealrAudioProcessorEditor : public juce::AudioProcessorEditor,
                                       public juce::ChangeListener,
                                       private juce::Timer
{
public:
    static constexpr int baseWidth = 1100, baseHeight = 680;

    explicit MagicDealrAudioProcessorEditor (MagicDealrAudioProcessor&);
    ~MagicDealrAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    void selectModule (md::ModuleId id);
    md::ui::MatterVisualizer& getChamber() noexcept { return chamber; }   // snapshot tool
    md::ui::ModulePanel& getModulePanel() noexcept { return modulePanel; }
    void refreshAll();                                                   // snapshot tool
    void updatePhysics();                                                // chamber laws from the chain

private:
    struct Panel { juce::Rectangle<int> bounds; juce::String title; std::vector<juce::Rectangle<float>> windows; };

    /** Holds every widget at the base size; the editor scales it with a transform. */
    class Surface : public juce::Component
    {
    public:
        explicit Surface (MagicDealrAudioProcessorEditor& o) : owner (o) { setOpaque (true); }
        void paint (juce::Graphics&) override;
        void invalidate() { cache = {}; repaint(); }
    private:
        MagicDealrAudioProcessorEditor& owner;
        juce::Image cache;
        float cacheScale = 0.0f;
    };

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;

    void layout();
    void drawBackground (juce::Graphics& g, float scale);
    /** Lays the main board out under the controls and renders what the chassis and the modules show of it.
        Rendered at the next half step above `scale` and kept while the editor shrinks or grows within it. */
    void renderBoard (float scale);

    // The main board seen through the smoked chassis (sharper) and the module plates (further, more frosted).
    juce::Image boardThroughChassis, boardThroughModules;
    float boardScale = 0.0f;
    void showBrandMenu();
    void showPresetMenu();
    void showSaveDialog();
    void applySkinChange();
    void refreshPresetName();
    void refreshABButtons();

    MagicDealrAudioProcessor& processor;
    juce::AudioProcessorValueTreeState& state;
    md::ui::CustomLookAndFeel lnf;
    /** Tooltips live in their own desktop window: as a child of the editor, the chamber's OpenGL
        surface (a native child window on Windows) was drawn over them. Only this editor's
        components get tips, so two open instances never show the same tip twice. */
    struct EditorTooltips : juce::TooltipWindow
    {
        explicit EditorTooltips (juce::Component& e) : juce::TooltipWindow (nullptr, 600), editor (e) {}
        juce::String getTipFor (juce::Component& c) override
        {
            return (&c == &editor || editor.isParentOf (&c)) ? juce::TooltipWindow::getTipFor (c) : juce::String();
        }
        juce::Component& editor;
    };
    EditorTooltips tooltips { *this };

    Surface surface { *this };
    md::ui::ShadowLayer shadowLayer;
    std::vector<Panel> panels;
    juce::Rectangle<int> brandArea, markArea;
    juce::Rectangle<float> cardBay, chamberWindow, meterWindow;   // cut-outs: the cartridge bay, the chamber's display window

    // Top bar
    md::ui::HotspotButton brandMenu;
    md::ui::PillButton savePreset { "guardar", "guarda tu propio preset" };
    md::ui::FlatTextButton presetName;
    md::ui::PillButton prevPreset { "<", "preset anterior" }, nextPreset { ">", "preset siguiente" };
    md::ui::PillButton dice { "dados", "una variación nueva de los efectos encendidos (clic derecho en una tarjeta para protegerla)"_u };
    md::ui::PillButton abA { "A", "comparar: ajuste A" }, abB { "B", "comparar: ajuste B" };
    md::ui::PillButton undoBtn { "deshacer", "deshace el último cambio"_u }, redoBtn { "rehacer", "rehace el cambio" };

    // Cards and centre band
    md::ui::ChainStrip strip;
    md::ui::SignalFlow flow;
    md::ui::MatterVisualizer chamber;
    md::ui::ModulePanel modulePanel;

    // Macro bar
    md::ui::Knob macroColor, macroSpace, macroMotion, macroChaos;
    md::ui::Knob inputKnob, mixKnob, outputKnob;
    md::ui::PillButton limiterBtn { "límite"_u, "limitador de seguridad a -0.3 dB: evita que la retroalimentación y los picos al azar saturen"_u };
    md::ui::LevelMeter meter;

    std::unique_ptr<juce::ComponentBoundsConstrainer> constrainer;
    std::unique_ptr<juce::AlertWindow> saveWindow;
    std::array<int, md::numModules> shownOrder {};
    int lastPresetIndex = -2;
    int pendingUndoTicks = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MagicDealrAudioProcessorEditor)
};
