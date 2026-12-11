#pragma once

#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include "ui/components/HoverTooltipOverlay.h"
#include "ui/components/ModSourceBadge.h"
#include "ui/components/ModulationDragOverlay.h"
#include "ui/components/ShapeParamIds.h"
#include "ui/components/ShapeSelectorBar.h"
#include "ui/components/ShapeView.h"
#include "ui/components/SilkscreenIcon.h"
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class LfoPanel : public juce::Component {
public:
    explicit LfoPanel(params::ParameterStore& store, ModulationDragOverlay& dragOverlay)
        : store_(store),
          shapeSelector_(store, ShapeParamIds::forLfo1()),
          shapeView_(store, ShapeParamIds::forLfo1()),
          dragBadge_(dragOverlay, mod::ModSource::Lfo1, "LFO 1") {
        shapeSelector_.onShapeChanged = [this] { shapeView_.repaint(); };
        shapeView_.onParameterChanged = [this] { syncFromStore(); };
        
        addAndMakeVisible(dragBadge_);

        addAndMakeVisible(shapeSelector_);
        addAndMakeVisible(shapeView_);

        // 8 mini-knobs de forme (identiques à OSC 1 en X / Y)
        setupKnob(bendSlider_,       bendIcon_,       params::ParamId::Lfo1Bend,         true);
        setupKnob(foldSlider_,       foldIcon_,       params::ParamId::Lfo1Fold,         false);
        setupKnob(shapeParamSlider_, shapeParamIcon_, params::ParamId::Lfo1ShapeParam,   false);
        setupKnob(slewSlider_,       slewIcon_,       params::ParamId::Lfo1EdgeSlew,     false);
        setupKnob(phaseSlider_,      phaseIcon_,      params::ParamId::Lfo1PhaseOffset,  false);
        setupKnob(stretchSlider_,    stretchIcon_,    params::ParamId::Lfo1PhaseStretch, false);
        setupKnob(skewSlider_,       skewIcon_,       params::ParamId::Lfo1Skew,         false);
        setupKnob(rectifySlider_,    rectifyIcon_,    params::ParamId::Lfo1Rectify,      false);

        // 3 mini-knobs temporels (Rate Hz, Period Sec, Fade In, Output Slew)
        setupKnob(rateHzSlider_,     rateIcon_,       params::ParamId::Lfo1Rate,         false, 0.35);
        setupKnob(periodSecSlider_,  rateIcon_,       params::ParamId::Lfo1PeriodSec,    false, 0.35);
        setupKnob(fadeInSlider_,     fadeIcon_,       params::ParamId::Lfo1FadeIn,       false, 0.4);
        setupKnob(outSlewSlider_,    outSlewIcon_,    params::ParamId::Lfo1OutputSlew,   false, 0.4);

        // Sélecteurs de synchronisation & rythme
        triggerBox_.addItemList({ "Free", "Retrig", "Playhead" }, 1);
        triggerBox_.onChange = [this] {
            store_.setBaseValue(params::ParamId::Lfo1TriggerMode, static_cast<float>(triggerBox_.getSelectedItemIndex()));
        };
        addAndMakeVisible(triggerBox_);

        rateModeBox_.addItemList({ "Hz", "Sec", "Tempo" }, 1);
        rateModeBox_.onChange = [this] {
            store_.setBaseValue(params::ParamId::Lfo1RateMode, static_cast<float>(rateModeBox_.getSelectedItemIndex()));
            updateRateControlsVisibility();
        };
        addAndMakeVisible(rateModeBox_);

        divisionBox_.addItemList({
            "64 Beats", "32 Beats", "16 Beats", "8 Beats", "4 (Whole)", "2 (Half)",
            "1 (Quarter)", "1/2 (8th)", "1/4 (16th)", "1/8 (32nd)", "1/16 (64th)",
            "1/32", "1/64", "1/128"
        }, 1);
        divisionBox_.onChange = [this] {
            store_.setBaseValue(params::ParamId::Lfo1Division, static_cast<float>(divisionBox_.getSelectedItemIndex()));
        };
        addAndMakeVisible(divisionBox_);

        modifierBox_.addItemList({ "Straight", "Dotted", "Triplet" }, 1);
        modifierBox_.onChange = [this] {
            store_.setBaseValue(params::ParamId::Lfo1Modifier, static_cast<float>(modifierBox_.getSelectedItemIndex()));
        };
        addAndMakeVisible(modifierBox_);

        bipolarBtn_.setButtonText("BI");
        bipolarBtn_.setClickingTogglesState(true);
        bipolarBtn_.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xfff59e0b).withAlpha(0.35f));
        bipolarBtn_.onClick = [this] {
            store_.setBaseValue(params::ParamId::Lfo1Bipolar, bipolarBtn_.getToggleState() ? 1.0f : 0.0f);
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
        shapeSelector_.updateModulatedIndex(
            static_cast<int>(snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::Lfo1Shape)]));
    }

    void syncFromStore() {
        shapeSelector_.repaint();
        shapeView_.repaint();

        bendSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1Bend), juce::dontSendNotification);
        foldSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1Fold), juce::dontSendNotification);
        shapeParamSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1ShapeParam), juce::dontSendNotification);
        slewSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1EdgeSlew), juce::dontSendNotification);
        phaseSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1PhaseOffset), juce::dontSendNotification);
        stretchSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1PhaseStretch), juce::dontSendNotification);
        skewSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1Skew), juce::dontSendNotification);
        rectifySlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1Rectify), juce::dontSendNotification);

        rateHzSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1Rate), juce::dontSendNotification);
        periodSecSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1PeriodSec), juce::dontSendNotification);
        fadeInSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1FadeIn), juce::dontSendNotification);
        outSlewSlider_.setValue(store_.getBaseValue(params::ParamId::Lfo1OutputSlew), juce::dontSendNotification);

        triggerBox_.setSelectedItemIndex(static_cast<int>(store_.getBaseValue(params::ParamId::Lfo1TriggerMode)), juce::dontSendNotification);
        rateModeBox_.setSelectedItemIndex(static_cast<int>(store_.getBaseValue(params::ParamId::Lfo1RateMode)), juce::dontSendNotification);
        divisionBox_.setSelectedItemIndex(static_cast<int>(store_.getBaseValue(params::ParamId::Lfo1Division)), juce::dontSendNotification);
        modifierBox_.setSelectedItemIndex(static_cast<int>(store_.getBaseValue(params::ParamId::Lfo1Modifier)), juce::dontSendNotification);

        bipolarBtn_.setToggleState(store_.getBaseValue(params::ParamId::Lfo1Bipolar) >= 0.5f, juce::dontSendNotification);
        oneShotBtn_.setToggleState(store_.getBaseValue(params::ParamId::Lfo1OneShot) >= 0.5f, juce::dontSendNotification);

        updateRateControlsVisibility();
    }

    void registerModulationTargets(ModulationDragOverlay& dragOverlay) {
        dragOverlay.registerTarget(shapeSelector_,    params::ParamId::Lfo1Shape);
        dragOverlay.registerTarget(bendSlider_,       params::ParamId::Lfo1Bend);
        dragOverlay.registerTarget(foldSlider_,       params::ParamId::Lfo1Fold);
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
        dragOverlay.registerTarget(triggerBox_,       params::ParamId::Lfo1TriggerMode);
        dragOverlay.registerTarget(rateModeBox_,      params::ParamId::Lfo1RateMode);
        dragOverlay.registerTarget(divisionBox_,      params::ParamId::Lfo1Division);
        dragOverlay.registerTarget(modifierBox_,      params::ParamId::Lfo1Modifier);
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

        overlay.registerControl(shapeSelector_, ControlHelpInfo{
            .title = "LFO 1 Waveform / Stochastic",
            .valueProvider = [this] { return shapeSelector_.getHoveredOrSelectedName(); },
            .actionsHint = "Click: Select | Wheel: Cycle (Amber = Stochastic)"
        });

        overlay.registerControl(shapeView_, ControlHelpInfo{
            .title = "LFO 1 Shape (Direct Manipulation)",
            .valueProvider = [fmt] {
                return "Bend: " + fmt(params::ParamId::Lfo1Bend) + " | Fold: " + fmt(params::ParamId::Lfo1Fold) + "\n"
                     + "Phase: " + fmt(params::ParamId::Lfo1PhaseOffset) + " | Stretch: " + fmt(params::ParamId::Lfo1PhaseStretch);
            },
            .actionsHint = "Left: Bend/Fold | Right: Shape/Slew\nShift+Left: Phase/Stretch | Shift+Right: Skew/Rectify"
        });

        reg(bendSlider_,       params::ParamId::Lfo1Bend,         "Drag: Curve | Double-click: Reset");
        reg(foldSlider_,       params::ParamId::Lfo1Fold,         "Drag: Wavefold | Double-click: Reset");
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
    }

    void paint(juce::Graphics& g) override {
        const auto b = getLocalBounds().toFloat();
        g.setColour(juce::Colour(0xff11151c));
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(juce::Colour(0xff232a35));
        g.drawRoundedRectangle(b, 8.0f, 1.0f);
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
        const std::array<params::ParamId, 9> shapeTargets = {
            params::ParamId::Lfo1Shape, params::ParamId::Lfo1ShapeParam, params::ParamId::Lfo1EdgeSlew,
            params::ParamId::Lfo1PhaseOffset, params::ParamId::Lfo1PhaseStretch, params::ParamId::Lfo1Skew,
            params::ParamId::Lfo1Bend, params::ParamId::Lfo1Fold, params::ParamId::Lfo1Rectify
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

        const int comboH = juce::jmax(20, static_cast<int>(timingArea.getHeight() * 0.16f));

        auto topControls = timingArea.removeFromTop(comboH);
        triggerBox_.setBounds(topControls.removeFromLeft(topControls.getWidth() / 2).reduced(1));
        rateModeBox_.setBounds(topControls.reduced(1));

        timingArea.removeFromTop(pad);
        auto midControls = timingArea.removeFromTop(comboH);
        divisionBox_.setBounds(midControls.removeFromLeft(static_cast<int>(midControls.getWidth() * 0.58f)).reduced(1));
        modifierBox_.setBounds(midControls.reduced(1));

        timingArea.removeFromTop(pad);
        const int toggleH = juce::jmax(20, static_cast<int>(timingArea.getHeight() * 0.24f));
        auto togglesRow = timingArea.removeFromBottom(toggleH);
        bipolarBtn_.setBounds(togglesRow.removeFromLeft(togglesRow.getWidth() / 2).reduced(2));
        oneShotBtn_.setBounds(togglesRow.reduced(2));

        timingArea.removeFromBottom(pad);
        const int kW = timingArea.getWidth() / 3;
        auto placeTimingKnob = [](juce::Rectangle<int> cell, juce::Slider& s, SilkscreenIcon& icon) {
            icon.setBounds(cell.removeFromTop(juce::jmax(11, cell.getHeight() / 4)));
            const int sz = juce::jmin(cell.getHeight(), cell.getWidth()) - 2;
            s.setBounds(cell.withSizeKeepingCentre(sz, sz));
        };

        auto rateCell = timingArea.removeFromLeft(kW);
        placeTimingKnob(rateCell, rateHzSlider_, rateIcon_);
        periodSecSlider_.setBounds(rateHzSlider_.getBounds());

        placeTimingKnob(timingArea.removeFromLeft(kW), fadeInSlider_, fadeIcon_);
        placeTimingKnob(timingArea, outSlewSlider_, outSlewIcon_);

        // --- PARTIE GAUCHE : Même architecture compacte que OscillatorPanel ---
        // 1. Rangée unique du bas (~22 % de la hauteur) : 8 mini-knobs en 1 ligne x 8 colonnes
        const int knobsH = juce::jmax(36, static_cast<int>(area.getHeight() * 0.22f));
        auto knobsArea = area.removeFromBottom(knobsH);
        const int colW = knobsArea.getWidth() / 8;

        auto placeKnobCol = [&](juce::Slider& s, SilkscreenIcon& icon) {
            auto cell = knobsArea.removeFromLeft(colW).reduced(1, 0);
            icon.setBounds(cell.removeFromTop(juce::jmax(11, cell.getHeight() / 4)));
            const int sz = juce::jmin(cell.getHeight(), cell.getWidth()) - 2;
            s.setBounds(cell.withSizeKeepingCentre(sz, sz));
        };

        placeKnobCol(bendSlider_,       bendIcon_);
        placeKnobCol(foldSlider_,       foldIcon_);
        placeKnobCol(shapeParamSlider_, shapeParamIcon_);
        placeKnobCol(slewSlider_,       slewIcon_);
        placeKnobCol(phaseSlider_,      phaseIcon_);
        placeKnobCol(stretchSlider_,    stretchIcon_);
        placeKnobCol(skewSlider_,       skewIcon_);
        placeKnobCol(rectifySlider_,    rectifyIcon_);

        area.removeFromBottom(pad);

        // 2. Zone supérieure : Sélecteur adaptatif à droite (~22 % de largeur) + ShapeView à gauche
        const int selectorW = juce::jmax(60, static_cast<int>(area.getWidth() * 0.22f));
        shapeSelector_.setBounds(area.removeFromRight(selectorW));
        area.removeFromRight(pad);
        shapeView_.setBounds(area);
    }

private:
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
        const int mode = rateModeBox_.getSelectedItemIndex();
        rateHzSlider_.setVisible(mode == 0);
        periodSecSlider_.setVisible(mode == 1);
        rateIcon_.setVisible(mode != 2);
        divisionBox_.setEnabled(mode == 2);
        modifierBox_.setEnabled(mode == 2);
    }

    params::ParameterStore& store_;
    ShapeSelectorBar shapeSelector_;
    ShapeView shapeView_;
    ModSourceBadge dragBadge_;

    juce::Slider bendSlider_, foldSlider_, shapeParamSlider_, slewSlider_;
    juce::Slider phaseSlider_, stretchSlider_, skewSlider_, rectifySlider_;

    SilkscreenIcon bendIcon_{ KnobIconType::Bend };
    SilkscreenIcon foldIcon_{ KnobIconType::Fold };
    SilkscreenIcon shapeParamIcon_{ KnobIconType::ShapeParam };
    SilkscreenIcon slewIcon_{ KnobIconType::Slew };
    SilkscreenIcon phaseIcon_{ KnobIconType::Phase };
    SilkscreenIcon stretchIcon_{ KnobIconType::Stretch };
    SilkscreenIcon skewIcon_{ KnobIconType::Skew };
    SilkscreenIcon rectifyIcon_{ KnobIconType::Rectify };

    juce::Slider rateHzSlider_, periodSecSlider_, fadeInSlider_, outSlewSlider_;
    SilkscreenIcon rateIcon_{ KnobIconType::Phase };
    SilkscreenIcon fadeIcon_{ KnobIconType::Bend };
    SilkscreenIcon outSlewIcon_{ KnobIconType::Slew };

    juce::ComboBox triggerBox_;
    juce::ComboBox rateModeBox_;
    juce::ComboBox divisionBox_;
    juce::ComboBox modifierBox_;

    juce::TextButton bipolarBtn_;
    juce::TextButton oneShotBtn_;
};

} // namespace shield::ui
