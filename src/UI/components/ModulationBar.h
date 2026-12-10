#pragma once

#include "modulation/ModulationTypes.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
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
        lfoRateSlider_.setRange(lfoMeta.minValue, lfoMeta.maxValue, 0.01);
        lfoRateSlider_.setSkewFactor(0.35);
        lfoRateSlider_.setDoubleClickReturnValue(true, lfoMeta.defaultValue);
        lfoRateSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1Rate), juce::dontSendNotification);
        lfoRateSlider_.onValueChange = [this] {
            store_.setBaseValue(params::ParamId::Lfo1Rate, static_cast<float>(lfoRateSlider_.getValue()));
        };
        addAndMakeVisible(lfoRateSlider_);

        lfoLabel_.setText("LFO1", juce::dontSendNotification);
        lfoLabel_.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        lfoLabel_.setColour(juce::Label::textColourId, juce::Colour(0xfff59e0b));
        lfoLabel_.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(lfoLabel_);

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
        g.setColour(juce::Colour(0xff14181f));
        g.fillRoundedRectangle(getLocalBounds().toFloat(), 6.0f);
        g.setColour(juce::Colour(0xff252c37));
        g.drawRoundedRectangle(getLocalBounds().toFloat(), 6.0f, 1.0f);
    }

    void resized() override {
        auto area = getLocalBounds().reduced(6, 4);

        auto lfoArea = area.removeFromLeft(54);
        lfoLabel_.setBounds(lfoArea.removeFromTop(14));
        lfoRateSlider_.setBounds(lfoArea.withSizeKeepingCentre(36, 36));

        area.removeFromLeft(6);
        const int slotW = area.getWidth() / static_cast<int>(kVisibleSlots);

        for (std::size_t i = 0; i < kVisibleSlots; ++i) {
            auto cell = area.removeFromLeft(slotW).reduced(4, 2);
            auto knobArea = cell.removeFromRight(40);
            slotControls_[i].depthSlider.setBounds(knobArea.withSizeKeepingCentre(36, 36));

            cell.removeFromRight(4);
            const int halfH = cell.getHeight() / 2;
            slotControls_[i].sourceBox.setBounds(cell.removeFromTop(halfH).reduced(0, 1));
            slotControls_[i].destBox.setBounds(cell.reduced(0, 1));
        }
    }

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
