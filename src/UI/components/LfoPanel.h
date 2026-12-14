#pragma once

#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include "ui/components/HoverTooltipOverlay.h"
#include "ui/components/IconChoiceBar.h"
#include "ui/components/ModSourceBadge.h"
#include "ui/components/ModulationDragOverlay.h"
#include "ui/components/ShapeParamIds.h"
#include "ui/components/ShapeSelectorBar.h"
#include "ui/components/ShapeView.h"
#include "ui/components/SilkscreenIcon.h"
#include <array>
#include <cmath>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

namespace shield::ui {

class LfoPanel : public juce::Component {
public:
    LfoPanel(params::ParameterStore& store, ModulationDragOverlay& dragOverlay)
        : store_(store),
          dragBadge_(dragOverlay, mod::ModSource::Lfo1, "LFO 1"),
          shapeSelector_(store, ShapeParamIds::forLfo1()),
          shapeView_(store, ShapeParamIds::forLfo1()),
          triggerBar_(store, params::ParamId::Lfo1TriggerMode, buildTriggerItems()),
          rateModeBar_(store, params::ParamId::Lfo1RateMode, buildRateModeItems()),
          modifierBar_(store, params::ParamId::Lfo1Modifier, buildModifierItems()) {
        addAndMakeVisible(dragBadge_);

        shapeSelector_.onShapeChanged = [this] { shapeView_.repaint(); };
        shapeView_.onParameterChanged = [this] { syncFromStore(); };
        addAndMakeVisible(shapeSelector_);
        addAndMakeVisible(shapeView_);

        // 8 mini-knobs de forme (X = Gauche, Y = Droite)
        setupKnob(bendSlider_,       bendIcon_,       params::ParamId::Lfo1Bend,         true);
        setupKnob(foldSlider_,       foldIcon_,       params::ParamId::Lfo1Fold,         false);
        setupKnob(foldOffsetSlider_, foldOffsetIcon_, params::ParamId::Lfo1FoldOffset,   false);
        setupKnob(shapeParamSlider_, shapeParamIcon_, params::ParamId::Lfo1ShapeParam,   false);
        setupKnob(slewSlider_,       slewIcon_,       params::ParamId::Lfo1EdgeSlew,     false);
        setupKnob(phaseSlider_,      phaseIcon_,      params::ParamId::Lfo1PhaseOffset,  false);
        setupKnob(stretchSlider_,    stretchIcon_,    params::ParamId::Lfo1PhaseStretch, false);
        setupKnob(skewSlider_,       skewIcon_,       params::ParamId::Lfo1Skew,         false);
        setupKnob(rectifySlider_,    rectifyIcon_,    params::ParamId::Lfo1Rectify,      false);

        // Mini-knobs temporels (Rate Hz, Period Sec, Fade In, Output Slew)
        setupKnob(rateHzSlider_,     rateIcon_,       params::ParamId::Lfo1Rate,         false, 0.35);
        setupKnob(periodSecSlider_,  rateIcon_,       params::ParamId::Lfo1PeriodSec,    false, 0.35);
        setupKnob(fadeInSlider_,     fadeIcon_,       params::ParamId::Lfo1FadeIn,       false, 0.4);
        setupKnob(outSlewSlider_,    outSlewIcon_,    params::ParamId::Lfo1OutputSlew,   false, 0.4);
        setupKnob(depthSlider_,      depthIcon_,      params::ParamId::Lfo1Depth,        false);

        addAndMakeVisible(triggerBar_);

        rateModeBar_.onSelectionChanged = [this] { updateRateControlsVisibility(); };
        addAndMakeVisible(rateModeBar_);

        divisionBox_.addItemList({
            "64 Beats", "32 Beats", "16 Beats", "8 Beats", "4 (Whole)", "2 (Half)",
            "1 (Quarter)", "1/2 (8th)", "1/4 (16th)", "1/8 (32nd)", "1/16 (64th)",
            "1/32", "1/64", "1/128"
        }, 1);
        divisionBox_.onChange = [this] {
            store_.setBaseValue(params::ParamId::Lfo1Division, static_cast<float>(divisionBox_.getSelectedItemIndex()));
        };
        addAndMakeVisible(divisionBox_);
        addAndMakeVisible(modifierBar_);

        bipolarBtn_.setButtonText("BI");
        bipolarBtn_.setClickingTogglesState(true);
        bipolarBtn_.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xfff59e0b).withAlpha(0.35f));
        bipolarBtn_.onClick = [this] {
            store_.setBaseValue(params::ParamId::Lfo1Bipolar, bipolarBtn_.getToggleState() ? 1.0f : 0.0f);
            shapeView_.repaint();
        };
        addAndMakeVisible(bipolarBtn_);

