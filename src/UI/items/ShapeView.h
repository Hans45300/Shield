#pragma once

#include "dsp/shapes/ShapeEngine.h"
#include "modulation/ModulationTypes.h"
#include "modulation/StochasticShapes.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include "UI/bindings/ModuleBindings.h"
#include "UI/components/ShapeParamIds.h"
#include "UI/theme/ShieldThemeColors.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class ShapeView : public juce::Component {
public:
    explicit ShapeView(params::ParameterStore& store, ShapeParamIds ids = ShapeParamIds::forOsc1()) noexcept
        : store_(store), ids_(ids) {
        setRepaintsOnMouseActivity(true);
    }

    std::function<void()> onParameterChanged;

    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        liveWaveform_ = snap.waveform.samples;
        modulatedParams_ = snap.modulation.modulatedValues;
        if (ids_.categoryId.has_value() && ids_.lfoIndex < snap.modulation.lfoPhase.size()) {
            livePhase_ = snap.modulation.lfoPhase[ids_.lfoIndex];
            stochHistory_[stochWritePos_] = snap.modulation.lfoValue[ids_.lfoIndex];
            stochWritePos_ = (stochWritePos_ + 1) % stochHistory_.size();
        }
        repaint();
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto bounds = getLocalBounds().toFloat().reduced(2.0f);

        g.setColour(c.plotBg);
        g.fillRect(bounds);
        g.setColour(c.borderSubtle);
        g.drawRect(bounds, 1.0f);

        const auto plot = bounds.reduced(8.0f, 10.0f);
        if (plot.getWidth() <= 4.0f || plot.getHeight() <= 4.0f) {
            return;
        }

        const float midY = plot.getCentreY();
        const float halfH = plot.getHeight() * 0.46f;
        g.setColour(c.plotGrid);
        g.drawHorizontalLine(static_cast<int>(midY), plot.getX(), plot.getRight());

        auto makePaths = [&](const std::array<Sample, 256>& samples, juce::Path& stroke, juce::Path* fill) {
            if (fill != nullptr) {
                fill->startNewSubPath(plot.getX(), midY);
            }
            for (std::size_t i = 0; i < samples.size(); ++i) {
                const float normX = static_cast<float>(i) / static_cast<float>(samples.size() - 1);
                const float x = plot.getX() + normX * plot.getWidth();
                const float y = midY - samples[i] * halfH;
                if (i == 0) stroke.startNewSubPath(x, y);
                else        stroke.lineTo(x, y);
                if (fill != nullptr) fill->lineTo(x, y);
            }
            if (fill != nullptr) {
                fill->lineTo(plot.getRight(), midY);
                fill->closeSubPath();
            }
        };

        // 1. Courbe de base (cyan avec dégradé symétrique depuis l'axe central midY)
        std::array<Sample, 256> basePreview{};
        evaluatePreviewCurve(false, basePreview);

        juce::Path baseStroke, baseFill;
        makePaths(basePreview, baseStroke, &baseFill);

        const auto baseGrad = theme::makeGradient(c.accentCyanFillTop, { plot.getCentreX(), plot.getY() },
                                                  c.accentCyanFill, { plot.getCentreX(), plot.getBottom() }, true);
        g.setGradientFill(baseGrad);
        g.fillPath(baseFill);

        g.setColour(c.accentCyan);
        g.strokePath(baseStroke, juce::PathStrokeType(1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // 2. Courbe modulée en direct (ambre avec remplissage dégradé distinct)
        std::array<Sample, 256> modPreview{};
        if (hasModulatedParams_) {
            evaluatePreviewCurve(true, modPreview);

            juce::Path modStroke, modFill;
            makePaths(modPreview, modStroke, &modFill);

            const auto modGrad = theme::makeGradient(c.modAmberFill, { plot.getCentreX(), plot.getY() },
                                                     c.modAmber.withAlpha(0.03f), { plot.getCentreX(), plot.getBottom() }, true);
            g.setGradientFill(modGrad);
            g.fillPath(modFill);

            g.setColour(c.modAmber);
            g.strokePath(modStroke, juce::PathStrokeType(1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        if (ids_.categoryId.has_value() && ids_.lfoIndex < mod::kNumMonoLfos &&
            std::isfinite(livePhase_) && livePhase_ >= 0.0f) {
            const auto& preview = hasModulatedParams_ ? modPreview : basePreview;
            const int category = static_cast<int>(store_.getBaseValue(*ids_.categoryId));
            const float position = (category > 0 && category <= 4)
                ? 1.0f : juce::jlimit(0.0f, 1.0f, livePhase_);
            const float samplePosition = position * static_cast<float>(preview.size() - 1);
            const auto first = static_cast<std::size_t>(samplePosition);
            const auto second = std::min(first + 1, preview.size() - 1);
            const float fraction = samplePosition - static_cast<float>(first);
            const float value = preview[first] + (preview[second] - preview[first]) * fraction;
            if (std::isfinite(value)) {
                const float x = plot.getX() + position * plot.getWidth();
                const float y = juce::jlimit(plot.getY(), plot.getBottom(), midY - value * halfH);
                g.setColour(c.textPrimary);
                g.fillEllipse(x - 2.5f, y - 2.5f, 5.0f, 5.0f);
            }
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        lastMousePos_ = e.position;
        if (e.mods.isRightButtonDown() && e.mods.isShiftDown()) {
            gestureIdA_ = ids_.skew;
            gestureIdB_ = ids_.rectify;
        } else if (e.mods.isRightButtonDown()) {
            gestureIdA_ = ids_.shapeParam;
            gestureIdB_ = ids_.edgeSlew;
        } else if (e.mods.isShiftDown()) {
            gestureIdA_ = ids_.phaseOffset;
            gestureIdB_ = ids_.phaseStretch;
        } else {
            gestureIdA_ = ids_.bend;
            gestureIdB_ = ids_.fold;
        }
        store_.beginParameterGesture(gestureIdA_);
        store_.beginParameterGesture(gestureIdB_);
        gestureActive_ = true;
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        const auto delta = e.position - lastMousePos_;
        lastMousePos_ = e.position;

        if (e.mods.isRightButtonDown() && e.mods.isShiftDown()) {
            const float curSkew = store_.getBaseValue(ids_.skew);
            store_.setBaseValueFromUi(ids_.skew, curSkew + delta.x * 0.004f);

            const float curRect = store_.getBaseValue(ids_.rectify);
            store_.setBaseValueFromUi(ids_.rectify, curRect - delta.y * 0.004f);
        } else if (e.mods.isRightButtonDown()) {
            const float curShapeP = store_.getBaseValue(ids_.shapeParam);
            store_.setBaseValueFromUi(ids_.shapeParam, curShapeP + delta.x * 0.004f);

            const float curSlew = store_.getBaseValue(ids_.edgeSlew);
            store_.setBaseValueFromUi(ids_.edgeSlew, curSlew - delta.y * 0.004f);
        } else if (e.mods.isShiftDown()) {
            const float curPhase = store_.getBaseValue(ids_.phaseOffset);
            float nextPhase = curPhase + delta.x * 0.004f;
            nextPhase -= std::floor(nextPhase);
            store_.setBaseValueFromUi(ids_.phaseOffset, nextPhase);

            const float curStretch = store_.getBaseValue(ids_.phaseStretch);
            store_.setBaseValueFromUi(ids_.phaseStretch, curStretch - delta.y * 0.04f);
        } else {
            const float curBend = store_.getBaseValue(ids_.bend);
            store_.setBaseValueFromUi(ids_.bend, curBend + delta.x * 0.005f);

            const float curFold = store_.getBaseValue(ids_.fold);
            store_.setBaseValueFromUi(ids_.fold, curFold - delta.y * 0.03f);
        }

        if (onParameterChanged) {
            onParameterChanged();
        }
        repaint();
    }

    void mouseUp(const juce::MouseEvent& e) override {
        if (gestureActive_) {
            store_.endParameterGesture(gestureIdB_);
            store_.endParameterGesture(gestureIdA_);
            gestureActive_ = false;
        }
        if (e.mods.isPopupMenu() && !e.mouseWasDraggedSinceMouseDown()) {
            juce::PopupMenu menu;
            menu.addItem(1, "Reset Bend & Fold");
            menu.addItem(2, "Reset Shape Param & Edge Slew");
            menu.addItem(3, "Reset Phase & Stretch");
            menu.addItem(4, "Reset Skew & Rectify");
            menu.addSeparator();
            menu.addItem(5, "Reset All (Pure Shape)");

            menu.showMenuAsync(juce::PopupMenu::Options(), [this](int result) {
                if (result == 1 || result == 5) {
                    store_.commitBaseValueFromUi(ids_.bend, 0.0f);
                    store_.commitBaseValueFromUi(ids_.fold, 1.0f);
                }
                if (result == 2 || result == 5) {
                    store_.commitBaseValueFromUi(ids_.shapeParam, 0.5f);
                    store_.commitBaseValueFromUi(ids_.edgeSlew, 0.0f);
                }
                if (result == 3 || result == 5) {
                    store_.commitBaseValueFromUi(ids_.phaseOffset, 0.0f);
                    store_.commitBaseValueFromUi(ids_.phaseStretch, 1.0f);
                }
                if (result == 4 || result == 5) {
                    store_.commitBaseValueFromUi(ids_.skew, 0.5f);
                    store_.commitBaseValueFromUi(ids_.rectify, 0.0f);
                }
                if (result != 0) {
                    if (onParameterChanged) onParameterChanged();
                    repaint();
                }
            });
        }
    }

    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override {
        const float curStretch = store_.getBaseValue(ids_.phaseStretch);
        store_.commitBaseValueFromUi(ids_.phaseStretch, curStretch + wheel.deltaY * 0.5f);
        if (onParameterChanged) {
            onParameterChanged();
        }
        repaint();
    }

    void setModulationActive(bool active) noexcept {
        if (hasModulatedParams_ != active) {
            hasModulatedParams_ = active;
            repaint();
        }
    }


private:
    void evaluatePreviewCurve(bool useModulated, std::array<Sample, 256>& outPreview) const noexcept {
        const dsp::ShapeChainConfig cfg = buildChainConfig(useModulated);

        if (ids_.categoryId.has_value()) {
            const int cat = static_cast<int>(store_.getBaseValue(*ids_.categoryId));
            if (cat > 0 && cat <= 4) {
                for (std::size_t i = 0; i < outPreview.size(); ++i) {
                    const std::size_t histIdx = (stochWritePos_ + (i * stochHistory_.size()) / outPreview.size()) % stochHistory_.size();
                    outPreview[i] = stochHistory_[histIdx];
                }
                return;
            }
        }
        dsp::ShapeEngine::evaluatePreview(cfg, outPreview);

        auto readVal = [this, useModulated](params::ParamId id) noexcept -> float {
            if (useModulated && hasModulatedParams_) {
                return modulatedParams_[static_cast<std::size_t>(id)];
            }
            return store_.getBaseValue(id);
        };

        if (ids_.amplitudeId.has_value()) {
            const float amp = readVal(*ids_.amplitudeId);
            const bool isBipolar = !ids_.bipolarId.has_value() || (readVal(*ids_.bipolarId) >= 0.5f);

            for (auto& s : outPreview) {
                const float v = isBipolar ? s : ((s + 1.0f) * 0.5f);
                s = v * amp;
            }
        }
    }

    dsp::ShapeChainConfig buildChainConfig(bool useModulated) const noexcept {
        auto readVal = [this, useModulated](params::ParamId id) noexcept -> float {
            if (useModulated && hasModulatedParams_) {
                return modulatedParams_[static_cast<std::size_t>(id)];
            }
            return store_.getBaseValue(id);
        };

        dsp::ShapeChainConfig cfg{};
        const auto shapeIdx = static_cast<std::uint8_t>(readVal(ids_.shape));
        cfg.base.type = (shapeIdx < static_cast<std::uint8_t>(dsp::BaseShapeType::Count))
            ? static_cast<dsp::BaseShapeType>(shapeIdx)
            : dsp::BaseShapeType::Saw;
        cfg.base.shapeParam = readVal(ids_.shapeParam);
        cfg.edgeSlewPreviewAmount = readVal(ids_.edgeSlew);

        const float phaseOffset  = readVal(ids_.phaseOffset);
        const float phaseStretch = readVal(ids_.phaseStretch);
        const float skew         = readVal(ids_.skew);
        const float bend         = readVal(ids_.bend);
        const float fold         = readVal(ids_.fold);
        const float foldOffset   = ids_.foldOffsetId.has_value() ? readVal(*ids_.foldOffsetId) : 0.0f;
        const float rectify      = readVal(ids_.rectify);

        cfg.processors[0] = { dsp::ShapeProcessorType::PhaseOffset,  phaseOffset != 0.0f,           phaseOffset,  0.0f };
        cfg.processors[1] = { dsp::ShapeProcessorType::PhaseStretch, phaseStretch != 1.0f,          phaseStretch, 0.0f };
        cfg.processors[2] = { dsp::ShapeProcessorType::Skew,         std::abs(skew - 0.5f) > 1e-4f, skew,         0.0f };
        cfg.processors[3] = { dsp::ShapeProcessorType::Bend,         bend != 0.0f,                  bend,         0.0f };
        cfg.processors[4] = { dsp::ShapeProcessorType::Fold,         fold > 1.001f || std::abs(foldOffset) > 1e-4f, fold, foldOffset };
        cfg.processors[5] = { dsp::ShapeProcessorType::Rectify,      rectify > 1e-4f,               rectify,      0.0f };
        return cfg;
    }

    params::ParameterStore& store_;
    ShapeParamIds ids_;
    std::array<Sample, params::kSnapshotWaveformPoints> liveWaveform_{};
    std::array<Sample, params::kNumParameters> modulatedParams_{};
    std::uint64_t stochCycleCounter_{ 0 };
    std::array<float, 128> stochHistory_{};
    std::size_t stochWritePos_{ 0 };
    params::ParamId gestureIdA_{ params::ParamId::Osc1Shape };
    params::ParamId gestureIdB_{ params::ParamId::Osc1Shape };
    bool gestureActive_{ false };
    float prevLivePhase_{ 0.0f };
    bool hasModulatedParams_{ false };
    float livePhase_{ -1.0f };
    juce::Point<float> lastMousePos_{};
};

} // namespace shield::ui
