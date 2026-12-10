#pragma once

#include "dsp/shapes/ShapeEngine.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include <array>
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class ShapeView : public juce::Component {
public:

    std::function<void()> onParameterChanged;
    
    explicit ShapeView(params::ParameterStore& store) noexcept : store_(store) {
        setRepaintsOnMouseActivity(true);
    }

    void updateLiveWaveform(const params::WaveformSnapshot& snap) noexcept {
        liveWaveform_ = snap.samples;
        repaint();
    }

    void paint(juce::Graphics& g) override {
        const auto bounds = getLocalBounds().toFloat().reduced(4.0f);

        // Fond sombre vectoriel + grille subtile
        g.setColour(juce::Colour(0xff14181f));
        g.fillRoundedRectangle(bounds, 8.0f);

        g.setColour(juce::Colour(0xff252c37));
        g.drawRoundedRectangle(bounds, 8.0f, 1.5f);

        const float midY = bounds.getCentreY();
        const float midX = bounds.getCentreX();
        g.setColour(juce::Colour(0x33ffffff));
        g.drawHorizontalLine(static_cast<int>(midY), bounds.getX() + 8.0f, bounds.getRight() - 8.0f);
        g.drawVerticalLine(static_cast<int>(midX), bounds.getY() + 8.0f, bounds.getBottom() - 8.0f);

        // 1. Évaluation de la courbe théorique via le ShapeEngine unifié
        dsp::ShapeChainConfig config{};
        const auto shapeIdx = static_cast<std::uint8_t>(store_.getBaseValue(params::ParamId::Osc1Shape));
        config.base.type = (shapeIdx < static_cast<std::uint8_t>(dsp::BaseShapeType::Count))
            ? static_cast<dsp::BaseShapeType>(shapeIdx)
            : dsp::BaseShapeType::Saw;
        config.base.shapeParam = store_.getBaseValue(params::ParamId::Osc1ShapeParam);
        config.edgeSlewPreviewAmount = store_.getBaseValue(params::ParamId::Osc1EdgeSlew);

        const float phaseOffset = store_.getBaseValue(params::ParamId::Osc1PhaseOffset);
        const float phaseStretch = store_.getBaseValue(params::ParamId::Osc1PhaseStretch);
        const float bend = store_.getBaseValue(params::ParamId::Osc1Bend);
        const float fold = store_.getBaseValue(params::ParamId::Osc1Fold);
        const float skew    = store_.getBaseValue(params::ParamId::Osc1Skew);
        const float rectify = store_.getBaseValue(params::ParamId::Osc1Rectify);

        config.processors[0] = { dsp::ShapeProcessorType::PhaseOffset,  phaseOffset != 0.0f,               phaseOffset,  0.0f };
        config.processors[1] = { dsp::ShapeProcessorType::PhaseStretch, phaseStretch != 1.0f,              phaseStretch, 0.0f };
        config.processors[2] = { dsp::ShapeProcessorType::Skew,         std::abs(skew - 0.5f) > 1e-4f,     skew,         0.0f };
        config.processors[3] = { dsp::ShapeProcessorType::Bend,         bend != 0.0f,                      bend,         0.0f };
        config.processors[4] = { dsp::ShapeProcessorType::Fold,         fold > 1.001f,                     fold,         0.0f };
        config.processors[5] = { dsp::ShapeProcessorType::Rectify,      rectify > 1e-4f,                   rectify,      0.0f };

        std::array<Sample, 256> preview{};
        dsp::ShapeEngine::evaluatePreview(config, preview);

        const auto plotArea = bounds.reduced(12.0f, 16.0f);
        const float halfH = plotArea.getHeight() * 0.5f;

        // 2. Tracé de la sortie audio temps réel (WaveformSnapshot) en arrière-plan
        juce::Path livePath;
        for (std::size_t i = 0; i < liveWaveform_.size(); ++i) {
            const float x = plotArea.getX() + (static_cast<float>(i) / static_cast<float>(liveWaveform_.size() - 1)) * plotArea.getWidth();
            const float y = midY - juce::jlimit(-1.2f, 1.2f, liveWaveform_[i]) * halfH;
            if (i == 0) livePath.startNewSubPath(x, y);
            else        livePath.lineTo(x, y);
        }
        g.setColour(juce::Colour(0x4438bdf8));
        g.strokePath(livePath, juce::PathStrokeType(1.5f));

        // 3. Tracé de la courbe principale du ShapeEngine
        juce::Path shapePath;
        for (std::size_t i = 0; i < preview.size(); ++i) {
            const float x = plotArea.getX() + (static_cast<float>(i) / static_cast<float>(preview.size() - 1)) * plotArea.getWidth();
            const float y = midY - preview[i] * halfH;
            if (i == 0) shapePath.startNewSubPath(x, y);
            else        shapePath.lineTo(x, y);
        }
        g.setColour(juce::Colour(0xff38bdf8));
        g.strokePath(shapePath, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void mouseDown(const juce::MouseEvent& e) override {
        lastMousePos_ = e.position;
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        const auto delta = e.position - lastMousePos_;
        lastMousePos_ = e.position;

        if (e.mods.isRightButtonDown() && e.mods.isShiftDown()) {
            // Ligne 4 : Shift + Right Drag -> Skew (X) / Rectify (Y)
            const float curSkew = store_.getBaseValue(params::ParamId::Osc1Skew);
            store_.setBaseValue(params::ParamId::Osc1Skew, curSkew + delta.x * 0.004f);

            const float curRect = store_.getBaseValue(params::ParamId::Osc1Rectify);
            store_.setBaseValue(params::ParamId::Osc1Rectify, curRect - delta.y * 0.004f);
        } else if (e.mods.isRightButtonDown()) {
            // Clic droit + Glisser : Shape Param (X) et Edge Slew (Y)
            const float curShapeP = store_.getBaseValue(params::ParamId::Osc1ShapeParam);
            store_.setBaseValue(params::ParamId::Osc1ShapeParam, curShapeP + delta.x * 0.004f);

            const float curSlew = store_.getBaseValue(params::ParamId::Osc1EdgeSlew);
            store_.setBaseValue(params::ParamId::Osc1EdgeSlew, curSlew - delta.y * 0.004f);
        } else if (e.mods.isShiftDown()) {
            // Ligne 3 : Shift + Left Drag -> Phase Offset (X) / Phase Stretch (Y)
            const float curPhase = store_.getBaseValue(params::ParamId::Osc1PhaseOffset);
            float nextPhase = curPhase + delta.x * 0.004f;
            nextPhase -= std::floor(nextPhase);
            store_.setBaseValue(params::ParamId::Osc1PhaseOffset, nextPhase);

            const float curStretch = store_.getBaseValue(params::ParamId::Osc1PhaseStretch);
            store_.setBaseValue(params::ParamId::Osc1PhaseStretch, curStretch - delta.y * 0.04f);
        } else {
            // Glisser gauche : Bend (X) et Fold (Y)
            const float curBend = store_.getBaseValue(params::ParamId::Osc1Bend);
            store_.setBaseValue(params::ParamId::Osc1Bend, curBend + delta.x * 0.005f);

            const float curFold = store_.getBaseValue(params::ParamId::Osc1Fold);
            store_.setBaseValue(params::ParamId::Osc1Fold, curFold - delta.y * 0.03f);
        }

        if (onParameterChanged) {
            onParameterChanged();
        }
        repaint();
    }

    void mouseUp(const juce::MouseEvent& e) override {
        // Clic droit sans glissement : menu rapide de réinitialisation des 4 paires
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
                    store_.setBaseValue(params::ParamId::Osc1Bend, 0.0f);
                    store_.setBaseValue(params::ParamId::Osc1Fold, 1.0f);
                }
                if (result == 2 || result == 5) {
                    store_.setBaseValue(params::ParamId::Osc1ShapeParam, 0.5f);
                    store_.setBaseValue(params::ParamId::Osc1EdgeSlew, 0.0f);
                }
                if (result == 3 || result == 5) {
                    store_.setBaseValue(params::ParamId::Osc1PhaseOffset, 0.0f);
                    store_.setBaseValue(params::ParamId::Osc1PhaseStretch, 1.0f);
                }
                if (result == 4 || result == 5) {
                    store_.setBaseValue(params::ParamId::Osc1Skew, 0.5f);
                    store_.setBaseValue(params::ParamId::Osc1Rectify, 0.0f);
                }
                if (result != 0) {
                    if (onParameterChanged) onParameterChanged();
                    repaint();
                }
            });
        }
    }

    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override {
        const float curStretch = store_.getBaseValue(params::ParamId::Osc1PhaseStretch);
        store_.setBaseValue(params::ParamId::Osc1PhaseStretch, curStretch + wheel.deltaY * 0.5f);
        if (onParameterChanged) {
            onParameterChanged();
        }
        repaint();
    }

private:
    params::ParameterStore& store_;
    std::array<Sample, params::kSnapshotWaveformPoints> liveWaveform_{};
    juce::Point<float> lastMousePos_{};
};

} // namespace shield::ui
