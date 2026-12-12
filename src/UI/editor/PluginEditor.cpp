#include "ui/editor/PluginEditor.h"
#include "app/PluginProcessor.h"
#include <cmath>

namespace shield::ui {

ShieldAudioProcessorEditor::ShieldAudioProcessorEditor(app::ShieldAudioProcessor& processor)
    : AudioProcessorEditor(&processor),
      processor_(processor),
      modDragOverlay_(processor.parameterStore(), processor.modulationTable()),
      osc1Panel_(processor.parameterStore(), ShapeParamIds::forOsc1(), "OSC 1"),
      lfoPanel_(processor.parameterStore(), modDragOverlay_),
      filterPanel_(processor.parameterStore()),
      env1Panel_(processor.parameterStore(), modDragOverlay_),
      velBadge_(modDragOverlay_, mod::ModSource::Velocity, "VEL"),
      modWheelBadge_(modDragOverlay_, mod::ModSource::ModWheel, "MOD"),
      midiKeyboard_(processor.keyboardState(), juce::MidiKeyboardComponent::horizontalKeyboard) {
        setResizable(true, true);
        
        setResizeLimits(860, 525, 2160, 1320);
        if (auto* editorConstrainer = getConstrainer()) {
            editorConstrainer->setFixedAspectRatio(1080.0 / 660.0);
        }
        setSize(1080, 660);
        setLookAndFeel(&lookAndFeel_);
        osc1Panel_.registerModulationTargets(modDragOverlay_);
        lfoPanel_.registerModulationTargets(modDragOverlay_);

        auto refreshAllModStates = [this] {
            const auto& table = processor_.modulationTable();
            modDragOverlay_.refreshTargetStates();
            env1Panel_.refreshBadgeState(table);
            env1Panel_.refreshModulationState(table);
            osc1Panel_.refreshModulationState(table);
            lfoPanel_.refreshBadgeState(table);
            lfoPanel_.refreshModulationState(table);
            filterPanel_.refreshModulationState(table);

            auto hasSrc = [&](mod::ModSource src) {
                const std::size_t limit = table.highWaterMark();
                for (std::size_t i = 0; i < limit; ++i) {
                    const auto s = table.getSlot(i);
                    if (s.enabled && s.source == src) return true;
                }
                return false;
            };
            velBadge_.setHasActiveRoutes(hasSrc(mod::ModSource::Velocity));
            modWheelBadge_.setHasActiveRoutes(hasSrc(mod::ModSource::ModWheel));
        };


        modDragOverlay_.onRoutingChanged = refreshAllModStates;

        addAndMakeVisible(env1Panel_);
        env1Panel_.registerModulationTargets(modDragOverlay_);
        addAndMakeVisible(velBadge_);
        addAndMakeVisible(modWheelBadge_);
        addAndMakeVisible(modDragOverlay_);
        addAndMakeVisible(tooltipOverlay_);
        modDragOverlay_.toFront(false);

    auto formatParamValue = [this](params::ParamId id) -> juce::String {
        const auto& meta = processor_.parameterStore().getMeta(id);
        const float val = processor_.parameterStore().getBaseValue(id);

        switch (meta.displayMode) {
            case params::DisplayMode::FrequencyHz:
                return (val >= 1000.0f)
                    ? juce::String(val * 0.001f, 2) + " kHz"
                    : juce::String(val, 1) + " Hz";
            case params::DisplayMode::Percentage:
                return juce::String(val * 100.0f, 1) + " %";
            case params::DisplayMode::Semitones:
                return juce::String(val, 1) + " st";
            case params::DisplayMode::Cents:
                return juce::String(val, 0) + " ct";
            case params::DisplayMode::TimeSec:
                return (val < 1.0f)
                    ? juce::String(val * 1000.0f, 0) + " ms"
                    : juce::String(val, 2) + " s";
            case params::DisplayMode::Toggle:
                return (val >= 0.5f) ? "On" : "Off";
            default:
                return juce::String(val, 2) + "x";
        }

    };

    voiceCounterLabel_.setJustificationType(juce::Justification::centredRight);
    voiceCounterLabel_.setColour(juce::Label::textColourId, juce::Colour(0xff38bdf8));
    addAndMakeVisible(voiceCounterLabel_);

    addAndMakeVisible(osc1Panel_);
    addAndMakeVisible(lfoPanel_);
    addAndMakeVisible(filterPanel_);
    filterPanel_.registerModulationTargets(modDragOverlay_);

    addAndMakeVisible(midiKeyboard_);

    osc1Panel_.registerTooltips(tooltipOverlay_, formatParamValue);
    filterPanel_.registerTooltips(tooltipOverlay_, formatParamValue);
    lfoPanel_.registerTooltips(tooltipOverlay_, formatParamValue);
    env1Panel_.registerTooltips(tooltipOverlay_, formatParamValue);
    tooltipOverlay_.toFront(false);

    syncControlsFromStore();
    startTimerHz(60);
}

ShieldAudioProcessorEditor::~ShieldAudioProcessorEditor() {
    stopTimer();
    setLookAndFeel(nullptr);
}

// Dans PluginEditor.cpp :
void ShieldAudioProcessorEditor::parentHierarchyChanged() {
    if (auto* docWindow = findParentComponentOfClass<juce::DocumentWindow>()) {
        docWindow->setTitleBarButtonsRequired(
            juce::DocumentWindow::minimiseButton |
            juce::DocumentWindow::maximiseButton |
            juce::DocumentWindow::closeButton,
            false
        );

        if (auto* winConstrainer = docWindow->getConstrainer()) {
            winConstrainer->setFixedAspectRatio(1080.0 / 660.0);
        }
    }
}

void ShieldAudioProcessorEditor::paint(juce::Graphics& g) {
    g.fillAll(juce::Colour(0xff0b0e13));

    // Titre principal
    g.setColour(juce::Colour(0xfff8fafc));
    g.setFont(juce::FontOptions(18.0f, juce::Font::bold));
    g.drawText("SHIELD", 16, 12, 110, 26, juce::Justification::centredLeft);
}

void ShieldAudioProcessorEditor::resized() {
    const int margin = juce::jmax(8, getWidth() / 90);
    auto area = getLocalBounds().reduced(margin);

    // 1. Barre supérieure (~4.5 % de la hauteur)
    const int topBarH = juce::jmax(26, static_cast<int>(area.getHeight() * 0.045f));
    auto topBar = area.removeFromTop(topBarH);
    voiceCounterLabel_.setBounds(topBar.removeFromRight(juce::jmax(120, area.getWidth() / 7)));

    auto badgeArea = topBar.withTrimmedLeft(110);
    const int badgeW = juce::jmax(64, area.getWidth() / 15);
    velBadge_.setBounds(badgeArea.removeFromLeft(badgeW).reduced(2));
    modWheelBadge_.setBounds(badgeArea.removeFromLeft(badgeW).reduced(2));

    const int gap = juce::jmax(6, margin * 3 / 4);
    area.removeFromTop(gap);

    // 2. Clavier MIDI en bas (~11 % de la hauteur)
    const int keyboardH = juce::jmax(56, static_cast<int>(area.getHeight() * 0.11f));
    midiKeyboard_.setBounds(area.removeFromBottom(keyboardH));
    area.removeFromBottom(gap);

    // 3. Grille centrale 2 lignes x 2 colonnes (62 % gauche, 38 % droite)
    const int halfH = (area.getHeight() - gap) / 2;
    const int leftW = static_cast<int>(area.getWidth() * 0.62f);

    // Ligne supérieure : OSC 1 compact (34 % de la largeur) + Filter & Spatial (38 % à droite)
    auto upperDeck = area.removeFromTop(halfH);
    const int oscW = static_cast<int>(area.getWidth() * 0.34f);
    osc1Panel_.setBounds(upperDeck.removeFromLeft(oscW));
    upperDeck.removeFromLeft(gap);

    const int rightW = static_cast<int>(area.getWidth() * 0.38f);
    filterPanel_.setBounds(upperDeck.removeFromRight(rightW));

    area.removeFromTop(gap);

    // Ligne inférieure : LFO 1 (62 % gauche) + Matrice de Modulation (38 % droite)
    lfoPanel_.setBounds(area.removeFromLeft(leftW));
    area.removeFromLeft(gap);
    env1Panel_.setBounds(area.removeFromRight(rightW));

    // 4. Overlay HUD Tooltip plein écran
    tooltipOverlay_.setBounds(getLocalBounds());
    modDragOverlay_.setBounds(getLocalBounds());
    tooltipOverlay_.setBounds(getLocalBounds());
}

void ShieldAudioProcessorEditor::timerCallback() {
    tooltipOverlay_.updateFromMouse();

    if (processor_.snapshotChannel().consume()) {
        const auto& snap = processor_.snapshotChannel().readBuffer();

        osc1Panel_.updateFromSnapshot(snap);
        env1Panel_.updateFromSnapshot(snap);
        env1Panel_.updateModArcs(snap.modulation.modulatedValues);
        lfoPanel_.updateFromSnapshot(snap);
        voiceCounterLabel_.setText("Voices: " + juce::String(snap.voices.activeVoiceCount) + " / 16",
                                   juce::dontSendNotification);

        osc1Panel_.updateModArcs(snap.modulation.modulatedValues);
        lfoPanel_.updateModArcs(snap.modulation.modulatedValues);

        filterPanel_.updateFromSnapshot(snap);
        filterPanel_.updateModArcs(snap.modulation.modulatedValues);
    }
}

void ShieldAudioProcessorEditor::syncControlsFromStore() {
    osc1Panel_.syncFromStore();
    env1Panel_.syncFromStore();
    lfoPanel_.syncFromStore();
    filterPanel_.syncFromStore();
}

} // namespace shield::ui
