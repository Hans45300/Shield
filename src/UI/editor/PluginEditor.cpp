#include "UI/editor/PluginEditor.h"
#include "app/PluginProcessor.h"
#include <cmath>

namespace shield::ui {

ShieldAudioProcessorEditor::ShieldAudioProcessorEditor(app::ShieldAudioProcessor& processor)
    : AudioProcessorEditor(&processor),
      processor_(processor),
      modDragOverlay_(processor.parameterStore(), processor.modulationTable(), processor.midiCcMap()),
      voiceModeSelector_(processor.parameterStore(), params::ParamId::VoiceMode, {
          { "Poly",   ShieldIconFactory::createIconPath(KnobIconType::UnisonVoices), true },
          { "Mono",   ShieldIconFactory::createIconPath(KnobIconType::OneShot),      true },
          { "Legato", ShieldIconFactory::createIconPath(KnobIconType::Slew),         true }
      }),
      presetBrowser_(processor.presetManager(), processor.parameterStore(),
                  processor.modulationTable(), processor.currentPreset()),
      osc1Panel_(processor.parameterStore(), OscillatorBinding::forOsc1()),
      osc2Panel_(processor.parameterStore(), OscillatorBinding::forOsc2()),
      scopePanel_(processor.parameterStore()),
      subPanel_(processor.parameterStore(), SubBinding::forSub()),
      oscModPanel_(processor.parameterStore()),
      filterPanel_(processor.parameterStore()),
      mixerPanel_(processor_.parameterStore(), {
          { "OSC 1", params::ParamId::Osc1Level,  params::ParamId::Osc1Pan },
          { "OSC 2", params::ParamId::Osc2Level,  params::ParamId::Osc2Pan },
          { "SUB",   params::ParamId::SubLevel,   params::ParamId::SubPan },
          { "NOISE", params::ParamId::NoiseLevel, params::ParamId::NoisePan }
      }),
      noisePanel_(processor.parameterStore(), NoiseBinding::forNoise()),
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
            editorConstrainer->setFixedAspectRatio(1600.0 / 860.0);
        }
        setSize(1600, 860);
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
        for(auto& lp : lfoPanels_) {
            lp->refreshBadgeState(table);
            lp->refreshModulationState(table);
        }
        for(auto& ep : envPanels_) {
            ep->refreshBadgeState(table);
            ep->refreshModulationState(table);
        }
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

        auto updatePresetBarUI = [this] {
            const auto* entry = processor_.presetManager().currentEntry();
            const juce::String bank = entry ? juce::String(entry->bank) : juce::String("User");
            presetBar_.setPresetInfo(bank, processor_.currentPreset().meta.name, processor_.currentPreset().meta.favorite);
        };

        presetBar_.onPrev = [this, updatePresetBarUI, refreshAllModStates] {
            if (processor_.presetManager().stepPreset(-1, processor_.parameterStore(), &processor_.modulationTable(), processor_.currentPreset())) {
                syncControlsFromStore();
                refreshAllModStates();
                updatePresetBarUI();
            }
        };
        presetBar_.onNext = [this, updatePresetBarUI, refreshAllModStates] {
            if (processor_.presetManager().stepPreset(1, processor_.parameterStore(), &processor_.modulationTable(), processor_.currentPreset())) {
                syncControlsFromStore();
                refreshAllModStates();
                updatePresetBarUI();
            }
        };
        presetBar_.onToggleFavorite = [this, updatePresetBarUI] {
            if (const auto* entry = processor_.presetManager().currentEntry()) {
                processor_.presetManager().toggleFavorite(entry->id);
                processor_.currentPreset().meta.favorite = !processor_.currentPreset().meta.favorite;
                updatePresetBarUI();
            }
        };
        presetBar_.onToggleBrowser = [this] {
            if (presetBrowser_.isVisible()) {
                presetBrowser_.setVisible(false);
            } else {
                presetBrowser_.setBounds(getLocalBounds());
                presetBrowser_.openBrowser();
            }
        };
        presetBar_.onSave = [this, updatePresetBarUI] {
            auto* aw = new juce::AlertWindow("Save Preset", "Save current patch:", juce::MessageBoxIconType::NoIcon);
            const auto* cur = processor_.presetManager().currentEntry();
            aw->addTextEditor("bank", cur ? cur->bank : "User", "Bank:");
            aw->addTextEditor("name", processor_.currentPreset().meta.name, "Preset Name:");
            aw->addTextEditor("tags", "", "Tags (comma-separated):");
            aw->addTextEditor("notes", processor_.currentPreset().meta.notes, "Notes:");
            aw->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
            aw->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

            aw->enterModalState(true, juce::ModalCallbackFunction::create([this, aw, updatePresetBarUI](int r) {
                std::unique_ptr<juce::AlertWindow> cleanup(aw);
                if (r == 1) {
                    processor_.currentPreset().meta.name = aw->getTextEditorContents("name").toStdString();
                    processor_.currentPreset().meta.notes = aw->getTextEditorContents("notes").toStdString();

                    juce::StringArray splitTags;
                    splitTags.addTokens(aw->getTextEditorContents("tags"), ",", "\"");
                    if (!splitTags.isEmpty()) {
                        processor_.currentPreset().meta.tags.clear();
                        for (auto& t : splitTags) {
                            if (t.trim().isNotEmpty()) {
                                processor_.currentPreset().meta.tags.push_back(t.trim().toStdString());
                            }
                        }
                    }

                    processor_.presetManager().savePreset(aw->getTextEditorContents("bank").toStdString(),
                                                        processor_.currentPreset(),
                                                        processor_.parameterStore(),
                                                        &processor_.modulationTable());
                    updatePresetBarUI();
                }
            }));
        };

        presetBrowser_.onPresetLoaded = [this, updatePresetBarUI, refreshAllModStates] {
            syncControlsFromStore();
            refreshAllModStates();
            updatePresetBarUI();
        };
        presetBrowser_.onMetadataChanged = updatePresetBarUI;

        addAndMakeVisible(presetBar_);
        addAndMakeVisible(voiceModeSelector_);
        updatePresetBarUI();
        
        addAndMakeVisible(velBadge_);
        addAndMakeVisible(modWheelBadge_);
        addAndMakeVisible(pitchWheelBadge_);
        addAndMakeVisible(chanAtBadge_);
        addAndMakeVisible(polyAtBadge_);
        addAndMakeVisible(noteBadge_);
        addAndMakeVisible(modDragOverlay_);
        addAndMakeVisible(tooltipOverlay_);
        addChildComponent(presetBrowser_);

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

    for (std::size_t i = 0; i < lfoPanels_.size(); ++i) {
        lfoPanels_[i] = std::make_unique<LfoPanel>(processor.parameterStore(), modDragOverlay_, LfoBinding::forIndex(i));
        addAndMakeVisible(*lfoPanels_[i]);
        lfoPanels_[i]->registerModulationTargets(modDragOverlay_);
        lfoPanels_[i]->registerTooltips(tooltipOverlay_, formatParamValue);
    }

    for (std::size_t i = 0; i < envPanels_.size(); ++i) {
        envPanels_[i] = std::make_unique<EnvelopePanel>(processor.parameterStore(), modDragOverlay_, EnvelopeBinding::forIndex(i));
        addAndMakeVisible(*envPanels_[i]);
        envPanels_[i]->registerModulationTargets(modDragOverlay_);
        envPanels_[i]->registerTooltips(tooltipOverlay_, formatParamValue);
    }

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


    syncControlsFromStore();

    modDragOverlay_.toFront(false);
    tooltipOverlay_.toFront(false);
    presetBrowser_.toFront(false);
    resized();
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
    auto area = getLocalBounds();

    // 1. Barre supérieure (hauteur fixe proportionnelle, jamais rognée)
    const float uiScale = static_cast<float>(getWidth()) / 1080.0f;
    auto sx = [uiScale](int basePx) { return juce::roundToInt(static_cast<float>(basePx) * uiScale); };

    const int topH = juce::jmax(36, getHeight() / 16);
    auto topBar = area.removeFromTop(topH).reduced(sx(12), juce::jmax(4, topH / 7));

    // Droite : Thème (Lune/Soleil) + Compteur de voix + Mode Poly/Mono/Legato
    themeSelector_.setBounds(topBar.removeFromRight(sx(58)));
    topBar.removeFromRight(sx(10));

    voiceCounterLabel_.setFont(juce::FontOptions(juce::jlimit(11.0f, 24.0f, static_cast<float>(topH) * 0.34f), juce::Font::bold));
    voiceCounterLabel_.setBounds(topBar.removeFromRight(sx(115)));
    topBar.removeFromRight(sx(8));

    voiceModeSelector_.setBounds(topBar.removeFromRight(sx(84)));
    topBar.removeFromRight(sx(12));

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

    // Espace restant au centre de la topBar : Barre de Presets
    topBar.removeFromLeft(sx(8));
    presetBar_.setBounds(topBar);

    const int gap = juce::jmax(3, juce::roundToInt(2.5f * uiScale));
    area.reduce(gap, gap);

    // 2. Clavier MIDI en bas (~11 % de la hauteur)
    const int keyboardH = juce::jmax(56, static_cast<int>(area.getHeight() * 0.11f));
    midiKeyboard_.setBounds(area.removeFromBottom(keyboardH));
    area.removeFromBottom(gap);
    
    // 3. Grille verticale uniforme : 4 rangées de hauteur identique rowH (LFO, OSC, SUB/FILTER/NOISE, 6 ENV)
    const int rowH = (area.getHeight() - gap * 3) / 4;

    // Dock droit : 8 LFO en 2 colonnes x 4 lignes (hauteur rowH par panneau)
    const int lfoDockW = static_cast<int>((area.getWidth() - gap) * 0.36f);
    auto lfoDock = area.removeFromRight(lfoDockW);
    area.removeFromRight(gap);

    const int lfoColW = (lfoDock.getWidth() - gap) / 2;
    for (std::size_t idx = 0; idx < 8; ++idx) {
        if (lfoPanels_[idx] == nullptr) continue;
        const int row = static_cast<int>(idx / 2);
        const int col = static_cast<int>(idx % 2);
        lfoPanels_[idx]->setBounds(lfoDock.getX() + col * (lfoColW + gap),
                                   lfoDock.getY() + row * (rowH + gap),
                                   lfoColW, rowH);
    }

    // 4. Zone gauche (4 rangées de hauteur rowH) :
    // Rangée 1 : OSC 1 | SCOPE | OSC 2
    auto row1 = area.removeFromTop(rowH);
    const int oscW = static_cast<int>((row1.getWidth() - gap * 2) * 0.36f);
    osc1Panel_.setBounds(row1.removeFromLeft(oscW));
    row1.removeFromLeft(gap);
    osc2Panel_.setBounds(row1.removeFromRight(oscW));
    row1.removeFromRight(gap);
    scopePanel_.setBounds(row1);

    area.removeFromTop(gap);

    // Rangée 2 : SUB | OSC MOD | FILTER | NOISE (Noise compacté à la largeur du Mixer)
    auto row2 = area.removeFromTop(rowH);
    const int noiseW  = juce::roundToInt(static_cast<float>(oscW) * 0.62f);
    const int subW    = juce::roundToInt(static_cast<float>(oscW) * 0.82f);
    const int oscModW = juce::roundToInt(static_cast<float>(oscW) * 0.56f);

    subPanel_.setBounds(row2.removeFromLeft(subW));
    row2.removeFromLeft(gap);
    oscModPanel_.setBounds(row2.removeFromLeft(oscModW));
    row2.removeFromLeft(gap);
    noisePanel_.setBounds(row2.removeFromRight(noiseW));
    row2.removeFromRight(gap);
    filterPanel_.setBounds(row2);

    area.removeFromTop(gap);

    // Rangées 3 & 4 : MIXER (à gauche, même largeur que OSC 1, hauteur double = 2*rowH + gap)
    //                 + Grille 3x2 des 6 Enveloppes à droite (chaque enveloppe a la hauteur rowH)
    mixerPanel_.setBounds(area.removeFromLeft(oscW));
    area.removeFromLeft(gap);

    const int envColW = (area.getWidth() - gap * 2) / 3;
    for (std::size_t idx = 0; idx < 6; ++idx) {
        if (envPanels_[idx] == nullptr) continue;
        const int row = static_cast<int>(idx / 3);
        const int col = static_cast<int>(idx % 3);
        envPanels_[idx]->setBounds(area.getX() + col * (envColW + gap),
                                   area.getY() + row * (rowH + gap),
                                   envColW, rowH);
    }
}

