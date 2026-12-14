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
        const auto& c = theme::current();
        const auto bounds = getLocalBounds().toFloat().reduced(2.0f);

        g.setColour(c.plotBg);
        g.fillRoundedRectangle(bounds, 6.0f);
        g.setColour(c.borderSubtle);
        g.drawRoundedRectangle(bounds, 6.0f, 1.2f);

        const auto plot = bounds.reduced(8.0f, 8.0f);
        if (plot.getWidth() <= 4.0f || plot.getHeight() <= 4.0f) {
            return;
        }

        const float zeroDbY = plot.getY() + plot.getHeight() * 0.34f;
        g.setColour(juce::Colour(c.plotGrid));
        g.drawHorizontalLine(static_cast<int>(zeroDbY), plot.getX(), plot.getRight());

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
        const float baseMrph = store_.getBaseValue(params::ParamId::Filter1Morph);

        juce::Path baseFill;
        juce::Path baseStroke = buildResponsePath(plot, zeroDbY, baseType, baseSlope, baseCut, baseRes, baseMrph, &baseFill);

        g.setColour(juce::Colour(c.accentCyanFill));
        g.fillPath(baseFill);
        g.setColour(juce::Colour(c.accentCyan));
        g.strokePath(baseStroke, juce::PathStrokeType(1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // 2. Courbe modulée en direct (ambre)
        if (hasModulation_) {
            const auto modType  = static_cast<dsp::FilterType>(static_cast<int>(modulatedParams_[static_cast<std::size_t>(params::ParamId::Filter1Type)]));
            const auto modSlope = static_cast<dsp::FilterSlope>(static_cast<int>(modulatedParams_[static_cast<std::size_t>(params::ParamId::Filter1Slope)]));
            const float modCut  = modulatedParams_[static_cast<std::size_t>(params::ParamId::Filter1Cutoff)];
            const float modRes  = modulatedParams_[static_cast<std::size_t>(params::ParamId::Filter1Resonance)];
            const float modMrph = modulatedParams_[static_cast<std::size_t>(params::ParamId::Filter1Morph)];

            juce::Path modStroke = buildResponsePath(plot, zeroDbY, modType, modSlope, modCut, modRes, modMrph, nullptr);
            g.setColour(juce::Colour(c.modAmber));
            g.strokePath(modStroke, juce::PathStrokeType(1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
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
                                           float morph,
                                           float freqHz,
                                           float sampleRate = 48000.0f) noexcept {
        const float clampedCut = juce::jlimit(20.0f, sampleRate * 0.45f, cutoffHz);
        const float g = std::tan(3.14159265f * clampedCut / sampleRate);
        const float res = juce::jlimit(0.0f, 1.0f, resonance);
        const float k = 2.0f - 1.96f * res;

        float wLp = 1.0f, wBp = 0.0f, wHp = 0.0f;
        dsp::SvfFilter::computeMorphWeights(morph, wLp, wBp, wHp);

        const float w = 2.0f * 3.14159265f * freqHz / sampleRate;
        const std::complex<float> zInv = std::polar(1.0f, -w);
        const std::complex<float> s = (1.0f - zInv) / (1.0f + zInv);

        const std::complex<float> denom1 = (s * s) + (k * g) * s + (g * g);
        const std::complex<float> num1 = (type == dsp::FilterType::Notch)
            ? ((s * s) + (g * g))
            : (wLp * (g * g) + wBp * (g * s) + wHp * (s * s));

        std::complex<float> H = num1 / denom1;

        if (slope == dsp::FilterSlope::Slope18dB) {
            const std::complex<float> num1p = (type == dsp::FilterType::Notch)
                ? std::complex<float>(g, 0.0f)
                : ((wLp + wBp * 0.5f) * g + (wHp + wBp * 0.5f) * s);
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
                                        float morph,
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
            const float db = juce::jlimit(-36.0f, 18.0f, computeCytomicMagnitudeDb(type, slope, cutoffHz, resonance, morph, freq));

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
          typeBar_(store, params::ParamId::Filter1Type, buildTypeItems()) {
        responseView_.onParameterChanged = [this] { syncFromStore(); };
        addAndMakeVisible(responseView_);

        typeBar_.onSelectionChanged = [this] {
            updateMorphVisibility();
            responseView_.repaint();
        };
        addAndMakeVisible(typeBar_);

        // Curseur linéaire horizontal de Morphing (0 = LP, 0.5 = BP, 1.0 = HP)
        const auto& morphMeta = store_.getMeta(params::ParamId::Filter1Morph);
        morphSlider_.setSliderStyle(juce::Slider::LinearHorizontal);
        morphSlider_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        morphSlider_.setRange(morphMeta.minValue, morphMeta.maxValue, 0.001);
        morphSlider_.setDoubleClickReturnValue(true, morphMeta.defaultValue);
        morphSlider_.onValueChange = [this] {
            store_.setBaseValue(params::ParamId::Filter1Morph, static_cast<float>(morphSlider_.getValue()));
            responseView_.repaint();
        };
        addAndMakeVisible(morphSlider_);

        setupKnob(cutoffSlider_,    cutoffIcon_,    params::ParamId::Filter1Cutoff,    0.3);
        setupKnob(resonanceSlider_, resonanceIcon_, params::ParamId::Filter1Resonance, 1.0);
        setupKnob(driveSlider_,     driveIcon_,     params::ParamId::Filter1Drive,     1.0);
        setupKnob(widthSlider_,     widthIcon_,     params::ParamId::SpatialWidth,     1.0);
        setupKnob(keyTrackSlider_,    keyTrackIcon_,  params::ParamId::Filter1KeyTrack,  1.0);
        syncFromStore();
    }

    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        responseView_.updateFromSnapshot(snap);
        typeBar_.updateModulatedIndex(static_cast<int>(snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::Filter1Type)]));
    }

    void syncFromStore() {
        typeBar_.repaint();
        morphSlider_.setValue(store_.getBaseValue(params::ParamId::Filter1Morph), juce::dontSendNotification);
        cutoffSlider_.setValue(store_.getBaseValue(params::ParamId::Filter1Cutoff), juce::dontSendNotification);
        resonanceSlider_.setValue(store_.getBaseValue(params::ParamId::Filter1Resonance), juce::dontSendNotification);
        driveSlider_.setValue(store_.getBaseValue(params::ParamId::Filter1Drive), juce::dontSendNotification);
        widthSlider_.setValue(store_.getBaseValue(params::ParamId::SpatialWidth), juce::dontSendNotification);
        keyTrackSlider_.setValue(store_.getBaseValue(params::ParamId::Filter1KeyTrack), juce::dontSendNotification);
        updateMorphVisibility();
        responseView_.repaint();
    }

    void refreshModulationState(const mod::ModulationRoutingTable& table) noexcept {
        const std::array<params::ParamId, 6> curveTargets = {
            params::ParamId::Filter1Type,
            params::ParamId::Filter1Slope,
            params::ParamId::Filter1Morph,
            params::ParamId::Filter1Cutoff,
            params::ParamId::Filter1Resonance,
            params::ParamId::Filter1KeyTrack
        };
        responseView_.setModulationActive(table.isAnyTargetModulated(curveTargets));
    }

    void updateModArcs(const std::array<Sample, params::kNumParameters>& modValues) {
        auto updateSlider = [&](juce::Slider& slider, params::ParamId id) {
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

        updateSlider(morphSlider_,     params::ParamId::Filter1Morph);
        updateSlider(cutoffSlider_,    params::ParamId::Filter1Cutoff);
        updateSlider(resonanceSlider_, params::ParamId::Filter1Resonance);
        updateSlider(driveSlider_,     params::ParamId::Filter1Drive);
        updateSlider(widthSlider_,     params::ParamId::SpatialWidth);
        updateSlider(keyTrackSlider_,  params::ParamId::Filter1KeyTrack);
    }

    void registerModulationTargets(ModulationDragOverlay& dragOverlay) {
        dragOverlay.registerTarget(typeBar_,         params::ParamId::Filter1Type);
        dragOverlay.registerTarget(morphSlider_,     params::ParamId::Filter1Morph);
        dragOverlay.registerTarget(cutoffSlider_,    params::ParamId::Filter1Cutoff);
        dragOverlay.registerTarget(resonanceSlider_, params::ParamId::Filter1Resonance);
        dragOverlay.registerTarget(driveSlider_,     params::ParamId::Filter1Drive);
        dragOverlay.registerTarget(widthSlider_,     params::ParamId::SpatialWidth);
        dragOverlay.registerTarget(keyTrackSlider_,  params::ParamId::Filter1KeyTrack);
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

        overlay.registerControl(typeBar_, ControlHelpInfo{
            .title = "Filter 1 Mode",
            .valueProvider = [this] { return typeBar_.getHoveredOrSelectedName(); },
            .actionsHint = "Click: Select (SVF Morph / Notch) | Wheel: Cycle"
        });

        reg(morphSlider_, params::ParamId::Filter1Morph, "Drag: Morph (0% LP -> 50% BP -> 100% HP) | Double-click: LP");

        overlay.registerControl(responseView_, ControlHelpInfo{
            .title = "Filter 1 Frequency Response",
            .valueProvider = [this, fmt] {
                return typeBar_.getHoveredOrSelectedName() + "\n"
                     + "Cutoff: "    + fmt(params::ParamId::Filter1Cutoff)    + "\n"
                     + "Resonance: " + fmt(params::ParamId::Filter1Resonance) + "\n"
                     + "Drive: "     + fmt(params::ParamId::Filter1Drive) + "\n"
                     + "Type: "      + fmt(params::ParamId::Filter1Type) + "\n"
                     + "Morph: "     + fmt(params::ParamId::Filter1Morph) + "\n"
                     + "Key Track: " + fmt(params::ParamId::Filter1KeyTrack); },
            .actionsHint = "Drag X: Cutoff | Drag Y: Resonance\nWheel: Drive | Double-click: Reset"
        });

        reg(cutoffSlider_,    params::ParamId::Filter1Cutoff,    "Drag: Cutoff Freq | Double-click: Reset");
        reg(resonanceSlider_, params::ParamId::Filter1Resonance, "Drag: Resonance | Double-click: Reset");
        reg(driveSlider_,     params::ParamId::Filter1Drive,     "Drag: Filter Drive | Double-click: Reset");
        reg(widthSlider_,     params::ParamId::SpatialWidth,     "Drag: Stereo Width | Double-click: Reset");
        reg(keyTrackSlider_,    params::ParamId::Filter1KeyTrack,   "Drag: Key Track | Double-click: Reset");
        reg(morphSlider_,   params::ParamId::Filter1Morph,  "Drag: LP/BP/HP Morp | Double-Click: Reset");
    }
    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto b = getLocalBounds().toFloat();
        g.setColour(juce::Colour(c.panelBg));
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(juce::Colour(c.borderSubtle));
        g.drawRoundedRectangle(b, 8.0f, 1.0f);

        g.setColour(juce::Colour(c.accentCyan));
        g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
        g.drawText("FILTER", 10, 4, 60, 18, juce::Justification::centredLeft);
    }

    void resized() override {
        const int pad = juce::jmax(4, getHeight() / 36);
        auto area = getLocalBounds().reduced(pad);

        // 1. En-tête : titre "FILTER" à gauche + Pentes (3) + Type (2 : Morph / Notch) à droite
        const int headerH = juce::jmax(20, getHeight() / 10);
        auto header = area.removeFromTop(headerH);
        header.removeFromLeft(50);
        typeBar_.setBounds(header.removeFromRight(juce::jmax(64, header.getWidth() / 2)));
        header.removeFromRight(pad);

        area.removeFromTop(pad);

        // 2. Barre linéaire de Morphing LP -> BP -> HP (visible uniquement en mode SVF Morph)
        const int morphH = juce::jmax(16, static_cast<int>(area.getHeight() * 0.11f));
        auto morphRow = area.removeFromTop(morphH);
        morphSlider_.setBounds(morphRow);
        area.removeFromTop(pad);

        // 3. Rangée du bas : 4 mini-knobs en 1 ligne
        const int knobsH = juce::jmax(36, static_cast<int>(area.getHeight() * 0.28f));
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
        placeKnobCol(keyTrackSlider_,  keyTrackIcon_);
        placeKnobCol(widthSlider_,     widthIcon_);

        area.removeFromBottom(pad);

        // 4. Courbe de réponse fréquentielle interactive
        responseView_.setBounds(area);
    }

private:

    static std::vector<IconChoiceItem> buildTypeItems() {
        // 0 : SVF Morph (courbe continue LP -> BP -> HP)
        juce::Path morphIcon;
        morphIcon.startNewSubPath(0.0f, 0.3f); morphIcon.lineTo(0.45f, 0.3f); morphIcon.lineTo(0.85f, 0.9f);
        morphIcon.startNewSubPath(0.15f, 0.9f); morphIcon.lineTo(0.55f, 0.3f); morphIcon.lineTo(1.0f, 0.3f);

        // 1 : Notch (réjecteur de bande)
        juce::Path notchIcon;
        notchIcon.startNewSubPath(0.0f, 0.25f); notchIcon.lineTo(0.35f, 0.25f); notchIcon.lineTo(0.5f, 0.95f);
        notchIcon.lineTo(0.65f, 0.25f); notchIcon.lineTo(1.0f, 0.25f);

        return {
            { "SVF Morph (LP - BP - HP)", std::move(morphIcon), false },
            { "Notch",                    std::move(notchIcon), false }
        };
    }

    void updateMorphVisibility() {
        morphSlider_.setVisible(typeBar_.getSelectedIndex() == 0);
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
    IconChoiceBar typeBar_;
    juce::Slider morphSlider_;
    juce::Slider cutoffSlider_, resonanceSlider_, driveSlider_, widthSlider_, keyTrackSlider_;
    SilkscreenIcon cutoffIcon_{ KnobIconType::Cutoff };
    SilkscreenIcon resonanceIcon_{ KnobIconType::Resonance };
    SilkscreenIcon driveIcon_{ KnobIconType::Drive };
    SilkscreenIcon widthIcon_{ KnobIconType::Width };
    SilkscreenIcon keyTrackIcon_{ KnobIconType::KeyTrack };
};

} // namespace shield::ui
