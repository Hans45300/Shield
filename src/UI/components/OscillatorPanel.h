#pragma once

#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include "ui/components/HoverTooltipOverlay.h"
#include "ui/components/ModulationDragOverlay.h"
#include "ui/components/ShapeParamIds.h"
#include "ui/components/ShapeSelectorBar.h"
#include "ui/components/ShapeView.h"
#include "ui/components/SilkscreenIcon.h"
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class OscillatorPanel : public juce::Component {
public:
    OscillatorPanel(params::ParameterStore& store,
                    ShapeParamIds ids = ShapeParamIds::forOsc1(),
                    juce::String title = "OSC 1")
        : store_(store),
          ids_(ids),
          title_(std::move(title)),
          shapeSelector_(store, ids),
          shapeView_(store, ids) {
        shapeSelector_.onShapeChanged = [this] { shapeView_.repaint(); };
        shapeView_.onParameterChanged = [this] { syncFromStore(); };
        addAndMakeVisible(shapeSelector_);
        addAndMakeVisible(shapeView_);

        // 8 mini-knobs de forme (X = Gauche, Y = Droite)
        setupKnob(bendSlider_,       bendIcon_,       ids_.bend,         true);
        setupKnob(foldSlider_,       foldIcon_,       ids_.fold,         false);
        setupKnob(shapeParamSlider_, shapeParamIcon_, ids_.shapeParam,   false);
        setupKnob(slewSlider_,       slewIcon_,       ids_.edgeSlew,     false);
        setupKnob(phaseSlider_,      phaseIcon_,      ids_.phaseOffset,  false);
        setupKnob(stretchSlider_,    stretchIcon_,    ids_.phaseStretch, false);
        setupKnob(skewSlider_,       skewIcon_,       ids_.skew,         false);
        setupKnob(rectifySlider_,    rectifyIcon_,    ids_.rectify,      false);

        syncFromStore();
    }

    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        shapeView_.updateFromSnapshot(snap);
        shapeSelector_.updateModulatedIndex(static_cast<int>(snap.modulation.modulatedValues[static_cast<std::size_t>(ids_.shape)]));
    }

    void syncFromStore() {
        shapeSelector_.repaint();
        shapeView_.repaint();

        bendSlider_.setValue(store_.getBaseValue(ids_.bend), juce::dontSendNotification);
        foldSlider_.setValue(store_.getBaseValue(ids_.fold), juce::dontSendNotification);
        shapeParamSlider_.setValue(store_.getBaseValue(ids_.shapeParam), juce::dontSendNotification);
        slewSlider_.setValue(store_.getBaseValue(ids_.edgeSlew), juce::dontSendNotification);
        phaseSlider_.setValue(store_.getBaseValue(ids_.phaseOffset), juce::dontSendNotification);
        stretchSlider_.setValue(store_.getBaseValue(ids_.phaseStretch), juce::dontSendNotification);
        skewSlider_.setValue(store_.getBaseValue(ids_.skew), juce::dontSendNotification);
        rectifySlider_.setValue(store_.getBaseValue(ids_.rectify), juce::dontSendNotification);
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

        updateKnob(bendSlider_,       ids_.bend);
        updateKnob(foldSlider_,       ids_.fold);
        updateKnob(shapeParamSlider_, ids_.shapeParam);
        updateKnob(slewSlider_,       ids_.edgeSlew);
        updateKnob(phaseSlider_,      ids_.phaseOffset);
        updateKnob(stretchSlider_,    ids_.phaseStretch);
        updateKnob(skewSlider_,       ids_.skew);
        updateKnob(rectifySlider_,    ids_.rectify);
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
            .title = title_ + " Base Shape",
            .valueProvider = [this] { return shapeSelector_.getHoveredOrSelectedName(); },
            .actionsHint = "Click: Select Shape | Mouse Wheel: Cycle"
        });

        overlay.registerControl(shapeView_, ControlHelpInfo{
            .title = title_ + " Shape (Direct Manipulation)",
            .valueProvider = [this, fmt] {
                return "Bend: "        + fmt(ids_.bend)         + "\n"
                     + "Fold: "        + fmt(ids_.fold)         + "\n"
                     + "Shape Param: " + fmt(ids_.shapeParam)   + "\n"
                     + "Edge Slew: "   + fmt(ids_.edgeSlew)     + "\n"
                     + "Phase: "       + fmt(ids_.phaseOffset)  + "\n"
                     + "Stretch: "     + fmt(ids_.phaseStretch) + "\n"
                     + "Skew: "        + fmt(ids_.skew)         + "\n"
                     + "Rectify: "     + fmt(ids_.rectify);
            },
            .actionsHint = "Left Drag (X/Y): Bend / Fold\nRight Drag (X/Y): Shape / Slew (Click: Reset)\nShift+Left (X/Y): Phase / Stretch\nShift+Right (X/Y): Skew / Rectify"
        });

        reg(bendSlider_,       ids_.bend,         "Drag: Curve | Double-click: Reset");
        reg(foldSlider_,       ids_.fold,         "Drag: Wavefold | Double-click: Reset");
        reg(shapeParamSlider_, ids_.shapeParam,   "Drag: Shape Param | Double-click: Reset");
        reg(slewSlider_,       ids_.edgeSlew,     "Drag: Edge Slew | Double-click: Reset");
        reg(phaseSlider_,      ids_.phaseOffset,  "Drag: Phase Offset | Double-click: Reset");
        reg(stretchSlider_,    ids_.phaseStretch, "Drag: Phase Stretch | Double-click: Reset");
        reg(skewSlider_,       ids_.skew,         "Drag: Skew Pivot | Double-click: Reset");
        reg(rectifySlider_,    ids_.rectify,      "Drag: Full-Wave Rectify | Double-click: Reset");
    }

    void registerModulationTargets(ModulationDragOverlay& dragOverlay) {
        dragOverlay.registerTarget(bendSlider_,       ids_.bend);
        dragOverlay.registerTarget(foldSlider_,       ids_.fold);
        dragOverlay.registerTarget(shapeParamSlider_, ids_.shapeParam);
        dragOverlay.registerTarget(slewSlider_,       ids_.edgeSlew);
        dragOverlay.registerTarget(phaseSlider_,      ids_.phaseOffset);
        dragOverlay.registerTarget(stretchSlider_,    ids_.phaseStretch);
        dragOverlay.registerTarget(skewSlider_,       ids_.skew);
        dragOverlay.registerTarget(rectifySlider_,    ids_.rectify);
        dragOverlay.registerTarget(shapeSelector_, ids_.shape);
    }

    void paint(juce::Graphics& g) override {
        const auto b = getLocalBounds().toFloat();
        g.setColour(juce::Colour(0xff11151c));
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(juce::Colour(0xff232a35));
        g.drawRoundedRectangle(b, 8.0f, 1.0f);

        g.setColour(juce::Colour(0xff38bdf8));
        g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
        g.drawText(title_, 10, 4, 80, 16, juce::Justification::centredLeft);
    }

    void resized() override {
        const int pad = juce::jmax(4, getHeight() / 36);
        auto area = getLocalBounds().reduced(pad);
        area.removeFromTop(juce::jmax(16, getHeight() / 12)); // Espace pour le titre "OSC 1"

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
        const int selectorW = juce::jmax(56, static_cast<int>(area.getWidth() * 0.22f));
        shapeSelector_.setBounds(area.removeFromRight(selectorW));
        area.removeFromRight(pad);
        shapeView_.setBounds(area);
    }

    void refreshModulationState(const mod::ModulationRoutingTable& table) noexcept {
        const std::array<params::ParamId, 9> shapeTargets = {
            ids_.shape, ids_.shapeParam, ids_.edgeSlew, ids_.phaseOffset,
            ids_.phaseStretch, ids_.skew, ids_.bend, ids_.fold, ids_.rectify
        };
        shapeView_.setModulationActive(table.isAnyTargetModulated(shapeTargets));
    }

private:
    void setupKnob(juce::Slider& s, SilkscreenIcon& icon, params::ParamId id, bool bipolar) {
        const auto& meta = store_.getMeta(id);
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        s.setRange(meta.minValue, meta.maxValue, 0.001);
        s.setDoubleClickReturnValue(true, meta.defaultValue);
        s.getProperties().set("bipolar", bipolar);
        s.onValueChange = [this, &s, id] {
            store_.setBaseValue(id, static_cast<float>(s.getValue()));
            shapeView_.repaint();
        };
        addAndMakeVisible(s);
        addAndMakeVisible(icon);
    }

    params::ParameterStore& store_;
    ShapeParamIds ids_;
    juce::String title_;

    ShapeSelectorBar shapeSelector_;
    ShapeView shapeView_;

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
};

} // namespace shield::ui
