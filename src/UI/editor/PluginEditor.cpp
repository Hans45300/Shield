#include "presets/MidiMapSerializer.h"
#include "UI/editor/PluginEditor.h"
#include "app/PluginProcessor.h"
#include <cmath>
#include <BinaryData.h>

namespace shield::ui {

namespace {
constexpr int kTopBarHeight = 48;

int uiGapPx() {
    //return juce::jmax(3, juce::roundToInt(2.5f * (static_cast<float>(width) / 1080.0f)));
    return 1;
}

void applyFxOrderMove(std::array<dsp::ReorderableFx, 5>& order, int fromSlot, int toSlot) {
    if (fromSlot < 0 || toSlot < 0 || fromSlot == toSlot) return;
    const auto moved = order[static_cast<std::size_t>(fromSlot)];
    if (fromSlot < toSlot) {
        for (int s = fromSlot; s < toSlot; ++s) order[static_cast<std::size_t>(s)] = order[static_cast<std::size_t>(s + 1)];
    } else {
        for (int s = fromSlot; s > toSlot; --s) order[static_cast<std::size_t>(s)] = order[static_cast<std::size_t>(s - 1)];
    }
    order[static_cast<std::size_t>(toSlot)] = moved;
}

template <typename Fn>
void launchJsonFileChooser(const juce::String& title, int flags, Fn&& onChosen) {
    const auto dir = juce::File(presets::MidiMapSerializer::getDefaultStoragePath().parent_path().string());
    auto chooser = std::make_shared<juce::FileChooser>(title, dir, "*.json");
    chooser->launchAsync(flags, [chooser, cb = std::forward<Fn>(onChosen)](const juce::FileChooser& fc) {
        const auto file = fc.getResult();
        if (file != juce::File{}) cb(file);
    });
}

bool applyUiPreferencesFromProcessor(app::ShieldAudioProcessor& processor) {
    processor.loadGlobalUiPreferences();
    const bool isLight = (static_cast<int>(std::lround(
        processor.parameterStore().getBaseValue(params::ParamId::UiTheme))) == 1);
    theme::ThemeState::setMode(isLight ? theme::ThemeMode::Light : theme::ThemeMode::Dark);
    theme::ThemeState::setLabelMode(processor.useTextLabels() ? theme::ControlLabelMode::Labels
                                                              : theme::ControlLabelMode::Icons);
    return true;
}

} // namespace

ShieldAudioProcessorEditor::ShieldAudioProcessorEditor(app::ShieldAudioProcessor& processor)
    : AudioProcessorEditor(&processor),
      processor_(processor),
      uiPrefsApplied_(applyUiPreferencesFromProcessor(processor)),
      modDragOverlay_(processor.parameterStore(), processor.modulationTable(), processor.midiCcMap()),
      presetBrowser_(processor.presetManager(), processor.parameterStore(),
                     processor.modulationTable(), processor.currentPreset()),
      osc1Panel_(processor.parameterStore(), OscillatorBinding::forOsc1()),
      osc2Panel_(processor.parameterStore(), OscillatorBinding::forOsc2()),
      scopePanel_(processor.parameterStore()),
      oscModPanel_(processor.parameterStore()),
      subPanel_(processor.parameterStore(), SubBinding::forSub()),
      filter1Panel_(processor.parameterStore(), FilterBinding::forFilter1()),
      filter2Panel_(processor.parameterStore(), FilterBinding::forFilter2()),
      filterRoutingPanel_(processor.parameterStore()),
      formantPanel_(processor.parameterStore()),
      noisePanel_(processor.parameterStore(), NoiseBinding::forNoise()),
      mixerPanel_(processor_.parameterStore(), {
          { "OSC 1", params::ParamId::Osc1Level,  params::ParamId::Osc1Pan },
          { "OSC 2", params::ParamId::Osc2Level,  params::ParamId::Osc2Pan },
          { "SUB",   params::ParamId::SubLevel,   params::ParamId::SubPan },
          { "NOISE", params::ParamId::NoiseLevel, params::ParamId::NoisePan }
      }),
      distPanel_(processor.parameterStore()),
      chorusPanel_(processor.parameterStore()),
      delayPanel_(processor.parameterStore()),
      reverbPanel_(processor.parameterStore()),
      compPanel_(processor.parameterStore()),
      limiterPanel_(processor.parameterStore()),
      themeSelector_(processor.parameterStore(), params::ParamId::UiTheme, {
          { "Dark Theme",  ShieldIconFactory::createIconPath(KnobIconType::ThemeDark),  true },
          { "Light Theme", ShieldIconFactory::createIconPath(KnobIconType::ThemeLight), true }
      }),
      modulationSourcesPanel_(processor.parameterStore(), modDragOverlay_),
      arpPanel_(processor.parameterStore()),
      midiKeyboard_(processor.keyboardState(), juce::MidiKeyboardComponent::horizontalKeyboard) {

    logoImage_ = juce::ImageCache::getFromMemory(BinaryData::icon_big_png, BinaryData::icon_big_pngSize);
    modDragOverlay_.onMidiMappingChanged = [this] { processor_.saveGlobalMidiMappings(); };

    midiMenuButton_.onClick = [this] { openGlobalMidiMenu(); };
    addAndMakeVisible(midiMenuButton_);
    mpeButton_.setClickingTogglesState(true);
    mpeButton_.onClick = [this] { processor_.setMpeEnabled(mpeButton_.getToggleState()); };
    addAndMakeVisible(mpeButton_);

    setResizable(true, true);
    setResizeLimits(1440, 780, 2720, 1440);
    if (auto* editorConstrainer = getConstrainer()) editorConstrainer->setFixedAspectRatio(1440.0 / 780.0);
    setLookAndFeel(&lookAndFeel_);
    juce::LookAndFeel::setDefaultLookAndFeel(&lookAndFeel_);
    setSize(juce::jlimit(1440, 2720, processor_.windowWidth()),
            juce::jlimit(780, 1440, processor_.windowHeight()));
    auto refreshAllModStates = [this] {
        const auto& table = processor_.modulationTable();
        modDragOverlay_.refreshTargetStates();
        helpers::refreshPanelsModState(table, panelList());
        modulationSourcesPanel_.refreshRouteState(table);
        for (auto& lp : lfoPanels_) { lp->refreshBadgeState(table); lp->refreshModulationState(table); }
        for (auto& ep : envPanels_) { ep->refreshBadgeState(table); ep->refreshModulationState(table); }
    };
    const bool initialIsLight = (static_cast<int>(std::lround(processor_.parameterStore().getBaseValue(params::ParamId::UiTheme))) == 1);
    theme::ThemeState::setMode(initialIsLight ? theme::ThemeMode::Light : theme::ThemeMode::Dark);
    theme::ThemeState::setLabelMode(processor_.useTextLabels() ? theme::ControlLabelMode::Labels
                                                               : theme::ControlLabelMode::Icons);
    lookAndFeel_.applyThemeColours();
    mpeButton_.setColour(juce::TextButton::textColourOnId, theme::current().accentCyan);

    themeSelector_.onSelectionChanged = [this] {
        const bool isLight = (themeSelector_.getSelectedIndex() == 1);
        theme::ThemeState::setMode(isLight ? theme::ThemeMode::Light : theme::ThemeMode::Dark);
        lookAndFeel_.applyThemeColours();
        mpeButton_.setColour(juce::TextButton::textColourOnId, theme::current().accentCyan);
        processor_.saveGlobalUiPreferences();
        sendLookAndFeelChange();
        repaint();
    };
    addAndMakeVisible(themeSelector_);
    labelModeButton_.setOffText("Aa");
    labelModeButton_.setToggleState(theme::isLabelMode(), juce::dontSendNotification);
    labelModeButton_.onToggleChanged = [this](bool showLabels) {
        theme::ThemeState::setLabelMode(showLabels ? theme::ControlLabelMode::Labels
                                                   : theme::ControlLabelMode::Icons);
        processor_.setUseTextLabels(showLabels);
        processor_.saveGlobalUiPreferences();
        repaint();
    };
    addAndMakeVisible(labelModeButton_);
    modDragOverlay_.onRoutingChanged = refreshAllModStates;
    modDragOverlay_.onParameterValueChanged = [this] { syncControlsFromStore(); };

    auto updatePresetBarUI = [this] {
        modulationSourcesPanel_.setMacroLabels(processor_.currentPreset().macroLabels);
        const auto* entry = processor_.presetManager().currentEntry();
        const juce::String bank = entry ? juce::String(entry->bank) : juce::String("User");
        presetBar_.setPresetInfo(bank, processor_.currentPreset().meta.name, processor_.currentPreset().meta.favorite);
    };
    auto stepPresetAndRefresh = [this, updatePresetBarUI, refreshAllModStates](int delta) {
        if (processor_.presetManager().stepPreset(delta, processor_.parameterStore(), &processor_.modulationTable(), processor_.currentPreset())) {
            processor_.notifyHostOfParameterStoreChange();
            syncControlsFromStore(); refreshAllModStates(); updatePresetBarUI();
        }
    };
    presetBar_.onPrev = [stepPresetAndRefresh] { stepPresetAndRefresh(-1); };
    presetBar_.onNext = [stepPresetAndRefresh] { stepPresetAndRefresh(1); };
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
            tooltipOverlay_.clearHoverState();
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
                    for (auto& t : splitTags) if (t.trim().isNotEmpty()) processor_.currentPreset().meta.tags.push_back(t.trim().toStdString());
                }
                processor_.presetManager().savePreset(aw->getTextEditorContents("bank").toStdString(),
                                                    processor_.currentPreset(), processor_.parameterStore(), &processor_.modulationTable());
                updatePresetBarUI();
            }
        }));
    };

    presetBrowser_.onPresetLoaded = [this, updatePresetBarUI, refreshAllModStates] {
        processor_.notifyHostOfParameterStoreChange();
        syncControlsFromStore(); refreshAllModStates(); updatePresetBarUI();
    };
    presetBrowser_.onMetadataChanged = updatePresetBarUI;

    addAndMakeVisible(presetBar_);
    updatePresetBarUI();
    addAndMakeVisible(modulationSourcesPanel_);
    modulationSourcesPanel_.setMacroLabels(processor_.currentPreset().macroLabels);
    modulationSourcesPanel_.onMacroLabelsChanged = [this](const std::array<std::string, mod::kNumMacros>& labels) {
        processor_.currentPreset().macroLabels = labels;
    };
    modDragOverlay_.macroNameResolver = [this](std::size_t idx) {
        return modulationSourcesPanel_.getMacroDisplayName(idx);
    };
    addAndMakeVisible(modDragOverlay_);
    addAndMakeVisible(tooltipOverlay_);
    addChildComponent(presetBrowser_);
    auto formatParamValue = [this](params::ParamId id) -> juce::String {
        const auto& meta = processor_.parameterStore().getMeta(id);
        const float val = processor_.parameterStore().getBaseValue(id);
        switch (meta.displayMode) {
            case params::DisplayMode::FrequencyHz: return (val >= 1000.0f) ? juce::String(val * 0.001f, 2) + " kHz" : juce::String(val, 1) + " Hz";
            case params::DisplayMode::Percentage:  return juce::String(val * 100.0f, 1) + " %";
            case params::DisplayMode::Semitones:   return juce::String(val, 1) + " st";
            case params::DisplayMode::Cents:       return juce::String(val, 0) + " ct";
            case params::DisplayMode::Decibels:    return juce::String(val, 1) + " dB";
            case params::DisplayMode::TimeMs:      return juce::String(val, 1) + " ms";
            case params::DisplayMode::TimeSec:     return (val < 1.0f) ? juce::String(val * 1000.0f, 1) + " ms" : juce::String(val, 2) + " s";
            case params::DisplayMode::Toggle:      return (val >= 0.5f) ? "On" : "Off";
            default:                               return juce::String(val, 2) + "x";
        }
    };

    voiceCounterLabel_.setJustificationType(juce::Justification::centredRight);
    voiceCounterLabel_.setColour(juce::Label::textColourId, juce::Colour(0xff38bdf8));
    voiceCounterLabel_.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    addAndMakeVisible(voiceCounterLabel_);
    tooltipOverlay_.registerControl(voiceCounterLabel_, {
        "Max Polyphony",
        [this] { return juce::String(static_cast<int>(std::round(processor_.parameterStore().getBaseValue(params::ParamId::MaxPolyphony)))) + " Voices"; },
        "Click: Select Max Voices (1 - 16) | Mouse Wheel: Adjust"
    });
    struct VoiceCounterInteraction final : juce::MouseListener {
        std::function<void()> onClick;
        std::function<void(int)> onStep;
        VoiceCounterInteraction(std::function<void()> c, std::function<void(int)> s) : onClick(std::move(c)), onStep(std::move(s)) {}
        void mouseUp(const juce::MouseEvent& e) override { if (e.mouseWasClicked() && onClick) onClick(); }
        void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& w) override {
            if (onStep && std::abs(w.deltaY) > 0.001f) onStep(w.deltaY > 0.0f ? 1 : -1);
        }
    };
    voiceCounterListener_ = std::make_unique<VoiceCounterInteraction>(
        [this] { openMaxPolyphonyMenu(); },
        [this](int delta) {
            const int cur = static_cast<int>(std::round(processor_.parameterStore().getBaseValue(params::ParamId::MaxPolyphony)));
            const int next = juce::jlimit(1, static_cast<int>(kMaxPolyphony), cur + delta);
            if (next != cur) processor_.parameterStore().commitBaseValueFromUi(params::ParamId::MaxPolyphony, static_cast<float>(next));
        });
    voiceCounterLabel_.addMouseListener(voiceCounterListener_.get(), true);

    const auto& bpmMeta = processor_.parameterStore().getMeta(params::ParamId::MasterBpm);
    masterBpmSlider_.setSliderStyle(juce::Slider::LinearBar);
    masterBpmSlider_.setRange(bpmMeta.minValue, bpmMeta.maxValue, 0.1);
    masterBpmSlider_.setTextValueSuffix(" BPM");
    masterBpmSlider_.setDoubleClickReturnValue(true, bpmMeta.defaultValue);
    masterBpmSlider_.onDragStart   = [this] { processor_.parameterStore().beginParameterGesture(params::ParamId::MasterBpm); };
    masterBpmSlider_.onDragEnd     = [this] { processor_.parameterStore().endParameterGesture(params::ParamId::MasterBpm); };
    masterBpmSlider_.onValueChange = [this] { processor_.parameterStore().setBaseValueFromUi(params::ParamId::MasterBpm, static_cast<float>(masterBpmSlider_.getValue())); };
    addChildComponent(masterBpmSlider_);
    tooltipOverlay_.registerControl(masterBpmSlider_, { "Master Tempo (Standalone)", [formatParamValue] { return juce::String(formatParamValue(params::ParamId::MasterBpm)) + " BPM"; }, "Drag / Double-click: Set Standalone BPM" });
    struct BpmPopupTrigger final : juce::MouseListener {
        std::function<void()> onRightClick;
        explicit BpmPopupTrigger(std::function<void()> cb) : onRightClick(std::move(cb)) {}
        void mouseDown(const juce::MouseEvent& e) override { if (e.mods.isPopupMenu() && onRightClick) onRightClick(); }
    };
    bpmMenuListener_ = std::make_unique<BpmPopupTrigger>([this] { openMasterBpmMenu(); });
    masterBpmSlider_.addMouseListener(bpmMenuListener_.get(), true);

    helpers::initPanels(*this, modDragOverlay_, tooltipOverlay_, formatParamValue, panelList());

    std::array<juce::Component*, 5> fxPanels = { &distPanel_, &chorusPanel_, &delayPanel_, &reverbPanel_, &compPanel_ };
    for (std::size_t idx = 0; idx < fxPanels.size(); ++idx) {
        auto* panel = fxPanels[idx];
        const auto fxType = static_cast<dsp::ReorderableFx>(idx);
        fxDragListeners_[idx] = std::make_unique<fx_detail::FxTitleDragListener>(*panel, fx_detail::FxTitleDragCallbacks{
            .onDragStart = [this, panel, fxType](int screenX) {
                const auto order = dsp::decodeFxOrder(static_cast<std::uint8_t>(std::round(processor_.parameterStore().getBaseValue(params::ParamId::FxRoutingOrder))));
                for (int s = 0; s < 5; ++s) if (order[static_cast<std::size_t>(s)] == fxType) { draggedFxSlot_ = s; break; }
                hoverFxSlot_ = draggedFxSlot_; dragFxCurrentScreenX_ = screenX; dragFxOffsetX_ = screenX - panel->getScreenX();
                panel->toFront(false); modDragOverlay_.toFront(false); tooltipOverlay_.toFront(false); repaint();
            },
            .onDragMove = [this](int screenX) {
                if (draggedFxSlot_ < 0 || fxRowBounds_.isEmpty()) return;
                dragFxCurrentScreenX_ = screenX;
                const int localCenterX = (screenX - dragFxOffsetX_) - getScreenX() + (fxRowBounds_.getWidth() / 12);
                hoverFxSlot_ = juce::jlimit(0, 4, (localCenterX - fxRowBounds_.getX()) / juce::jmax(1, fxRowBounds_.getWidth() / 6));
                resized(); repaint();
            },
            .onDragEnd = [this] {
                if (draggedFxSlot_ >= 0 && hoverFxSlot_ >= 0 && draggedFxSlot_ != hoverFxSlot_) {
                    auto order = dsp::decodeFxOrder(static_cast<std::uint8_t>(std::round(processor_.parameterStore().getBaseValue(params::ParamId::FxRoutingOrder))));
                    applyFxOrderMove(order, draggedFxSlot_, hoverFxSlot_);
                    processor_.parameterStore().commitBaseValueFromUi(params::ParamId::FxRoutingOrder, static_cast<float>(dsp::encodeFxOrder(order)));
                }
                draggedFxSlot_ = -1; hoverFxSlot_ = -1; resized(); repaint();
            }
        });
    }

    for (std::size_t i = 0; i < lfoPanels_.size(); ++i) {
        lfoPanels_[i] = std::make_unique<LfoPanel>(processor.parameterStore(), modDragOverlay_, LfoBinding::forIndex(i));
        addAndMakeVisible(*lfoPanels_[i]); lfoPanels_[i]->registerModulationTargets(modDragOverlay_); lfoPanels_[i]->registerTooltips(tooltipOverlay_, formatParamValue);
    }
    for (std::size_t i = 0; i < envPanels_.size(); ++i) {
        envPanels_[i] = std::make_unique<EnvelopePanel>(processor.parameterStore(), modDragOverlay_, EnvelopeBinding::forIndex(i));
        addAndMakeVisible(*envPanels_[i]); envPanels_[i]->registerModulationTargets(modDragOverlay_); envPanels_[i]->registerTooltips(tooltipOverlay_, formatParamValue);
    }

    addAndMakeVisible(midiKeyboard_);
    const bool initialShowKeyboard = processor_.showMidiKeyboard();
    midiKeyboard_.setVisible(initialShowKeyboard);
    filterRoutingPanel_.setKeyboardVisible(initialShowKeyboard, juce::dontSendNotification);
    filterRoutingPanel_.onKeyboardToggleChanged = [this](bool visible) {
        midiKeyboard_.setVisible(visible);
        processor_.setShowMidiKeyboard(visible);
        processor_.saveGlobalUiPreferences();
        resized();
        repaint();
    };
    modulationSourcesPanel_.registerModulationTargets(modDragOverlay_);
    modulationSourcesPanel_.registerTooltips(tooltipOverlay_, formatParamValue);
    tooltipOverlay_.registerControl(mpeButton_, { "MPE", [this] { return mpeButton_.getToggleState() ? "On" : "Off"; }, "Click: Toggle MPE" });
    tooltipOverlay_.registerControl(labelModeButton_, {
        "Parameter Display Mode",
        [this] { return labelModeButton_.getToggleState() ? "Short Labels" : "Icons"; },
        "Click: Toggle Icons / Short Parameter Labels"
    });

    syncControlsFromStore(); refreshAllModStates();
    modDragOverlay_.toFront(false); tooltipOverlay_.toFront(false); presetBrowser_.toFront(false);
    resized();
    isInitializingSize_ = false;
    windowSizeDirty_ = false;
    startTimerHz(60);
}

