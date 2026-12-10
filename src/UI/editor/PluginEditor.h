#pragma once

#include "ui/components/HoverTooltipOverlay.h"
#include "ui/components/ModulationBar.h"
#include "ui/components/ShapeSelectorBar.h"
#include "ui/components/ShapeView.h"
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

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;
    void syncControlsFromStore();

    app::ShieldAudioProcessor& processor_;
    ShieldLookAndFeel lookAndFeel_;

    ShapeSelectorBar shapeSelector_;
    ShapeView shapeView_;
    ModulationBar modulationBar_;
    juce::Label voiceCounterLabel_{ {}, "Voices: 0 / 16" };

    juce::Slider bendSlider_;
    juce::Slider foldSlider_;
    juce::Slider phaseSlider_;
    juce::Slider stretchSlider_;
    juce::Slider slewSlider_;
    juce::Slider cutoffSlider_;
    juce::Slider resonanceSlider_;
    juce::Slider widthSlider_;
    juce::Slider shapeParamSlider_;
    juce::Slider driveSlider_;
    juce::Slider skewSlider_;
    juce::Slider rectifySlider_;

    SilkscreenIcon bendIcon_{ KnobIconType::Bend };
    SilkscreenIcon foldIcon_{ KnobIconType::Fold };
    SilkscreenIcon phaseIcon_{ KnobIconType::Phase };
    SilkscreenIcon stretchIcon_{ KnobIconType::Stretch };
    SilkscreenIcon slewIcon_{ KnobIconType::Slew };
    SilkscreenIcon cutoffIcon_{ KnobIconType::Cutoff };
    SilkscreenIcon resonanceIcon_{ KnobIconType::Resonance };
    SilkscreenIcon widthIcon_{ KnobIconType::Width };
    SilkscreenIcon shapeParamIcon_{ KnobIconType::ShapeParam };
    SilkscreenIcon driveIcon_{ KnobIconType::Drive };
    SilkscreenIcon skewIcon_{ KnobIconType::Skew };
    SilkscreenIcon rectifyIcon_{ KnobIconType::Rectify };

    juce::MidiKeyboardComponent midiKeyboard_;
    HoverTooltipOverlay tooltipOverlay_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ShieldAudioProcessorEditor)
};

} // namespace shield::ui
