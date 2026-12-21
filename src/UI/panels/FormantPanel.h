#pragma once

#include "modulation/ModulationTypes.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include "UI/bindings/UiBindingHelpers.h"
#include "UI/items/FormantXyPad.h"
#include "UI/items/HoverTooltipOverlay.h"
#include "UI/items/IconToggleButton.h"
#include "UI/items/ModulationDragOverlay.h"
#include "UI/items/SilkscreenIcon.h"
#include <array>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class FormantPanel : public juce::Component {
public:
    explicit FormantPanel(params::ParameterStore& store)
        : store_(store), xyPad_(store) {
        xyPad_.onParameterChanged = [this] { syncFromStore(); };
        addAndMakeVisible(xyPad_);

        powerBtn_.onToggleChanged = [this](bool on) {
            store_.commitBaseValueFromUi(params::ParamId::FormantEnabled, on ? 1.0f : 0.0f);
            syncFromStore();
            repaint();
        };
        addAndMakeVisible(powerBtn_);

        setupLinearSlider(xSlider_, juce::Slider::LinearHorizontal, params::ParamId::FormantX);
        setupLinearSlider(ySlider_, juce::Slider::LinearVertical,   params::ParamId::FormantY);

        helpers::setupKnob(*this, store_, shiftSlider_,  shiftIcon_,  params::ParamId::FormantShift,     { .interval = 0.1 });
        helpers::setupKnob(*this, store_, resSlider_,    resIcon_,    params::ParamId::FormantResonance);
        helpers::setupKnob(*this, store_, spreadSlider_, spreadIcon_, params::ParamId::FormantSpread);
        helpers::setupKnob(*this, store_, mixSlider_,    mixIcon_,    params::ParamId::FormantMix);
        syncFromStore();
    }

    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        xyPad_.updateFromSnapshot(snap);
    }

    void syncFromStore() {
        powerBtn_.setToggleState(store_.getBaseValue(params::ParamId::FormantEnabled) >= 0.5f, juce::dontSendNotification);
        xSlider_.setValue(store_.getBaseValue(params::ParamId::FormantX), juce::dontSendNotification);
        ySlider_.setValue(store_.getBaseValue(params::ParamId::FormantY), juce::dontSendNotification);
        helpers::syncSliderFromStore(store_, shiftSlider_, params::ParamId::FormantShift);
        helpers::syncSliderFromStore(store_, resSlider_,    params::ParamId::FormantResonance);
        helpers::syncSliderFromStore(store_, spreadSlider_, params::ParamId::FormantSpread);
        helpers::syncSliderFromStore(store_, mixSlider_,    params::ParamId::FormantMix);
        xyPad_.repaint();
        repaint();
    }

    void refreshModulationState(const mod::ModulationRoutingTable& table) noexcept {
        const std::array<params::ParamId, 2> xyTargets = { params::ParamId::FormantX, params::ParamId::FormantY };
        xyPad_.setModulationActive(table.isAnyTargetModulated(xyTargets));
    }

    void updateModArcs(const std::array<Sample, params::kNumParameters>& modValues) {
        helpers::updateSliderModArc(store_, xSlider_,     params::ParamId::FormantX,         modValues);
        helpers::updateSliderModArc(store_, ySlider_,     params::ParamId::FormantY,         modValues);
        helpers::updateSliderModArc(store_, shiftSlider_, params::ParamId::FormantShift,     modValues);
        helpers::updateSliderModArc(store_, resSlider_,    params::ParamId::FormantResonance, modValues);
        helpers::updateSliderModArc(store_, spreadSlider_, params::ParamId::FormantSpread,    modValues);
        helpers::updateSliderModArc(store_, mixSlider_,    params::ParamId::FormantMix,       modValues);
    }
    void registerModulationTargets(ModulationDragOverlay& dragOverlay) {
        dragOverlay.registerTarget(powerBtn_,    params::ParamId::FormantEnabled);
        dragOverlay.registerTarget(xyPad_,       params::ParamId::FormantX);
        dragOverlay.registerTarget(xSlider_,     params::ParamId::FormantX);
        dragOverlay.registerTarget(ySlider_,     params::ParamId::FormantY);
        dragOverlay.registerTarget(shiftSlider_, params::ParamId::FormantShift);
        dragOverlay.registerTarget(resSlider_,    params::ParamId::FormantResonance);
        dragOverlay.registerTarget(spreadSlider_, params::ParamId::FormantSpread);
        dragOverlay.registerTarget(mixSlider_,    params::ParamId::FormantMix);
    }

    void registerTooltips(HoverTooltipOverlay& overlay, std::function<juce::String(params::ParamId)> fmt) {
        helpers::registerSliderTooltip(store_, overlay, powerBtn_, params::ParamId::FormantEnabled, fmt, "Click: Toggle Formant Filter");
        overlay.registerControl(xyPad_, ControlHelpInfo{
            .title = "Formant Vowel Pad (X / Y)",
            .valueProvider = [fmt] { return "X: " + fmt(params::ParamId::FormantX) + " | Y: " + fmt(params::ParamId::FormantY); },
            .actionsHint = "Drag: Vowel Morph (X/Y) | Wheel: Formant Shift | Double-click: Center"
        });
        helpers::registerSliderTooltip(store_, overlay, xSlider_,     params::ParamId::FormantX,         fmt, "Drag: Vowel X | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, ySlider_,     params::ParamId::FormantY,         fmt, "Drag: Vowel Y | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, shiftSlider_, params::ParamId::FormantShift,     fmt, "Drag: Formant Shift (Semis) | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, resSlider_,    params::ParamId::FormantResonance, fmt, "Drag: Formant Resonance (Q) | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, spreadSlider_, params::ParamId::FormantSpread,    fmt, "Drag: Formant Stereo Spread | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, mixSlider_,    params::ParamId::FormantMix,       fmt, "Drag: Formant Dry/Wet Mix | Double-click: Reset");
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const bool enabled = powerBtn_.getToggleState();
        const float titleFont = juce::jlimit(10.0f, 18.0f, static_cast<float>(getHeight()) * 0.048f);
        const auto b = getLocalBounds().toFloat();
        g.setColour(c.panelBg);
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(enabled ? c.borderMid : c.borderSubtle);
        g.drawRoundedRectangle(b, 8.0f, 1.0f);

        const int pad = juce::jmax(3, getHeight() / 42);
        const int headerH = juce::jmax(14, getHeight() / 10);
        g.setColour(enabled ? c.accentCyan : c.textMuted);
        g.setFont(juce::FontOptions(titleFont, juce::Font::bold));
        g.drawText("FORMANT", pad + headerH + 4, pad, 84, headerH, juce::Justification::centredLeft);
    }

    void resized() override {
        const int pad = juce::jmax(3, getHeight() / 42);
        auto area = getLocalBounds().reduced(pad);

        const int headerH = juce::jmax(14, getHeight() / 10);
        auto header = area.removeFromTop(headerH);
        powerBtn_.setBounds(header.removeFromLeft(headerH).reduced(1));
        area.removeFromTop(pad);

        const int knobsH = juce::jmax(22, static_cast<int>(area.getHeight() * 0.28f));
        auto knobsArea = area.removeFromBottom(knobsH);
        const int colW = knobsArea.getWidth() / 4;
        auto placeKnobCol = [&](juce::Slider& s, SilkscreenIcon& icon) {
            auto cell = knobsArea.removeFromLeft(colW).reduced(1, 0);
            icon.setBounds(cell.removeFromTop(juce::jmax(10, cell.getHeight() / 4)));
            const int sz = juce::jmin(helpers::knobDiameter(s), cell.getWidth(), cell.getHeight());
            s.setBounds(cell.withSizeKeepingCentre(sz, sz));
        };
        placeKnobCol(shiftSlider_,  shiftIcon_);
        placeKnobCol(resSlider_,    resIcon_);
        placeKnobCol(spreadSlider_, spreadIcon_);
        placeKnobCol(mixSlider_,    mixIcon_);
        area.removeFromBottom(pad);

        const int trackThick = juce::jmax(6, static_cast<int>(area.getWidth() * 0.04f));
        auto bottomTrackRow = area.removeFromBottom(trackThick);
        area.removeFromBottom(pad);

        auto leftTrack = area.removeFromLeft(trackThick);
        area.removeFromLeft(pad);
        const auto plot = helpers::fitAspectRatio(area, 3.1f);
        xyPad_.setBounds(plot);
        xSlider_.setBounds(plot.getX(), bottomTrackRow.getY(), plot.getWidth(), bottomTrackRow.getHeight());
        ySlider_.setBounds(leftTrack.getX(), plot.getY(), leftTrack.getWidth(), plot.getHeight());
    }

private:
    void setupLinearSlider(juce::Slider& s, juce::Slider::SliderStyle style, params::ParamId id) {
        const auto& meta = store_.getMeta(id);
        s.setSliderStyle(style);
        s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        s.setRange(meta.minValue, meta.maxValue, 0.001);
        s.setDoubleClickReturnValue(true, meta.defaultValue);
        s.onDragStart = [this, id] { store_.beginParameterGesture(id); };
        s.onDragEnd   = [this, id] { store_.endParameterGesture(id); };
        s.onValueChange = [this, &s, id] {
            store_.setBaseValueFromUi(id, static_cast<float>(s.getValue()));
            xyPad_.repaint();
        };
        addAndMakeVisible(s);
    }

    params::ParameterStore& store_;
    FormantXyPad xyPad_;
    IconToggleButton powerBtn_{ KnobIconType::Formant };
    juce::Slider xSlider_, ySlider_;
    juce::Slider shiftSlider_, resSlider_, spreadSlider_, mixSlider_;
    SilkscreenIcon shiftIcon_{ KnobIconType::Transpose }, resIcon_{ KnobIconType::Resonance },
                   spreadIcon_{ KnobIconType::Width }, mixIcon_{ KnobIconType::Level };
};

} // namespace shield::ui