ShieldAudioProcessorEditor::~ShieldAudioProcessorEditor() {
    stopTimer();
    if (windowSizeDirty_) {
        processor_.setWindowSize(getWidth(), getHeight());
        processor_.saveGlobalUiPreferences();
    }
    if (&juce::LookAndFeel::getDefaultLookAndFeel() == &lookAndFeel_) {
        juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
    }
    setLookAndFeel(nullptr);
}

void ShieldAudioProcessorEditor::parentHierarchyChanged() {
    if (auto* docWindow = findParentComponentOfClass<juce::DocumentWindow>()) {
        docWindow->setTitleBarButtonsRequired(juce::DocumentWindow::minimiseButton | juce::DocumentWindow::maximiseButton | juce::DocumentWindow::closeButton, false);
        if (auto* winConstrainer = docWindow->getConstrainer()) winConstrainer->setFixedAspectRatio(1440.0 / 780.0);
        if (!restoredDocWindowSize_) {
            restoredDocWindowSize_ = true;
            const int targetW = juce::jlimit(1440, 2720, processor_.windowWidth());
            const int targetH = juce::jlimit(780, 1440, processor_.windowHeight());
            docWindow->centreWithSize(targetW, targetH);
        }
    }
    resized(); repaint();
}

void ShieldAudioProcessorEditor::paint(juce::Graphics& g) {
    const auto& c = theme::current();
    g.fillAll(c.windowBg);
    constexpr int topH = kTopBarHeight;
    auto topBar = getLocalBounds().removeFromTop(topH);
    g.setColour(c.panelBg); g.fillRect(topBar);
    g.setColour(c.borderSubtle); g.drawHorizontalLine(topBar.getBottom(), 0.0f, static_cast<float>(getWidth()));

    auto brandArea = topBar.withTrimmedLeft(juce::roundToInt(static_cast<float>(topH) * 0.28f));
    if (logoImage_.isValid()) {
        const int iconSize = juce::roundToInt(static_cast<float>(topH) * 0.62f);
        g.setImageResamplingQuality(juce::Graphics::ResamplingQuality::highResamplingQuality);
        g.drawImage(logoImage_, brandArea.getX(), (topH - iconSize) / 2, iconSize, iconSize, 0, 0, logoImage_.getWidth(), logoImage_.getHeight());
        brandArea.removeFromLeft(iconSize + juce::roundToInt(static_cast<float>(topH) * 0.18f));
    }
    const float logoFont = juce::jlimit(14.0f, 32.0f, static_cast<float>(topH) * 0.46f);
    g.setColour(c.accentCyan); g.setFont(juce::FontOptions(logoFont, juce::Font::bold));
    g.drawText("SHIELD", brandArea, juce::Justification::centredLeft);
}

