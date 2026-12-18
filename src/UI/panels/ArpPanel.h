#pragma once

#include "modulation/ModulationTypes.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include "UI/bindings/UiBindingHelpers.h"
#include "UI/items/HoverTooltipOverlay.h"
#include "UI/items/IconChoiceBar.h"
#include "UI/items/IconToggleButton.h"
#include "UI/items/ModulationDragOverlay.h"
#include "UI/items/SilkscreenIcon.h"
#include "UI/theme/ShieldThemeColors.h"
#include <array>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

namespace shield::ui {

class ArpPanel : public juce::Component {
public:
    explicit ArpPanel(params::ParameterStore& store)
        : store_(store), modBar_(store, params::ParamId::ArpModifier, buildModifierItems()) {
        powerBtn_.onToggleChanged = [this](bool on) {
            store_.commitBaseValueFromUi(params::ParamId::ArpEnabled, on ? 1.0f : 0.0f);
            repaint();
        };
        addAndMakeVisible(powerBtn_);

        latchBtn_.onToggleChanged = [this](bool on) {
            store_.commitBaseValueFromUi(params::ParamId::ArpLatch, on ? 1.0f : 0.0f);
        };
        addAndMakeVisible(latchBtn_);
        addAndMakeVisible(modBar_);

        setupChoiceBox(patternBox_, params::ParamId::ArpPattern,
            { "Up", "Down", "Up/Dn", "Dn/Up", "Conv", "Div", "Rand", "Played", "Chord" });
        setupChoiceBox(velBox_, params::ParamId::ArpVelocityMode,
            { "Played", "Accent", "Ramp+", "Ramp-" });

        helpers::setupKnob(*this, store_, rateSlider_, rateIcon_, params::ParamId::ArpDivision, { .interval = 1.0 });
        helpers::setupKnob(*this, store_, octSlider_,  octIcon_,  params::ParamId::ArpOctaves,  { .interval = 1.0 });
        helpers::setupKnob(*this, store_, gateSlider_, gateIcon_, params::ParamId::ArpGate);
        helpers::setupKnob(*this, store_, swingSlider_,swingIcon_,params::ParamId::ArpSwing);
        syncFromStore();
    }

    void updateFromSnapshot(const params::EngineSnapshots&) noexcept {}

    void syncFromStore() {
        powerBtn_.setToggleState(store_.getBaseValue(params::ParamId::ArpEnabled) >= 0.5f, juce::dontSendNotification);
        latchBtn_.setToggleState(store_.getBaseValue(params::ParamId::ArpLatch) >= 0.5f, juce::dontSendNotification);
        modBar_.repaint();
        patternBox_.setSelectedId(static_cast<int>(std::round(store_.getBaseValue(params::ParamId::ArpPattern))) + 1, juce::dontSendNotification);
        velBox_.setSelectedId(static_cast<int>(std::round(store_.getBaseValue(params::ParamId::ArpVelocityMode))) + 1, juce::dontSendNotification);
        helpers::syncSliderFromStore(store_, rateSlider_,  params::ParamId::ArpDivision);
        helpers::syncSliderFromStore(store_, octSlider_,   params::ParamId::ArpOctaves);
        helpers::syncSliderFromStore(store_, gateSlider_,  params::ParamId::ArpGate);
        helpers::syncSliderFromStore(store_, swingSlider_, params::ParamId::ArpSwing);
        repaint();
    }

    void refreshModulationState(const mod::ModulationRoutingTable&) noexcept {}

    void updateModArcs(const std::array<Sample, params::kNumParameters>& m) {
        helpers::updateSliderModArc(store_, rateSlider_,  params::ParamId::ArpDivision, m);
        helpers::updateSliderModArc(store_, octSlider_,   params::ParamId::ArpOctaves,  m);
        helpers::updateSliderModArc(store_, gateSlider_,  params::ParamId::ArpGate,     m);
        helpers::updateSliderModArc(store_, swingSlider_, params::ParamId::ArpSwing,    m);
    }
    void registerModulationTargets(ModulationDragOverlay& o) {
        o.registerTarget(powerBtn_,   params::ParamId::ArpEnabled);
        o.registerTarget(latchBtn_,   params::ParamId::ArpLatch);
        o.registerTarget(rateSlider_, params::ParamId::ArpDivision);
        o.registerTarget(octSlider_,  params::ParamId::ArpOctaves);
        o.registerTarget(gateSlider_, params::ParamId::ArpGate);
        o.registerTarget(swingSlider_,params::ParamId::ArpSwing);
    }

