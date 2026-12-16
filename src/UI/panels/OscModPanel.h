#pragma once

#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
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

class OscModPanel : public juce::Component {
public:
    explicit OscModPanel(params::ParameterStore& store)
        : store_(store),
          sourceBar_(store, params::ParamId::OscModSource, buildSourceItems()),
          syncBar_(store, params::ParamId::OscModSyncMode, buildSyncItems()),
          fmModeBar_(store, params::ParamId::OscModFmMode, buildFmModeItems()),
          warpModeBar_(store, params::ParamId::OscModWarpMode, buildWarpModeItems()),
          ampModeBar_(store, params::ParamId::OscModAmpMode, buildAmpModeItems()) {
        addAndMakeVisible(sourceBar_);
        addAndMakeVisible(syncBar_);
        addAndMakeVisible(fmModeBar_);
        addAndMakeVisible(warpModeBar_);
        addAndMakeVisible(ampModeBar_);

        helpers::setupKnob(*this, store_, fmDepthSlider_,   fmIcon_,   params::ParamId::OscModFmDepth);
        helpers::setupKnob(*this, store_, warpDepthSlider_, warpIcon_, params::ParamId::OscModWarpDepth);
        helpers::setupKnob(*this, store_, ampMixSlider_,    ampIcon_,  params::ParamId::OscModAmpMix);

        syncFromStore();
    }

    void syncFromStore() {
        sourceBar_.repaint();
        syncBar_.repaint();
        fmModeBar_.repaint();
        warpModeBar_.repaint();
        ampModeBar_.repaint();
        helpers::syncSliderFromStore(store_, fmDepthSlider_,   params::ParamId::OscModFmDepth);
        helpers::syncSliderFromStore(store_, warpDepthSlider_, params::ParamId::OscModWarpDepth);
        helpers::syncSliderFromStore(store_, ampMixSlider_,    params::ParamId::OscModAmpMix);
    }

    void updateModArcs(const std::array<Sample, params::kNumParameters>& modValues) {
        helpers::updateSliderModArc(store_, fmDepthSlider_,   params::ParamId::OscModFmDepth,   modValues);
        helpers::updateSliderModArc(store_, warpDepthSlider_, params::ParamId::OscModWarpDepth, modValues);
        helpers::updateSliderModArc(store_, ampMixSlider_,    params::ParamId::OscModAmpMix,    modValues);
    }

    void registerModulationTargets(ModulationDragOverlay& dragOverlay) {
        dragOverlay.registerTarget(sourceBar_,       params::ParamId::OscModSource);
        dragOverlay.registerTarget(syncBar_,         params::ParamId::OscModSyncMode);
        dragOverlay.registerTarget(fmModeBar_,       params::ParamId::OscModFmMode);
        dragOverlay.registerTarget(fmDepthSlider_,   params::ParamId::OscModFmDepth);
        dragOverlay.registerTarget(warpModeBar_,     params::ParamId::OscModWarpMode);
        dragOverlay.registerTarget(warpDepthSlider_, params::ParamId::OscModWarpDepth);
        dragOverlay.registerTarget(ampModeBar_,      params::ParamId::OscModAmpMode);
        dragOverlay.registerTarget(ampMixSlider_,    params::ParamId::OscModAmpMix);
    }

    void registerTooltips(HoverTooltipOverlay& overlay, std::function<juce::String(params::ParamId)> fmt) {
        auto regBar = [&](IconChoiceBar& bar, const juce::String& title, const juce::String& hint) {
            overlay.registerControl(bar, ControlHelpInfo{
                .title = title,
                .valueProvider = [&bar] { return bar.getHoveredOrSelectedName(); },
                .actionsHint = hint
            });
        };
        regBar(sourceBar_,   "Modulator Source",      "Click: Select OSC 2 or SUB as modulator");
        regBar(syncBar_,     "Oscillator Sync",       "Click: Off / Hard Sync / Soft Sync (cumulative)");
        regBar(fmModeBar_,   "Phase / Freq / X-Mod",  "Click: PM / Linear FM / Cross-Mod (OSC 1 <-> OSC 2)");
        regBar(warpModeBar_, "Warp Modulation Mode",  "Click: Bend Mod / Fold Mod on OSC 1");
        regBar(ampModeBar_,  "Amplitude / Ring Mode", "Click: Ring Mod (bipolar) / AM (unipolar)");

        helpers::registerSliderTooltip(store_, overlay, fmDepthSlider_,   params::ParamId::OscModFmDepth,   fmt, "Drag: FM / PM / X-Mod Depth | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, warpDepthSlider_, params::ParamId::OscModWarpDepth, fmt, "Drag: Bend / Fold Mod Depth | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, ampMixSlider_,    params::ParamId::OscModAmpMix,    fmt, "Drag: Ring / AM Mix | Double-click: Reset");
    }
    void lookAndFeelChanged() override { repaint(); }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto b = getLocalBounds().toFloat();
        g.setColour(c.panelBg);
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(c.borderSubtle);
        g.drawRoundedRectangle(b, 8.0f, 1.0f);

