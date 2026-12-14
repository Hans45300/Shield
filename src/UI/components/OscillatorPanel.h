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
#include <array>
#include <cmath>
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

        // 9 mini-knobs de déformation d'onde (rangée du bas à gauche)
        setupShapeKnob(bendSlider_,       bendIcon_,       ids_.bend,                       true);
        setupShapeKnob(foldSlider_,       foldIcon_,       ids_.fold,                       false);
        setupShapeKnob(foldOffsetSlider_, foldOffsetIcon_, params::ParamId::Osc1FoldOffset, true);
        setupShapeKnob(shapeParamSlider_, shapeParamIcon_, ids_.shapeParam,                 false);
        setupShapeKnob(slewSlider_,       slewIcon_,       ids_.edgeSlew,                   false);
        setupShapeKnob(phaseSlider_,      phaseIcon_,      ids_.phaseOffset,                false);
        setupShapeKnob(stretchSlider_,    stretchIcon_,    ids_.phaseStretch,               false);
        setupShapeKnob(skewSlider_,       skewIcon_,       ids_.skew,                       false);
        setupShapeKnob(rectifySlider_,    rectifyIcon_,    ids_.rectify,                    false);

        // Groupe Pitch (Transpose + Tune)
        setupOscKnob(transposeSlider_, transposeIcon_, params::ParamId::Osc1PitchSemis, true, 1.0);
        setupOscKnob(tuneSlider_,      tuneIcon_,      params::ParamId::Osc1PitchCents, true, 0.5);

        // Groupe Unison (Voices + Detune + Harmonize)
        setupOscKnob(unisonVoicesSlider_, unisonVoicesIcon_, params::ParamId::Osc1UnisonVoices,    false, 1.0);
        setupOscKnob(unisonDetuneSlider_, unisonDetuneIcon_, params::ParamId::Osc1UnisonDetune,    false, 0.001);
        setupOscKnob(unisonHarmSlider_,   unisonHarmIcon_,   params::ParamId::Osc1UnisonHarmonize, false, 0.001);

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
        foldOffsetSlider_.setValue(store_.getBaseValue(params::ParamId::Osc1FoldOffset), juce::dontSendNotification);
        shapeParamSlider_.setValue(store_.getBaseValue(ids_.shapeParam), juce::dontSendNotification);
        slewSlider_.setValue(store_.getBaseValue(ids_.edgeSlew), juce::dontSendNotification);
        phaseSlider_.setValue(store_.getBaseValue(ids_.phaseOffset), juce::dontSendNotification);
        stretchSlider_.setValue(store_.getBaseValue(ids_.phaseStretch), juce::dontSendNotification);
        skewSlider_.setValue(store_.getBaseValue(ids_.skew), juce::dontSendNotification);
        rectifySlider_.setValue(store_.getBaseValue(ids_.rectify), juce::dontSendNotification);

        transposeSlider_.setValue(store_.getBaseValue(params::ParamId::Osc1PitchSemis), juce::dontSendNotification);
        tuneSlider_.setValue(store_.getBaseValue(params::ParamId::Osc1PitchCents), juce::dontSendNotification);

        unisonVoicesSlider_.setValue(store_.getBaseValue(params::ParamId::Osc1UnisonVoices), juce::dontSendNotification);
        unisonDetuneSlider_.setValue(store_.getBaseValue(params::ParamId::Osc1UnisonDetune), juce::dontSendNotification);
        unisonHarmSlider_.setValue(store_.getBaseValue(params::ParamId::Osc1UnisonHarmonize), juce::dontSendNotification);
    }
    void refreshModulationState(const mod::ModulationRoutingTable& table) noexcept {
        const std::array<params::ParamId, 10> shapeTargets = {
            ids_.shape, ids_.shapeParam, ids_.edgeSlew, ids_.phaseOffset,
            ids_.phaseStretch, ids_.skew, ids_.bend, ids_.fold, ids_.rectify,
            params::ParamId::Osc1FoldOffset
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

        updateKnob(bendSlider_,         ids_.bend);
        updateKnob(foldSlider_,         ids_.fold);
        updateKnob(foldOffsetSlider_,   params::ParamId::Osc1FoldOffset);
        updateKnob(shapeParamSlider_,   ids_.shapeParam);
        updateKnob(slewSlider_,         ids_.edgeSlew);
        updateKnob(phaseSlider_,        ids_.phaseOffset);
        updateKnob(stretchSlider_,      ids_.phaseStretch);
        updateKnob(skewSlider_,         ids_.skew);
        updateKnob(rectifySlider_,      ids_.rectify);

        updateKnob(transposeSlider_,    params::ParamId::Osc1PitchSemis);
        updateKnob(tuneSlider_,         params::ParamId::Osc1PitchCents);
        updateKnob(unisonVoicesSlider_, params::ParamId::Osc1UnisonVoices);
        updateKnob(unisonDetuneSlider_, params::ParamId::Osc1UnisonDetune);
        updateKnob(unisonHarmSlider_,   params::ParamId::Osc1UnisonHarmonize);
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
                return "Bend: "        + fmt(ids_.bend)                    + "\n"
                     + "Fold: "        + fmt(ids_.fold)                    + " (Ofs: " + fmt(params::ParamId::Osc1FoldOffset) + ")\n"
                     + "Shape Param: " + fmt(ids_.shapeParam)              + "\n"
                     + "Edge Slew: "   + fmt(ids_.edgeSlew)                + "\n"
                     + "Phase: "       + fmt(ids_.phaseOffset)             + "\n"
                     + "Stretch: "     + fmt(ids_.phaseStretch)            + "\n"
                     + "Skew: "        + fmt(ids_.skew)                    + "\n"
                     + "Rectify: "     + fmt(ids_.rectify);
            },
            .actionsHint = "Left Drag (X/Y): Bend / Fold\nRight Drag (X/Y): Shape / Slew (Click: Reset)\nShift+Left (X/Y): Phase / Stretch\nShift+Right (X/Y): Skew / Rectify"
        });

        reg(bendSlider_,         ids_.bend,                              "Drag: Curve | Double-click: Reset");
        reg(foldSlider_,         ids_.fold,                              "Drag: Wavefold | Double-click: Reset");
        reg(foldOffsetSlider_,   params::ParamId::Osc1FoldOffset,      "Drag: Asymmetric Fold Offset | Double-click: 0%");
        reg(shapeParamSlider_,   ids_.shapeParam,                        "Drag: Shape Param | Double-click: Reset");
        reg(slewSlider_,         ids_.edgeSlew,                          "Drag: Edge Slew | Double-click: Reset");
        reg(phaseSlider_,        ids_.phaseOffset,                       "Drag: Phase Offset | Double-click: Reset");
        reg(stretchSlider_,      ids_.phaseStretch,                      "Drag: Phase Stretch | Double-click: Reset");
        reg(skewSlider_,         ids_.skew,                              "Drag: Skew Pivot | Double-click: Reset");
        reg(rectifySlider_,      ids_.rectify,                           "Drag: Full-Wave Rectify | Double-click: Reset");

        reg(transposeSlider_,    params::ParamId::Osc1PitchSemis,      "Drag: Transpose (Semitones) | Double-click: 0 st");
        reg(tuneSlider_,         params::ParamId::Osc1PitchCents,      "Drag: Fine Tune (Cents) | Double-click: 0 ct");
        reg(unisonVoicesSlider_, params::ParamId::Osc1UnisonVoices,    "Drag: Unison Voices (1..8) | Double-click: 1");
        reg(unisonDetuneSlider_, params::ParamId::Osc1UnisonDetune,    "Drag: Unison Stereo Detune | Double-click: Reset");
        reg(unisonHarmSlider_,   params::ParamId::Osc1UnisonHarmonize, "Drag: Unison Harmonic Spread | Double-click: 0%");
    }

    void registerModulationTargets(ModulationDragOverlay& dragOverlay) {
        dragOverlay.registerTarget(shapeSelector_,      ids_.shape);
        dragOverlay.registerTarget(bendSlider_,         ids_.bend);
        dragOverlay.registerTarget(foldSlider_,         ids_.fold);
        dragOverlay.registerTarget(foldOffsetSlider_,   params::ParamId::Osc1FoldOffset);
        dragOverlay.registerTarget(shapeParamSlider_,   ids_.shapeParam);
        dragOverlay.registerTarget(slewSlider_,         ids_.edgeSlew);
        dragOverlay.registerTarget(phaseSlider_,        ids_.phaseOffset);
        dragOverlay.registerTarget(stretchSlider_,      ids_.phaseStretch);
        dragOverlay.registerTarget(skewSlider_,         ids_.skew);
        dragOverlay.registerTarget(rectifySlider_,      ids_.rectify);

        dragOverlay.registerTarget(transposeSlider_,    params::ParamId::Osc1PitchSemis);
        dragOverlay.registerTarget(tuneSlider_,         params::ParamId::Osc1PitchCents);
        dragOverlay.registerTarget(unisonVoicesSlider_, params::ParamId::Osc1UnisonVoices);
        dragOverlay.registerTarget(unisonDetuneSlider_, params::ParamId::Osc1UnisonDetune);
        dragOverlay.registerTarget(unisonHarmSlider_,   params::ParamId::Osc1UnisonHarmonize);
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto b = getLocalBounds().toFloat();
        g.setColour(c.panelBg);
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(c.borderSubtle);
        g.drawRoundedRectangle(b, 8.0f, 1.0f);

        g.setColour(c.accentCyan);
        g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
        g.drawText(title_, 10, 4, 80, 16, juce::Justification::centredLeft);

        auto drawGroupBox = [&](juce::Rectangle<int> box, const juce::String& label) {
            if (box.isEmpty()) return;
            g.setColour(c.subPanelBg);
            g.fillRoundedRectangle(box.toFloat(), 5.0f);
            g.setColour(c.borderSubtle);
            g.drawRoundedRectangle(box.toFloat(), 5.0f, 1.0f);

            g.setColour(c.textMuted);
            g.setFont(juce::FontOptions(8.5f, juce::Font::bold));
            g.drawText(label, box.getX() + 5, box.getY() + 2, box.getWidth() - 10, 11, juce::Justification::centredLeft);
        };

        drawGroupBox(pitchGroupBounds_, "PITCH");
        drawGroupBox(unisonGroupBounds_, "UNISON");
    }

    void lookAndFeelChanged() override {
        repaint();
    }

    void resized() override {
        const int pad = juce::jmax(4, getHeight() / 36);
        auto area = getLocalBounds().reduced(pad);
        area.removeFromTop(juce::jmax(16, getHeight() / 12));

        // --- PARTIE DROITE (~30 % de largeur) : 2 groupes (PITCH en haut, UNISON en bas) ---
        const int rightW = juce::jmax(112, static_cast<int>(area.getWidth() * 0.30f));
        auto rightArea = area.removeFromRight(rightW);
        area.removeFromRight(pad * 2);

        const int halfH = (rightArea.getHeight() - pad) / 2;
        pitchGroupBounds_ = rightArea.removeFromTop(halfH);
        rightArea.removeFromTop(pad);
        unisonGroupBounds_ = rightArea;

        auto placeGroupCell = [](juce::Rectangle<int> cell, juce::Slider& s, SilkscreenIcon& icon) {
            icon.setBounds(cell.removeFromTop(juce::jmax(11, cell.getHeight() / 3)));
            const int sz = juce::jlimit(18, 28, juce::jmin(cell.getHeight(), cell.getWidth()) - 2);
            s.setBounds(cell.withSizeKeepingCentre(sz, sz));
        };

        // Groupe PITCH (2 colonnes : Transpose + Tune)
        auto pitchInner = pitchGroupBounds_.withTrimmedTop(13).reduced(2, 2);
        const int pitchColW = pitchInner.getWidth() / 2;
        placeGroupCell(pitchInner.removeFromLeft(pitchColW), transposeSlider_, transposeIcon_);
        placeGroupCell(pitchInner,                           tuneSlider_,      tuneIcon_);

        // Groupe UNISON (3 colonnes : Voices + Detune + Harmonize)
        auto unisonInner = unisonGroupBounds_.withTrimmedTop(13).reduced(2, 2);
        const int uniColW = unisonInner.getWidth() / 3;
        placeGroupCell(unisonInner.removeFromLeft(uniColW), unisonVoicesSlider_, unisonVoicesIcon_);
        placeGroupCell(unisonInner.removeFromLeft(uniColW), unisonDetuneSlider_, unisonDetuneIcon_);
        placeGroupCell(unisonInner,                         unisonHarmSlider_,   unisonHarmIcon_);

        // --- PARTIE GAUCHE (~70 % de largeur) : Forme d'onde & 9 modificateurs ---
        const int knobsH = juce::jmax(34, static_cast<int>(area.getHeight() * 0.22f));
        auto knobsArea = area.removeFromBottom(knobsH);
        const int colW = knobsArea.getWidth() / 9;

        auto placeKnobCol = [&](juce::Slider& s, SilkscreenIcon& icon) {
            auto cell = knobsArea.removeFromLeft(colW);
            icon.setBounds(cell.removeFromTop(juce::jmax(11, cell.getHeight() / 3)));
            const int sz = juce::jmax(16, juce::jmin(cell.getHeight(), cell.getWidth()) - 1);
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

        const int selectorW = juce::jmax(46, static_cast<int>(area.getWidth() * 0.19f));
        shapeSelector_.setBounds(area.removeFromRight(selectorW));
        area.removeFromRight(pad);
        shapeView_.setBounds(area);
    }

private:
    void setupShapeKnob(juce::Slider& s, SilkscreenIcon& icon, params::ParamId id, bool bipolar) {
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

    void setupOscKnob(juce::Slider& s, SilkscreenIcon& icon, params::ParamId id, bool bipolar, double interval) {
        const auto& meta = store_.getMeta(id);
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        s.setRange(meta.minValue, meta.maxValue, interval);
        s.setDoubleClickReturnValue(true, meta.defaultValue);
        s.getProperties().set("bipolar", bipolar);
        s.onValueChange = [this, &s, id] {
            store_.setBaseValue(id, static_cast<float>(s.getValue()));
        };
        addAndMakeVisible(s);
        addAndMakeVisible(icon);
    }

    params::ParameterStore& store_;
    ShapeParamIds ids_;
    juce::String title_;

    ShapeSelectorBar shapeSelector_;
    ShapeView shapeView_;

    // 9 modificateurs de forme d'onde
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

    // Groupe Pitch
    juce::Slider transposeSlider_, tuneSlider_;
    SilkscreenIcon transposeIcon_{ KnobIconType::Transpose };
    SilkscreenIcon tuneIcon_{ KnobIconType::Tune };

    // Groupe Unison
    juce::Slider unisonVoicesSlider_, unisonDetuneSlider_, unisonHarmSlider_;
    SilkscreenIcon unisonVoicesIcon_{ KnobIconType::UnisonVoices };
    SilkscreenIcon unisonDetuneIcon_{ KnobIconType::UnisonDetune };
    SilkscreenIcon unisonHarmIcon_{ KnobIconType::UnisonHarmonize };

    juce::Rectangle<int> pitchGroupBounds_;
    juce::Rectangle<int> unisonGroupBounds_;
};

} // namespace shield::ui