void ShieldAudioProcessorEditor::resized() {
    if (!isInitializingSize_ && getWidth() >= 1440 && getHeight() >= 780) {
        if (getWidth() != processor_.windowWidth() || getHeight() != processor_.windowHeight()) {
            windowSizeDirty_ = true;
        }
    }
    lookAndFeel_.setDefaultKnobRadius(juce::roundToInt(12.0f * static_cast<float>(getWidth()) / 1440.0f));
    auto area = getLocalBounds();
    const float uiScale = static_cast<float>(getWidth()) / 1080.0f;
    auto sx = [uiScale](int basePx) { return juce::roundToInt(static_cast<float>(basePx) * uiScale); };

    constexpr int topH = kTopBarHeight;
    auto topBar = area.removeFromTop(topH).reduced(sx(12), juce::jmax(4, topH / 7));
    const int squareBtnSide = topBar.getHeight();
    labelModeButton_.setBounds(topBar.removeFromRight(squareBtnSide));
    topBar.removeFromRight(sx(6));
    themeSelector_.setBounds(topBar.removeFromRight(sx(58))); topBar.removeFromRight(sx(6));
    midiMenuButton_.setBounds(topBar.removeFromRight(sx(48))); topBar.removeFromRight(sx(6));
    mpeButton_.setBounds(topBar.removeFromRight(sx(48))); topBar.removeFromRight(sx(10));
    voiceCounterLabel_.setFont(juce::FontOptions(juce::jlimit(11.0f, 24.0f, static_cast<float>(topH) * 0.34f), juce::Font::bold));
    voiceCounterLabel_.setBounds(topBar.removeFromRight(sx(115))); topBar.removeFromRight(sx(8));
    const bool showMasterBpm = !processor_.hasHostTempo();
    masterBpmSlider_.setVisible(showMasterBpm);
    if (showMasterBpm) { masterBpmSlider_.setBounds(topBar.removeFromRight(sx(88))); topBar.removeFromRight(sx(8)); }

    const float logoFont = juce::jlimit(14.0f, 32.0f, static_cast<float>(topH) * 0.46f);
    const auto brandFont = juce::Font(juce::FontOptions(logoFont, juce::Font::bold));
    const int logoWidth = logoImage_.isValid() ? (juce::roundToInt(static_cast<float>(topH) * 0.62f) + juce::roundToInt(static_cast<float>(topH) * 0.18f)) : 0;
    const int brandRight = juce::roundToInt(static_cast<float>(topH) * 0.28f) + logoWidth
        + static_cast<int>(std::ceil(juce::GlyphArrangement::getStringWidth(brandFont, "SHIELD"))) + juce::roundToInt(static_cast<float>(topH) * 0.22f);
    topBar.removeFromLeft(juce::jmax(0, brandRight - topBar.getX()));
    presetBar_.setBounds(topBar);

    const int gap = uiGapPx();
    area.reduce(gap, gap);

    if (midiKeyboard_.isVisible()) {
        const int keyboardH = juce::jmax(52, static_cast<int>(area.getHeight() * 0.10f));
        midiKeyboard_.setBounds(area.removeFromBottom(keyboardH));
        area.removeFromBottom(gap);
    }

    const int fxRowBaseH = juce::jmax(64, static_cast<int>(area.getHeight() * 0.135f));
    const int mainGridAvailH = area.getHeight() - fxRowBaseH - gap;
    const int rowH = (mainGridAvailH - gap * 3) / 4;
    const int exactMainGridH = rowH * 4 + gap * 3;
    const int fxRowH = area.getHeight() - exactMainGridH - gap;

    auto bottomRow = area.removeFromBottom(fxRowH);
    area.removeFromBottom(gap);
    const int modSourcesW = juce::jmax(195, static_cast<int>(bottomRow.getWidth() * 0.185f));
    modulationSourcesPanel_.setBounds(bottomRow.removeFromLeft(modSourcesW));
    bottomRow.removeFromLeft(gap);
    fxRowBounds_ = bottomRow;
    layoutEffectsRow(bottomRow, gap);

    const int lfoDockW = static_cast<int>((area.getWidth() - gap) * 0.36f);
    auto lfoDock = area.removeFromRight(lfoDockW);
    area.removeFromRight(gap);
    const int lfoColW = (lfoDock.getWidth() - gap) / 2;
    for (std::size_t idx = 0; idx < 8; ++idx) {
        if (lfoPanels_[idx] != nullptr)
            lfoPanels_[idx]->setBounds(lfoDock.getX() + static_cast<int>(idx % 2) * (lfoColW + gap), lfoDock.getY() + static_cast<int>(idx / 2) * (rowH + gap), lfoColW, rowH);
    }

    auto row1 = area.removeFromTop(rowH);
    const int oscW = static_cast<int>((row1.getWidth() - gap * 2) * 0.36f);
    osc1Panel_.setBounds(row1.removeFromLeft(oscW)); row1.removeFromLeft(gap);
    osc2Panel_.setBounds(row1.removeFromRight(oscW)); row1.removeFromRight(gap);
    scopePanel_.setBounds(row1);
    area.removeFromTop(gap);
    auto row2 = area.removeFromTop(rowH);
    const int subW    = juce::roundToInt(static_cast<float>(oscW) * 0.82f);
    const int oscModW = juce::roundToInt(static_cast<float>(oscW) * 0.42f);
    subPanel_.setBounds(row2.removeFromLeft(subW)); row2.removeFromLeft(gap);

    auto oscModColumn = row2.removeFromLeft(oscModW);
    row2.removeFromLeft(gap);
    const int compactH = (oscModColumn.getHeight() - gap) / 2;
    oscModPanel_.setBounds(oscModColumn.removeFromTop(compactH));
    oscModColumn.removeFromTop(gap);
    noisePanel_.setBounds(oscModColumn);

    const int routingW = juce::jmax(22, juce::roundToInt(static_cast<float>(rowH) * 0.16f));
    const int filterW = (row2.getWidth() - routingW - gap * 2) / 2;
    filter1Panel_.setBounds(row2.removeFromLeft(filterW));
    row2.removeFromLeft(gap);
    filterRoutingPanel_.setBounds(row2.removeFromLeft(routingW));
    row2.removeFromLeft(gap);
    filter2Panel_.setBounds(row2);
    area.removeFromTop(gap);

    const int envAreaH = rowH * 2 + gap;
    const int arpFormantW = oscW / 2;
    const int envColW = (area.getWidth() - arpFormantW - gap * 5) / 5;
    const int mixerW = area.getWidth() - arpFormantW - envColW * 4 - gap * 5;

    mixerPanel_.setBounds(area.removeFromLeft(mixerW).withHeight(envAreaH));
    area.removeFromLeft(gap);

    auto arpFormantCol = area.removeFromLeft(arpFormantW).withHeight(envAreaH);
    arpPanel_.setBounds(arpFormantCol.removeFromTop(rowH));
    arpFormantCol.removeFromTop(gap);
    formantPanel_.setBounds(arpFormantCol);
    area.removeFromLeft(gap);

    for (std::size_t idx = 0; idx < 8; ++idx) {
        if (envPanels_[idx] != nullptr)
            envPanels_[idx]->setBounds(area.getX() + static_cast<int>(idx % 4) * (envColW + gap), area.getY() + static_cast<int>(idx / 4) * (rowH + gap), envColW, rowH);
    }
}

