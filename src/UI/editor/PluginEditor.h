#pragma once

#include "UI/items/HoverTooltipOverlay.h"
#include "UI/items/IconChoiceBar.h"
#include "UI/items/IconToggleButton.h"
#include "UI/items/MidiKeyboard.h"
#include "UI/items/ModSourceBadge.h"
#include "UI/items/ModulationDragOverlay.h"
#include "UI/items/PresetBar.h"
#include "UI/items/SilkscreenIcon.h"
#include "UI/panels/ArpPanel.h"
#include "UI/panels/EffectsPanel.h"
#include "UI/panels/EnvelopePanel.h"
#include "UI/panels/FilterPanel.h"
#include "UI/panels/FilterRoutingPanel.h"
#include "UI/panels/FormantPanel.h"
#include "UI/panels/LfoPanel.h"
#include "UI/panels/MixerPanel.h"
#include "UI/panels/ModulationSourcesPanel.h"
#include "UI/panels/NoisePanel.h"
#include "UI/panels/OscillatorPanel.h"
#include "UI/panels/OscModPanel.h"
#include "UI/panels/OscilloscopePanel.h"
#include "UI/panels/PresetBrowserOverlay.h"
#include "UI/panels/SubPanel.h"
#include "UI/theme/ShieldLookAndFeel.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::app {
class ShieldAudioProcessor;
}

namespace shield::ui {

class ShieldAudioProcessorEditor : public juce::AudioProcessorEditor,
                                   private juce::Timer {
public:
    explicit ShieldAudioProcessorEditor(app::ShieldAudioProcessor& processor);
    ~ShieldAudioProcessorEditor() override;

    void parentHierarchyChanged() override;
    void paint(juce::Graphics& g) override;
    void resized() override;
    void paintOverChildren(juce::Graphics& g) override;

private:
    void timerCallback() override;
    void syncControlsFromStore();
    void syncMpeButton();
    void openGlobalMidiMenu();

    juce::Image logoImage_;
    app::ShieldAudioProcessor& processor_;
    bool uiPrefsApplied_{ false };
    bool isInitializingSize_{ true };
    bool windowSizeDirty_{ false };
    bool restoredDocWindowSize_{ false };
    ShieldLookAndFeel lookAndFeel_;

    IconChoiceBar themeSelector_;
    IconToggleButton labelModeButton_{ KnobIconType::IconView };

    OscillatorPanel osc1Panel_, osc2Panel_;
    OscilloscopePanel scopePanel_;
    OscModPanel oscModPanel_;
    SubPanel subPanel_;
    FilterPanel filter1Panel_, filter2Panel_;
    FilterRoutingPanel filterRoutingPanel_;
    FormantPanel formantPanel_;
    NoisePanel noisePanel_;
    MixerPanel mixerPanel_;

    DistortionPanel distPanel_;
    ChorusPanel chorusPanel_;
    DelayPanel delayPanel_;
    ReverbPanel reverbPanel_;
    BusCompressorPanel compPanel_;
    LimiterPanel limiterPanel_;

    ModulationSourcesPanel modulationSourcesPanel_;
    ArpPanel arpPanel_;

    std::array<std::unique_ptr<EnvelopePanel>, 8  > envPanels_;

    auto panelList() noexcept {
        return std::tie(osc1Panel_, osc2Panel_, subPanel_, filter1Panel_, filter2Panel_, filterRoutingPanel_, formantPanel_,
                        noisePanel_, mixerPanel_, scopePanel_, oscModPanel_, arpPanel_,
                        distPanel_, chorusPanel_, delayPanel_, reverbPanel_, compPanel_, limiterPanel_);
    }
    ModulationDragOverlay modDragOverlay_;

    juce::Label voiceCounterLabel_{ {}, "VOICES: 0 / 16" };
    std::unique_ptr<juce::MouseListener> voiceCounterListener_;
    void openMaxPolyphonyMenu();

    juce::Slider masterBpmSlider_;
    std::unique_ptr<juce::MouseListener> bpmMenuListener_;
    void openMasterBpmMenu();

    std::array<std::unique_ptr<LfoPanel>, 8> lfoPanels_;

    MidiKeyboard midiKeyboard_;
    HoverTooltipOverlay tooltipOverlay_;

    PresetBar presetBar_;
    PresetBrowserOverlay presetBrowser_;

    std::uint32_t lastMidiRevision_{ 0 };
    std::uint32_t lastParameterRevision_{ 0 };

    std::optional<params::ParamId> wasLearningParam_;
    juce::TextButton midiMenuButton_{ "MIDI" };
    juce::TextButton mpeButton_{ "MPE" };

    std::array<std::unique_ptr<fx_detail::FxTitleDragListener>, 5> fxDragListeners_;
    juce::Rectangle<int> fxRowBounds_;
    int draggedFxSlot_{ -1 };
    int hoverFxSlot_{ -1 };
    int dragFxCurrentScreenX_{ 0 };
    int dragFxOffsetX_{ 0 };
    void layoutEffectsRow(juce::Rectangle<int> fxRow, int gap);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ShieldAudioProcessorEditor)
};

} // namespace shield::ui