        oneShotBtn_.setButtonText("1-SHOT");
        oneShotBtn_.setClickingTogglesState(true);
        oneShotBtn_.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xfff59e0b).withAlpha(0.35f));
        oneShotBtn_.onClick = [this] {
            store_.setBaseValue(params::ParamId::Lfo1OneShot, oneShotBtn_.getToggleState() ? 1.0f : 0.0f);
        };
        addAndMakeVisible(oneShotBtn_);

        syncFromStore();
    }
    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        shapeView_.updateFromSnapshot(snap);
        shapeSelector_.updateModulatedIndex(static_cast<int>(snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::Lfo1Shape)]));
        triggerBar_.updateModulatedIndex(static_cast<int>(snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::Lfo1TriggerMode)]));
        rateModeBar_.updateModulatedIndex(static_cast<int>(snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::Lfo1RateMode)]));
        modifierBar_.updateModulatedIndex(static_cast<int>(snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::Lfo1Modifier)]));
    }

    void syncFromStore() {
        shapeSelector_.repaint();
        shapeView_.repaint();
        triggerBar_.repaint();
        rateModeBar_.repaint();
        modifierBar_.repaint();

        bendSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1Bend), juce::dontSendNotification);
        foldSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1Fold), juce::dontSendNotification);
        foldOffsetSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1FoldOffset), juce::dontSendNotification);
        shapeParamSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1ShapeParam), juce::dontSendNotification);
        slewSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1EdgeSlew), juce::dontSendNotification);
        phaseSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1PhaseOffset), juce::dontSendNotification);
        stretchSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1PhaseStretch), juce::dontSendNotification);
        skewSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1Skew), juce::dontSendNotification);
        rectifySlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1Rectify), juce::dontSendNotification);
        depthSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1Depth), juce::dontSendNotification);

        rateHzSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1Rate), juce::dontSendNotification);
        periodSecSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1PeriodSec), juce::dontSendNotification);
        fadeInSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1FadeIn), juce::dontSendNotification);
        outSlewSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1OutputSlew), juce::dontSendNotification);

        divisionBox_.setSelectedItemIndex(static_cast<int>(store_.getBaseValue(params::ParamId::Lfo1Division)), juce::dontSendNotification);
        bipolarBtn_.setToggleState(store_.getBaseValue(params::ParamId::Lfo1Bipolar) >= 0.5f, juce::dontSendNotification);
        oneShotBtn_.setToggleState(store_.getBaseValue(params::ParamId::Lfo1OneShot) >= 0.5f, juce::dontSendNotification);

        updateRateControlsVisibility();
    }

    void refreshBadgeState(const mod::ModulationRoutingTable& table) noexcept {
        bool active = false;
        const std::size_t limit = table.highWaterMark();
        for (std::size_t i = 0; i < limit; ++i) {
            const auto s = table.getSlot(i);
            if (s.enabled && s.source == mod::ModSource::Lfo1) {
                active = true;
                break;
            }
        }
        dragBadge_.setHasActiveRoutes(active);
    }

    void refreshModulationState(const mod::ModulationRoutingTable& table) noexcept {
        const std::array<params::ParamId, 11> shapeTargets = {
            params::ParamId::Lfo1Shape, params::ParamId::Lfo1ShapeParam, params::ParamId::Lfo1EdgeSlew,
            params::ParamId::Lfo1PhaseOffset, params::ParamId::Lfo1PhaseStretch, params::ParamId::Lfo1Skew,
            params::ParamId::Lfo1Bend, params::ParamId::Lfo1Fold, params::ParamId::Lfo1Rectify,
            params::ParamId::Lfo1FoldOffset, params::ParamId::Lfo1Bipolar
        };
        shapeView_.setModulationActive(table.isAnyTargetModulated(shapeTargets));
    }

    void updateModArcs(const std::array<Sample, params::kNumParameters>& modValues) {
        auto updateKnob = [&](juce::Slider& slider, params::ParamId id) {
            const float baseVal = store_.getBaseValue(id);
            const float modVal  = modValues[static_cast<std::size_t>(id)];
            const float normOffset = static_cast<float>(
                slider.valueToProportionOfLength(modVal) - slider.valueToProportionOfLength(baseVal));

            const float prevOffset = static_cast<float>(slider.getProperties().getWithDefault("modOffset", 0.0f));
            if (std::abs(normOffset - prevOffset) > 0.001f) {
                slider.getProperties().set("modOffset", normOffset);
                slider.repaint();
            }
        };

        updateKnob(bendSlider_,       params::ParamId::Lfo1Bend);
        updateKnob(foldSlider_,       params::ParamId::Lfo1Fold);
        updateKnob(foldOffsetSlider_, params::ParamId::Lfo1FoldOffset);
        updateKnob(shapeParamSlider_, params::ParamId::Lfo1ShapeParam);
        updateKnob(slewSlider_,       params::ParamId::Lfo1EdgeSlew);
        updateKnob(phaseSlider_,      params::ParamId::Lfo1PhaseOffset);
        updateKnob(stretchSlider_,    params::ParamId::Lfo1PhaseStretch);
        updateKnob(skewSlider_,       params::ParamId::Lfo1Skew);
        updateKnob(rectifySlider_,    params::ParamId::Lfo1Rectify);
        updateKnob(rateHzSlider_,     params::ParamId::Lfo1Rate);
        updateKnob(periodSecSlider_,  params::ParamId::Lfo1PeriodSec);
        updateKnob(fadeInSlider_,     params::ParamId::Lfo1FadeIn);
        updateKnob(outSlewSlider_,    params::ParamId::Lfo1OutputSlew);
        updateKnob(depthSlider_,       params::ParamId::Lfo1Depth);
    }
    void registerModulationTargets(ModulationDragOverlay& dragOverlay) {
        dragOverlay.registerTarget(shapeSelector_,    params::ParamId::Lfo1Shape);
        dragOverlay.registerTarget(bendSlider_,       params::ParamId::Lfo1Bend);
        dragOverlay.registerTarget(foldSlider_,       params::ParamId::Lfo1Fold);
        dragOverlay.registerTarget(foldOffsetSlider_, params::ParamId::Lfo1FoldOffset);
        dragOverlay.registerTarget(shapeParamSlider_, params::ParamId::Lfo1ShapeParam);
        dragOverlay.registerTarget(slewSlider_,       params::ParamId::Lfo1EdgeSlew);
        dragOverlay.registerTarget(phaseSlider_,      params::ParamId::Lfo1PhaseOffset);
        dragOverlay.registerTarget(stretchSlider_,    params::ParamId::Lfo1PhaseStretch);
        dragOverlay.registerTarget(skewSlider_,       params::ParamId::Lfo1Skew);
        dragOverlay.registerTarget(rectifySlider_,    params::ParamId::Lfo1Rectify);
        dragOverlay.registerTarget(rateHzSlider_,     params::ParamId::Lfo1Rate);
        dragOverlay.registerTarget(periodSecSlider_,  params::ParamId::Lfo1PeriodSec);
        dragOverlay.registerTarget(fadeInSlider_,     params::ParamId::Lfo1FadeIn);
        dragOverlay.registerTarget(outSlewSlider_,    params::ParamId::Lfo1OutputSlew);
        dragOverlay.registerTarget(triggerBar_,       params::ParamId::Lfo1TriggerMode);
        dragOverlay.registerTarget(rateModeBar_,      params::ParamId::Lfo1RateMode);
        dragOverlay.registerTarget(divisionBox_,      params::ParamId::Lfo1Division);
        dragOverlay.registerTarget(modifierBar_,      params::ParamId::Lfo1Modifier);
        dragOverlay.registerTarget(depthSlider_,       params::ParamId::Lfo1Depth);
    }

    void registerTooltips(HoverTooltipOverlay& overlay, std::function<juce::String(params::ParamId)> fmt) {
        auto reg = [&](juce::Component& comp, params::ParamId id, const juce::String& hint) {
            const auto& meta = store_.getMeta(id);
            overlay.registerControl(comp, ControlHelpInfo{
                .title = juce::String(meta.displayName.data(), meta.displayName.size()),
                .valueProvider = [fmt, id] { return fmt(id); },
                .actionsHint = hint
            });
        };

        overlay.registerControl(dragBadge_, ControlHelpInfo{
            .title = "LFO 1 Modulation Source",
            .valueProvider = [] { return "Drag & Drop"; },
            .actionsHint = "Drag onto any knob or selector to modulate"
        });

        overlay.registerControl(triggerBar_, ControlHelpInfo{
            .title = "LFO 1 Trigger Mode",
            .valueProvider = [this] { return triggerBar_.getHoveredOrSelectedName(); },
            .actionsHint = "Click: Select (Free / Retrig / Playhead) | Wheel: Cycle"
        });

        overlay.registerControl(rateModeBar_, ControlHelpInfo{
            .title = "LFO 1 Rate Mode",
            .valueProvider = [this] { return rateModeBar_.getHoveredOrSelectedName(); },
            .actionsHint = "Click: Select (Hz / Seconds / Tempo Sync) | Wheel: Cycle"
        });

        overlay.registerControl(modifierBar_, ControlHelpInfo{
            .title = "LFO 1 Tempo Modifier",
            .valueProvider = [this] { return modifierBar_.getHoveredOrSelectedName(); },
            .actionsHint = "Click: Select (Straight / Dotted / Triplet) | Wheel: Cycle"
        });

        overlay.registerControl(shapeSelector_, ControlHelpInfo{
            .title = "LFO 1 Waveform / Stochastic",
            .valueProvider = [this] { return shapeSelector_.getHoveredOrSelectedName(); },
            .actionsHint = "Click: Select | Wheel: Cycle (Amber = Stochastic)"
        });

        overlay.registerControl(shapeView_, ControlHelpInfo{
            .title = "LFO 1 Shape (Direct Manipulation)",
            .valueProvider = [fmt] {
                return "Bend: "        + fmt(params::ParamId::Lfo1Bend)         + "\n"
                     + "Fold: "        + fmt(params::ParamId::Lfo1Fold)         + "\n"
                     + "Fold Offset: " + fmt(params::ParamId::Lfo1FoldOffset)   + "\n"
                     + "Shape Param: " + fmt(params::ParamId::Lfo1ShapeParam)   + "\n"
                     + "Edge Slew: "   + fmt(params::ParamId::Lfo1EdgeSlew)     + "\n"
                     + "Phase: "       + fmt(params::ParamId::Lfo1PhaseOffset)  + "\n"
                     + "Stretch: "     + fmt(params::ParamId::Lfo1PhaseStretch) + "\n"
                     + "Skew: "        + fmt(params::ParamId::Lfo1Skew)         + "\n"
                     + "Rectify: "     + fmt(params::ParamId::Lfo1Rectify)      + "\n"
                     + "Depth: "       + fmt(params::ParamId::Lfo1Depth);
            },
            .actionsHint = "Left Drag (X/Y): Bend / Fold\nRight Drag (X/Y): Shape / Slew (Click: Reset)\nShift+Left (X/Y): Phase / Stretch\nShift+Right (X/Y): Skew / Rectify"
        });

        reg(bendSlider_,       params::ParamId::Lfo1Bend,         "Drag: Curve | Double-click: Reset");
        reg(foldSlider_,       params::ParamId::Lfo1Fold,         "Drag: Wavefold | Double-click: Reset");
        reg(foldOffsetSlider_, params::ParamId::Lfo1FoldOffset,   "Drag: Fold Offset | Double-click: Reset");
        reg(shapeParamSlider_, params::ParamId::Lfo1ShapeParam,   "Drag: Shape Param | Double-click: Reset");
        reg(slewSlider_,       params::ParamId::Lfo1EdgeSlew,     "Drag: Edge Slew | Double-click: Reset");
        reg(phaseSlider_,      params::ParamId::Lfo1PhaseOffset,  "Drag: Phase Offset | Double-click: Reset");
        reg(stretchSlider_,    params::ParamId::Lfo1PhaseStretch, "Drag: Phase Stretch | Double-click: Reset");
        reg(skewSlider_,       params::ParamId::Lfo1Skew,         "Drag: Skew Pivot | Double-click: Reset");
        reg(rectifySlider_,    params::ParamId::Lfo1Rectify,      "Drag: Full-Wave Rectify | Double-click: Reset");
        reg(rateHzSlider_,     params::ParamId::Lfo1Rate,         "Drag: Frequency (Hz) | Double-click: Reset");
        reg(periodSecSlider_,  params::ParamId::Lfo1PeriodSec,    "Drag: Cycle Period (s) | Double-click: Reset");
        reg(fadeInSlider_,     params::ParamId::Lfo1FadeIn,       "Drag: Fade-In Time | Double-click: Reset");
        reg(outSlewSlider_,    params::ParamId::Lfo1OutputSlew,   "Drag: Output Smoothing | Double-click: Reset");
        reg(depthSlider_,      params::ParamId::Lfo1Depth,        "Drag: Depth | Double-click: Reset");
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto b = getLocalBounds().toFloat();
        g.setColour(c.panelBg);
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(c.borderSubtle);
        g.drawRoundedRectangle(b, 8.0f, 1.0f);
    }

    void resized() override {
        const int pad = juce::jmax(4, getHeight() / 36);
        auto area = getLocalBounds().reduced(pad);

        // Bandeau d'en-tête pour la pastille glissable LFO 1
        const int headerH = juce::jmax(20, getHeight() / 10);
        auto headerArea = area.removeFromTop(headerH);
        dragBadge_.setBounds(headerArea.removeFromLeft(juce::jmax(68, headerH * 3)).reduced(0, 1));
        area.removeFromTop(pad);

        // --- PARTIE DROITE (~32 % de largeur) : Contrôles temporels & synchro ---
        const int timingW = juce::jmax(150, static_cast<int>(area.getWidth() * 0.32f));
        auto timingArea = area.removeFromRight(timingW);
        area.removeFromRight(pad * 2);

        const int barH = juce::jmax(22, static_cast<int>(timingArea.getHeight() * 0.17f));

        // Ligne 1 : Trigger (Free / Retrig / Playhead) + RateMode (Hz / Sec / Tempo)
        auto topControls = timingArea.removeFromTop(barH);
        triggerBar_.setBounds(topControls.removeFromLeft(topControls.getWidth() / 2).reduced(1));
        rateModeBar_.setBounds(topControls.reduced(1));

        timingArea.removeFromTop(pad);

        // Ligne 2 : DivisionBox + ModifierBar (uniquement visible en mode Tempo)
        auto midControls = timingArea.removeFromTop(barH);
        divisionBox_.setBounds(midControls.removeFromLeft(static_cast<int>(midControls.getWidth() * 0.56f)).reduced(1));
        modifierBar_.setBounds(midControls.reduced(1));

        // Ligne du bas : Toggles BI / 1-SHOT
        const int toggleH = juce::jmax(20, static_cast<int>(timingArea.getHeight() * 0.24f));
        auto togglesRow = timingArea.removeFromBottom(toggleH);
        bipolarBtn_.setBounds(togglesRow.removeFromLeft(togglesRow.getWidth() / 2).reduced(2));
        oneShotBtn_.setBounds(togglesRow.reduced(2));

        timingArea.removeFromBottom(pad);

        // Knobs temporels (Rate/Period si non-Tempo, FadeIn, OutSlew, Depth/Amplitude)
        const bool isTempo = (rateModeBar_.getSelectedIndex() == 2);
        const int numTimingCols = isTempo ? 3 : 4;
        const int kW = timingArea.getWidth() / numTimingCols;

        auto placeTimingKnob = [](juce::Rectangle<int> cell, juce::Slider& s, SilkscreenIcon& icon) {
            icon.setBounds(cell.removeFromTop(juce::jmax(11, cell.getHeight() / 4)));
            const int sz = juce::jlimit(18, 28, juce::jmin(cell.getHeight(), cell.getWidth()) - 2);
            s.setBounds(cell.withSizeKeepingCentre(sz, sz));
        };

        if (!isTempo) {
            auto rateCell = timingArea.removeFromLeft(kW);
            placeTimingKnob(rateCell, rateHzSlider_, rateIcon_);
            periodSecSlider_.setBounds(rateHzSlider_.getBounds());
        }

        placeTimingKnob(timingArea.removeFromLeft(kW), fadeInSlider_, fadeIcon_);
        placeTimingKnob(timingArea.removeFromLeft(kW), outSlewSlider_, outSlewIcon_);
        placeTimingKnob(timingArea,                    depthSlider_,   depthIcon_);

        // --- PARTIE GAUCHE : Forme d'onde & 9 modificateurs ---
        const int knobsH = juce::jmax(36, static_cast<int>(area.getHeight() * 0.22f));
        auto knobsArea = area.removeFromBottom(knobsH);
        const int colW = knobsArea.getWidth() / 9;

        auto placeKnobCol = [&](juce::Slider& s, SilkscreenIcon& icon) {
            auto cell = knobsArea.removeFromLeft(colW).reduced(1, 0);
            icon.setBounds(cell.removeFromTop(juce::jmax(11, cell.getHeight() / 4)));
            const int sz = juce::jmin(cell.getHeight(), cell.getWidth()) - 2;
            s.setBounds(cell.withSizeKeepingCentre(sz, sz));
        };

        placeKnobCol(bendSlider_,       bendIcon_);
        placeKnobCol(foldSlider_,       foldIcon_);
        placeKnobCol(foldOffsetSlider_, foldOffsetIcon_);
        placeKnobCol(shapeParamSlider_, shapeParamIcon_);
        placeKnobCol(slewSlider_,       slewIcon_);
        placeKnobCol(phaseSlider_,      phaseIcon_);
        placeKnobCol(stretchSlider_,    stretchIcon_);
        placeKnobCol(skewSlider_,       skewIcon_);
        placeKnobCol(rectifySlider_,    rectifyIcon_);

        area.removeFromBottom(pad);

        const int selectorW = juce::jmax(76, static_cast<int>(area.getWidth() * 0.29f));
        shapeSelector_.setBounds(area.removeFromRight(selectorW));
        area.removeFromRight(pad);
        shapeView_.setBounds(area);
    }