void ShieldAudioProcessorEditor::timerCallback() {
    if (windowSizeDirty_ && !juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()) {
        windowSizeDirty_ = false;
        processor_.setWindowSize(getWidth(), getHeight());
        processor_.saveGlobalUiPreferences();
    }
    const std::uint32_t currentParameterRevision = processor_.parameterStore().revision();
    if (currentParameterRevision != lastParameterRevision_) { lastParameterRevision_ = currentParameterRevision; syncControlsFromStore(); }
    const std::uint32_t currentMidiRev = processor_.midiCcMap().revision();
    if (currentMidiRev != lastMidiRevision_) { lastMidiRevision_ = currentMidiRev; syncControlsFromStore(); modDragOverlay_.repaint(); }

    auto& snapChan = processor_.snapshotChannel();
    syncMpeButton();
    snapChan.consume();
    const auto& snap = snapChan.readBuffer();
    modDragOverlay_.updateModulationLimits(snap.modulation);

    const bool showMasterBpm = !processor_.hasHostTempo();
    if (masterBpmSlider_.isVisible() != showMasterBpm) resized();
    if (showMasterBpm && !masterBpmSlider_.isMouseButtonDown())
        masterBpmSlider_.setValue(processor_.parameterStore().getBaseValue(params::ParamId::MasterBpm), juce::dontSendNotification);

    const int maxPoly = static_cast<int>(std::round(processor_.parameterStore().getBaseValue(params::ParamId::MaxPolyphony)));
    voiceCounterLabel_.setText("VOICES: " + juce::String(snap.voices.activeVoiceCount) + " / " + juce::String(maxPoly), juce::dontSendNotification);

    helpers::updatePanelsFromSnapshot(snap, panelList());
    for (auto& lp : lfoPanels_) if (lp != nullptr) { lp->updateFromSnapshot(snap); lp->updateModArcs(snap.modulation.modulatedValues); }
    for (auto& ep : envPanels_) if (ep != nullptr) { ep->updateFromSnapshot(snap); ep->updateModArcs(snap.modulation.modulatedValues); }

    if (presetBrowser_.isVisible()) tooltipOverlay_.clearHoverState();
    else                            tooltipOverlay_.updateFromMouse();

    const auto currentLearn = processor_.midiCcMap().learningParam();
    if (wasLearningParam_.has_value() && !currentLearn.has_value()) { processor_.saveGlobalMidiMappings(); modDragOverlay_.repaint(); }
    wasLearningParam_ = currentLearn;
}

