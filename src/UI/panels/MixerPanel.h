#pragma once

#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "UI/items/HoverTooltipOverlay.h"
#include "UI/items/ModulationDragOverlay.h"
#include "UI/items/SilkscreenIcon.h"
#include "UI/bindings/UiBindingHelpers.h"
#include "UI/theme/ShieldThemeColors.h"
#include <array>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

namespace shield::ui {

struct MixerChannelBinding {
    const char* name;
    params::ParamId levelId;
    params::ParamId panId;
};

class MixerPanel : public juce::Component {
public:
    MixerPanel(params::ParameterStore& store, std::vector<MixerChannelBinding> channels)
        : store_(store) {
        strips_.reserve(channels.size());
        for (const auto& ch : channels) {
            strips_.push_back(std::make_unique<ChannelStrip>(store_, ch));
            addAndMakeVisible(*strips_.back());
        }
        syncFromStore();
    }

    void syncFromStore() {
        for (auto& s : strips_) {
            s->syncFromStore();
        }
    }

    void updateModArcs(const std::array<Sample, params::kNumParameters>& modValues) {
        for (auto& s : strips_) {
            s->updateModArcs(modValues);
        }
    }

    void registerModulationTargets(ModulationDragOverlay& dragOverlay) {
        for (auto& s : strips_) {
            s->registerModulationTargets(dragOverlay);
        }
    }

    void registerTooltips(HoverTooltipOverlay& overlay, std::function<juce::String(params::ParamId)> fmt) {
        for (auto& s : strips_) {
            s->registerTooltips(overlay, fmt);
        }
    }

    void lookAndFeelChanged() override {
        repaint();
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto b = getLocalBounds().toFloat();
        g.setColour(c.panelBg);
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(c.borderSubtle);
        g.drawRoundedRectangle(b, 8.0f, 1.0f);

        const float titleFont = juce::jlimit(10.0f, 20.0f, static_cast<float>(getHeight()) * 0.048f);
        g.setColour(c.accentCyan);
        g.setFont(juce::FontOptions(titleFont, juce::Font::bold));
        g.drawText("MIXER", 10, 4, 80, juce::jmax(16, getHeight() / 12), juce::Justification::centredLeft);
    }

    void resized() override {
        const int pad = juce::jmax(4, getHeight() / 36);
        auto area = getLocalBounds().reduced(pad);
        area.removeFromTop(juce::jmax(16, getHeight() / 12));

        const int count = static_cast<int>(strips_.size());
        if (count == 0) return;

        const int colW = (area.getWidth() - pad * (count - 1)) / count;
        for (int i = 0; i < count; ++i) {
            strips_[static_cast<std::size_t>(i)]->setBounds(area.removeFromLeft(colW));
            if (i < count - 1) {
                area.removeFromLeft(pad);
            }
        }
    }

private:
    class ChannelStrip : public juce::Component {
    public:
        ChannelStrip(params::ParameterStore& store, MixerChannelBinding binding)
            : store_(store), binding_(binding) {
            helpers::setupKnob(*this, store_, panSlider_, panIcon_, binding_.panId, { .bipolar = true });
            helpers::setupFader(*this, store_, levelSlider_, levelIcon_, binding_.levelId);
        }

        void syncFromStore() {
            helpers::syncSliderFromStore(store_, panSlider_, binding_.panId);
            helpers::syncSliderFromStore(store_, levelSlider_, binding_.levelId);
        }

        void updateModArcs(const std::array<Sample, params::kNumParameters>& modValues) {
            helpers::updateSliderModArc(store_, panSlider_, binding_.panId, modValues);
            helpers::updateSliderModArc(store_, levelSlider_, binding_.levelId, modValues);
        }

        void registerModulationTargets(ModulationDragOverlay& dragOverlay) {
            dragOverlay.registerTarget(panSlider_, binding_.panId);
            dragOverlay.registerTarget(levelSlider_, binding_.levelId);
        }