        const float titleFont = juce::jlimit(10.0f, 18.0f, static_cast<float>(getHeight()) * 0.048f);
        g.setColour(c.accentCyan);
        g.setFont(juce::FontOptions(titleFont, juce::Font::bold));
        g.drawText("OSC MOD", 8, 4, 76, juce::jmax(16, getHeight() / 11), juce::Justification::centredLeft);
    }

    void resized() override {
        const int pad = juce::jmax(3, getHeight() / 42);
        auto area = getLocalBounds().reduced(pad);

        const int headerH = juce::jmax(18, getHeight() / 10);
        auto header = area.removeFromTop(headerH);
        header.removeFromLeft(66);
        sourceBar_.setBounds(header);
        area.removeFromTop(pad);

        const int syncH = juce::jmax(16, area.getHeight() / 7);
        syncBar_.setBounds(area.removeFromTop(syncH));
        area.removeFromTop(pad);

        const int colW = area.getWidth() / 3;
        auto placeFamilyCol = [&](IconChoiceBar& modeBar, SilkscreenIcon& icon, juce::Slider& slider) {
            auto col = area.removeFromLeft(colW).reduced(1, 0);
            modeBar.setBounds(col.removeFromTop(juce::jmax(16, col.getHeight() / 5)));
            col.removeFromTop(pad);
            icon.setBounds(col.removeFromTop(juce::jmax(10, col.getHeight() / 5)));
            const int sz = juce::jmax(18, juce::jmin(col.getHeight(), col.getWidth()) - 2);
            slider.setBounds(col.withSizeKeepingCentre(sz, sz));
        };

        placeFamilyCol(fmModeBar_,   fmIcon_,   fmDepthSlider_);
        placeFamilyCol(warpModeBar_, warpIcon_, warpDepthSlider_);
        placeFamilyCol(ampModeBar_,  ampIcon_,  ampMixSlider_);
    }

private:
    static std::vector<IconChoiceItem> buildSourceItems() {
        juce::Path p2; p2.startNewSubPath(0.2f, 0.3f); p2.lineTo(0.8f, 0.3f); p2.lineTo(0.2f, 0.8f); p2.lineTo(0.8f, 0.8f);
        juce::Path pS; pS.startNewSubPath(0.8f, 0.25f); pS.lineTo(0.25f, 0.25f); pS.lineTo(0.25f, 0.5f); pS.lineTo(0.75f, 0.5f); pS.lineTo(0.75f, 0.8f); pS.lineTo(0.2f, 0.8f);
        return { { "Source: OSC 2", std::move(p2), true }, { "Source: SUB", std::move(pS), true } };
    }

    static std::vector<IconChoiceItem> buildSyncItems() {
        juce::Path pOff;  pOff.startNewSubPath(0.2f, 0.5f); pOff.lineTo(0.8f, 0.5f);
        juce::Path pHard; pHard.startNewSubPath(0.1f, 0.8f); pHard.lineTo(0.45f, 0.2f); pHard.lineTo(0.45f, 0.8f); pHard.lineTo(0.85f, 0.2f); pHard.lineTo(0.85f, 0.8f);
        juce::Path pSoft; pSoft.startNewSubPath(0.1f, 0.8f); pSoft.lineTo(0.45f, 0.2f); pSoft.lineTo(0.75f, 0.7f); pSoft.lineTo(0.95f, 0.3f);
        return { { "Sync: Off", std::move(pOff), true }, { "Hard Sync", std::move(pHard), false }, { "Soft Sync", std::move(pSoft), false } };
    }

    static std::vector<IconChoiceItem> buildFmModeItems() {
        juce::Path pPm; pPm.startNewSubPath(0.1f, 0.5f); pPm.quadraticTo(0.3f, 0.1f, 0.5f, 0.5f); pPm.quadraticTo(0.7f, 0.9f, 0.9f, 0.5f);
        juce::Path pFm; pFm.startNewSubPath(0.1f, 0.5f); pFm.lineTo(0.25f, 0.15f); pFm.lineTo(0.4f, 0.85f); pFm.lineTo(0.5f, 0.15f); pFm.lineTo(0.6f, 0.85f); pFm.lineTo(0.8f, 0.3f); pFm.lineTo(0.9f, 0.5f);
        juce::Path pXm; pXm.startNewSubPath(0.15f, 0.3f); pXm.lineTo(0.85f, 0.3f); pXm.lineTo(0.7f, 0.15f); pXm.startNewSubPath(0.85f, 0.7f); pXm.lineTo(0.15f, 0.7f); pXm.lineTo(0.3f, 0.85f);
        return { { "Phase Mod (PM)", std::move(pPm), false }, { "Linear FM", std::move(pFm), false }, { "Cross-Mod (OSC 1 <-> 2)", std::move(pXm), true } };
    }

    static std::vector<IconChoiceItem> buildWarpModeItems() {
        return {
            { "Bend Mod", ShieldIconFactory::createIconPath(KnobIconType::Bend), false },
            { "Fold Mod", ShieldIconFactory::createIconPath(KnobIconType::Fold), false }
        };
    }

    static std::vector<IconChoiceItem> buildAmpModeItems() {
        juce::Path pRm; pRm.addEllipse(0.2f, 0.2f, 0.6f, 0.6f); pRm.startNewSubPath(0.35f, 0.35f); pRm.lineTo(0.65f, 0.65f); pRm.startNewSubPath(0.65f, 0.35f); pRm.lineTo(0.35f, 0.65f);
        juce::Path pAm; pAm.startNewSubPath(0.1f, 0.8f); pAm.quadraticTo(0.5f, 0.15f, 0.9f, 0.8f);
        return { { "Ring Mod", std::move(pRm), true }, { "Amplitude Mod (AM)", std::move(pAm), false } };
    }

    params::ParameterStore& store_;
    IconChoiceBar sourceBar_, syncBar_, fmModeBar_, warpModeBar_, ampModeBar_;
    juce::Slider fmDepthSlider_, warpDepthSlider_, ampMixSlider_;
    SilkscreenIcon fmIcon_{ KnobIconType::Phase };
    SilkscreenIcon warpIcon_{ KnobIconType::Fold };
    SilkscreenIcon ampIcon_{ KnobIconType::Level };
};

} // namespace shield::ui