void ShieldAudioProcessorEditor::syncMpeButton() {
    const bool showMpe = processor_.isMpeAvailable();
    if (!showMpe && processor_.isMpeEnabled()) processor_.setMpeEnabled(false);
    mpeButton_.setVisible(showMpe);
    mpeButton_.setToggleState(processor_.isMpeEnabled(), juce::dontSendNotification);
}

void ShieldAudioProcessorEditor::syncControlsFromStore() {
    lastParameterRevision_ = processor_.parameterStore().revision();
    syncMpeButton();
    mpeButton_.setColour(juce::TextButton::textColourOnId, theme::current().accentCyan);
    helpers::syncPanels(panelList());
    for (auto& lp : lfoPanels_) lp->syncFromStore();
    for (auto& ep : envPanels_) ep->syncFromStore();
    themeSelector_.repaint();
    modulationSourcesPanel_.syncFromStore();
}
void ShieldAudioProcessorEditor::openGlobalMidiMenu() {
    juce::PopupMenu menu;
    menu.addItem(1, "Save MIDI Profile...");
    menu.addItem(2, "Load MIDI Profile...");
    menu.addSeparator();
    menu.addItem(3, "Clear All MIDI Mappings");
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(midiMenuButton_), [this](int res) {
        if (res == 1) {
            launchJsonFileChooser("Export MIDI Profile", juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                [this](const juce::File& file) {
                    presets::MidiMapSerializer::saveToFile(file.withFileExtension(".json").getFullPathName().toStdString(), processor_.midiCcMap(), processor_.parameterStore());
                });
        } else if (res == 2) {
            launchJsonFileChooser("Import MIDI Profile", juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [this](const juce::File& file) {
                    if (file.existsAsFile() && presets::MidiMapSerializer::loadFromFile(file.getFullPathName().toStdString(), processor_.midiCcMap(), processor_.parameterStore())) {
                        processor_.saveGlobalMidiMappings(); modDragOverlay_.repaint();
                    }
                });
        } else if (res == 3) {
            processor_.midiCcMap().clearAll(); processor_.saveGlobalMidiMappings(); modDragOverlay_.repaint();
        }
    });
}