    void registerTooltips(HoverTooltipOverlay& o, std::function<juce::String(params::ParamId)> fmt) {
        helpers::registerSliderTooltip(store_, o, powerBtn_,    params::ParamId::ArpEnabled,  fmt, "Click: Toggle Arpeggiator");
        helpers::registerSliderTooltip(store_, o, latchBtn_,    params::ParamId::ArpLatch,    fmt, "Click: Latch / Hold Notes");
        o.registerControl(modBar_, { "Arp Timing Modifier", [this] { return modBar_.getHoveredOrSelectedName(); }, "Click: Straight / Dotted / Triplet" });
        helpers::registerSliderTooltip(store_, o, rateSlider_,  params::ParamId::ArpDivision, fmt, "Drag: Arp Step Division (1/1 .. 1/32)");
        helpers::registerSliderTooltip(store_, o, octSlider_,   params::ParamId::ArpOctaves,  fmt, "Drag: Octave Range (1 .. 4)");
        helpers::registerSliderTooltip(store_, o, gateSlider_,  params::ParamId::ArpGate,     fmt, "Drag: Note Gate Length");
        helpers::registerSliderTooltip(store_, o, swingSlider_, params::ParamId::ArpSwing,    fmt, "Drag: Groove Swing Amount");
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const bool enabled = powerBtn_.getToggleState();
        const float titleFont = juce::jlimit(9.5f, 16.0f, static_cast<float>(getHeight()) * 0.085f);
        const auto b = getLocalBounds().toFloat();
        g.setColour(c.panelBg);
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(enabled ? c.borderMid : c.borderSubtle);
        g.drawRoundedRectangle(b, 8.0f, 1.0f);

        const int pad = juce::jmax(3, getHeight() / 32);
        const int headerH = juce::jmax(16, getHeight() / 7);
        g.setColour(enabled ? c.accentCyan : c.textMuted);
        g.setFont(juce::FontOptions(titleFont, juce::Font::bold));
        g.drawText("ARP", pad + headerH + 4, pad, 44, headerH, juce::Justification::centredLeft);
    }

    void resized() override {
        const int pad = juce::jmax(3, getHeight() / 32);
        auto area = getLocalBounds().reduced(pad);

        const int headerH = juce::jmax(16, getHeight() / 7);
        auto header = area.removeFromTop(headerH);
        powerBtn_.setBounds(header.removeFromLeft(headerH).reduced(1));
        modBar_.setBounds(header.removeFromRight(juce::jmin(54, header.getWidth() / 3)));
        header.removeFromRight(3);
        latchBtn_.setBounds(header.removeFromRight(headerH).reduced(1));
        area.removeFromTop(pad);

        const int comboH = juce::jmax(16, getHeight() / 7);
        auto comboRow = area.removeFromTop(comboH);
        const int halfW = (comboRow.getWidth() - pad) / 2;
        patternBox_.setBounds(comboRow.removeFromLeft(halfW));
        comboRow.removeFromLeft(pad);
        velBox_.setBounds(comboRow);
        area.removeFromTop(pad);

        const int colW = area.getWidth() / 4;
        auto placeKnob = [&](juce::Slider& s, SilkscreenIcon& icon) {
            auto cell = area.removeFromLeft(colW).reduced(1, 0);
            icon.setBounds(cell.removeFromTop(juce::jmax(9, cell.getHeight() / 4)));
            const int sz = helpers::knobDiameter(s, true);
            s.setBounds(cell.withSizeKeepingCentre(sz, sz));
        };
        placeKnob(rateSlider_,  rateIcon_);
        placeKnob(octSlider_,   octIcon_);
        placeKnob(gateSlider_,  gateIcon_);
        placeKnob(swingSlider_, swingIcon_);
    }

private:
    void setupChoiceBox(juce::ComboBox& box, params::ParamId id, const juce::StringArray& items) {
        box.addItemList(items, 1);
        box.onChange = [this, &box, id] {
            if (box.getSelectedId() > 0) {
                store_.commitBaseValueFromUi(id, static_cast<float>(box.getSelectedId() - 1));
            }
        };
        addAndMakeVisible(box);
    }

    static std::vector<IconChoiceItem> buildModifierItems() {
        juce::Path s; s.startNewSubPath(0.2f, 0.5f); s.lineTo(0.8f, 0.5f);
        juce::Path d; d.startNewSubPath(0.15f, 0.5f); d.lineTo(0.62f, 0.5f); d.addEllipse(0.74f, 0.42f, 0.16f, 0.16f);
        juce::Path t; t.startNewSubPath(0.15f, 0.25f); t.lineTo(0.85f, 0.25f); t.startNewSubPath(0.5f, 0.25f); t.lineTo(0.5f, 0.85f);
        return { { "Straight", std::move(s), false }, { "Dotted", std::move(d), false }, { "Triplet", std::move(t), false } };
    }

    params::ParameterStore& store_;
    IconToggleButton powerBtn_{ KnobIconType::Arp }, latchBtn_{ KnobIconType::EnvHold };
    IconChoiceBar modBar_;
    juce::ComboBox patternBox_, velBox_;
    juce::Slider rateSlider_, octSlider_, gateSlider_, swingSlider_;
    SilkscreenIcon rateIcon_{ KnobIconType::Stretch }, octIcon_{ KnobIconType::Transpose },
                   gateIcon_{ KnobIconType::EnvHold }, swingIcon_{ KnobIconType::Skew };
};

} // namespace shield::ui
