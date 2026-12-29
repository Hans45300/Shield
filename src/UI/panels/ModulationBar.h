#pragma once

#include "modulation/ModulationTypes.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "UI/theme/ShieldThemeColors.h"
#include "UI/bindings/UiBindingHelpers.h"
#include <array>
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class ModulationBar : public juce::Component {
public:
    static constexpr std::size_t kVisibleSlots = 4;

    ModulationBar(params::ParameterStore& store, mod::ModulationRoutingTable& table)
        : store_(store), table_(table) {
        // Contrôle rapide de la fréquence du LFO 1
        const auto& lfoMeta = store_.getMeta(params::ParamId::Lfo1Rate);
        lfoRateSlider_.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        lfoRateSlider_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        helpers::setLogarithmicRange(lfoRateSlider_, lfoMeta.minValue, lfoMeta.maxValue, 0.01);
        lfoRateSlider_.setDoubleClickReturnValue(true, lfoMeta.defaultValue);
        lfoRateSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1Rate), juce::dontSendNotification);
        lfoRateSlider_.onValueChange = [this] {
            store_.setBaseValueFromUi(
                params::ParamId::Lfo1Rate,
                static_cast<float>(lfoRateSlider_.getValue()));
        };
        addAndMakeVisible(lfoRateSlider_);

        lfoLabel_.setText("LFO1", juce::dontSendNotification);
        lfoLabel_.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        lfoLabel_.setColour(juce::Label::textColourId, theme::current().modAmber);
        lfoLabel_.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(lfoLabel_);
U
        // Initialisation des 4 slots rapides de modulation
        for (std::size_t i = 0; i < kVisibleSlots; ++i) {
            auto& row = slotControls_[i];

            row.sourceBox.addItemList({ "Off", "Env 1", "LFO 1", "Velocity", "ModWheel" }, 1);
            row.sourceBox.setSelectedId(1, juce::dontSendNotification);
            row.sourceBox.onChange = [this, i] { pushSlotToTable(i); };
            addAndMakeVisible(row.sourceBox);

            row.destBox.addItemList({
                "Cutoff", "Resonance", "Bend", "Fold", "Phase", "Stretch", "Skew", "Rectify", "Width"
            }, 1);
            row.destBox.setSelectedId(1, juce::dontSendNotification);
            row.destBox.onChange = [this, i] { pushSlotToTable(i); };
            addAndMakeVisible(row.destBox);

            row.depthSlider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            row.depthSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
            row.depthSlider.setRange(-1.0, 1.0, 0.01);
            row.depthSlider.setDoubleClickReturnValue(true, 0.0);
            row.depthSlider.getProperties().set("bipolar", true);
            row.depthSlider.setValue(0.0, juce::dontSendNotification);
            row.depthSlider.onValueChange = [this, i] { pushSlotToTable(i); };
            addAndMakeVisible(row.depthSlider);
        }
    }

    juce::Slider& lfoRateSlider() noexcept { return lfoRateSlider_; }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        lfoLabel_.setColour(juce::Label::textColourId, c.modAmber);
        g.setColour(c.panelBg);
        g.fillRoundedRectangle(getLocalBounds().toFloat(), 6.0f);
        g.setColour(c.borderSubtle);
        g.drawRoundedRectangle(getLocalBounds().toFloat(), 6.0f, 1.0f);
    }

    void resized() override {
        auto area = getLocalBounds().reduced(6, 6);

        // Cache l'ancien mini-knob LFO1 de la barre (remplacé par LfoPanel à gauche)
        lfoLabel_.setVisible(false);
        lfoRateSlider_.setVisible(false);

        const int rowH = area.getHeight() / static_cast<int>(kVisibleSlots);

        for (std::size_t i = 0; i < kVisibleSlots; ++i) {
            auto row = area.removeFromTop(rowH).reduced(2, 2);

            // Potentiomètre Depth à droite
            const int knobSize = helpers::knobDiameter(slotControls_[i].depthSlider);
            auto knobArea = row.removeFromRight(knobSize + 4);
            slotControls_[i].depthSlider.setBounds(knobArea.withSizeKeepingCentre(knobSize, knobSize));
            row.removeFromRight(6);

            // Source (gauche) et Destination (droite) côte à côte
            const int halfW = row.getWidth() / 2;
            slotControls_[i].sourceBox.setBounds(row.removeFromLeft(halfW).reduced(0, 2));
            row.removeFromLeft(4);
            slotControls_[i].destBox.setBounds(row.reduced(0, 2));
        }
    }

    std::function<void()> onModulationChanged;

private:
    static params::ParamId destIndexToParamId(int idx) noexcept {
        static constexpr params::ParamId kMap[] = {
            params::ParamId::Filter1Cutoff,
            params::ParamId::Filter1Resonance,
            params::ParamId::Osc1Bend,
            params::ParamId::Osc1Fold,
            params::ParamId::Osc1PhaseOffset,
            params::ParamId::Osc1PhaseStretch,
            params::ParamId::Osc1Skew,
            params::ParamId::Osc1Rectify,
            params::ParamId::SpatialWidth
        };
        return (idx >= 0 && idx < 9) ? kMap[idx] : params::ParamId::Filter1Cutoff;
    }

    void pushSlotToTable(std::size_t idx) {
        const auto& row = slotControls_[idx];
        const int srcId = row.sourceBox.getSelectedId();

        mod::ModSlotState state{};
        if (srcId <= 1) {
            state.enabled = false;
            state.source = mod::ModSource::None;
        } else {
            state.enabled = true;
            state.source = static_cast<mod::ModSource>(srcId - 1);
            state.destination = destIndexToParamId(row.destBox.getSelectedItemIndex());
            state.depth = static_cast<Sample>(row.depthSlider.getValue());
        }
        table_.setSlot(idx, state);
        if (onModulationChanged) onModulationChanged();
    }

    struct SlotControls {
        SlotControls() = default;
        juce::ComboBox sourceBox;
        juce::ComboBox destBox;
        juce::Slider depthSlider;
    };

    params::ParameterStore& store_;
    mod::ModulationRoutingTable& table_;

    juce::Label lfoLabel_;
    juce::Slider lfoRateSlider_;
    std::array<SlotControls, kVisibleSlots> slotControls_;
};

} // namespace shield::ui