void ShieldAudioProcessorEditor::openMasterBpmMenu() {
    juce::PopupMenu menu;
    menu.addItem(1, "Enter Exact BPM..."); menu.addSeparator();
    for (int bpm : { 60, 90, 100, 120, 128, 140, 160 }) menu.addItem(bpm, juce::String(bpm) + " BPM");
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(masterBpmSlider_), [this](int res) {
        if (res == 1) {
            auto* aw = new juce::AlertWindow("Master Tempo", "Enter exact tempo (40 - 300 BPM):", juce::MessageBoxIconType::NoIcon);
            aw->addTextEditor("bpm", juce::String(processor_.parameterStore().getBaseValue(params::ParamId::MasterBpm), 1), "BPM:");
            aw->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey)); aw->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
            aw->enterModalState(true, juce::ModalCallbackFunction::create([this, aw](int r) {
                std::unique_ptr<juce::AlertWindow> cleanup(aw);
                if (r == 1) {
                    const float entered = aw->getTextEditorContents("bpm").getFloatValue();
                    const auto& meta = processor_.parameterStore().getMeta(params::ParamId::MasterBpm);
                    if (entered > 0.0f) processor_.parameterStore().commitBaseValueFromUi(params::ParamId::MasterBpm, juce::jlimit(meta.minValue, meta.maxValue, entered));
                }
            }));
        } else if (res >= 40) processor_.parameterStore().commitBaseValueFromUi(params::ParamId::MasterBpm, static_cast<float>(res));
    });
}