private:
    static std::vector<IconChoiceItem> buildTriggerItems() {
        juce::Path freeP;
        freeP.startNewSubPath(0.0f, 0.5f);
        freeP.cubicTo(0.25f, 0.0f, 0.25f, 0.0f, 0.5f, 0.5f);
        freeP.cubicTo(0.75f, 1.0f, 0.75f, 1.0f, 1.0f, 0.5f);

        juce::Path retrigP;
        retrigP.startNewSubPath(0.15f, 0.15f); retrigP.lineTo(0.15f, 0.85f);
        retrigP.startNewSubPath(0.3f, 0.5f);   retrigP.lineTo(0.9f, 0.5f);
        retrigP.startNewSubPath(0.65f, 0.25f); retrigP.lineTo(0.9f, 0.5f); retrigP.lineTo(0.65f, 0.75f);

        juce::Path syncP;
        syncP.addEllipse(0.15f, 0.15f, 0.7f, 0.7f);
        syncP.startNewSubPath(0.5f, 0.28f); syncP.lineTo(0.5f, 0.52f); syncP.lineTo(0.7f, 0.52f);

        return {
            { "Free",     std::move(freeP),   true },
            { "Retrig",   std::move(retrigP), true },
            { "Playhead", std::move(syncP),   true }
        };
    }

    static std::vector<IconChoiceItem> buildRateModeItems() {
        juce::Path hzP;
        hzP.startNewSubPath(0.0f, 0.5f);
        hzP.lineTo(0.2f, 0.15f); hzP.lineTo(0.4f, 0.85f);
        hzP.lineTo(0.6f, 0.15f); hzP.lineTo(0.8f, 0.85f); hzP.lineTo(1.0f, 0.5f);

        juce::Path secP;
        secP.startNewSubPath(0.2f, 0.15f); secP.lineTo(0.8f, 0.15f);
        secP.lineTo(0.2f, 0.85f);          secP.lineTo(0.8f, 0.85f); secP.closeSubPath();

        juce::Path tempoP;
        tempoP.addEllipse(0.2f, 0.6f, 0.28f, 0.25f);
        tempoP.startNewSubPath(0.48f, 0.72f); tempoP.lineTo(0.48f, 0.15f); tempoP.lineTo(0.8f, 0.28f);

        return {
            { "Hz",         std::move(hzP),    true },
            { "Seconds",    std::move(secP),   true },
            { "Tempo Sync", std::move(tempoP), true }
        };
    }

    static std::vector<IconChoiceItem> buildModifierItems() {
        juce::Path straightP;
        straightP.addEllipse(0.28f, 0.6f, 0.3f, 0.25f);
        straightP.startNewSubPath(0.58f, 0.72f); straightP.lineTo(0.58f, 0.15f);

        juce::Path dottedP;
        dottedP.addEllipse(0.2f, 0.6f, 0.3f, 0.25f);
        dottedP.startNewSubPath(0.5f, 0.72f); dottedP.lineTo(0.5f, 0.15f);
        dottedP.addEllipse(0.7f, 0.68f, 0.14f, 0.14f);

        juce::Path tripletP;
        tripletP.startNewSubPath(0.15f, 0.35f); tripletP.lineTo(0.15f, 0.2f);
        tripletP.lineTo(0.85f, 0.2f);           tripletP.lineTo(0.85f, 0.35f);
        tripletP.addEllipse(0.15f, 0.65f, 0.2f, 0.18f);
        tripletP.addEllipse(0.42f, 0.65f, 0.2f, 0.18f);
        tripletP.addEllipse(0.68f, 0.65f, 0.2f, 0.18f);

        return {
            { "Straight", std::move(straightP), true },
            { "Dotted",   std::move(dottedP),   true },
            { "Triplet",  std::move(tripletP),  true }
        };
    }

    void setupKnob(juce::Slider& s, SilkscreenIcon& icon, params::ParamId id, bool bipolar, double skew = 1.0) {
        const auto& meta = store_.getMeta(id);
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        s.setRange(meta.minValue, meta.maxValue, 0.001);
        s.setDoubleClickReturnValue(true, meta.defaultValue);
        s.getProperties().set("bipolar", bipolar);
        if (skew != 1.0) {
            s.setSkewFactor(skew);
        }
        s.onValueChange = [this, &s, id] {
            store_.setBaseValue(id, static_cast<float>(s.getValue()));
            shapeView_.repaint();
        };
        addAndMakeVisible(s);
        addAndMakeVisible(icon);
    }

    void updateRateControlsVisibility() {
        const int mode     = rateModeBar_.getSelectedIndex();
        const bool isHz    = (mode == 0);
        const bool isSec   = (mode == 1);
        const bool isTempo = (mode == 2);

        rateHzSlider_.setVisible(isHz);
        periodSecSlider_.setVisible(isSec);
        rateIcon_.setVisible(!isTempo);

        divisionBox_.setVisible(isTempo);
        modifierBar_.setVisible(isTempo);
        resized();
    }

    params::ParameterStore& store_;
    ModSourceBadge dragBadge_;
    ShapeSelectorBar shapeSelector_;
    ShapeView shapeView_;

    juce::Slider bendSlider_, foldSlider_, foldOffsetSlider_, shapeParamSlider_, slewSlider_;
    juce::Slider phaseSlider_, stretchSlider_, skewSlider_, rectifySlider_, depthSlider_;

    SilkscreenIcon bendIcon_{ KnobIconType::Bend };
    SilkscreenIcon foldIcon_{ KnobIconType::Fold };
    SilkscreenIcon shapeParamIcon_{ KnobIconType::ShapeParam };
    SilkscreenIcon slewIcon_{ KnobIconType::Slew };
    SilkscreenIcon phaseIcon_{ KnobIconType::Phase };
    SilkscreenIcon stretchIcon_{ KnobIconType::Stretch };
    SilkscreenIcon skewIcon_{ KnobIconType::Skew };
    SilkscreenIcon rectifyIcon_{ KnobIconType::Rectify };
    SilkscreenIcon foldOffsetIcon_{ KnobIconType::FoldOffset };
    SilkscreenIcon depthIcon_{ KnobIconType::Width };

    juce::Slider rateHzSlider_, periodSecSlider_, fadeInSlider_, outSlewSlider_;
    SilkscreenIcon rateIcon_{ KnobIconType::Phase };
    SilkscreenIcon fadeIcon_{ KnobIconType::Bend };
    SilkscreenIcon outSlewIcon_{ KnobIconType::Slew };

    IconChoiceBar triggerBar_;
    IconChoiceBar rateModeBar_;
    juce::ComboBox divisionBox_;
    IconChoiceBar modifierBar_;

    juce::TextButton bipolarBtn_;
    juce::TextButton oneShotBtn_;
};

} // namespace shield::ui