void ShieldAudioProcessorEditor::timerCallback() {
    const std::uint32_t currentMidiRev = processor_.midiCcMap().revision();
    if (currentMidiRev != lastMidiRevision_) {
        lastMidiRevision_ = currentMidiRev;
        syncControlsFromStore();
        modDragOverlay_.repaint();
    }

    auto& snapChan = processor_.snapshotChannel();
    snapChan.consume();
    const auto& snap = snapChan.readBuffer();

    voiceCounterLabel_.setText(
        "VOICES: " + juce::String(snap.voices.activeVoiceCount) + " / " + juce::String(static_cast<int>(kMaxPolyphony)),
        juce::dontSendNotification);

    helpers::updatePanelsFromSnapshot(snap, panelList());

    for (auto& lp : lfoPanels_) {
        if (lp != nullptr) {
            lp->updateFromSnapshot(snap);
            lp->updateModArcs(snap.modulation.modulatedValues);
        }
    }

    for (auto& ep : envPanels_) {
        if (ep != nullptr) {
            ep->updateFromSnapshot(snap);
            ep->updateModArcs(snap.modulation.modulatedValues);
        }
    }

    tooltipOverlay_.updateFromMouse();
}

void ShieldAudioProcessorEditor::syncControlsFromStore() {
    helpers::syncPanels(panelList());
    for(auto& lp : lfoPanels_) {
        lp->syncFromStore();
    }
    for(auto& ep : envPanels_) {
        ep->syncFromStore();
    }
    themeSelector_.repaint();
    voiceModeSelector_.repaint();
}

} // namespace shield::ui