void ShieldAudioProcessorEditor::openMaxPolyphonyMenu() {
    const int currentMax = static_cast<int>(std::round(processor_.parameterStore().getBaseValue(params::ParamId::MaxPolyphony)));
    juce::PopupMenu menu;
    for (int v = 1; v <= static_cast<int>(kMaxPolyphony); ++v) {
        menu.addItem(v, juce::String(v) + (v == 1 ? " Voice" : " Voices"), true, v == currentMax);
    }
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(voiceCounterLabel_), [this](int res) {
        if (res >= 1 && res <= static_cast<int>(kMaxPolyphony)) {
            processor_.parameterStore().commitBaseValueFromUi(params::ParamId::MaxPolyphony, static_cast<float>(res));
        }
    });
}

void ShieldAudioProcessorEditor::layoutEffectsRow(juce::Rectangle<int> fxRow, int gap) {
    const int fxColW = (fxRow.getWidth() - gap * 5) / 6;
    std::array<juce::Component*, 5> fxPanels = { &distPanel_, &chorusPanel_, &delayPanel_, &reverbPanel_, &compPanel_ };
    auto order = dsp::decodeFxOrder(static_cast<std::uint8_t>(std::round(processor_.parameterStore().getBaseValue(params::ParamId::FxRoutingOrder))));
    applyFxOrderMove(order, draggedFxSlot_, hoverFxSlot_);
    for (int slot = 0; slot < 5; ++slot) {
        auto slotBounds = fxRow.removeFromLeft(fxColW); fxRow.removeFromLeft(gap);
        auto* panel = fxPanels[static_cast<std::size_t>(order[static_cast<std::size_t>(slot)])];
        if (draggedFxSlot_ >= 0 && slot == hoverFxSlot_) {
            const int draggedLocalX = juce::jlimit(fxRowBounds_.getX(), fxRowBounds_.getRight() - fxColW * 2 - gap, (dragFxCurrentScreenX_ - dragFxOffsetX_) - getScreenX());
            panel->setBounds(draggedLocalX, slotBounds.getY() - 2, fxColW, slotBounds.getHeight());
        } else panel->setBounds(slotBounds);
    }
    limiterPanel_.setBounds(fxRow);
}

void ShieldAudioProcessorEditor::paintOverChildren(juce::Graphics& g) {
    if (draggedFxSlot_ >= 0 && hoverFxSlot_ >= 0 && !fxRowBounds_.isEmpty()) {
        const auto& c = theme::current();
        const int gap = uiGapPx();
        const int fxColW = (fxRowBounds_.getWidth() - gap * 5) / 6;
        g.setColour(c.accentCyan.withAlpha(0.45f));
        g.drawRoundedRectangle(juce::Rectangle<int>(fxRowBounds_.getX() + hoverFxSlot_ * (fxColW + gap), fxRowBounds_.getY(), fxColW, fxRowBounds_.getHeight()).toFloat(), 7.0f, 2.0f);
    }
}

} // namespace shield::ui
