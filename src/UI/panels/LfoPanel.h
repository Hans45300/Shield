// Fichier : src/UI/panels/LfoPanel.h (lignes 1 à 91)
#pragma once

#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include "UI/items/HoverTooltipOverlay.h"
#include "UI/items/IconChoiceBar.h"
#include "UI/items/IconToggleButton.h"
#include "UI/items/ModSourceBadge.h"
#include "UI/items/ModulationDragOverlay.h"
#include "UI/bindings/ModuleBindings.h"
#include "UI/items/ShapeSelectorBar.h"
#include "UI/items/ShapeView.h"
#include "UI/items/SilkscreenIcon.h"
#include "UI/bindings/UiBindingHelpers.h"
#include "UI/theme/ShieldThemeColors.h"
#include <array>
#include <cmath>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

namespace shield::ui {

class LfoPanel : public juce::Component {
public:
    LfoPanel(params::ParameterStore& store,
             ModulationDragOverlay& dragOverlay,
             LfoBinding binding = LfoBinding::forLfo1())
        : store_(store),
          binding_(binding),
          dragBadge_(dragOverlay, binding_.source, binding_.badgeLabel),
          shapeSelector_(store, binding_.shape),
          shapeView_(store, binding_.shape),
          triggerBar_(store, binding_.triggerMode, buildTriggerItems()),
          rateModeBar_(store, binding_.rateMode, buildRateModeItems()),
          modifierBar_(store, binding_.modifier, buildModifierItems()) {
        addAndMakeVisible(dragBadge_);

        shapeSelector_.onShapeChanged = [this] { shapeView_.repaint(); };
        shapeView_.onParameterChanged = [this] { syncFromStore(); };
        addAndMakeVisible(shapeSelector_);
        addAndMakeVisible(shapeView_);

        auto repaintShape = [this] { shapeView_.repaint(); };

        // 9 modificateurs de forme d'onde
        helpers::setupKnob(*this, store_, bendSlider_,       bendIcon_,       binding_.shape.bend,         { .bipolar = true, .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, foldSlider_,       foldIcon_,       binding_.shape.fold,         { .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, foldOffsetSlider_, foldOffsetIcon_, *binding_.shape.foldOffsetId, { .bipolar = true, .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, shapeParamSlider_, shapeParamIcon_, binding_.shape.shapeParam,   { .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, slewSlider_,       slewIcon_,       binding_.shape.edgeSlew,     { .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, phaseSlider_,      phaseIcon_,      binding_.shape.phaseOffset,  { .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, stretchSlider_,    stretchIcon_,    binding_.shape.phaseStretch, { .onChanged = repaintShape });
        foldSlider_.setSliderStyle(juce::Slider::LinearVertical);
        foldOffsetSlider_.setSliderStyle(juce::Slider::LinearVertical);
        phaseSlider_.setSliderStyle(juce::Slider::LinearHorizontal);
        helpers::setupKnob(*this, store_, skewSlider_,       skewIcon_,       binding_.shape.skew,         { .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, rectifySlider_,    rectifyIcon_,    binding_.shape.rectify,      { .onChanged = repaintShape });

        // Timing & Amplitude
        helpers::setupKnob(*this, store_, rateHzSlider_,     rateIcon_,       binding_.rate,               { .isLog = true,   .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, periodSecSlider_,  rateIcon_,       binding_.periodSec,          { .isLog = true,   .onChanged = repaintShape });
        rateHzSlider_.setSliderStyle(juce::Slider::LinearHorizontal);
        periodSecSlider_.setSliderStyle(juce::Slider::LinearHorizontal);
        helpers::setupKnob(*this, store_, fadeInSlider_,     fadeIcon_,       binding_.fadeIn,             { .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, outSlewSlider_,    outSlewIcon_,    binding_.outputSlew,         { .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, depthSlider_,      depthIcon_,      binding_.depth,              { .onChanged = repaintShape });

        addAndMakeVisible(triggerBar_);

        rateModeBar_.onSelectionChanged = [this] { updateRateControlsVisibility(); };
        addAndMakeVisible(rateModeBar_);
        divisionBox_.addItemList({
            "64 Beats", "32 Beats", "16 Beats", "8 Beats", "4 (Whole)", "2 (Half)",
            "1 (Quarter)", "1/2 (8th)", "1/4 (16th)", "1/8 (32nd)", "1/16 (64th)",
            "1/32", "1/64", "1/128"
        }, 1);
        divisionBox_.onChange = [this] {
            store_.commitBaseValueFromUi(
                binding_.division,
                static_cast<float>(divisionBox_.getSelectedItemIndex()));
        };
        addAndMakeVisible(divisionBox_);
        addAndMakeVisible(modifierBar_);

        bipolarBtn_.setOffIcon(KnobIconType::Unipolar);
        bipolarBtn_.onToggleChanged = [this](bool state) {
            store_.commitBaseValueFromUi(binding_.bipolar, state ? 1.0f : 0.0f);
            shapeView_.repaint();
        };
        addAndMakeVisible(bipolarBtn_);

        oneShotBtn_.onToggleChanged = [this](bool state) {
            store_.commitBaseValueFromUi(binding_.oneShot, state ? 1.0f : 0.0f);
        };
        addAndMakeVisible(oneShotBtn_);

        syncFromStore();
    }

    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        shapeView_.updateFromSnapshot(snap);
        shapeSelector_.updateModulatedIndex(static_cast<int>(snap.modulation.modulatedValues[static_cast<std::size_t>(binding_.shape.shape)]));
        triggerBar_.updateModulatedIndex(static_cast<int>(snap.modulation.modulatedValues[static_cast<std::size_t>(binding_.triggerMode)]));
        rateModeBar_.updateModulatedIndex(static_cast<int>(snap.modulation.modulatedValues[static_cast<std::size_t>(binding_.rateMode)]));
        modifierBar_.updateModulatedIndex(static_cast<int>(snap.modulation.modulatedValues[static_cast<std::size_t>(binding_.modifier)]));
    }

    void syncFromStore() {
        shapeSelector_.repaint();
        shapeView_.repaint();
        triggerBar_.repaint();
        rateModeBar_.repaint();
        modifierBar_.repaint();

        helpers::syncSliderFromStore(store_, bendSlider_,       binding_.shape.bend);
        helpers::syncSliderFromStore(store_, foldSlider_,       binding_.shape.fold);
        helpers::syncSliderFromStore(store_, foldOffsetSlider_, *binding_.shape.foldOffsetId);
        helpers::syncSliderFromStore(store_, shapeParamSlider_, binding_.shape.shapeParam);
        helpers::syncSliderFromStore(store_, slewSlider_,       binding_.shape.edgeSlew);
        helpers::syncSliderFromStore(store_, phaseSlider_,      binding_.shape.phaseOffset);
        helpers::syncSliderFromStore(store_, stretchSlider_,    binding_.shape.phaseStretch);
        helpers::syncSliderFromStore(store_, skewSlider_,       binding_.shape.skew);
        helpers::syncSliderFromStore(store_, rectifySlider_,    binding_.shape.rectify);
        helpers::syncSliderFromStore(store_, depthSlider_,      binding_.depth);

        helpers::syncSliderFromStore(store_, rateHzSlider_,     binding_.rate);
        helpers::syncSliderFromStore(store_, periodSecSlider_,  binding_.periodSec);
        helpers::syncSliderFromStore(store_, fadeInSlider_,     binding_.fadeIn);
        helpers::syncSliderFromStore(store_, outSlewSlider_,    binding_.outputSlew);

        divisionBox_.setSelectedItemIndex(static_cast<int>(store_.getBaseValue(binding_.division)), juce::dontSendNotification);
        bipolarBtn_.setToggleState(store_.getBaseValue(binding_.bipolar) >= 0.5f, juce::dontSendNotification);
        oneShotBtn_.setToggleState(store_.getBaseValue(binding_.oneShot) >= 0.5f, juce::dontSendNotification);

        updateRateControlsVisibility();
    }

    void refreshBadgeState(const mod::ModulationRoutingTable& table) noexcept {
        dragBadge_.setHasActiveRoutes(helpers::hasActiveRoutesForSource(table, binding_.source));
    }

    void refreshModulationState(const mod::ModulationRoutingTable& table) noexcept {
        const std::array<params::ParamId, 12> shapeTargets = {
            binding_.shape.shape, binding_.shape.shapeParam, binding_.shape.edgeSlew,
            binding_.shape.phaseOffset, binding_.shape.phaseStretch, binding_.shape.skew,
            binding_.shape.bend, binding_.shape.fold, binding_.shape.rectify,
            *binding_.shape.foldOffsetId, binding_.depth, binding_.bipolar
        };
        shapeView_.setModulationActive(table.isAnyTargetModulated(shapeTargets));
    }
    void updateModArcs(const std::array<Sample, params::kNumParameters>& modValues) {
        helpers::updateSliderModArc(store_, bendSlider_,       binding_.shape.bend,         modValues);
        helpers::updateSliderModArc(store_, foldSlider_,       binding_.shape.fold,         modValues);
        helpers::updateSliderModArc(store_, foldOffsetSlider_, *binding_.shape.foldOffsetId, modValues);
        helpers::updateSliderModArc(store_, shapeParamSlider_, binding_.shape.shapeParam,   modValues);
        helpers::updateSliderModArc(store_, slewSlider_,       binding_.shape.edgeSlew,     modValues);
        helpers::updateSliderModArc(store_, phaseSlider_,      binding_.shape.phaseOffset,  modValues);
        helpers::updateSliderModArc(store_, stretchSlider_,    binding_.shape.phaseStretch, modValues);
        helpers::updateSliderModArc(store_, skewSlider_,       binding_.shape.skew,         modValues);
        helpers::updateSliderModArc(store_, rectifySlider_,    binding_.shape.rectify,      modValues);
        helpers::updateSliderModArc(store_, rateHzSlider_,     binding_.rate,               modValues);
        helpers::updateSliderModArc(store_, periodSecSlider_,  binding_.periodSec,          modValues);
        helpers::updateSliderModArc(store_, fadeInSlider_,     binding_.fadeIn,             modValues);
        helpers::updateSliderModArc(store_, outSlewSlider_,    binding_.outputSlew,         modValues);
        helpers::updateSliderModArc(store_, depthSlider_,      binding_.depth,              modValues);
    }

    void registerModulationTargets(ModulationDragOverlay& dragOverlay) {
        dragOverlay.registerTarget(shapeSelector_,    binding_.shape.shape);
        dragOverlay.registerTarget(bendSlider_,       binding_.shape.bend);
        dragOverlay.registerTarget(foldSlider_,       binding_.shape.fold);
        dragOverlay.registerTarget(foldOffsetSlider_, *binding_.shape.foldOffsetId);
        dragOverlay.registerTarget(shapeParamSlider_, binding_.shape.shapeParam);
        dragOverlay.registerTarget(slewSlider_,       binding_.shape.edgeSlew);
        dragOverlay.registerTarget(phaseSlider_,      binding_.shape.phaseOffset);
        dragOverlay.registerTarget(stretchSlider_,    binding_.shape.phaseStretch);
        dragOverlay.registerTarget(skewSlider_,       binding_.shape.skew);
        dragOverlay.registerTarget(rectifySlider_,    binding_.shape.rectify);
        dragOverlay.registerTarget(rateHzSlider_,     binding_.rate);
        dragOverlay.registerTarget(periodSecSlider_,  binding_.periodSec);
        dragOverlay.registerTarget(fadeInSlider_,     binding_.fadeIn);
        dragOverlay.registerTarget(outSlewSlider_,    binding_.outputSlew);
        dragOverlay.registerTarget(triggerBar_,       binding_.triggerMode);
        dragOverlay.registerTarget(rateModeBar_,      binding_.rateMode);
        dragOverlay.registerTarget(divisionBox_,      binding_.division);
        dragOverlay.registerTarget(modifierBar_,      binding_.modifier);
        dragOverlay.registerTarget(depthSlider_,      binding_.depth);
    }

    void registerTooltips(HoverTooltipOverlay& overlay, std::function<juce::String(params::ParamId)> fmt) {
        const juce::String badgeTitle(binding_.badgeLabel);
        overlay.registerControl(dragBadge_, ControlHelpInfo{
            .title = badgeTitle + " Modulation Source",
            .valueProvider = [] { return "Drag & Drop"; },
            .actionsHint = "Drag onto any knob or selector to modulate"
        });

        helpers::registerShapeControlsTooltips(
            overlay, shapeSelector_, shapeView_, binding_.shape, *binding_.shape.foldOffsetId, badgeTitle, fmt,
            "\nDepth: " + fmt(binding_.depth));

        overlay.registerControl(triggerBar_, ControlHelpInfo{
            .title = badgeTitle + " Trigger",
            .valueProvider = [this] { return triggerBar_.getHoveredOrSelectedName(); },
            .actionsHint = "Click: Select trigger mode | Mouse Wheel: Cycle",
            .hoverDelaySeconds = 0.55
        });

        overlay.registerControl(rateModeBar_, ControlHelpInfo{
            .title = badgeTitle + " Rate Mode",
            .valueProvider = [this] { return rateModeBar_.getHoveredOrSelectedName(); },
            .actionsHint = "Click: Select Hz / Seconds / Tempo | Mouse Wheel: Cycle",
            .hoverDelaySeconds = 0.55
        });

        helpers::registerSliderTooltip(store_, overlay, bendSlider_,       binding_.shape.bend,         fmt, "Drag: Curve | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, foldSlider_,       binding_.shape.fold,         fmt, "Drag: Wavefold | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, foldOffsetSlider_, *binding_.shape.foldOffsetId, fmt, "Drag: Asymmetric Fold Offset | Double-click: 0%");
        helpers::registerSliderTooltip(store_, overlay, shapeParamSlider_, binding_.shape.shapeParam,   fmt, "Drag: Shape Param | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, slewSlider_,       binding_.shape.edgeSlew,     fmt, "Drag: Edge Slew | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, phaseSlider_,      binding_.shape.phaseOffset,  fmt, "Drag: Phase Offset | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, stretchSlider_,    binding_.shape.phaseStretch, fmt, "Drag: Phase Stretch | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, skewSlider_,       binding_.shape.skew,         fmt, "Drag: Skew Pivot | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, rectifySlider_,    binding_.shape.rectify,      fmt, "Drag: Full-Wave Rectify | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, rateHzSlider_,     binding_.rate,               fmt, "Drag: Frequency (Hz) | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, periodSecSlider_,  binding_.periodSec,          fmt, "Drag: Period (Sec) | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, fadeInSlider_,     binding_.fadeIn,             fmt, "Drag: Fade-In Time | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, outSlewSlider_,    binding_.outputSlew,         fmt, "Drag: Output Smoothing | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, depthSlider_,      binding_.depth,              fmt, "Drag: Output Amplitude | Double-click: 100%");
        helpers::registerSliderTooltip(store_, overlay, bipolarBtn_,       binding_.bipolar,            fmt, "Click: Toggle Bipolar / Unipolar");
        helpers::registerSliderTooltip(store_, overlay, oneShotBtn_,       binding_.oneShot,            fmt, "Click: Toggle Loop / One-Shot");
    }
    void lookAndFeelChanged() override {
        repaint();
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto b = getLocalBounds().toFloat();
        g.setColour(c.panelBg);
        g.fillRoundedRectangle(b, 3.0f);
        g.setColour(c.borderSubtle);
        g.drawRoundedRectangle(b, 3.0f, 1.0f);
    }

    void resized() override {
        const int pad = juce::jmax(2, getHeight() / 42);
        auto area = getLocalBounds().reduced(pad);

        // --- PARTIE DROITE (~35 % de largeur) : Badge + Synchro & Timing ---
        const int rightW = juce::jmax(70, static_cast<int>(area.getWidth() * 0.35f));
        auto rightArea = area.removeFromRight(rightW);
        area.removeFromRight(pad);

        const int headerH = juce::jmax(11, getHeight() / 10);
        auto headerRow = rightArea.removeFromTop(headerH);
        auto badgeArea = headerRow.removeFromLeft(juce::jmin(88, juce::roundToInt(static_cast<float>(headerH) * 2.6f))).reduced(0, 1);
        dragBadge_.setBounds(badgeArea.withSizeKeepingCentre(badgeArea.getWidth(), juce::jmin(24, badgeArea.getHeight())));
        headerRow.removeFromLeft(pad);
        triggerBar_.setBounds(headerRow);

        rightArea.removeFromTop(pad);

        const int flagsH = juce::jmax(10, getHeight() / 11);
        auto flagsRow = rightArea.removeFromTop(flagsH);
        const int flagW = (flagsRow.getWidth() - pad) / 2;
        bipolarBtn_.setBounds(flagsRow.removeFromLeft(flagW));
        oneShotBtn_.setBounds(flagsRow.removeFromRight(flagW));

        rightArea.removeFromTop(pad);

        const int modeH = juce::jmax(10, getHeight() / 11);
        rateModeBar_.setBounds(rightArea.removeFromTop(modeH));

        const bool isTempo = (rateModeBar_.getSelectedIndex() == 2);
        rightArea.removeFromTop(pad);
        const int rateControlH = juce::jmax(10, getHeight() / 11);
        if (isTempo) {
            modifierBar_.setBounds(rightArea.removeFromTop(rateControlH));
            rightArea.removeFromTop(pad);
            divisionBox_.setBounds(rightArea.removeFromTop(rateControlH));
        } else {
            const auto rateBounds = rightArea.removeFromTop(rateControlH);
            rateHzSlider_.setBounds(rateBounds);
            periodSecSlider_.setBounds(rateBounds);
        }

        rightArea.removeFromTop(pad);

        const int timingH = juce::jmax(16, static_cast<int>(getHeight() * 0.20f));
        auto timingRow = rightArea.removeFromBottom(timingH);
        const int kW = timingRow.getWidth() / 3;

        auto placeTimingKnob = [](juce::Rectangle<int> cell, juce::Slider& s, SilkscreenIcon& icon) {
            icon.setBounds(cell.removeFromTop(juce::jmax(8, cell.getHeight() / 4)));
            const int sz = juce::jmin(helpers::knobDiameter(s), cell.getWidth(), cell.getHeight());
            s.setBounds(cell.withSizeKeepingCentre(sz, sz));
        };

        placeTimingKnob(timingRow.removeFromLeft(kW), fadeInSlider_,  fadeIcon_);
        placeTimingKnob(timingRow.removeFromLeft(kW), outSlewSlider_, outSlewIcon_);
        placeTimingKnob(timingRow,                    depthSlider_,   depthIcon_);

        const int knobsH = juce::jmax(26, static_cast<int>(area.getHeight() * 0.25f));
        auto knobsArea = area.removeFromBottom(knobsH);
        const int colW = knobsArea.getWidth() / 6;

        auto placeKnobCol = [&](juce::Slider& s, SilkscreenIcon& icon) {
            auto cell = knobsArea.removeFromLeft(colW);
            icon.setBounds(cell.removeFromTop(juce::jmax(8, cell.getHeight() / 3)));
            const int sz = juce::jmin(helpers::knobDiameter(s), cell.getWidth(), cell.getHeight());
            s.setBounds(cell.withSizeKeepingCentre(sz, sz));
        };

        placeKnobCol(bendSlider_,       bendIcon_);
        placeKnobCol(shapeParamSlider_, shapeParamIcon_);
        placeKnobCol(slewSlider_,       slewIcon_);
        placeKnobCol(stretchSlider_,    stretchIcon_);
        placeKnobCol(skewSlider_,       skewIcon_);
        placeKnobCol(rectifySlider_,    rectifyIcon_);

        area.removeFromBottom(pad);

        helpers::layoutShapeView(area, shapeView_, shapeSelector_, foldSlider_, foldIcon_,
                     foldOffsetSlider_, foldOffsetIcon_, phaseSlider_, phaseIcon_, pad);
        shapeView_.repaint();
    }
private:
    void updateRateControlsVisibility() {
        const int mode = rateModeBar_.getSelectedIndex();
        rateHzSlider_.setVisible(mode == 0);
        periodSecSlider_.setVisible(mode == 1);
        rateIcon_.setVisible(false);

        const bool isTempo = (mode == 2);
        divisionBox_.setVisible(isTempo);
        modifierBar_.setVisible(isTempo);
        resized();
    }

    static std::vector<IconChoiceItem> buildTriggerItems() {
        juce::Path freeP;
        freeP.startNewSubPath(0.1f, 0.5f); freeP.quadraticTo(0.3f, 0.1f, 0.5f, 0.5f);
        freeP.quadraticTo(0.7f, 0.9f, 0.9f, 0.5f);

        juce::Path trigP;
        trigP.startNewSubPath(0.15f, 0.85f); trigP.lineTo(0.15f, 0.15f);
        trigP.startNewSubPath(0.35f, 0.85f); trigP.lineTo(0.85f, 0.2f);

        juce::Path syncP;
        syncP.addCentredArc(0.5f, 0.5f, 0.36f, 0.36f, 0.0f, 0.0f, 6.283f, true);
        syncP.startNewSubPath(0.5f, 0.5f); syncP.lineTo(0.5f, 0.25f);
        syncP.startNewSubPath(0.5f, 0.5f); syncP.lineTo(0.7f, 0.5f);

        return {
            { "Free",       std::move(freeP), true },
            { "Retrigger",  std::move(trigP), true },
            { "Tempo Sync", std::move(syncP), true }
        };
    }

    static std::vector<IconChoiceItem> buildRateModeItems() {
        juce::Path hzP;
        hzP.startNewSubPath(0.1f, 0.5f); hzP.quadraticTo(0.3f, 0.1f, 0.5f, 0.5f);
        hzP.quadraticTo(0.7f, 0.9f, 0.9f, 0.5f);

        juce::Path secP;
        secP.addCentredArc(0.5f, 0.5f, 0.35f, 0.35f, 0.0f, 0.0f, 6.283f, true);
        secP.startNewSubPath(0.5f, 0.25f); secP.lineTo(0.5f, 0.5f); secP.lineTo(0.68f, 0.62f);

        juce::Path noteP;
        noteP.addEllipse(0.25f, 0.62f, 0.25f, 0.22f);
        noteP.startNewSubPath(0.48f, 0.72f); noteP.lineTo(0.48f, 0.15f); noteP.lineTo(0.75f, 0.28f);

        return {
            { "Hz",         std::move(hzP),   true },
            { "Seconds",    std::move(secP),  true },
            { "Tempo Sync", std::move(noteP), true }
        };
    }

    static std::vector<IconChoiceItem> buildModifierItems() {
        juce::Path strP;
        strP.startNewSubPath(0.2f, 0.5f); strP.lineTo(0.8f, 0.5f);

        juce::Path dotP;
        dotP.startNewSubPath(0.15f, 0.5f); dotP.lineTo(0.6f, 0.5f);
        dotP.addEllipse(0.72f, 0.42f, 0.14f, 0.14f);

        juce::Path tripP;
        tripP.startNewSubPath(0.15f, 0.65f); tripP.lineTo(0.15f, 0.35f);
        tripP.lineTo(0.85f, 0.35f); tripP.lineTo(0.85f, 0.65f);
        tripP.startNewSubPath(0.5f, 0.35f); tripP.lineTo(0.5f, 0.65f);

        return {
            { "Straight", std::move(strP),  true },
            { "Dotted",   std::move(dotP),  true },
            { "Triplet",  std::move(tripP), true }
        };
    }

    params::ParameterStore& store_;
    LfoBinding binding_;
    ModSourceBadge dragBadge_;

    ShapeSelectorBar shapeSelector_;
    ShapeView shapeView_;

    juce::Slider bendSlider_, foldSlider_, foldOffsetSlider_, shapeParamSlider_, slewSlider_;
    juce::Slider phaseSlider_, stretchSlider_, skewSlider_, rectifySlider_;

    SilkscreenIcon bendIcon_{ KnobIconType::Bend };
    SilkscreenIcon foldIcon_{ KnobIconType::Fold };
    SilkscreenIcon foldOffsetIcon_{ KnobIconType::FoldOffset };
    SilkscreenIcon shapeParamIcon_{ KnobIconType::ShapeParam };
    SilkscreenIcon slewIcon_{ KnobIconType::Slew };
    SilkscreenIcon phaseIcon_{ KnobIconType::Phase };
    SilkscreenIcon stretchIcon_{ KnobIconType::Stretch };
    SilkscreenIcon skewIcon_{ KnobIconType::Skew };
    SilkscreenIcon rectifyIcon_{ KnobIconType::Rectify };

    IconChoiceBar triggerBar_;
    IconChoiceBar rateModeBar_;
    juce::ComboBox divisionBox_;
    IconChoiceBar modifierBar_;

    class RateSlider : public juce::Slider {
    public:
        void mouseDown(const juce::MouseEvent& event) override {
            popupClick_ = event.mods.isPopupMenu();
            if (!popupClick_) juce::Slider::mouseDown(event);
        }

        void mouseDrag(const juce::MouseEvent& event) override {
            if (!popupClick_) juce::Slider::mouseDrag(event);
        }

        void mouseUp(const juce::MouseEvent& event) override {
            if (!popupClick_) juce::Slider::mouseUp(event);
            popupClick_ = false;
        }

    private:
        bool popupClick_{ false };
    };

    RateSlider rateHzSlider_, periodSecSlider_;
    juce::Slider fadeInSlider_, outSlewSlider_, depthSlider_;
    SilkscreenIcon rateIcon_{ KnobIconType::Phase };
    SilkscreenIcon fadeIcon_{ KnobIconType::Slew };
    SilkscreenIcon outSlewIcon_{ KnobIconType::Bend };
    SilkscreenIcon depthIcon_{ KnobIconType::Width };

    IconToggleButton bipolarBtn_{ KnobIconType::Bipolar };
    IconToggleButton oneShotBtn_{ KnobIconType::OneShot };
};

} // namespace shield::ui
