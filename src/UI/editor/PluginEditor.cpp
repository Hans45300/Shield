#include "UI/editor/PluginEditor.h"
#include "app/PluginProcessor.h"
#include <cmath>

namespace shield::ui {

ShieldAudioProcessorEditor::ShieldAudioProcessorEditor(app::ShieldAudioProcessor& processor)
    : AudioProcessorEditor(&processor),
      processor_(processor),
      modDragOverlay_(processor.parameterStore(), processor.modulationTable()),
      osc1Panel_(processor.parameterStore(), OscillatorBinding::forOsc1()),
      osc2Panel_(processor.parameterStore(), OscillatorBinding::forOsc2()),
      subPanel_(processor.parameterStore(), SubBinding::forSub()),
      noisePanel_(processor.parameterStore(), NoiseBinding::forNoise()),
      mixerPanel_(processor_.parameterStore(), {
          { "OSC 1", params::ParamId::Osc1Level,  params::ParamId::Osc1Pan },
          { "OSC 2", params::ParamId::Osc2Level,  params::ParamId::Osc2Pan },
          { "SUB",   params::ParamId::SubLevel,   params::ParamId::SubPan },
          { "NOISE", params::ParamId::NoiseLevel, params::ParamId::NoisePan }
      }),
      lfoPanel_(processor.parameterStore(), modDragOverlay_, LfoBinding::forLfo1()),
      filterPanel_(processor.parameterStore()),
      env1Panel_(processor.parameterStore(), modDragOverlay_, EnvelopeBinding::forEnv1()),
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
        setResizeLimits(1020, 540, 2720, 1440);
        if (auto* editorConstrainer = getConstrainer()) {
            editorConstrainer->setFixedAspectRatio(1360.0 / 720.0);
        }
        setSize(1360, 720);
        setLookAndFeel(&lookAndFeel_);

    auto refreshAllModStates = [this] {
        const auto& table = processor_.modulationTable();
        modDragOverlay_.refreshTargetStates();
        helpers::refreshPanelsModState(table, panelList());

        velBadge_.setHasActiveRoutes(helpers::hasActiveRoutesForSource(table, mod::ModSource::Velocity));
        modWheelBadge_.setHasActiveRoutes(helpers::hasActiveRoutesForSource(table, mod::ModSource::ModWheel));
        pitchWheelBadge_.setHasActiveRoutes(helpers::hasActiveRoutesForSource(table, mod::ModSource::PitchWheel));
        chanAtBadge_.setHasActiveRoutes(helpers::hasActiveRoutesForSource(table, mod::ModSource::ChannelAftertouch));
        polyAtBadge_.setHasActiveRoutes(helpers::hasActiveRoutesForSource(table, mod::ModSource::PolyAftertouch));
        noteBadge_.setHasActiveRoutes(helpers::hasActiveRoutesForSource(table, mod::ModSource::Note));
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

    helpers::initPanels(*this, modDragOverlay_, tooltipOverlay_, formatParamValue, panelList());

    filterPanel_.registerModulationTargets(modDragOverlay_);

    addAndMakeVisible(midiKeyboard_);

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

    const float logoFont = juce::jlimit(14.0f, 32.0f, static_cast<float>(topH) * 0.46f);
    const int logoPad    = juce::roundToInt(static_cast<float>(topH) * 0.38f);
    g.setColour(c.accentCyan);
    g.setFont(juce::FontOptions(logoFont, juce::Font::bold));
    g.drawText("SHIELD", topBar.withTrimmedLeft(logoPad), juce::Justification::centredLeft);
}

void ShieldAudioProcessorEditor::resized() {
    const int margin = juce::jmax(8, getWidth() / 90);
    auto area = getLocalBounds();

    // 1. Barre supérieure (hauteur fixe proportionnelle, jamais rognée)
    const float uiScale = static_cast<float>(getWidth()) / 1080.0f;
    auto sx = [uiScale](int basePx) { return juce::roundToInt(static_cast<float>(basePx) * uiScale); };

    const int topH = juce::jmax(36, getHeight() / 16);
    auto topBar = area.removeFromTop(topH).reduced(sx(12), juce::jmax(4, topH / 7));

    // Droite : Thème (Lune/Soleil) + Compteur de voix
    themeSelector_.setBounds(topBar.removeFromRight(sx(58)));
    topBar.removeFromRight(sx(10));

    voiceCounterLabel_.setFont(juce::FontOptions(juce::jlimit(11.0f, 24.0f, static_cast<float>(topH) * 0.34f), juce::Font::bold));
    voiceCounterLabel_.setBounds(topBar.removeFromRight(sx(115)));

    // Centre/Gauche : Pastilles globales MIDI proportionnelles
    topBar.removeFromLeft(sx(96));
    auto placeBadge = [&](ModSourceBadge& badge, int baseW) {
        badge.setBounds(topBar.removeFromLeft(sx(baseW)));
        topBar.removeFromLeft(sx(5));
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

    // 3. Grille centrale 3 rangées
    const int deckH = (area.getHeight() - gap * 2) / 3;

    // Rangée 1 : OSC 1 (36 %) | [Futur module central] | OSC 2 (36 %)
    auto row1 = area.removeFromTop(deckH);
    const int oscW = static_cast<int>((row1.getWidth() - gap * 2) * 0.36f);
    osc1Panel_.setBounds(row1.removeFromLeft(oscW));
    osc2Panel_.setBounds(row1.removeFromRight(oscW));

    area.removeFromTop(gap);

    // Rangée 2 : SUB (36 %) | FILTER (36 %) | NOISE (28 %)
    auto row2 = area.removeFromTop(deckH);
    const int subW    = static_cast<int>((row2.getWidth() - gap * 2) * 0.36f);
    const int filterW = static_cast<int>((row2.getWidth() - gap * 2) * 0.36f);
    subPanel_.setBounds(row2.removeFromLeft(subW));
    row2.removeFromLeft(gap);
    filterPanel_.setBounds(row2.removeFromLeft(filterW));
    row2.removeFromLeft(gap);
    noisePanel_.setBounds(row2);

    area.removeFromTop(gap);

    // Rangée 3 : LFO 1 (50 %) | MIXER (18 %) | AMP AHDSR (32 %)
    auto row3 = area;
    const int totalLowerW = row3.getWidth() - gap * 2;
    const int leftW = static_cast<int>(totalLowerW * 0.50f);
    const int mixW  = static_cast<int>(totalLowerW * 0.18f);

    lfoPanel_.setBounds(row3.removeFromLeft(leftW));
    row3.removeFromLeft(gap);
    mixerPanel_.setBounds(row3.removeFromLeft(mixW));
    row3.removeFromLeft(gap);
    env1Panel_.setBounds(row3);

    // 4. Overlay HUD Tooltip plein écran
    tooltipOverlay_.setBounds(getLocalBounds());
    modDragOverlay_.setBounds(getLocalBounds());
    tooltipOverlay_.setBounds(getLocalBounds());
}

void ShieldAudioProcessorEditor::timerCallback() {
    tooltipOverlay_.updateFromMouse();

    if (processor_.snapshotChannel().consume()) {
        const auto& snap = processor_.snapshotChannel().readBuffer();
        voiceCounterLabel_.setText("Voices: " + juce::String(snap.voices.activeVoiceCount) + " / 16",
                                   juce::dontSendNotification);

        helpers::updatePanelsFromSnapshot(snap, panelList());
    }
}

void ShieldAudioProcessorEditor::syncControlsFromStore() {
    helpers::syncPanels(panelList());
}

} // namespace shield::ui
