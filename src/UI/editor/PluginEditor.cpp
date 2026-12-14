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
      themeSelector_(processor.parameterStore(), params::ParamId::UiTheme, {
          { "Dark Theme",  ShieldIconFactory::createIconPath(KnobIconType::ThemeDark),  true },
          { "Light Theme", ShieldIconFactory::createIconPath(KnobIconType::ThemeLight), true }
      }),
      velBadge_(modDragOverlay_, mod::ModSource::Velocity, "VEL"),
      modWheelBadge_(modDragOverlay_, mod::ModSource::ModWheel, "MOD"),
      pitchWheelBadge_(modDragOverlay_, mod::ModSource::PitchWheel, "PB"),
      chanAtBadge_(modDragOverlay_, mod::ModSource::ChannelAftertouch, "AT"),
      polyAtBadge_(modDragOverlay_, mod::ModSource::PolyAftertouch, "POLY AT"),
      noteBadge_(modDragOverlay_, mod::ModSource::Note, "NOTE"),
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
            pitchWheelBadge_.setHasActiveRoutes(hasSrc(mod::ModSource::PitchWheel));
            velBadge_.setHasActiveRoutes(hasSrc(mod::ModSource::Velocity));
            modWheelBadge_.setHasActiveRoutes(hasSrc(mod::ModSource::ModWheel));
            chanAtBadge_.setHasActiveRoutes(hasSrc(mod::ModSource::ChannelAftertouch));
            polyAtBadge_.setHasActiveRoutes(hasSrc(mod::ModSource::PolyAftertouch));
            noteBadge_.setHasActiveRoutes(hasSrc(mod::ModSource::Note));
        };

        themeSelector_.onSelectionChanged = [this] {
            const bool isLight = (themeSelector_.getSelectedIndex() == 1);
            theme::ThemeState::setMode(isLight ? theme::ThemeMode::Light : theme::ThemeMode::Dark);
            lookAndFeel_.applyThemeColours();
            sendLookAndFeelChange();
            repaint();
        };
        addAndMakeVisible(themeSelector_);

        modDragOverlay_.onRoutingChanged = refreshAllModStates;

        addAndMakeVisible(env1Panel_);
        env1Panel_.registerModulationTargets(modDragOverlay_);
        addAndMakeVisible(velBadge_);
        addAndMakeVisible(modWheelBadge_);
        addAndMakeVisible(pitchWheelBadge_);
        addAndMakeVisible(chanAtBadge_);
        addAndMakeVisible(polyAtBadge_);
        addAndMakeVisible(noteBadge_);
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

    auto regBadgeTooltip = [&](ModSourceBadge& badge, const juce::String& title, const juce::String& desc) {
        tooltipOverlay_.registerControl(badge, ControlHelpInfo{
            .title = title,
            .valueProvider = [desc] { return desc; },
            .actionsHint = "Drag onto any knob or selector to modulate"
        });
    };

    regBadgeTooltip(velBadge_,        "MIDI Note Velocity",       "Unipolar [0% .. 100%]");
    regBadgeTooltip(modWheelBadge_,   "MIDI Mod Wheel (CC1)",     "Unipolar [0% .. 100%]");
    regBadgeTooltip(pitchWheelBadge_, "MIDI Pitch Bend Wheel",    "Bipolar [-100% .. +100%]");
    regBadgeTooltip(chanAtBadge_,     "MIDI Channel Aftertouch",  "Unipolar [0% .. 100%]");
    regBadgeTooltip(polyAtBadge_,     "MIDI Polyphonic Aftertouch","Per-Note [0% .. 100%]");
    regBadgeTooltip(noteBadge_,       "MIDI Key / Note Tracking", "Bipolar (Center = C4)");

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
    const auto& c = theme::current();
    g.fillAll(c.windowBg);

    const int topH = juce::jmax(36, getHeight() / 16);
    auto topBar = getLocalBounds().removeFromTop(topH);

    g.setColour(c.panelBg);
    g.fillRect(topBar);
    g.setColour(c.borderSubtle);
    g.drawHorizontalLine(topBar.getBottom(), 0.0f, static_cast<float>(getWidth()));

    g.setColour(c.accentCyan);
    g.setFont(juce::FontOptions(16.0f, juce::Font::bold));
    g.drawText("SHIELD", topBar.withTrimmedLeft(14), juce::Justification::centredLeft);
}

void ShieldAudioProcessorEditor::resized() {
    const int margin = juce::jmax(8, getWidth() / 90);
    auto area = getLocalBounds();

    // 1. Barre supérieure (hauteur fixe proportionnelle, jamais rognée)
    const int topH = juce::jmax(36, getHeight() / 16);
    auto topBar = area.removeFromTop(topH).reduced(12, 5);

    // Droite : Thème (Lune/Soleil) + Compteur de voix
    themeSelector_.setBounds(topBar.removeFromRight(58));
    topBar.removeFromRight(10);
    voiceCounterLabel_.setBounds(topBar.removeFromRight(115));

    // Centre/Gauche : Pastilles globales VEL et MOD (après le titre "SHIELD")
    auto placeBadge = [&](ModSourceBadge& badge, int w) {
        badge.setBounds(topBar.removeFromLeft(w));
        topBar.removeFromLeft(5);
    };
    placeBadge(velBadge_,        48);
    placeBadge(modWheelBadge_,   50);
    placeBadge(pitchWheelBadge_, 44);
    placeBadge(chanAtBadge_,     44);
    placeBadge(polyAtBadge_,     68);
    placeBadge(noteBadge_,       52);
    const int gap = juce::jmax(6, margin * 3 / 4);
    area.removeFromTop(gap);

    // 2. Clavier MIDI en bas (~11 % de la hauteur)
    const int keyboardH = juce::jmax(56, static_cast<int>(area.getHeight() * 0.11f));
    midiKeyboard_.setBounds(area.removeFromBottom(keyboardH));
    area.removeFromBottom(gap);

    // 3. Grille centrale 2 lignes x 2 colonnes (62 % gauche, 38 % droite)
    const int halfH = (area.getHeight() - gap) / 2;
    const int leftW = static_cast<int>(area.getWidth() * 0.62f);

    // Ligne supérieure : OSC 1 (46 %) + espace central libre + Filter & Spatial (36 %)
    auto upperDeck = area.removeFromTop(halfH);
    const int oscW   = static_cast<int>(area.getWidth() * 0.46f);
    const int rightW = static_cast<int>(area.getWidth() * 0.36f);

    osc1Panel_.setBounds(upperDeck.removeFromLeft(oscW));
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
