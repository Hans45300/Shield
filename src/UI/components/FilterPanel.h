#pragma once

#include "common/Math.h"
#include "dsp/filters/SvfFilter.h"
#include "modulation/ModulationTypes.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include "ui/components/HoverTooltipOverlay.h"
#include "ui/components/IconChoiceBar.h"
#include "ui/components/ModulationDragOverlay.h"
#include "ui/components/SilkscreenIcon.h"
#include <array>
#include <cmath>
#include <complex>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class FilterResponseView : public juce::Component {
public:
    explicit FilterResponseView(params::ParameterStore& store) noexcept : store_(store) {
        setRepaintsOnMouseActivity(true);
    }

    std::function<void()> onParameterChanged;

    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        modulatedParams_ = snap.modulation.modulatedValues;
        if (hasModulation_) {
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
        const auto bounds = getLocalBounds().toFloat().reduced(2.0f);

        g.setColour(juce::Colour(0xff14181f));
        g.fillRoundedRectangle(bounds, 6.0f);
        g.setColour(juce::Colour(0xff252c37));
        g.drawRoundedRectangle(bounds, 6.0f, 1.2f);

        const auto plot = bounds.reduced(8.0f, 8.0f);
        if (plot.getWidth() <= 4.0f || plot.getHeight() <= 4.0f) {
            return;
        }

        // Ligne de référence 0 dB
        const float zeroDbY = plot.getY() + plot.getHeight() * 0.34f;
        g.setColour(juce::Colour(0x28ffffff));
        g.drawHorizontalLine(static_cast<int>(zeroDbY), plot.getX(), plot.getRight());

        // Repères logarithmiques discrets (100 Hz, 1 kHz, 10 kHz)
        constexpr float kFreqMarkers[3] = { 100.0f, 1000.0f, 10000.0f };
        for (float f : kFreqMarkers) {
            const float normX = std::log2(f / 20.0f) / std::log2(20000.0f / 20.0f);
            const float gx = plot.getX() + normX * plot.getWidth();
            g.drawVerticalLine(static_cast<int>(gx), plot.getY(), plot.getBottom());
        }

        // 1. Courbe de base (cyan)
        const auto baseType  = static_cast<dsp::FilterType>(static_cast<int>(store_.getBaseValue(params::ParamId::Filter1Type)));
        const auto baseSlope = static_cast<dsp::FilterSlope>(static_cast<int>(store_.getBaseValue(params::ParamId::Filter1Slope)));
        const float baseCut  = store_.getBaseValue(params::ParamId::Filter1Cutoff);
        const float baseRes  = store_.getBaseValue(params::ParamId::Filter1Resonance);

        juce::Path baseFill;
        juce::Path baseStroke = buildResponsePath(plot, zeroDbY, baseType, baseSlope, baseCut, baseRes, &baseFill);

        g.setColour(juce::Colour(0x2238bdf8));
        g.fillPath(baseFill);
        g.setColour(juce::Colour(0xff38bdf8));
        g.strokePath(baseStroke, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // 2. Courbe modulée en direct (ambre)
        if (hasModulation_) {
            const auto modType  = static_cast<dsp::FilterType>(static_cast<int>(modulatedParams_[static_cast<std::size_t>(params::ParamId::Filter1Type)]));
            const auto modSlope = static_cast<dsp::FilterSlope>(static_cast<int>(modulatedParams_[static_cast<std::size_t>(params::ParamId::Filter1Slope)]));
            const float modCut  = modulatedParams_[static_cast<std::size_t>(params::ParamId::Filter1Cutoff)];
            const float modRes  = modulatedParams_[static_cast<std::size_t>(params::ParamId::Filter1Resonance)];

            juce::Path modStroke = buildResponsePath(plot, zeroDbY, modType, modSlope, modCut, modRes, nullptr);
            g.setColour(juce::Colour(0xfff59e0b));
            g.strokePath(modStroke, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        lastMousePos_ = e.position;
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        const auto delta = e.position - lastMousePos_;
        lastMousePos_ = e.position;

        const float curCut = store_.getBaseValue(params::ParamId::Filter1Cutoff);
        const float nextCut = juce::jlimit(20.0f, 20000.0f, curCut * std::exp2(delta.x * 0.035f));
        store_.setBaseValue(params::ParamId::Filter1Cutoff, nextCut);

        const float curRes = store_.getBaseValue(params::ParamId::Filter1Resonance);
        store_.setBaseValue(params::ParamId::Filter1Resonance, curRes - delta.y * 0.006f);

        if (onParameterChanged) {
            onParameterChanged();
        }
        repaint();
    }

    void mouseDoubleClick(const juce::MouseEvent&) override {
        store_.setBaseValue(params::ParamId::Filter1Cutoff, store_.getMeta(params::ParamId::Filter1Cutoff).defaultValue);
        store_.setBaseValue(params::ParamId::Filter1Resonance, store_.getMeta(params::ParamId::Filter1Resonance).defaultValue);
        if (onParameterChanged) {
            onParameterChanged();
        }
        repaint();
    }

    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override {
        const float curDrive = store_.getBaseValue(params::ParamId::Filter1Drive);
        store_.setBaseValue(params::ParamId::Filter1Drive, curDrive + wheel.deltaY * 0.5f);
        if (onParameterChanged) {
            onParameterChanged();
        }
        repaint();
    }

private:
    static float computeCytomicMagnitudeDb(dsp::FilterType type,
                                           dsp::FilterSlope slope,
                                           float cutoffHz,
                                           float resonance,
                                           float freqHz,
                                           float sampleRate = 48000.0f) noexcept {
        const float clampedCut = juce::jlimit(20.0f, sampleRate * 0.45f, cutoffHz);
        const float g = std::tan(3.14159265f * clampedCut / sampleRate);
        const float res = juce::jlimit(0.0f, 1.0f, resonance);
        const float k = 2.0f - 1.96f * res;

        const float w = 2.0f * 3.14159265f * freqHz / sampleRate;
        const std::complex<float> zInv = std::polar(1.0f, -w);
        const std::complex<float> s = (1.0f - zInv) / (1.0f + zInv);

        const std::complex<float> denom1 = (s * s) + (k * g) * s + (g * g);
        std::complex<float> num1{};
        switch (type) {
            case dsp::FilterType::Highpass: num1 = s * s; break;
            case dsp::FilterType::Bandpass: num1 = g * s; break;
            case dsp::FilterType::Notch:    num1 = (s * s) + (g * g); break;
            case dsp::FilterType::Lowpass:
            default:                        num1 = std::complex<float>(g * g, 0.0f); break;
        }
        std::complex<float> H = num1 / denom1;

        if (slope == dsp::FilterSlope::Slope18dB) {
            const std::complex<float> num1p = (type == dsp::FilterType::Highpass) ? s : std::complex<float>(g, 0.0f);
            H *= num1p / (s + g);
        } else if (slope == dsp::FilterSlope::Slope24dB) {
            constexpr float kButterworth = 1.41421356f;
            const std::complex<float> denom2 = (s * s) + (kButterworth * g) * s + (g * g);
            H *= (num1 / denom2);
        }

        const float mag = std::abs(H);
        return 20.0f * std::log10(std::max(1e-4f, mag));
    }

    static juce::Path buildResponsePath(juce::Rectangle<float> plot,
                                        float zeroDbY,
                                        dsp::FilterType type,
                                        dsp::FilterSlope slope,
                                        float cutoffHz,
                                        float resonance,
                                        juce::Path* outFill) {
        constexpr std::size_t kPoints = 96;
        constexpr float kMinFreq = 20.0f;
        constexpr float kMaxFreq = 20000.0f;
        const float logRatio = std::log2(kMaxFreq / kMinFreq);

        const float pxPerDbTop = (zeroDbY - plot.getY()) / 18.0f;
        const float pxPerDbBot = (plot.getBottom() - zeroDbY) / 36.0f;

        juce::Path stroke;
        if (outFill != nullptr) {
            outFill->startNewSubPath(plot.getX(), plot.getBottom());
        }

        for (std::size_t i = 0; i < kPoints; ++i) {
            const float normX = static_cast<float>(i) / static_cast<float>(kPoints - 1);
            const float freq = kMinFreq * std::exp2(normX * logRatio);
            const float db = juce::jlimit(-36.0f, 18.0f, computeCytomicMagnitudeDb(type, slope, cutoffHz, resonance, freq));

            const float x = plot.getX() + normX * plot.getWidth();
            const float y = (db >= 0.0f)
                ? (zeroDbY - db * pxPerDbTop)
                : (zeroDbY - db * pxPerDbBot);

            if (i == 0) stroke.startNewSubPath(x, y);
            else        stroke.lineTo(x, y);

            if (outFill != nullptr) {
                outFill->lineTo(x, y);
            }
        }

        if (outFill != nullptr) {
            outFill->lineTo(plot.getRight(), plot.getBottom());
            outFill->closeSubPath();
        }
        return stroke;
    }

    params::ParameterStore& store_;
    std::array<Sample, params::kNumParameters> modulatedParams_{};
    bool hasModulation_{ false };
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
        typeBar_.onSelectionChanged  = [this] { responseView_.repaint(); };
        addAndMakeVisible(slopeBar_);
        addAndMakeVisible(typeBar_);

        setupKnob(cutoffSlider_,    cutoffIcon_,    params::ParamId::Filter1Cutoff,    0.3);
        setupKnob(resonanceSlider_, resonanceIcon_, params::ParamId::Filter1Resonance, 1.0);
        setupKnob(driveSlider_,     driveIcon_,     params::ParamId::Filter1Drive,     1.0);
        setupKnob(widthSlider_,     widthIcon_,     params::ParamId::SpatialWidth,     1.0);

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
        cutoffSlider_.setValue(store_.getBaseValue(params::ParamId::Filter1Cutoff), juce::dontSendNotification);
        resonanceSlider_.setValue(store_.getBaseValue(params::ParamId::Filter1Resonance), juce::dontSendNotification);
        driveSlider_.setValue(store_.getBaseValue(params::ParamId::Filter1Drive), juce::dontSendNotification);
        widthSlider_.setValue(store_.getBaseValue(params::ParamId::SpatialWidth), juce::dontSendNotification);
        responseView_.repaint();
    }

    void refreshModulationState(const mod::ModulationRoutingTable& table) noexcept {
        const std::array<params::ParamId, 4> curveTargets = {
            params::ParamId::Filter1Type,
            params::ParamId::Filter1Slope,
            params::ParamId::Filter1Cutoff,
            params::ParamId::Filter1Resonance
        };
        responseView_.setModulationActive(table.isAnyTargetModulated(curveTargets));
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

        updateKnob(cutoffSlider_,    params::ParamId::Filter1Cutoff);
        updateKnob(resonanceSlider_, params::ParamId::Filter1Resonance);
        updateKnob(driveSlider_,     params::ParamId::Filter1Drive);
        updateKnob(widthSlider_,     params::ParamId::SpatialWidth);
    }

    void registerModulationTargets(ModulationDragOverlay& dragOverlay) {
        dragOverlay.registerTarget(slopeBar_,        params::ParamId::Filter1Slope);
        dragOverlay.registerTarget(typeBar_,         params::ParamId::Filter1Type);
        dragOverlay.registerTarget(cutoffSlider_,    params::ParamId::Filter1Cutoff);
        dragOverlay.registerTarget(resonanceSlider_, params::ParamId::Filter1Resonance);
        dragOverlay.registerTarget(driveSlider_,     params::ParamId::Filter1Drive);
        dragOverlay.registerTarget(widthSlider_,     params::ParamId::SpatialWidth);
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

        overlay.registerControl(slopeBar_, ControlHelpInfo{
            .title = "Filter 1 Slope",
            .valueProvider = [this] { return slopeBar_.getHoveredOrSelectedName(); },
            .actionsHint = "Click: Select Slope (12 / 18 / 24 dB) | Wheel: Cycle"
        });

        overlay.registerControl(typeBar_, ControlHelpInfo{
            .title = "Filter 1 Topology",
            .valueProvider = [this] { return typeBar_.getHoveredOrSelectedName(); },
            .actionsHint = "Click: Select Mode (LP / HP / BP / Notch) | Wheel: Cycle"
        });

        overlay.registerControl(responseView_, ControlHelpInfo{
            .title = "Filter 1 Frequency Response",
            .valueProvider = [this, fmt] {
                return slopeBar_.getHoveredOrSelectedName() + " " + typeBar_.getHoveredOrSelectedName() + "\n"
                     + "Cutoff: "    + fmt(params::ParamId::Filter1Cutoff)    + "\n"
                     + "Resonance: " + fmt(params::ParamId::Filter1Resonance) + "\n"
                     + "Drive: "     + fmt(params::ParamId::Filter1Drive);
            },
            .actionsHint = "Drag X: Cutoff | Drag Y: Resonance\nWheel: Drive | Double-click: Reset"
        });

        reg(cutoffSlider_,    params::ParamId::Filter1Cutoff,    "Drag: Cutoff Freq | Double-click: Reset");
        reg(resonanceSlider_, params::ParamId::Filter1Resonance, "Drag: Resonance | Double-click: Reset");
        reg(driveSlider_,     params::ParamId::Filter1Drive,     "Drag: Filter Drive | Double-click: Reset");
        reg(widthSlider_,     params::ParamId::SpatialWidth,     "Drag: Stereo Width | Double-click: Reset");
    }

    void paint(juce::Graphics& g) override {
        const auto b = getLocalBounds().toFloat();
        g.setColour(juce::Colour(0xff11151c));
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(juce::Colour(0xff232a35));
        g.drawRoundedRectangle(b, 8.0f, 1.0f);

        g.setColour(juce::Colour(0xff38bdf8));
        g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
        g.drawText("FILTER", 10, 4, 80, 18, juce::Justification::centredLeft);
    }

    void resized() override {
        const int pad = juce::jmax(4, getHeight() / 36);
        auto area = getLocalBounds().reduced(pad);

        // 1. En-tête : titre "FILTER" à gauche + Pentes (3 vignettes) + Modes (4 vignettes) à droite
        const int headerH = juce::jmax(20, getHeight() / 10);
        auto header = area.removeFromTop(headerH);
        header.removeFromLeft(56);

        const int totalBarsW = header.getWidth();
        const int typeBarW   = static_cast<int>(totalBarsW * 0.56f);
        typeBar_.setBounds(header.removeFromRight(typeBarW));
        header.removeFromRight(pad);
        slopeBar_.setBounds(header);

        area.removeFromTop(pad);

        // 2. Rangée du bas : 4 mini-knobs en 1 ligne
        const int knobsH = juce::jmax(38, static_cast<int>(area.getHeight() * 0.25f));
        auto knobsArea = area.removeFromBottom(knobsH);
        const int colW = knobsArea.getWidth() / 4;

        auto placeKnobCol = [&](juce::Slider& s, SilkscreenIcon& icon) {
            auto cell = knobsArea.removeFromLeft(colW).reduced(2, 0);
            icon.setBounds(cell.removeFromTop(juce::jmax(11, cell.getHeight() / 4)));
            const int sz = juce::jmin(cell.getHeight(), cell.getWidth()) - 2;
            s.setBounds(cell.withSizeKeepingCentre(sz, sz));
        };

        placeKnobCol(cutoffSlider_,    cutoffIcon_);
        placeKnobCol(resonanceSlider_, resonanceIcon_);
        placeKnobCol(driveSlider_,     driveIcon_);
        placeKnobCol(widthSlider_,     widthIcon_);

        area.removeFromBottom(pad);

        // 3. Courbe de réponse fréquentielle interactive
        responseView_.setBounds(area);
    }

private:
    static std::vector<IconChoiceItem> buildSlopeItems() {
        // 3 courbes de coupure de plus en plus raides (12 dB, 18 dB, 24 dB)
        juce::Path p12;
        p12.startNewSubPath(0.0f, 0.25f); p12.lineTo(0.45f, 0.25f); p12.lineTo(1.0f, 0.65f);

        juce::Path p18;
        p18.startNewSubPath(0.0f, 0.25f); p18.lineTo(0.45f, 0.25f); p18.lineTo(0.85f, 0.85f);

        juce::Path p24;
        p24.startNewSubPath(0.0f, 0.25f); p24.lineTo(0.45f, 0.25f); p24.lineTo(0.68f, 0.95f);

        return {
            { "12 dB/oct", std::move(p12), false },
            { "18 dB/oct", std::move(p18), false },
            { "24 dB/oct", std::move(p24), false }
        };
    }

    static std::vector<IconChoiceItem> buildTypeItems() {
        juce::Path lp;
        lp.startNewSubPath(0.0f, 0.3f); lp.lineTo(0.55f, 0.3f); lp.lineTo(1.0f, 0.9f);

        juce::Path hp;
        hp.startNewSubPath(0.0f, 0.9f); hp.lineTo(0.45f, 0.3f); hp.lineTo(1.0f, 0.3f);

        juce::Path bp;
        bp.startNewSubPath(0.0f, 0.9f); bp.lineTo(0.45f, 0.2f); bp.lineTo(0.55f, 0.2f); bp.lineTo(1.0f, 0.9f);

        juce::Path notch;
        notch.startNewSubPath(0.0f, 0.25f); notch.lineTo(0.35f, 0.25f); notch.lineTo(0.5f, 0.95f);
        notch.lineTo(0.65f, 0.25f); notch.lineTo(1.0f, 0.25f);

        return {
            { "Lowpass",  std::move(lp),    false },
            { "Highpass", std::move(hp),    false },
            { "Bandpass", std::move(bp),    false },
            { "Notch",    std::move(notch), false }
        };
    }

    void setupKnob(juce::Slider& s, SilkscreenIcon& icon, params::ParamId id, double skew) {
        const auto& meta = store_.getMeta(id);
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        s.setRange(meta.minValue, meta.maxValue, 0.001);
        s.setDoubleClickReturnValue(true, meta.defaultValue);
        if (skew != 1.0) {
            s.setSkewFactor(skew);
        }
        s.onValueChange = [this, &s, id] {
            store_.setBaseValue(id, static_cast<float>(s.getValue()));
            responseView_.repaint();
        };
        addAndMakeVisible(s);
        addAndMakeVisible(icon);
    }

    params::ParameterStore& store_;
    FilterResponseView responseView_;
    IconChoiceBar slopeBar_;
    IconChoiceBar typeBar_;

    juce::Slider cutoffSlider_, resonanceSlider_, driveSlider_, widthSlider_;
    SilkscreenIcon cutoffIcon_{ KnobIconType::Cutoff };
    SilkscreenIcon resonanceIcon_{ KnobIconType::Resonance };
    SilkscreenIcon driveIcon_{ KnobIconType::Drive };
    SilkscreenIcon widthIcon_{ KnobIconType::Width };
};

} // namespace shield::ui
