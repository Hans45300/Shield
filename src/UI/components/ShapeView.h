#pragma once

#include "dsp/shapes/ShapeEngine.h"
#include "modulation/StochasticShapes.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include "ui/components/ShapeParamIds.h"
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
        hasModulatedParams_ = true;
        if (ids_.categoryId.has_value()) {
            livePhase_ = snap.modulation.lfo1Phase;
        }
        repaint();
    }

    void paint(juce::Graphics& g) override {
        const auto bounds = getLocalBounds().toFloat().reduced(4.0f);

        g.setColour(juce::Colour(0xff14181f));
        g.fillRoundedRectangle(bounds, 8.0f);

        g.setColour(juce::Colour(0xff252c37));
        g.drawRoundedRectangle(bounds, 8.0f, 1.5f);

        const float midY = bounds.getCentreY();
        const float midX = bounds.getCentreX();
        g.setColour(juce::Colour(0x33ffffff));
        g.drawHorizontalLine(static_cast<int>(midY), bounds.getX() + 8.0f, bounds.getRight() - 8.0f);
        g.drawVerticalLine(static_cast<int>(midX), bounds.getY() + 8.0f, bounds.getBottom() - 8.0f);

        const auto plotArea = bounds.reduced(12.0f, 16.0f);
        const float halfH = plotArea.getHeight() * 0.5f;

        // 1. Live audio output waveform (Oscillator view only)
        if (!ids_.categoryId.has_value()) {
            juce::Path livePath;
            for (std::size_t i = 0; i < liveWaveform_.size(); ++i) {
                const float x = plotArea.getX() + (static_cast<float>(i) / static_cast<float>(liveWaveform_.size() - 1)) * plotArea.getWidth();
                const float y = midY - juce::jlimit(-1.2f, 1.2f, liveWaveform_[i]) * halfH;
                if (i == 0) livePath.startNewSubPath(x, y);
                else        livePath.lineTo(x, y);
            }
            g.setColour(juce::Colour(0x4438bdf8));
            g.strokePath(livePath, juce::PathStrokeType(1.5f));
        }

        // 2. Base static shape curve (cyan)
        std::array<Sample, 256> basePreview{};
        evaluatePreviewCurve(false, basePreview);

        juce::Path basePath;
        for (std::size_t i = 0; i < basePreview.size(); ++i) {
            const float x = plotArea.getX() + (static_cast<float>(i) / static_cast<float>(basePreview.size() - 1)) * plotArea.getWidth();
            const float y = midY - basePreview[i] * halfH;
            if (i == 0) basePath.startNewSubPath(x, y);
            else        basePath.lineTo(x, y);
        }
        g.setColour(juce::Colour(0xff38bdf8));
        g.strokePath(basePath, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // 3. Modulated curve in real time (amber)
        if (hasModulatedParams_) {
            std::array<Sample, 256> modPreview{};
            evaluatePreviewCurve(true, modPreview);

            juce::Path modPath;
            for (std::size_t i = 0; i < modPreview.size(); ++i) {
                const float x = plotArea.getX() + (static_cast<float>(i) / static_cast<float>(modPreview.size() - 1)) * plotArea.getWidth();
                const float y = midY - modPreview[i] * halfH;
                if (i == 0) modPath.startNewSubPath(x, y);
                else        modPath.lineTo(x, y);
            }
            g.setColour(juce::Colour(0xfff59e0b));
            g.strokePath(modPath, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // 4. Live phase cursor (LFO view)
        if (ids_.categoryId.has_value() && livePhase_ >= 0.0f) {
            const float cursorX = plotArea.getX() + juce::jlimit(0.0f, 1.0f, livePhase_) * plotArea.getWidth();
            g.setColour(juce::Colour(0xccf59e0b));
            g.drawLine(cursorX, plotArea.getY(), cursorX, plotArea.getBottom(), 1.5f);
        }
    }
    void mouseDown(const juce::MouseEvent& e) override {
        lastMousePos_ = e.position;
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        const auto delta = e.position - lastMousePos_;
        lastMousePos_ = e.position;

        if (e.mods.isRightButtonDown() && e.mods.isShiftDown()) {
            const float curSkew = store_.getBaseValue(ids_.skew);
            store_.setBaseValue(ids_.skew, curSkew + delta.x * 0.004f);

            const float curRect = store_.getBaseValue(ids_.rectify);
            store_.setBaseValue(ids_.rectify, curRect - delta.y * 0.004f);
        } else if (e.mods.isRightButtonDown()) {
            const float curShapeP = store_.getBaseValue(ids_.shapeParam);
            store_.setBaseValue(ids_.shapeParam, curShapeP + delta.x * 0.004f);

            const float curSlew = store_.getBaseValue(ids_.edgeSlew);
            store_.setBaseValue(ids_.edgeSlew, curSlew - delta.y * 0.004f);
        } else if (e.mods.isShiftDown()) {
            const float curPhase = store_.getBaseValue(ids_.phaseOffset);
            float nextPhase = curPhase + delta.x * 0.004f;
            nextPhase -= std::floor(nextPhase);
            store_.setBaseValue(ids_.phaseOffset, nextPhase);

            const float curStretch = store_.getBaseValue(ids_.phaseStretch);
            store_.setBaseValue(ids_.phaseStretch, curStretch - delta.y * 0.04f);
        } else {
            const float curBend = store_.getBaseValue(ids_.bend);
            store_.setBaseValue(ids_.bend, curBend + delta.x * 0.005f);

            const float curFold = store_.getBaseValue(ids_.fold);
            store_.setBaseValue(ids_.fold, curFold - delta.y * 0.03f);
        }

        if (onParameterChanged) {
            onParameterChanged();
        }
        repaint();
    }

    void mouseUp(const juce::MouseEvent& e) override {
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
                    store_.setBaseValue(ids_.bend, 0.0f);
                    store_.setBaseValue(ids_.fold, 1.0f);
                }
                if (result == 2 || result == 5) {
                    store_.setBaseValue(ids_.shapeParam, 0.5f);
                    store_.setBaseValue(ids_.edgeSlew, 0.0f);
                }
                if (result == 3 || result == 5) {
                    store_.setBaseValue(ids_.phaseOffset, 0.0f);
                    store_.setBaseValue(ids_.phaseStretch, 1.0f);
                }
                if (result == 4 || result == 5) {
                    store_.setBaseValue(ids_.skew, 0.5f);
                    store_.setBaseValue(ids_.rectify, 0.0f);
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
        store_.setBaseValue(ids_.phaseStretch, curStretch + wheel.deltaY * 0.5f);
        if (onParameterChanged) {
            onParameterChanged();
        }
        repaint();
    }

private:
    void evaluatePreviewCurve(bool useModulated, std::array<Sample, 256>& outPreview) const noexcept {
        const dsp::ShapeChainConfig cfg = buildChainConfig(useModulated);

        if (ids_.categoryId.has_value()) {
            const int cat = static_cast<int>(store_.getBaseValue(*ids_.categoryId));
            if (cat > 0 && cat <= 4) {
                mod::StochasticShapes previewStoch;
                previewStoch.initSeed(0x51E1DULL);
                const auto stochCat = static_cast<mod::LfoShapeCategory>(cat);

                constexpr float kPreviewCycles = 8.0f;
                for (std::size_t i = 0; i < outPreview.size(); ++i) {
                    const float totalPhase = (static_cast<float>(i) / static_cast<float>(outPreview.size())) * kPreviewCycles;
                    Sample p = totalPhase - std::floor(totalPhase);

                    for (const auto& proc : cfg.processors) {
                        if (!proc.enabled) continue;
                        if (proc.type == dsp::ShapeProcessorType::PhaseOffset)  p = dsp::ShapeProcessors::processPhaseOffset(p, proc.param1);
                        if (proc.type == dsp::ShapeProcessorType::PhaseStretch) p = dsp::ShapeProcessors::processPhaseStretch(p, proc.param1);
                        if (proc.type == dsp::ShapeProcessorType::Skew)         p = dsp::ShapeProcessors::processSkew(p, proc.param1);
                    }

                    Sample val = previewStoch.tick(stochCat, p);

                    for (const auto& proc : cfg.processors) {
                        if (!proc.enabled) continue;
                        if (proc.type == dsp::ShapeProcessorType::Bend)    val = dsp::ShapeProcessors::processBend(val, proc.param1);
                        if (proc.type == dsp::ShapeProcessorType::Fold)    val = dsp::ShapeProcessors::processFold(val, proc.param1);
                        if (proc.type == dsp::ShapeProcessorType::Rectify) val = dsp::ShapeProcessors::processRectify(val, proc.param1);
                    }

                    outPreview[i] = val;
                }
                return;
            }
        }

        dsp::ShapeEngine::evaluatePreview(cfg, outPreview);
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
        const float rectify      = readVal(ids_.rectify);

        cfg.processors[0] = { dsp::ShapeProcessorType::PhaseOffset,  phaseOffset != 0.0f,           phaseOffset,  0.0f };
        cfg.processors[1] = { dsp::ShapeProcessorType::PhaseStretch, phaseStretch != 1.0f,          phaseStretch, 0.0f };
        cfg.processors[2] = { dsp::ShapeProcessorType::Skew,         std::abs(skew - 0.5f) > 1e-4f, skew,         0.0f };
        cfg.processors[3] = { dsp::ShapeProcessorType::Bend,         bend != 0.0f,                  bend,         0.0f };
        cfg.processors[4] = { dsp::ShapeProcessorType::Fold,         fold > 1.001f,                 fold,         0.0f };
        cfg.processors[5] = { dsp::ShapeProcessorType::Rectify,      rectify > 1e-4f,               rectify,      0.0f };
        return cfg;
    }

    params::ParameterStore& store_;
    ShapeParamIds ids_;
    std::array<Sample, params::kSnapshotWaveformPoints> liveWaveform_{};
    std::array<Sample, params::kNumParameters> modulatedParams_{};
    bool hasModulatedParams_{ false };
    float livePhase_{ -1.0f };
    juce::Point<float> lastMousePos_{};
};

} // namespace shield::ui
