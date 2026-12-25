#pragma once

#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include "UI/bindings/ModuleBindings.h"
#include "UI/bindings/UiBindingHelpers.h"
#include "UI/items/HoverTooltipOverlay.h"
#include "UI/items/IconToggleButton.h"
#include "UI/items/ModulationDragOverlay.h"
#include "UI/items/ShapeSelectorBar.h"
#include "UI/items/ShapeView.h"
#include "UI/items/SilkscreenIcon.h"
#include "UI/theme/ShieldThemeColors.h"
#include <array>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class SubPanel : public juce::Component {
public:
    SubPanel(params::ParameterStore& store,
             SubBinding binding = SubBinding::forSub())
        : store_(store),
          binding_(binding),
          shapeSelector_(store, binding_.shape),
          shapeView_(store, binding_.shape) {
        shapeSelector_.onShapeChanged = [this] { shapeView_.repaint(); };
        shapeView_.onParameterChanged = [this] { syncFromStore(); };
        addAndMakeVisible(shapeSelector_);
        addAndMakeVisible(shapeView_);

        auto repaintShape = [this] { shapeView_.repaint(); };

        helpers::setupKnob(*this, store_, bendSlider_,       bendIcon_,       binding_.shape.bend,         { .bipolar = true, .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, foldSlider_,       foldIcon_,       binding_.shape.fold,         { .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, foldOffsetSlider_, foldOffsetIcon_, binding_.foldOffset,         { .bipolar = true, .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, shapeParamSlider_, shapeParamIcon_, binding_.shape.shapeParam,   { .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, slewSlider_,       slewIcon_,       binding_.shape.edgeSlew,     { .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, phaseSlider_,      phaseIcon_,      binding_.shape.phaseOffset,  { .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, stretchSlider_,    stretchIcon_,    binding_.shape.phaseStretch, { .onChanged = repaintShape });
        foldSlider_.setSliderStyle(juce::Slider::LinearVertical);
        foldOffsetSlider_.setSliderStyle(juce::Slider::LinearVertical);
        phaseSlider_.setSliderStyle(juce::Slider::LinearHorizontal);
        helpers::setupKnob(*this, store_, skewSlider_,       skewIcon_,       binding_.shape.skew,         { .onChanged = repaintShape });
        helpers::setupKnob(*this, store_, rectifySlider_,    rectifyIcon_,    binding_.shape.rectify,      { .onChanged = repaintShape });

        octaveDownBtn_.onToggleChanged = [this](bool state) {
            store_.commitBaseValueFromUi(binding_.octaveDown, state ? 1.0f : 0.0f);
        };
        addAndMakeVisible(octaveDownBtn_);
        helpers::setupKnob(*this, store_, pitchBendSlider_, pitchBendIcon_, binding_.pitchBendRange, { .bipolar = true, .interval = 1.0 });
        helpers::setupKnob(*this, store_, driftSlider_,     driftIcon_,     binding_.drift,          { .interval = 0.001 });

        helpers::setupKnob(*this, store_, unisonVoicesSlider_, unisonVoicesIcon_, binding_.unisonVoices,    { .interval = 1.0 });
        helpers::setupKnob(*this, store_, unisonDetuneSlider_, unisonDetuneIcon_, binding_.unisonDetune,    { .interval = 0.001 });
        helpers::setupKnob(*this, store_, unisonHarmSlider_,   unisonHarmIcon_,   binding_.unisonHarmonize, { .interval = 0.001 });
        helpers::setupKnob(*this, store_, unisonSpreadSlider_, unisonSpreadIcon_, binding_.unisonSpread,    { .interval = 0.001 });
        helpers::setupKnob(*this, store_, feedbackAmountSlider_,    feedbackAmountIcon_,    binding_.feedbackAmount,    { .bipolar = true, .interval = 0.001 });
        helpers::setupKnob(*this, store_, feedbackTransposeSlider_, feedbackTransposeIcon_, binding_.feedbackTranspose, { .bipolar = true, .interval = 1.0 });
        helpers::setupKnob(*this, store_, feedbackTuneSlider_,      feedbackTuneIcon_,      binding_.feedbackTune,      { .bipolar = true, .interval = 0.5 });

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

        octaveDownBtn_.setToggleState(store_.getBaseValue(binding_.octaveDown) >= 0.5f, juce::dontSendNotification);
        helpers::syncSliderFromStore(store_, pitchBendSlider_,    binding_.pitchBendRange);
        helpers::syncSliderFromStore(store_, driftSlider_,        binding_.drift);

        helpers::syncSliderFromStore(store_, unisonVoicesSlider_, binding_.unisonVoices);
        helpers::syncSliderFromStore(store_, unisonDetuneSlider_, binding_.unisonDetune);
        helpers::syncSliderFromStore(store_, unisonHarmSlider_,   binding_.unisonHarmonize);
        helpers::syncSliderFromStore(store_, unisonSpreadSlider_, binding_.unisonSpread);
        helpers::syncSliderFromStore(store_, feedbackAmountSlider_,    binding_.feedbackAmount);
        helpers::syncSliderFromStore(store_, feedbackTransposeSlider_, binding_.feedbackTranspose);
        helpers::syncSliderFromStore(store_, feedbackTuneSlider_,      binding_.feedbackTune);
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
        helpers::updateSliderModArc(store_, pitchBendSlider_,    binding_.pitchBendRange,     modValues);
        helpers::updateSliderModArc(store_, driftSlider_,        binding_.drift,              modValues);
        helpers::updateSliderModArc(store_, unisonVoicesSlider_, binding_.unisonVoices,       modValues);
        helpers::updateSliderModArc(store_, unisonDetuneSlider_, binding_.unisonDetune,       modValues);
        helpers::updateSliderModArc(store_, unisonHarmSlider_,   binding_.unisonHarmonize,    modValues);
        helpers::updateSliderModArc(store_, unisonSpreadSlider_, binding_.unisonSpread,       modValues);
        helpers::updateSliderModArc(store_, feedbackAmountSlider_,    binding_.feedbackAmount,    modValues);
        helpers::updateSliderModArc(store_, feedbackTransposeSlider_, binding_.feedbackTranspose, modValues);
        helpers::updateSliderModArc(store_, feedbackTuneSlider_,      binding_.feedbackTune,      modValues);
    }

    void registerTooltips(HoverTooltipOverlay& overlay, std::function<juce::String(params::ParamId)> fmt) {
        const juce::String titleStr(binding_.title);
        overlay.registerControl(shapeSelector_, { titleStr + " Base Shape", [this] { return shapeSelector_.getHoveredOrSelectedName(); }, "Click: Select Shape | Mouse Wheel: Cycle" });
        overlay.registerControl(shapeView_, { titleStr + " Shape (Direct Manipulation)", [this, fmt] {
            return "Bend: " + fmt(binding_.shape.bend) + "\nFold: " + fmt(binding_.shape.fold) + " (Ofs: " + fmt(binding_.foldOffset) + ")\n"
                 + "Shape Param: " + fmt(binding_.shape.shapeParam) + "\nEdge Slew: " + fmt(binding_.shape.edgeSlew) + "\n"
                 + "Phase: " + fmt(binding_.shape.phaseOffset) + "\nStretch: " + fmt(binding_.shape.phaseStretch) + "\n"
                 + "Skew: " + fmt(binding_.shape.skew) + "\nRectify: " + fmt(binding_.shape.rectify) + "\n"
                 + "Level: " + fmt(binding_.level) + "\nPan: " + fmt(binding_.pan);
        }, "Left Drag (X/Y): Bend / Fold\nRight Drag (X/Y): Shape / Slew (Click: Reset)\nShift+Left (X/Y): Phase / Stretch\nShift+Right (X/Y): Skew / Rectify" });

        helpers::registerSliderTooltip(store_, overlay, bendSlider_,         binding_.shape.bend,         fmt, "Drag: Curve | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, foldSlider_,         binding_.shape.fold,         fmt, "Drag: Wavefold | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, foldOffsetSlider_,   binding_.foldOffset,         fmt, "Drag: Asymmetric Fold Offset | Double-click: 0%");
        helpers::registerSliderTooltip(store_, overlay, shapeParamSlider_,   binding_.shape.shapeParam,   fmt, "Drag: Shape Param | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, slewSlider_,         binding_.shape.edgeSlew,     fmt, "Drag: Edge Slew | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, phaseSlider_,        binding_.shape.phaseOffset,  fmt, "Drag: Phase Offset | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, stretchSlider_,      binding_.shape.phaseStretch, fmt, "Drag: Phase Stretch | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, skewSlider_,         binding_.shape.skew,         fmt, "Drag: Skew Pivot | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, rectifySlider_,      binding_.shape.rectify,      fmt, "Drag: Full-Wave Rectify | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, octaveDownBtn_,      binding_.octaveDown,         fmt, "Click: Toggle -1 Oct / -2 Oct");
        helpers::registerSliderTooltip(store_, overlay, pitchBendSlider_,    binding_.pitchBendRange,     fmt, "Drag: Sub Pitch Bend Range (Semitones) | Double-click: 2 st");
        helpers::registerSliderTooltip(store_, overlay, driftSlider_,        binding_.drift,              fmt, "Drag: Sub Analog Thermal Pitch Drift | Double-click: 0%");
        helpers::registerSliderTooltip(store_, overlay, unisonVoicesSlider_, binding_.unisonVoices,       fmt, "Drag: Unison Voices (1..8) | Double-click: 1");
        helpers::registerSliderTooltip(store_, overlay, unisonDetuneSlider_, binding_.unisonDetune,       fmt, "Drag: Unison Stereo Detune | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, unisonHarmSlider_,   binding_.unisonHarmonize,    fmt, "Drag: Unison Harmonic Spread | Double-click: 0%");
        helpers::registerSliderTooltip(store_, overlay, unisonSpreadSlider_, binding_.unisonSpread,       fmt, "Drag: Unison Stereo Spread (0% Mono .. 100% Wide) | Double-click: 85%");
        helpers::registerSliderTooltip(store_, overlay, feedbackAmountSlider_,    binding_.feedbackAmount,    fmt, "Drag: Sub Feedback Amount (-100% .. +100%) | Double-click: 0%");
        helpers::registerSliderTooltip(store_, overlay, feedbackTransposeSlider_, binding_.feedbackTranspose, fmt, "Drag: Sub Feedback Pitch (Semitones) | Double-click: 0 st");
        helpers::registerSliderTooltip(store_, overlay, feedbackTuneSlider_,      binding_.feedbackTune,      fmt, "Drag: Sub Feedback Fine Tune (Cents) | Double-click: 0 ct");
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
        dragOverlay.registerTarget(octaveDownBtn_,      binding_.octaveDown);
        dragOverlay.registerTarget(pitchBendSlider_,    binding_.pitchBendRange);
        dragOverlay.registerTarget(driftSlider_,        binding_.drift);
        dragOverlay.registerTarget(unisonVoicesSlider_, binding_.unisonVoices);
        dragOverlay.registerTarget(unisonDetuneSlider_, binding_.unisonDetune);
        dragOverlay.registerTarget(unisonHarmSlider_,   binding_.unisonHarmonize);
        dragOverlay.registerTarget(unisonSpreadSlider_, binding_.unisonSpread);
        dragOverlay.registerTarget(feedbackAmountSlider_,    binding_.feedbackAmount);
        dragOverlay.registerTarget(feedbackTransposeSlider_, binding_.feedbackTranspose);
        dragOverlay.registerTarget(feedbackTuneSlider_,      binding_.feedbackTune);
    }

    void lookAndFeelChanged() override { repaint(); }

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
        const int titleH = juce::jmax(16, getHeight() / 12);
        auto titleRow = area.removeFromTop(titleH).reduced(1, 0);
        auto feedbackArea = titleRow.removeFromRight(juce::jmin(150, titleRow.getWidth() / 2));
        helpers::layoutFeedbackKnobRow(feedbackArea, {{
            { &feedbackAmountSlider_, &feedbackAmountIcon_ },
            { &feedbackTransposeSlider_, &feedbackTransposeIcon_ },
            { &feedbackTuneSlider_, &feedbackTuneIcon_ }
        }});

        const int rightW = juce::jmax(80, static_cast<int>(area.getWidth() * 0.30f));
        auto rightArea = area.removeFromRight(rightW);
        area.removeFromRight(pad * 2);

        const int halfH = (rightArea.getHeight() - pad) / 2;
        pitchGroupBounds_ = rightArea.removeFromTop(halfH);
        rightArea.removeFromTop(pad);
        unisonGroupBounds_ = rightArea;

        auto placeGroupCell = [](juce::Rectangle<int> cell, juce::Slider& s, SilkscreenIcon& icon) {
            icon.setBounds(cell.removeFromTop(juce::jmax(11, cell.getHeight() / 4)));
            const int sz = juce::jmin(helpers::knobDiameter(s), cell.getWidth(), cell.getHeight());
            s.setBounds(cell.withSizeKeepingCentre(sz, sz));
        };

        auto pitchInner = pitchGroupBounds_.withTrimmedTop(juce::jmax(13, halfH / 6)).reduced(2, 2);
        const int pitchColW = pitchInner.getWidth() / 3;
        octaveDownBtn_.setBounds(pitchInner.removeFromLeft(pitchColW).reduced(2, 4));
        placeGroupCell(pitchInner.removeFromLeft(pitchColW), pitchBendSlider_, pitchBendIcon_);
        placeGroupCell(pitchInner,                         driftSlider_,     driftIcon_);

        auto unisonInner = unisonGroupBounds_.withTrimmedTop(juce::jmax(13, halfH / 6)).reduced(2, 2);
        const int uniColW = unisonInner.getWidth() / 4;
        placeGroupCell(unisonInner.removeFromLeft(uniColW), unisonVoicesSlider_, unisonVoicesIcon_);
        placeGroupCell(unisonInner.removeFromLeft(uniColW), unisonDetuneSlider_, unisonDetuneIcon_);
        placeGroupCell(unisonInner.removeFromLeft(uniColW), unisonHarmSlider_,   unisonHarmIcon_);
        placeGroupCell(unisonInner,                         unisonSpreadSlider_, unisonSpreadIcon_);

        const int knobsH = juce::jmax(34, static_cast<int>(area.getHeight() * 0.22f));
        auto knobsArea = area.removeFromBottom(knobsH);
        const int colW = knobsArea.getWidth() / 6;
        auto placeKnobCol = [&](juce::Slider& s, SilkscreenIcon& icon) {
            auto cell = knobsArea.removeFromLeft(colW);
            icon.setBounds(cell.removeFromTop(juce::jmax(11, cell.getHeight() / 3)));
            const int sz = juce::jmin(helpers::knobDiameter(s), cell.getWidth(), cell.getHeight());
            s.setBounds(cell.withSizeKeepingCentre(sz, sz));
        };
        placeKnobCol(bendSlider_, bendIcon_); placeKnobCol(shapeParamSlider_, shapeParamIcon_);
        placeKnobCol(slewSlider_, slewIcon_); placeKnobCol(stretchSlider_, stretchIcon_);
        placeKnobCol(skewSlider_, skewIcon_); placeKnobCol(rectifySlider_, rectifyIcon_);

        area.removeFromBottom(pad);
        helpers::layoutShapeView(area, shapeView_, shapeSelector_, foldSlider_, foldIcon_,
                     foldOffsetSlider_, foldOffsetIcon_, phaseSlider_, phaseIcon_, pad);
    }

private:
    params::ParameterStore& store_;
    SubBinding binding_;
    ShapeSelectorBar shapeSelector_;
    ShapeView shapeView_;
    juce::Slider bendSlider_, foldSlider_, foldOffsetSlider_, shapeParamSlider_, slewSlider_;
    juce::Slider phaseSlider_, stretchSlider_, skewSlider_, rectifySlider_;
    juce::Slider pitchBendSlider_, driftSlider_;
    juce::Slider unisonVoicesSlider_, unisonDetuneSlider_, unisonHarmSlider_, unisonSpreadSlider_;
    juce::Slider feedbackAmountSlider_, feedbackTransposeSlider_, feedbackTuneSlider_;
    IconToggleButton octaveDownBtn_{ KnobIconType::Transpose };
    SilkscreenIcon bendIcon_{ KnobIconType::Bend }, foldIcon_{ KnobIconType::Fold }, foldOffsetIcon_{ KnobIconType::FoldOffset };
    SilkscreenIcon shapeParamIcon_{ KnobIconType::ShapeParam }, slewIcon_{ KnobIconType::Slew }, phaseIcon_{ KnobIconType::Phase };
    SilkscreenIcon stretchIcon_{ KnobIconType::Stretch }, skewIcon_{ KnobIconType::Skew }, rectifyIcon_{ KnobIconType::Rectify };
    SilkscreenIcon pitchBendIcon_{ KnobIconType::PitchBend }, driftIcon_{ KnobIconType::OscDrift };
    SilkscreenIcon unisonVoicesIcon_{ KnobIconType::UnisonVoices }, unisonDetuneIcon_{ KnobIconType::UnisonDetune };
    SilkscreenIcon unisonHarmIcon_{ KnobIconType::UnisonHarmonize }, unisonSpreadIcon_{ KnobIconType::Width };
    SilkscreenIcon feedbackAmountIcon_{ KnobIconType::Level }, feedbackTransposeIcon_{ KnobIconType::Transpose }, feedbackTuneIcon_{ KnobIconType::Tune };
    juce::Rectangle<int> pitchGroupBounds_, unisonGroupBounds_;
};
} // namespace shield::ui