        void registerTooltips(HoverTooltipOverlay& overlay, std::function<juce::String(params::ParamId)> fmt) {
            helpers::registerSliderTooltip(store_, overlay, panSlider_, binding_.panId, fmt, "Drag: Stereo Pan | Double-click: Center");
            helpers::registerSliderTooltip(store_, overlay, levelSlider_, binding_.levelId, fmt, "Drag: Source Volume (0%..100%) | Double-click: Reset");
        }

        void paint(juce::Graphics& g) override {
            const auto& c = theme::current();
            const auto b = getLocalBounds().toFloat();
            g.setColour(c.subPanelBg);
            g.fillRoundedRectangle(b, 5.0f);
            g.setColour(c.borderSubtle);
            g.drawRoundedRectangle(b, 5.0f, 1.0f);

            const float fontH = juce::jlimit(7.5f, 11.0f, static_cast<float>(getHeight()) * 0.04f);
            g.setColour(c.textMuted);
            g.setFont(juce::FontOptions(fontH, juce::Font::bold));
            g.drawText(binding_.name, 2, 3, getWidth() - 4, juce::jmax(13, getHeight() / 11), juce::Justification::centred);
        }

        void resized() override {
            auto area = getLocalBounds().reduced(3, 3);
            area.removeFromTop(juce::jmax(13, getHeight() / 11));

            // 1. Haut de tranche : icône Pan + Knob Pan
            const int panIconH = juce::jmax(10, getHeight() / 16);
            panIcon_.setBounds(area.removeFromTop(panIconH));

            const int panKnobSz = helpers::knobDiameter(panSlider_);
            panSlider_.setBounds(area.removeFromTop(panKnobSz + 2).withSizeKeepingCentre(panKnobSz, panKnobSz));

            area.removeFromTop(4);

            // 2. Bas de tranche : icône Level + Fader linéaire vertical
            levelIcon_.setBounds(area.removeFromBottom(panIconH));
            area.removeFromBottom(2);
            const int faderW = juce::jmin(24, area.getWidth() * 2 / 3);
            levelSlider_.setBounds(area.withSizeKeepingCentre(faderW, area.getHeight()));
        }

    private:
        void setupKnob(juce::Slider& s, params::ParamId id, bool bipolar) {
            const auto& meta = store_.getMeta(id);
            s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
            s.setRange(meta.minValue, meta.maxValue, 0.001);
            s.setDoubleClickReturnValue(true, meta.defaultValue);
            s.getProperties().set("bipolar", bipolar);
            s.onValueChange = [this, &s, id] {
                store_.setBaseValueFromUi(id, static_cast<float>(s.getValue()));
            };
            s.onDragStart = [this, id] { store_.beginParameterGesture(id); };
            s.onDragEnd = [this, id] { store_.endParameterGesture(id); };
            addAndMakeVisible(s);
        }

        void setupFader(juce::Slider& s, params::ParamId id) {
            const auto& meta = store_.getMeta(id);
            s.setSliderStyle(juce::Slider::LinearVertical);
            s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
            s.setRange(meta.minValue, meta.maxValue, 0.001);
            s.setDoubleClickReturnValue(true, meta.defaultValue);
            s.onValueChange = [this, &s, id] {
                store_.setBaseValueFromUi(id, static_cast<float>(s.getValue()));
            };
            s.onDragStart = [this, id] { store_.beginParameterGesture(id); };
            s.onDragEnd = [this, id] { store_.endParameterGesture(id); };
            addAndMakeVisible(s);
        }

        params::ParameterStore& store_;
        MixerChannelBinding binding_;

        juce::Slider panSlider_;
        juce::Slider levelSlider_;
        SilkscreenIcon panIcon_{ KnobIconType::Pan };
        SilkscreenIcon levelIcon_{ KnobIconType::Level };
    };

    params::ParameterStore& store_;
    std::vector<std::unique_ptr<ChannelStrip>> strips_;
};

} // namespace shield::ui
