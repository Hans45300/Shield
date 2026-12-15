#pragma once

#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "UI/bindings/ModuleBindings.h"
#include "UI/bindings/UiBindingHelpers.h"
#include "UI/items/HoverTooltipOverlay.h"
#include "UI/items/IconChoiceBar.h"
#include "UI/items/ModulationDragOverlay.h"
#include "UI/items/SilkscreenIcon.h"
#include "UI/theme/ShieldThemeColors.h"
#include <array>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

namespace shield::ui {

class NoisePanel : public juce::Component {
public:
    NoisePanel(params::ParameterStore& store,
               NoiseBinding binding = NoiseBinding::forNoise())
        : store_(store),
          binding_(binding),
          colorBar_(store, binding_.color, buildColorItems()) {
        addAndMakeVisible(colorBar_);

        helpers::setupKnob(*this, store_, rateSlider_,      rateIcon_,      binding_.rate,      { .isLog = true, .interval = 0.1 });
        helpers::setupKnob(*this, store_, densitySlider_,   densityIcon_,   binding_.density);
        helpers::setupKnob(*this, store_, resonanceSlider_, resonanceIcon_, binding_.resonance);
        helpers::setupKnob(*this, store_, driveSlider_,     driveIcon_,     binding_.drive);

        syncFromStore();
    }

    void syncFromStore() {
        colorBar_.repaint();
        helpers::syncSliderFromStore(store_, rateSlider_,      binding_.rate);
        helpers::syncSliderFromStore(store_, densitySlider_,   binding_.density);
        helpers::syncSliderFromStore(store_, resonanceSlider_, binding_.resonance);
        helpers::syncSliderFromStore(store_, driveSlider_,     binding_.drive);
    }

    void updateModArcs(const std::array<Sample, params::kNumParameters>& modValues) {
        helpers::updateSliderModArc(store_, rateSlider_,      binding_.rate,      modValues);
        helpers::updateSliderModArc(store_, densitySlider_,   binding_.density,   modValues);
        helpers::updateSliderModArc(store_, resonanceSlider_, binding_.resonance, modValues);
        helpers::updateSliderModArc(store_, driveSlider_,     binding_.drive,     modValues);
    }

    void registerModulationTargets(ModulationDragOverlay& dragOverlay) {
        dragOverlay.registerTarget(colorBar_,        binding_.color);
        dragOverlay.registerTarget(rateSlider_,      binding_.rate);
        dragOverlay.registerTarget(densitySlider_,   binding_.density);
        dragOverlay.registerTarget(resonanceSlider_, binding_.resonance);
        dragOverlay.registerTarget(driveSlider_,     binding_.drive);
    }

    void registerTooltips(HoverTooltipOverlay& overlay, std::function<juce::String(params::ParamId)> fmt) {
        helpers::registerSliderTooltip(store_, overlay, colorBar_,        binding_.color,     fmt, "Click: Select Noise Color (White / Pink / Brown)");
        helpers::registerSliderTooltip(store_, overlay, rateSlider_,      binding_.rate,      fmt, "Drag: Sample & Hold / Filter Rate (Hz) | Double-click: Max");
        helpers::registerSliderTooltip(store_, overlay, densitySlider_,   binding_.density,   fmt, "Drag: Grain Density | Double-click: 100%");
        helpers::registerSliderTooltip(store_, overlay, resonanceSlider_, binding_.resonance, fmt, "Drag: Filter Resonance | Double-click: 0%");
        helpers::registerSliderTooltip(store_, overlay, driveSlider_,     binding_.drive,     fmt, "Drag: Filter Drive | Double-click: 1.0x");
    }

    void lookAndFeelChanged() override { repaint(); }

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
        g.drawText(binding_.title, 10, 4, 120, juce::jmax(16, getHeight() / 12), juce::Justification::centredLeft);
    }

    void resized() override {
        const int pad = juce::jmax(4, getHeight() / 36);
        auto area = getLocalBounds().reduced(pad);
        area.removeFromTop(juce::jmax(16, getHeight() / 12));

        const int barH = juce::jmax(20, area.getHeight() / 6);
        colorBar_.setBounds(area.removeFromTop(barH));
        area.removeFromTop(pad * 2);

        const int rowH = (area.getHeight() - pad) / 2;
        auto topRow = area.removeFromTop(rowH);
        area.removeFromTop(pad);
        auto botRow = area;

        auto placeCell = [](juce::Rectangle<int> cell, juce::Slider& s, SilkscreenIcon& icon) {
            icon.setBounds(cell.removeFromTop(juce::jmax(11, cell.getHeight() / 4)));
            const int sz = juce::jmax(18, juce::jmin(cell.getHeight(), cell.getWidth()) - 2);
            s.setBounds(cell.withSizeKeepingCentre(sz, sz));
        };

        const int halfW = topRow.getWidth() / 2;
        placeCell(topRow.removeFromLeft(halfW), rateSlider_,      rateIcon_);
        placeCell(topRow,                       densitySlider_,   densityIcon_);
        placeCell(botRow.removeFromLeft(halfW), resonanceSlider_, resonanceIcon_);
        placeCell(botRow,                       driveSlider_,     driveIcon_);
    }

private:
    static std::vector<IconChoiceItem> buildColorItems() {
        juce::Path whiteP;
        whiteP.startNewSubPath(0.1f, 0.5f); whiteP.lineTo(0.25f, 0.15f); whiteP.lineTo(0.4f, 0.85f);
        whiteP.lineTo(0.55f, 0.2f); whiteP.lineTo(0.7f, 0.8f); whiteP.lineTo(0.9f, 0.35f);

        juce::Path pinkP;
        pinkP.startNewSubPath(0.1f, 0.25f); pinkP.quadraticTo(0.45f, 0.45f, 0.9f, 0.75f);

        juce::Path brownP;
        brownP.startNewSubPath(0.1f, 0.2f); brownP.quadraticTo(0.35f, 0.75f, 0.9f, 0.85f);

        return {
            { "White Noise", std::move(whiteP), true },
            { "Pink Noise",  std::move(pinkP),  true },
            { "Brown Noise", std::move(brownP), true }
        };
    }

    params::ParameterStore& store_;
    NoiseBinding binding_;

    IconChoiceBar colorBar_;
    juce::Slider rateSlider_, densitySlider_, resonanceSlider_, driveSlider_;

    SilkscreenIcon rateIcon_{ KnobIconType::Cutoff };
    SilkscreenIcon densityIcon_{ KnobIconType::UnisonVoices };
    SilkscreenIcon resonanceIcon_{ KnobIconType::Resonance };
    SilkscreenIcon driveIcon_{ KnobIconType::Drive };
};

} // namespace shield::ui
