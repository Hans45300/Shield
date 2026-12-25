#pragma once

#include "dsp/filters/StereoFormantFilter.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include "UI/theme/ShieldLookAndFeel.h"
#include <array>
#include <cmath>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class FormantXyPad : public juce::Component {
public:
    explicit FormantXyPad(params::ParameterStore& store) noexcept : store_(store) {
        setRepaintsOnMouseActivity(true);
    }

    std::function<void()> onParameterChanged;

    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        modX_ = snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::FormantX)];
        modY_ = snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::FormantY)];
        if (hasModulation_) repaint();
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

        const auto plot = bounds.reduced(8.0f);
        if (plot.getWidth() <= 4.0f || plot.getHeight() <= 4.0f) return;

        g.setColour(juce::Colour(c.plotGrid));
        g.drawHorizontalLine(static_cast<int>(plot.getCentreY()), plot.getX(), plot.getRight());
        g.drawVerticalLine(static_cast<int>(plot.getCentreX()), plot.getY(), plot.getBottom());

        const float baseX = store_.getBaseValue(params::ParamId::FormantX);
        const float baseY = store_.getBaseValue(params::ParamId::FormantY);
        const float evalX = hasModulation_ ? modX_ : baseX;
        const float evalY = hasModulation_ ? modY_ : baseY;
        const int modeIdx = juce::jlimit(0, 3, static_cast<int>(store_.getBaseValue(params::ParamId::FormantMode)));
        const auto mode = static_cast<dsp::FormantMode>(modeIdx);
        const float shift = store_.getBaseValue(params::ParamId::FormantShift);
        const float res = store_.getBaseValue(params::ParamId::FormantResonance);
        const float spread = store_.getBaseValue(params::ParamId::FormantSpread);

        const auto snap = dsp::StereoFormantFilter::evaluateBandSnapshot(mode, evalX, evalY, shift, res, spread);
        juce::Path fillL;
        juce::Path strokeL = buildFormantCurve(plot, snap.freqsL, snap.qs, snap.gains, &fillL);
        g.setColour(juce::Colour(c.accentCyan).withAlpha(0.11f));
        g.fillPath(fillL);
        g.setColour(juce::Colour(c.accentCyan).withAlpha(0.38f));
        g.strokePath(strokeL, juce::PathStrokeType(1.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        if (spread > 0.02f) {
            juce::Path strokeR = buildFormantCurve(plot, snap.freqsR, snap.qs, snap.gains, nullptr);
            g.setColour(juce::Colour(c.modAmber).withAlpha(0.45f));
            g.strokePath(strokeR, juce::PathStrokeType(1.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        constexpr std::array<std::array<const char*, 4>, 4> kCornerLabels = {{
            { "EE", "EH", "AH", "OO" },
            { "ER", "OH", "AW", "UH" },
            { "II", "AE", "AA", "OU" },
            { "R3", "R4", "R1", "R2" }
        }};
        const auto& labels = kCornerLabels[static_cast<std::size_t>(modeIdx)];
        g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
        g.setColour(juce::Colour(c.textMuted));
        g.drawText(labels[0], plot.reduced(2.0f), juce::Justification::topLeft);
        g.drawText(labels[1], plot.reduced(2.0f), juce::Justification::topRight);
        g.drawText(labels[2], plot.reduced(2.0f), juce::Justification::bottomLeft);
        g.drawText(labels[3], plot.reduced(2.0f), juce::Justification::bottomRight);

        auto toPt = [&](float nx, float ny) {
            return juce::Point<float>(plot.getX() + nx * plot.getWidth(),
                                      plot.getY() + (1.0f - ny) * plot.getHeight());
        };

        const auto basePt = toPt(baseX, baseY);
        if (hasModulation_) {
            const auto modPt = toPt(modX_, modY_);
            g.setColour(juce::Colour(c.modAmber).withAlpha(0.55f));
            g.drawLine(basePt.x, basePt.y, modPt.x, modPt.y, 1.2f);
            g.setColour(juce::Colour(c.modAmber));
            g.drawEllipse(modPt.x - 4.5f, modPt.y - 4.5f, 9.0f, 9.0f, 1.4f);
        }

        g.setColour(juce::Colour(c.accentCyanFill));
        g.fillEllipse(basePt.x - 7.5f, basePt.y - 7.5f, 15.0f, 15.0f);
        g.setColour(juce::Colour(c.accentCyan));
        g.fillEllipse(basePt.x - 4.5f, basePt.y - 4.5f, 9.0f, 9.0f);
    }

    void mouseDown(const juce::MouseEvent& e) override {
        store_.beginParameterGesture(params::ParamId::FormantX);
        store_.beginParameterGesture(params::ParamId::FormantY);
        gestureActive_ = true;
        applyMouse(e.position);
    }

    void mouseDrag(const juce::MouseEvent& e) override { applyMouse(e.position); }

    void mouseUp(const juce::MouseEvent&) override {
        if (gestureActive_) {
            store_.endParameterGesture(params::ParamId::FormantY);
            store_.endParameterGesture(params::ParamId::FormantX);
            gestureActive_ = false;
        }
    }

    void mouseDoubleClick(const juce::MouseEvent&) override {
        store_.commitBaseValueFromUi(params::ParamId::FormantX, store_.getMeta(params::ParamId::FormantX).defaultValue);
        store_.commitBaseValueFromUi(params::ParamId::FormantY, store_.getMeta(params::ParamId::FormantY).defaultValue);
        if (onParameterChanged) onParameterChanged();
        repaint();
    }

    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override {
        store_.commitBaseValueFromUi(params::ParamId::FormantShift, store_.getBaseValue(params::ParamId::FormantShift) + wheel.deltaY * 4.0f);
        if (onParameterChanged) onParameterChanged();
    }

private:
    void applyMouse(juce::Point<float> pos) {
        const auto plot = getLocalBounds().toFloat().reduced(10.0f);
        if (plot.getWidth() <= 0.0f || plot.getHeight() <= 0.0f) return;
        store_.setBaseValueFromUi(params::ParamId::FormantX, juce::jlimit(0.0f, 1.0f, (pos.x - plot.getX()) / plot.getWidth()));
        store_.setBaseValueFromUi(params::ParamId::FormantY, juce::jlimit(0.0f, 1.0f, 1.0f - (pos.y - plot.getY()) / plot.getHeight()));
        if (onParameterChanged) onParameterChanged();
        repaint();
    }

    static juce::Path buildFormantCurve(juce::Rectangle<float> plot,
                                        const std::array<Sample, 4>& freqs,
                                        const std::array<Sample, 4>& qs,
                                        const std::array<Sample, 4>& gains,
                                        juce::Path* outFill) {
        constexpr std::size_t kPoints = 72;
        constexpr float kMinHz = 100.0f, kMaxHz = 8000.0f;
        const float logSpan = std::log2(kMaxHz / kMinHz);

        juce::Path stroke;
        if (outFill != nullptr) outFill->startNewSubPath(plot.getX(), plot.getBottom());

        for (std::size_t i = 0; i < kPoints; ++i) {
            const float normX = static_cast<float>(i) / static_cast<float>(kPoints - 1);
            const float f = kMinHz * std::exp2(normX * logSpan);

            float sumRe = 0.0f, sumIm = 0.0f;
            for (std::size_t b = 0; b < 4; ++b) {
                const float r = f / std::max(20.0f, freqs[b]);
                const float denomRe = 1.0f - r * r;
                const float denomIm = r / std::max(0.5f, qs[b]);
                const float magSq = denomRe * denomRe + denomIm * denomIm;
                // Réponse passe-bande complexe H(jw) = (g * r / Q) * j / ((1 - r^2) + j * (r / Q))
                const float num = gains[b] * denomIm;
                sumRe += (num * denomIm) / magSq;
                sumIm += (num * denomRe) / magSq;
            }
            const float mag = std::sqrt(sumRe * sumRe + sumIm * sumIm);
            const float db = juce::jlimit(-24.0f, 12.0f, 20.0f * std::log10(std::max(1e-4f, mag)));
            const float normY = (db + 24.0f) / 36.0f;

            const float x = plot.getX() + normX * plot.getWidth();
            const float y = plot.getBottom() - normY * plot.getHeight();
            if (i == 0) stroke.startNewSubPath(x, y); else stroke.lineTo(x, y);
            if (outFill != nullptr) outFill->lineTo(x, y);
        }

        if (outFill != nullptr) {
            outFill->lineTo(plot.getRight(), plot.getBottom());
            outFill->closeSubPath();
        }
        return stroke;
    }


    params::ParameterStore& store_;
    float modX_{ 0.5f }, modY_{ 0.5f };
    bool hasModulation_{ false }, gestureActive_{ false };
};

} // namespace shield::ui
