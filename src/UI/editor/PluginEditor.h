#pragma once

#include "ui/components/HoverTooltipOverlay.h"
#include "ui/components/LfoPanel.h"
#include "ui/components/ModSourceBadge.h"
#include "ui/components/ModulationDragOverlay.h"
#include "ui/components/OscillatorPanel.h"
#include "ui/components/SilkscreenIcon.h"
#include "ui/theme/ShieldLookAndFeel.h"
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

private:
    void timerCallback() override;
    void syncControlsFromStore();

    app::ShieldAudioProcessor& processor_;
    ShieldLookAndFeel lookAndFeel_;

    OscillatorPanel osc1Panel_;
    juce::Rectangle<int> filterPanelBounds_;
    ModulationDragOverlay modDragOverlay_;
    ModSourceBadge env1Badge_;
    ModSourceBadge velBadge_;
    ModSourceBadge modWheelBadge_;
    juce::Label voiceCounterLabel_{ {}, "Voices: 0 / 16" };

    juce::Slider cutoffSlider_;
    juce::Slider resonanceSlider_;
    juce::Slider widthSlider_;
    juce::Slider driveSlider_;

    SilkscreenIcon cutoffIcon_{ KnobIconType::Cutoff };
    SilkscreenIcon resonanceIcon_{ KnobIconType::Resonance };
    SilkscreenIcon widthIcon_{ KnobIconType::Width };
    SilkscreenIcon driveIcon_{ KnobIconType::Drive };

    LfoPanel lfoPanel_;
    
    juce::MidiKeyboardComponent midiKeyboard_;
    HoverTooltipOverlay tooltipOverlay_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ShieldAudioProcessorEditor)
};

} // namespace shield::ui
