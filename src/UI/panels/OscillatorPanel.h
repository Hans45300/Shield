#pragma once

#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include "UI/items/HoverTooltipOverlay.h"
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

namespace shield::ui {

class OscillatorPanel : public juce::Component {
public:
    OscillatorPanel(params::ParameterStore& store,
                    OscillatorBinding binding = OscillatorBinding::forOsc1())
        : store_(store),
          binding_(binding),
          shapeSelector_(store, binding_.shape),
          shapeView_(store, binding_.shape) {
        shapeSelector_.onShapeChanged = [this] { shapeView_.repaint(); };
        shapeView_.onParameterChanged = [this] { syncFromStore(); };
        addAndMakeVisible(shapeSelector_);
        addAndMakeVisible(shapeView_);

        auto repaintShape = [this] { shapeView_.repaint(); };

        // 9 mini-knobs de déformation d'onde
        helpers::setupKnob(*this, store_, bendSlider_,       bendIcon_,       binding_.shape.bend,         { .bipolar = true, .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, foldSlider_,       foldIcon_,       binding_.shape.fold,         { .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, foldOffsetSlider_, foldOffsetIcon_, binding_.foldOffset,         { .bipolar = true, .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, shapeParamSlider_, shapeParamIcon_, binding_.shape.shapeParam,   { .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, slewSlider_,       slewIcon_,       binding_.shape.edgeSlew,     { .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, phaseSlider_,      phaseIcon_,      binding_.shape.phaseOffset,  { .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, stretchSlider_,    stretchIcon_,    binding_.shape.phaseStretch, { .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, skewSlider_,       skewIcon_,       binding_.shape.skew,         { .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, rectifySlider_,    rectifyIcon_,    binding_.shape.rectify,      { .onChanged = repaintShape });

        // Groupe Pitch (Transpose + Tune)
        helpers::setupKnob(*this, store_, transposeSlider_, transposeIcon_, binding_.pitchSemis, { .bipolar = true, .interval = 1.0 });
        helpers::setupKnob(*this, store_, tuneSlider_,      tuneIcon_,      binding_.pitchCents, { .bipolar = true, .interval = 0.5 });

        // Groupe Unison (Voices + Detune + Harmonize)
        helpers::setupKnob(*this, store_, unisonVoicesSlider_, unisonVoicesIcon_, binding_.unisonVoices,    { .interval = 1.0 });
        helpers::setupKnob(*this, store_, unisonDetuneSlider_, unisonDetuneIcon_, binding_.unisonDetune,    { .interval = 0.001 });
        helpers::setupKnob(*this, store_, unisonHarmSlider_,   unisonHarmIcon_,   binding_.unisonHarmonize, { .interval = 0.001 });
        helpers::setupKnob(*this, store_, unisonSpreadSlider_, unisonSpreadIcon_, binding_.unisonSpread,    { .interval = 0.001 });

        syncFromStore();
    }

    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        shapeView_.updateFromSnapshot(snap);
        shapeSelector_.updateModulatedIndex(static_cast<int>(snap.modulation.modulatedValues[static_cast<std::size_t>(binding_.shape.shape)]));
    }

    void syncFromStore() {
        shapeSelector_.repaint();
        shapeView_.repaint();

        helpers::syncSliderFromStore(store_, bendSlider_,         binding_.shape.bend);
        helpers::syncSliderFromStore(store_, foldSlider_,         binding_.shape.fold);
        helpers::syncSliderFromStore(store_, foldOffsetSlider_,   binding_.foldOffset);
        helpers::syncSliderFromStore(store_, shapeParamSlider_,   binding_.shape.shapeParam);
        helpers::syncSliderFromStore(store_, slewSlider_,         binding_.shape.edgeSlew);
        helpers::syncSliderFromStore(store_, phaseSlider_,        binding_.shape.phaseOffset);
        helpers::syncSliderFromStore(store_, stretchSlider_,      binding_.shape.phaseStretch);
        helpers::syncSliderFromStore(store_, skewSlider_,         binding_.shape.skew);
        helpers::syncSliderFromStore(store_, rectifySlider_,      binding_.shape.rectify);

        helpers::syncSliderFromStore(store_, transposeSlider_,    binding_.pitchSemis);
        helpers::syncSliderFromStore(store_, tuneSlider_,         binding_.pitchCents);
        helpers::syncSliderFromStore(store_, unisonVoicesSlider_, binding_.unisonVoices);
        helpers::syncSliderFromStore(store_, unisonDetuneSlider_, binding_.unisonDetune);
        helpers::syncSliderFromStore(store_, unisonHarmSlider_,   binding_.unisonHarmonize);
        helpers::syncSliderFromStore(store_, unisonSpreadSlider_,   binding_.unisonSpread);
    }

    void refreshModulationState(const mod::ModulationRoutingTable& table) noexcept {
        const std::array<params::ParamId, 10> shapeTargets = {
            binding_.shape.shape, binding_.shape.shapeParam, binding_.shape.edgeSlew, binding_.shape.phaseOffset,
            binding_.shape.phaseStretch, binding_.shape.skew, binding_.shape.bend, binding_.shape.fold,
            binding_.shape.rectify, binding_.foldOffset
        };
        shapeView_.setModulationActive(table.isAnyTargetModulated(shapeTargets));
    }

    void updateModArcs(const std::array<Sample, params::kNumParameters>& modValues) {
        helpers::updateSliderModArc(store_, bendSlider_,         binding_.shape.bend,         modValues);
        helpers::updateSliderModArc(store_, foldSlider_,         binding_.shape.fold,         modValues);
        helpers::updateSliderModArc(store_, foldOffsetSlider_,   binding_.foldOffset,         modValues);
        helpers::updateSliderModArc(store_, shapeParamSlider_,   binding_.shape.shapeParam,   modValues);
        helpers::updateSliderModArc(store_, slewSlider_,         binding_.shape.edgeSlew,     modValues);
        helpers::updateSliderModArc(store_, phaseSlider_,        binding_.shape.phaseOffset,  modValues);
        helpers::updateSliderModArc(store_, stretchSlider_,      binding_.shape.phaseStretch, modValues);
        helpers::updateSliderModArc(store_, skewSlider_,         binding_.shape.skew,         modValues);
        helpers::updateSliderModArc(store_, rectifySlider_,      binding_.shape.rectify,      modValues);

        helpers::updateSliderModArc(store_, transposeSlider_,    binding_.pitchSemis,         modValues);
        helpers::updateSliderModArc(store_, tuneSlider_,         binding_.pitchCents,         modValues);
        helpers::updateSliderModArc(store_, unisonVoicesSlider_, binding_.unisonVoices,       modValues);
        helpers::updateSliderModArc(store_, unisonDetuneSlider_, binding_.unisonDetune,       modValues);
        helpers::updateSliderModArc(store_, unisonHarmSlider_,   binding_.unisonHarmonize,    modValues);
        helpers::updateSliderModArc(store_, unisonSpreadSlider_, binding_.unisonSpread,       modValues);
    }

    void registerTooltips(HoverTooltipOverlay& overlay, std::function<juce::String(params::ParamId)> fmt) {
        const juce::String titleStr(binding_.title);

        overlay.registerControl(shapeSelector_, ControlHelpInfo{
            .title = titleStr + " Base Shape",
            .valueProvider = [this] { return shapeSelector_.getHoveredOrSelectedName(); },
            .actionsHint = "Click: Select Shape | Mouse Wheel: Cycle"
        });

        overlay.registerControl(shapeView_, ControlHelpInfo{
            .title = titleStr + " Shape (Direct Manipulation)",
            .valueProvider = [this, fmt] {
                return "Bend: "        + fmt(binding_.shape.bend)         + "\n"
                     + "Fold: "        + fmt(binding_.shape.fold)         + " (Ofs: " + fmt(binding_.foldOffset) + ")\n"
                     + "Shape Param: " + fmt(binding_.shape.shapeParam)   + "\n"
                     + "Edge Slew: "   + fmt(binding_.shape.edgeSlew)     + "\n"
                     + "Phase: "       + fmt(binding_.shape.phaseOffset)  + "\n"
                     + "Stretch: "     + fmt(binding_.shape.phaseStretch) + "\n"
                     + "Skew: "        + fmt(binding_.shape.skew)         + "\n"
                     + "Rectify: "     + fmt(binding_.shape.rectify)      + "\n"
                     + "Level: "       + fmt(binding_.level)              + "\n"
                     + "Pan: "         + fmt(binding_.pan)                + "\n";
            },
            .actionsHint = "Left Drag (X/Y): Bend / Fold\nRight Drag (X/Y): Shape / Slew (Click: Reset)\nShift+Left (X/Y): Phase / Stretch\nShift+Right (X/Y): Skew / Rectify"
        });

        helpers::registerSliderTooltip(store_, overlay, bendSlider_,         binding_.shape.bend,         fmt, "Drag: Curve | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, foldSlider_,         binding_.shape.fold,         fmt, "Drag: Wavefold | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, foldOffsetSlider_,   binding_.foldOffset,         fmt, "Drag: Asymmetric Fold Offset | Double-click: 0%");
        helpers::registerSliderTooltip(store_, overlay, shapeParamSlider_,   binding_.shape.shapeParam,   fmt, "Drag: Shape Param | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, slewSlider_,         binding_.shape.edgeSlew,     fmt, "Drag: Edge Slew | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, phaseSlider_,        binding_.shape.phaseOffset,  fmt, "Drag: Phase Offset | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, stretchSlider_,      binding_.shape.phaseStretch, fmt, "Drag: Phase Stretch | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, skewSlider_,         binding_.shape.skew,         fmt, "Drag: Skew Pivot | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, rectifySlider_,      binding_.shape.rectify,      fmt, "Drag: Full-Wave Rectify | Double-click: Reset");

        helpers::registerSliderTooltip(store_, overlay, transposeSlider_,    binding_.pitchSemis,         fmt, "Drag: Transpose (Semitones) | Double-click: 0 st");
        helpers::registerSliderTooltip(store_, overlay, tuneSlider_,         binding_.pitchCents,         fmt, "Drag: Fine Tune (Cents) | Double-click: 0 ct");
        helpers::registerSliderTooltip(store_, overlay, unisonVoicesSlider_, binding_.unisonVoices,       fmt, "Drag: Unison Voices (1..8) | Double-click: 1");
        helpers::registerSliderTooltip(store_, overlay, unisonDetuneSlider_, binding_.unisonDetune,       fmt, "Drag: Unison Stereo Detune | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, unisonHarmSlider_,   binding_.unisonHarmonize,    fmt, "Drag: Unison Harmonic Spread | Double-click: 0%");
        helpers::registerSliderTooltip(store_, overlay, unisonSpreadSlider_, binding_.unisonSpread,       fmt, "Drag: Unison Stereo Spread | Double-click: 0%");
    }

    void registerModulationTargets(ModulationDragOverlay& dragOverlay) {
        dragOverlay.registerTarget(shapeSelector_,      binding_.shape.shape);
        dragOverlay.registerTarget(bendSlider_,         binding_.shape.bend);
        dragOverlay.registerTarget(foldSlider_,         binding_.shape.fold);
        dragOverlay.registerTarget(foldOffsetSlider_,   binding_.foldOffset);
        dragOverlay.registerTarget(shapeParamSlider_,   binding_.shape.shapeParam);
        dragOverlay.registerTarget(slewSlider_,         binding_.shape.edgeSlew);
        dragOverlay.registerTarget(phaseSlider_,        binding_.shape.phaseOffset);
        dragOverlay.registerTarget(stretchSlider_,      binding_.shape.phaseStretch);
        dragOverlay.registerTarget(skewSlider_,         binding_.shape.skew);
        dragOverlay.registerTarget(rectifySlider_,      binding_.shape.rectify);

        dragOverlay.registerTarget(transposeSlider_,    binding_.pitchSemis);
        dragOverlay.registerTarget(tuneSlider_,         binding_.pitchCents);
        dragOverlay.registerTarget(unisonVoicesSlider_, binding_.unisonVoices);
        dragOverlay.registerTarget(unisonDetuneSlider_, binding_.unisonDetune);
        dragOverlay.registerTarget(unisonHarmSlider_,   binding_.unisonHarmonize);
        dragOverlay.registerTarget(unisonSpreadSlider_,  binding_.unisonSpread);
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

        const float titleFont = juce::jlimit(10.0f, 20.0f, static_cast<float>(getHeight()) * 0.048f);
        g.setColour(c.accentCyan);
        g.setFont(juce::FontOptions(titleFont, juce::Font::bold));
        g.drawText(binding_.title, 10, 4, 120, juce::jmax(16, getHeight() / 12), juce::Justification::centredLeft);

        auto drawGroupBox = [&](juce::Rectangle<int> box, const juce::String& label) {
            if (box.isEmpty()) return;
            g.setColour(c.subPanelBg);
            g.fillRoundedRectangle(box.toFloat(), 2.0f);
            g.setColour(c.borderSubtle);
            g.drawRoundedRectangle(box.toFloat(), 2.0f, 1.0f);

            const float grpFont = juce::jlimit(8.0f, 15.0f, static_cast<float>(box.getHeight()) * 0.12f);
            g.setColour(c.textMuted);
            g.setFont(juce::FontOptions(grpFont, juce::Font::bold));
            g.drawText(label, box.getX() + 5, box.getY() + 2, box.getWidth() - 10, juce::jmax(11, box.getHeight() / 6), juce::Justification::centredLeft);
        };

        drawGroupBox(pitchGroupBounds_, "PITCH");
        drawGroupBox(unisonGroupBounds_, "UNISON");
    }

    void resized() override {
        const int pad = juce::jmax(4, getHeight() / 36);
        auto area = getLocalBounds().reduced(pad);
        area.removeFromTop(juce::jmax(16, getHeight() / 12));

        const int rightW = juce::jmax(112, static_cast<int>(area.getWidth() * 0.30f));
        auto rightArea = area.removeFromRight(rightW);
        area.removeFromRight(pad * 2);

        const int halfH = (rightArea.getHeight() - pad) / 2;
        pitchGroupBounds_ = rightArea.removeFromTop(halfH);
        rightArea.removeFromTop(pad);
        unisonGroupBounds_ = rightArea;

        auto placeGroupCell = [](juce::Rectangle<int> cell, juce::Slider& s, SilkscreenIcon& icon) {
            icon.setBounds(cell.removeFromTop(juce::jmax(11, cell.getHeight() / 4)));
            const int sz = helpers::knobDiameter(s);
            s.setBounds(cell.withSizeKeepingCentre(sz, sz));
        };

        auto pitchInner = pitchGroupBounds_.withTrimmedTop(juce::jmax(13, halfH / 6)).reduced(2, 2);
        const int pitchColW = pitchInner.getWidth() / 4;
        placeGroupCell(pitchInner.removeFromLeft(pitchColW), transposeSlider_, transposeIcon_);
        placeGroupCell(pitchInner.removeFromLeft(pitchColW), tuneSlider_,      tuneIcon_);

        auto unisonInner = unisonGroupBounds_.withTrimmedTop(juce::jmax(13, halfH / 6)).reduced(2, 2);
        const int uniColW = unisonInner.getWidth() / 4;
        placeGroupCell(unisonInner.removeFromLeft(uniColW), unisonVoicesSlider_, unisonVoicesIcon_);
        placeGroupCell(unisonInner.removeFromLeft(uniColW), unisonDetuneSlider_, unisonDetuneIcon_);
        placeGroupCell(unisonInner.removeFromLeft(uniColW), unisonHarmSlider_, unisonHarmIcon_);
        placeGroupCell(unisonInner,                         unisonSpreadSlider_,   unisonSpreadIcon_);

        const int knobsH = juce::jmax(34, static_cast<int>(area.getHeight() * 0.22f));
        auto knobsArea = area.removeFromBottom(knobsH);
        const int colW = knobsArea.getWidth() / 9;

        auto placeKnobCol = [&](juce::Slider& s, SilkscreenIcon& icon) {
            auto cell = knobsArea.removeFromLeft(colW);
            icon.setBounds(cell.removeFromTop(juce::jmax(11, cell.getHeight() / 3)));
            const int sz = helpers::knobDiameter(s);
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

        const int selectorW = juce::jlimit(64, 140, static_cast<int>(area.getWidth() * 0.19f));
        shapeSelector_.setBounds(area.removeFromRight(selectorW));
        area.removeFromRight(pad);
        const int viewW = juce::jmin(area.getWidth(), juce::roundToInt(static_cast<float>(area.getHeight()) * 1.6f));
        const int viewH = juce::jmin(area.getHeight(), juce::roundToInt(static_cast<float>(viewW) / 1.6f));
        shapeView_.setBounds(area.withSizeKeepingCentre(viewW, viewH));
    }

private:

    params::ParameterStore& store_;
    OscillatorBinding binding_;

    ShapeSelectorBar shapeSelector_;
    ShapeView shapeView_;

    juce::Slider bendSlider_, foldSlider_, foldOffsetSlider_, shapeParamSlider_, slewSlider_;
    juce::Slider phaseSlider_, stretchSlider_, skewSlider_, rectifySlider_;
    juce::Slider unisonVoicesSlider_, unisonDetuneSlider_, unisonHarmSlider_, unisonSpreadSlider_;
    juce::Slider transposeSlider_, tuneSlider_;

    SilkscreenIcon bendIcon_{ KnobIconType::Bend };
    SilkscreenIcon foldIcon_{ KnobIconType::Fold };
    SilkscreenIcon foldOffsetIcon_{ KnobIconType::FoldOffset };
    SilkscreenIcon shapeParamIcon_{ KnobIconType::ShapeParam };
    SilkscreenIcon slewIcon_{ KnobIconType::Slew };
    SilkscreenIcon phaseIcon_{ KnobIconType::Phase };
    SilkscreenIcon stretchIcon_{ KnobIconType::Stretch };
    SilkscreenIcon skewIcon_{ KnobIconType::Skew };
    SilkscreenIcon rectifyIcon_{ KnobIconType::Rectify };

    SilkscreenIcon transposeIcon_{ KnobIconType::Transpose };
    SilkscreenIcon tuneIcon_{ KnobIconType::Tune };

    SilkscreenIcon unisonVoicesIcon_{ KnobIconType::UnisonVoices };
    SilkscreenIcon unisonDetuneIcon_{ KnobIconType::UnisonDetune };
    SilkscreenIcon unisonHarmIcon_{ KnobIconType::UnisonHarmonize };
    SilkscreenIcon unisonSpreadIcon_{ KnobIconType::Width};

    juce::Rectangle<int> pitchGroupBounds_;
    juce::Rectangle<int> unisonGroupBounds_;
};

} // namespace shield::ui

