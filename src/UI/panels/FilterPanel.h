#pragma once

#include "common/Math.h"
#include "dsp/filters/MultiModeFilter.h"
#include "modulation/ModulationTypes.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include "UI/bindings/UiBindingHelpers.h"
#include "UI/items/HoverTooltipOverlay.h"
#include "UI/items/IconChoiceBar.h"
#include "UI/items/ModulationDragOverlay.h"
#include "UI/items/SilkscreenIcon.h"
#include <array>
#include <cmath>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

namespace shield::ui {

class FilterResponseView : public juce::Component {
public:
    explicit FilterResponseView(params::ParameterStore& store) noexcept : store_(store) {
        setRepaintsOnMouseActivity(true);
    }

    std::function<void()> onParameterChanged;

    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        modulatedParams_ = snap.modulation.modulatedValues;
        const bool env2Direct = std::abs(store_.getBaseValue(params::ParamId::Filter1EnvAmount)) > 1e-4f;
        const bool spreadActive = std::abs(store_.getBaseValue(params::ParamId::Filter1CutoffSpread)) > 1e-4f;
        if (hasModulation_ || env2Direct || spreadActive) {
            repaint();
        }
    }

    void setModulationActive(bool active) noexcept {
        if (hasModulation_ != active) {
            hasModulation_ = active;
            repaint();
        }
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto bounds = getLocalBounds().toFloat().reduced(2.0f);

        g.setColour(c.plotBg);
        g.fillRect(bounds);
        g.setColour(c.borderSubtle);
        g.drawRect(bounds, 1.2f);

        const auto plot = bounds.reduced(8.0f, 8.0f);
        if (plot.getWidth() <= 4.0f || plot.getHeight() <= 4.0f) return;

        const float zeroDbY = plot.getY() + plot.getHeight() * 0.34f;
        g.setColour(juce::Colour(c.plotGrid));
        g.drawHorizontalLine(static_cast<int>(zeroDbY), plot.getX(), plot.getRight());

        constexpr float kFreqMarkers[3] = { 100.0f, 1000.0f, 10000.0f };
        for (float f : kFreqMarkers) {
            const float normX = std::log2(f / 20.0f) / std::log2(20000.0f / 20.0f);
            g.drawVerticalLine(static_cast<int>(plot.getX() + normX * plot.getWidth()), plot.getY(), plot.getBottom());
        }

        const auto baseType  = static_cast<dsp::FilterType>(static_cast<int>(store_.getBaseValue(params::ParamId::Filter1Type)));
        const auto baseSlope = static_cast<dsp::FilterSlope>(static_cast<int>(store_.getBaseValue(params::ParamId::Filter1Slope)));
        const float baseCut  = store_.getBaseValue(params::ParamId::Filter1Cutoff);
        const float baseRes  = store_.getBaseValue(params::ParamId::Filter1Resonance);
        const float baseMrph = store_.getBaseValue(params::ParamId::Filter1Morph);

        juce::Path baseFill;
        juce::Path baseStroke = buildResponsePath(plot, zeroDbY, baseType, baseSlope, baseCut, baseRes, baseMrph, &baseFill);
        const auto baseGrad = theme::makeGradient(c.accentCyanFillTop, { plot.getCentreX(), plot.getY() },
                                                  c.accentCyanFill, { plot.getCentreX(), plot.getBottom() });
        g.setGradientFill(baseGrad);
        g.fillPath(baseFill);
        g.setColour(juce::Colour(c.accentCyan));
        g.strokePath(baseStroke, juce::PathStrokeType(1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const bool showModCurve = hasModulation_ || (std::abs(store_.getBaseValue(params::ParamId::Filter1EnvAmount)) > 1e-4f);
        if (showModCurve) {
            const auto modType  = static_cast<dsp::FilterType>(static_cast<int>(modulatedParams_[static_cast<std::size_t>(params::ParamId::Filter1Type)]));
            const auto modSlope = static_cast<dsp::FilterSlope>(static_cast<int>(modulatedParams_[static_cast<std::size_t>(params::ParamId::Filter1Slope)]));
            const float modCut  = modulatedParams_[static_cast<std::size_t>(params::ParamId::Filter1Cutoff)];
            const float modRes  = modulatedParams_[static_cast<std::size_t>(params::ParamId::Filter1Resonance)];
            const float modMrph = modulatedParams_[static_cast<std::size_t>(params::ParamId::Filter1Morph)];

            juce::Path modFill;
            juce::Path modStroke = buildResponsePath(plot, zeroDbY, modType, modSlope, modCut, modRes, modMrph, &modFill);
            const auto modGrad = theme::makeGradient(c.modAmberFill, { plot.getCentreX(), plot.getY() },
                                                     c.modAmber.withAlpha(0.03f), { plot.getCentreX(), plot.getBottom() });
            g.setGradientFill(modGrad);
            g.fillPath(modFill);

            g.setColour(juce::Colour(c.modAmber));
            g.strokePath(modStroke, juce::PathStrokeType(1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        const float spreadSemis = showModCurve
            ? modulatedParams_[static_cast<std::size_t>(params::ParamId::Filter1CutoffSpread)]
            : store_.getBaseValue(params::ParamId::Filter1CutoffSpread);
        if (std::abs(spreadSemis) > 0.05f) {
            const float refCut = showModCurve ? modulatedParams_[static_cast<std::size_t>(params::ParamId::Filter1Cutoff)] : baseCut;
            const float refRes = showModCurve ? modulatedParams_[static_cast<std::size_t>(params::ParamId::Filter1Resonance)] : baseRes;
            const float refMrph = showModCurve ? modulatedParams_[static_cast<std::size_t>(params::ParamId::Filter1Morph)] : baseMrph;
            const auto refType = showModCurve ? static_cast<dsp::FilterType>(static_cast<int>(modulatedParams_[static_cast<std::size_t>(params::ParamId::Filter1Type)])) : baseType;
            const auto refSlope = showModCurve ? static_cast<dsp::FilterSlope>(static_cast<int>(modulatedParams_[static_cast<std::size_t>(params::ParamId::Filter1Slope)])) : baseSlope;
            const float factorR = std::exp2(spreadSemis * (0.5f / 12.0f));
            const float cutL = juce::jlimit(20.0f, 20000.0f, refCut / factorR);
            const float cutR = juce::jlimit(20.0f, 20000.0f, refCut * factorR);
            juce::Path strokeL = buildResponsePath(plot, zeroDbY, refType, refSlope, cutL, refRes, refMrph, nullptr);
            juce::Path strokeR = buildResponsePath(plot, zeroDbY, refType, refSlope, cutR, refRes, refMrph, nullptr);
            g.setColour(juce::Colour(c.accentCyan).withAlpha(0.65f));
            g.strokePath(strokeL, juce::PathStrokeType(1.0f));
            g.setColour(juce::Colour(c.modAmber).withAlpha(0.75f));
            g.strokePath(strokeR, juce::PathStrokeType(1.0f));
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        lastMousePos_ = e.position;
        store_.beginParameterGesture(params::ParamId::Filter1Cutoff);
        store_.beginParameterGesture(params::ParamId::Filter1Resonance);
        gestureActive_ = true;
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        const auto delta = e.position - lastMousePos_;
        lastMousePos_ = e.position;
        store_.setBaseValueFromUi(params::ParamId::Filter1Cutoff, juce::jlimit(20.0f, 20000.0f, store_.getBaseValue(params::ParamId::Filter1Cutoff) * std::exp2(delta.x * 0.035f)));
        store_.setBaseValueFromUi(params::ParamId::Filter1Resonance, store_.getBaseValue(params::ParamId::Filter1Resonance) - delta.y * 0.006f);
        if (onParameterChanged) onParameterChanged();
        repaint();
    }

    void mouseUp(const juce::MouseEvent&) override {
        if (gestureActive_) {
            store_.endParameterGesture(params::ParamId::Filter1Resonance);
            store_.endParameterGesture(params::ParamId::Filter1Cutoff);
            gestureActive_ = false;
        }
    }

    void mouseDoubleClick(const juce::MouseEvent&) override {
        store_.commitBaseValueFromUi(params::ParamId::Filter1Cutoff, store_.getMeta(params::ParamId::Filter1Cutoff).defaultValue);
        store_.commitBaseValueFromUi(params::ParamId::Filter1Resonance, store_.getMeta(params::ParamId::Filter1Resonance).defaultValue);
        if (onParameterChanged) onParameterChanged();
        repaint();
    }

    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override {
        store_.commitBaseValueFromUi(params::ParamId::Filter1Drive, store_.getBaseValue(params::ParamId::Filter1Drive) + wheel.deltaY * 0.5f);
        if (onParameterChanged) onParameterChanged();
        repaint();
    }

private:
    static juce::Path buildResponsePath(juce::Rectangle<float> plot, float zeroDbY,
                                        dsp::FilterType type, dsp::FilterSlope slope,
                                        float cutoffHz, float resonance, float morph, juce::Path* outFill) {
        constexpr std::size_t kPoints = 96;
        constexpr float kMinFreq = 20.0f, kMaxFreq = 20000.0f;
        const float logRatio = std::log2(kMaxFreq / kMinFreq);
        const float pxPerDbTop = (zeroDbY - plot.getY()) / 18.0f;
        const float pxPerDbBot = (plot.getBottom() - zeroDbY) / 36.0f;

        juce::Path stroke;
        if (outFill != nullptr) outFill->startNewSubPath(plot.getX(), plot.getBottom());

        for (std::size_t i = 0; i < kPoints; ++i) {
            const float normX = static_cast<float>(i) / static_cast<float>(kPoints - 1);
            const float freq = kMinFreq * std::exp2(normX * logRatio);
            const float db = juce::jlimit(-36.0f, 18.0f, dsp::MultiModeFilter::evaluateSingleMagnitudeDb(type, slope, cutoffHz, resonance, morph, freq));
            const float x = plot.getX() + normX * plot.getWidth();
            const float y = (db >= 0.0f) ? (zeroDbY - db * pxPerDbTop) : (zeroDbY - db * pxPerDbBot);
            if (i == 0) stroke.startNewSubPath(x, y); else stroke.lineTo(x, y);
            if (outFill != nullptr) outFill->lineTo(x, y);
        }

        if (outFill != nullptr) { outFill->lineTo(plot.getRight(), plot.getBottom()); outFill->closeSubPath(); }
        return stroke;
    }

    params::ParameterStore& store_;
    std::array<Sample, params::kNumParameters> modulatedParams_{};
    bool hasModulation_{ false }, gestureActive_{ false };
    juce::Point<float> lastMousePos_{};
};
class FilterPanel : public juce::Component {
public:
    explicit FilterPanel(params::ParameterStore& store)
        : store_(store),
          responseView_(store),
          slopeBar_(store, params::ParamId::Filter1Slope, buildSlopeItems()),
          typeBar_(store, params::ParamId::Filter1Type, buildTypeItems()) {
        responseView_.onParameterChanged = [this] { syncFromStore(); };
        addAndMakeVisible(responseView_);

        slopeBar_.onSelectionChanged = [this] { responseView_.repaint(); };
        addAndMakeVisible(slopeBar_);

        typeBar_.onSelectionChanged = [this] {
            updateModeControlsVisibility();
            responseView_.repaint();
        };
        addAndMakeVisible(typeBar_);

        const auto& morphMeta = store_.getMeta(params::ParamId::Filter1Morph);
        morphSlider_.setSliderStyle(juce::Slider::LinearVertical);
        morphSlider_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        morphSlider_.setRange(morphMeta.minValue, morphMeta.maxValue, 0.001);
        morphSlider_.setDoubleClickReturnValue(true, morphMeta.defaultValue);
        morphSlider_.onDragStart = [this] { store_.beginParameterGesture(params::ParamId::Filter1Morph); };
        morphSlider_.onDragEnd = [this] { store_.endParameterGesture(params::ParamId::Filter1Morph); };
        morphSlider_.onValueChange = [this] {
            store_.setBaseValueFromUi(params::ParamId::Filter1Morph, static_cast<float>(morphSlider_.getValue()));
            responseView_.repaint();
        };
        addAndMakeVisible(morphSlider_);

        helpers::setupKnob(*this, store_, cutoffSlider_,    cutoffIcon_,    params::ParamId::Filter1Cutoff,    { .isLog = true, .interval = 0.1 });
        helpers::setupKnob(*this, store_, resonanceSlider_, resonanceIcon_, params::ParamId::Filter1Resonance);
        helpers::setupKnob(*this, store_, driveSlider_,     driveIcon_,     params::ParamId::Filter1Drive);
        helpers::setupKnob(*this, store_, envAmtSlider_,    envAmtIcon_,    params::ParamId::Filter1EnvAmount);
        helpers::setupKnob(*this, store_, keyTrackSlider_,  keyTrackIcon_,  params::ParamId::Filter1KeyTrack);
        helpers::setupKnob(*this, store_, spreadSlider_,    spreadIcon_,    params::ParamId::Filter1CutoffSpread, { .bipolar = true });
        syncFromStore();
    }

    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        responseView_.updateFromSnapshot(snap);
        slopeBar_.updateModulatedIndex(static_cast<int>(snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::Filter1Slope)]));
        typeBar_.updateModulatedIndex(static_cast<int>(snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::Filter1Type)]));
    }

    void syncFromStore() {
        slopeBar_.repaint();
        typeBar_.repaint();
        morphSlider_.setValue(store_.getBaseValue(params::ParamId::Filter1Morph), juce::dontSendNotification);
        cutoffSlider_.setValue(store_.getBaseValue(params::ParamId::Filter1Cutoff), juce::dontSendNotification);
        resonanceSlider_.setValue(store_.getBaseValue(params::ParamId::Filter1Resonance), juce::dontSendNotification);
        driveSlider_.setValue(store_.getBaseValue(params::ParamId::Filter1Drive), juce::dontSendNotification);
        envAmtSlider_.setValue(store_.getBaseValue(params::ParamId::Filter1EnvAmount), juce::dontSendNotification);
        keyTrackSlider_.setValue(store_.getBaseValue(params::ParamId::Filter1KeyTrack), juce::dontSendNotification);
        spreadSlider_.setValue(store_.getBaseValue(params::ParamId::Filter1CutoffSpread), juce::dontSendNotification);
        updateModeControlsVisibility();
        responseView_.repaint();
    }

    void refreshModulationState(const mod::ModulationRoutingTable& table) noexcept {
        const std::array<params::ParamId, 8> curveTargets = {
            params::ParamId::Filter1Type,   params::ParamId::Filter1Slope,
            params::ParamId::Filter1Morph,  params::ParamId::Filter1Cutoff,
            params::ParamId::Filter1Resonance, params::ParamId::Filter1KeyTrack,
            params::ParamId::Filter1EnvAmount, params::ParamId::Filter1CutoffSpread
        };
        const bool env2Direct = std::abs(store_.getBaseValue(params::ParamId::Filter1EnvAmount)) > 1e-4f;
        responseView_.setModulationActive(env2Direct || table.isAnyTargetModulated(curveTargets));
    }

    void updateModArcs(const std::array<Sample, params::kNumParameters>& modValues) {
        helpers::updateSliderModArc(store_, morphSlider_,     params::ParamId::Filter1Morph,        modValues);
        helpers::updateSliderModArc(store_, cutoffSlider_,    params::ParamId::Filter1Cutoff,       modValues);
        helpers::updateSliderModArc(store_, resonanceSlider_, params::ParamId::Filter1Resonance,    modValues);
        helpers::updateSliderModArc(store_, driveSlider_,     params::ParamId::Filter1Drive,        modValues);
        helpers::updateSliderModArc(store_, envAmtSlider_,    params::ParamId::Filter1EnvAmount,    modValues);
        helpers::updateSliderModArc(store_, keyTrackSlider_,  params::ParamId::Filter1KeyTrack,     modValues);
        helpers::updateSliderModArc(store_, spreadSlider_,    params::ParamId::Filter1CutoffSpread, modValues);
    }
    void registerModulationTargets(ModulationDragOverlay& dragOverlay) {
        dragOverlay.registerTarget(slopeBar_,        params::ParamId::Filter1Slope);
        dragOverlay.registerTarget(typeBar_,         params::ParamId::Filter1Type);
        dragOverlay.registerTarget(morphSlider_,     params::ParamId::Filter1Morph);
        dragOverlay.registerTarget(cutoffSlider_,    params::ParamId::Filter1Cutoff);
        dragOverlay.registerTarget(resonanceSlider_, params::ParamId::Filter1Resonance);
        dragOverlay.registerTarget(driveSlider_,     params::ParamId::Filter1Drive);
        dragOverlay.registerTarget(envAmtSlider_,    params::ParamId::Filter1EnvAmount);
        dragOverlay.registerTarget(keyTrackSlider_,  params::ParamId::Filter1KeyTrack);
        dragOverlay.registerTarget(spreadSlider_,    params::ParamId::Filter1CutoffSpread);
    }

    void registerTooltips(HoverTooltipOverlay& overlay, std::function<juce::String(params::ParamId)> fmt) {
        overlay.registerControl(slopeBar_, ControlHelpInfo{
            .title = "Filter Slope",
            .valueProvider = [this] { return slopeBar_.getHoveredOrSelectedName(); },
            .actionsHint = "Click: 12 / 18 / 24 / 36 dB/oct (SVF & Ladder)"
        });
        overlay.registerControl(typeBar_, ControlHelpInfo{
            .title = "Filter Model",
            .valueProvider = [this] { return typeBar_.getHoveredOrSelectedName(); },
            .actionsHint = "Click: SVF Morph / Notch / Ladder / Diode / Steiner-Parker / Comb"
        });
        overlay.registerControl(responseView_, ControlHelpInfo{
            .title = "Filter Frequency Response",
            .valueProvider = [this, fmt] {
                return typeBar_.getHoveredOrSelectedName() + " (" + slopeBar_.getHoveredOrSelectedName() + ")\n"
                     + "Cutoff: " + fmt(params::ParamId::Filter1Cutoff) + " | Res: " + fmt(params::ParamId::Filter1Resonance);
            },
            .actionsHint = "Drag X: Cutoff | Drag Y: Resonance | Wheel: Drive"
        });

        helpers::registerSliderTooltip(store_, overlay, morphSlider_,     params::ParamId::Filter1Morph,        fmt, "Drag: SVF Morph (LP->BP->HP) / Comb Polarity");
        helpers::registerSliderTooltip(store_, overlay, cutoffSlider_,    params::ParamId::Filter1Cutoff,       fmt, "Drag: Cutoff Freq | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, resonanceSlider_, params::ParamId::Filter1Resonance,    fmt, "Drag: Resonance | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, driveSlider_,     params::ParamId::Filter1Drive,        fmt, "Drag: Filter Drive | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, envAmtSlider_,    params::ParamId::Filter1EnvAmount,    fmt, "Drag: ENV 2 -> Cutoff Amount | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, keyTrackSlider_,  params::ParamId::Filter1KeyTrack,     fmt, "Drag: Key Track | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, spreadSlider_,    params::ParamId::Filter1CutoffSpread, fmt, "Drag: Stereo L/R Cutoff Spread (+/- semitones)");
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const float titleFont = juce::jlimit(10.0f, 18.0f, static_cast<float>(getHeight()) * 0.048f);
        const auto b = getLocalBounds().toFloat();
        g.setColour(juce::Colour(c.panelBg));
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(juce::Colour(c.borderSubtle));
        g.drawRoundedRectangle(b, 8.0f, 1.0f);

        g.setColour(juce::Colour(c.accentCyan));
        g.setFont(juce::FontOptions(titleFont, juce::Font::bold));
        g.drawText("FILTER", 8, 4, 54, 18, juce::Justification::centredLeft);
    }

    void resized() override {
        const int pad = juce::jmax(3, getHeight() / 42);
        auto area = getLocalBounds().reduced(pad);

        const int headerH = juce::jmax(18, getHeight() / 10);
        auto header = area.removeFromTop(headerH);
        header.removeFromLeft(52);
        const int typeW = juce::jmax(85, static_cast<int>(header.getWidth() * 0.56f));
        typeBar_.setBounds(header.removeFromRight(typeW));
        header.removeFromRight(pad);
        slopeBar_.setBounds(header);
        area.removeFromTop(pad);

        const int knobsH = juce::jmax(22, static_cast<int>(area.getHeight() * 0.28f));
        auto knobsArea = area.removeFromBottom(knobsH);
        const int colW = knobsArea.getWidth() / 6;
        auto placeKnobCol = [&](juce::Slider& s, SilkscreenIcon& icon) {
            auto cell = knobsArea.removeFromLeft(colW).reduced(1, 0);
            icon.setBounds(cell.removeFromTop(juce::jmax(10, cell.getHeight() / 4)));
            const int sz = juce::jmin(helpers::knobDiameter(s), cell.getWidth(), cell.getHeight());
            s.setBounds(cell.withSizeKeepingCentre(sz, sz));
        };
        placeKnobCol(cutoffSlider_, cutoffIcon_); placeKnobCol(resonanceSlider_, resonanceIcon_);
        placeKnobCol(driveSlider_, driveIcon_);   placeKnobCol(envAmtSlider_, envAmtIcon_);
        placeKnobCol(keyTrackSlider_, keyTrackIcon_); placeKnobCol(spreadSlider_, spreadIcon_);

        area.removeFromBottom(pad);
        morphSlider_.setBounds(area.removeFromRight(juce::jlimit(8, 14, area.getWidth() / 12)));
        area.removeFromRight(pad);
        responseView_.setBounds(area);
    }

private:
    static std::vector<IconChoiceItem> buildSlopeItems() {
        auto makeSlope = [](float endX) {
            juce::Path p; p.startNewSubPath(0.1f, 0.25f); p.lineTo(0.42f, 0.25f); p.lineTo(endX, 0.88f); return p;
        };
        return {
            { "12 dB/oct (2-Pole)", makeSlope(0.92f), false },
            { "18 dB/oct (3-Pole)", makeSlope(0.76f), false },
            { "24 dB/oct (4-Pole)", makeSlope(0.62f), false },
            { "36 dB/oct (6-Pole)", makeSlope(0.49f), false }
        };
    }

    static std::vector<IconChoiceItem> buildTypeItems() {
        juce::Path morphIcon;
        morphIcon.startNewSubPath(0.0f, 0.3f); morphIcon.lineTo(0.45f, 0.3f); morphIcon.lineTo(0.85f, 0.9f);
        morphIcon.startNewSubPath(0.15f, 0.9f); morphIcon.lineTo(0.55f, 0.3f); morphIcon.lineTo(1.0f, 0.3f);
        juce::Path notchIcon;
        notchIcon.startNewSubPath(0.0f, 0.25f); notchIcon.lineTo(0.35f, 0.25f); notchIcon.lineTo(0.5f, 0.95f);
        notchIcon.lineTo(0.65f, 0.25f); notchIcon.lineTo(1.0f, 0.25f);
        juce::Path ladderIcon;
        ladderIcon.startNewSubPath(0.0f, 0.35f); ladderIcon.lineTo(0.42f, 0.35f); ladderIcon.quadraticTo(0.55f, 0.05f, 0.65f, 0.95f);
        juce::Path diodeIcon;
        diodeIcon.startNewSubPath(0.0f, 0.45f); diodeIcon.lineTo(0.38f, 0.45f); diodeIcon.lineTo(0.50f, 0.05f); diodeIcon.lineTo(0.62f, 0.95f);
        juce::Path combIcon;
        combIcon.startNewSubPath(0.05f, 0.85f); combIcon.lineTo(0.2f, 0.15f); combIcon.lineTo(0.35f, 0.85f);
        combIcon.lineTo(0.5f, 0.15f); combIcon.lineTo(0.65f, 0.85f); combIcon.lineTo(0.8f, 0.15f); combIcon.lineTo(0.95f, 0.85f);
        juce::Path steinerIcon;
        steinerIcon.startNewSubPath(0.0f, 0.35f); steinerIcon.lineTo(0.42f, 0.35f);
        steinerIcon.lineTo(0.52f, 0.05f); steinerIcon.lineTo(0.85f, 0.90f);

        return {
            { "SVF Morph (LP - BP - HP)",     std::move(morphIcon),   false },
            { "SVF Notch",                    std::move(notchIcon),   false },
            { "Ladder (12-36dB Moog)",        std::move(ladderIcon),  false },
            { "Diode Acid (303)",             std::move(diodeIcon),   false },
            { "Steiner-Parker (Brute Morph)", std::move(steinerIcon), false },
            { "Comb / Karplus",               std::move(combIcon),    false }
        };
    }

    void updateModeControlsVisibility() {
        const int typeIdx = typeBar_.getSelectedIndex();
        slopeBar_.setVisible(typeIdx <= 2);
        morphSlider_.setVisible(typeIdx == 0 || typeIdx == 4 || typeIdx == 5);
    }

    params::ParameterStore& store_;
    FilterResponseView responseView_;
    IconChoiceBar slopeBar_, typeBar_;
    juce::Slider morphSlider_;
    juce::Slider cutoffSlider_, resonanceSlider_, driveSlider_, envAmtSlider_, keyTrackSlider_, spreadSlider_;
    SilkscreenIcon cutoffIcon_{ KnobIconType::Cutoff }, resonanceIcon_{ KnobIconType::Resonance },
                   driveIcon_{ KnobIconType::Drive }, envAmtIcon_{ KnobIconType::EnvAttack },
                   keyTrackIcon_{ KnobIconType::KeyTrack }, spreadIcon_{ KnobIconType::Width };
};

} // namespace shield::ui
