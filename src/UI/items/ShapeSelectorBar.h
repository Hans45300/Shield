#pragma once

#include "dsp/shapes/BaseShapes.h"
#include "dsp/shapes/ShapeTypes.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "UI/components/ShapeParamIds.h"
#include "UI/theme/ShieldIconFactory.h"
#include <array>
#include <cmath>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class ShapeSelectorBar : public juce::Component {
public:
    static constexpr std::size_t kBaseShapesCount = static_cast<std::size_t>(dsp::BaseShapeType::Count);
    static constexpr std::size_t kStochasticCount = 6;
    static constexpr std::size_t kMaxTotalShapes  = kBaseShapesCount + kStochasticCount;

    explicit ShapeSelectorBar(params::ParameterStore& store, ShapeParamIds ids = ShapeParamIds::forOsc1())
        : store_(store), ids_(ids) {
        setRepaintsOnMouseActivity(true);
        buildThumbnails();
    }

    std::function<void()> onShapeChanged;

    std::size_t totalShapeCount() const noexcept {
        return ids_.categoryId.has_value() ? kMaxTotalShapes : kBaseShapesCount;
    }

    int getSelectedIndex() const noexcept {
        if (ids_.categoryId.has_value()) {
            const int cat = static_cast<int>(store_.getBaseValue(*ids_.categoryId));
            if (cat > 0 && cat <= static_cast<int>(kStochasticCount)) {
                return static_cast<int>(kBaseShapesCount) + (cat - 1);
            }
        }
        return static_cast<int>(store_.getBaseValue(ids_.shape));
    }

    int getHoveredIndex() const noexcept {
        return hoveredIndex_;
    }

    juce::String getHoveredOrSelectedName() const {
        const int idx = (hoveredIndex_ >= 0) ? hoveredIndex_ : getSelectedIndex();
        return getShapeName(idx);
    }

    static juce::String getShapeName(int index) {
        static constexpr const char* kNames[kMaxTotalShapes] = {
            "Sine", "Triangle", "Saw", "Square", "Saw-Triangle",
            "Supersaw", "Half-Sine", "Trapezoid", "Sharkfin", "Stepped",
            "Pulse-Triangle", "Octave Sine", "Formant Sync", "Harmonic Organ",
            "Sample & Hold", "Sample & Glide", "Smooth Random", "Random Walk", "Chaos",
            "Bernoulli Gate"
        };
        if (index >= 0 && index < static_cast<int>(kMaxTotalShapes)) {
            return kNames[index];
        }
        return "Unknown";
    }
    static juce::String getShapeDescription(int index) {
        static constexpr const char* kDescriptions[kMaxTotalShapes] = {
            "Pure sine wave",
            "Linear symmetric triangle wave",
            "Band-limited rising sawtooth",
            "Band-limited 50% square wave",
            "Morph: Triangle <-> Sawtooth (Shape Param)",
            "7 detuned sawtooth oscillators (Shape Param: Spread)",
            "Rectified positive sine arch",
            "Symmetric trapezoid (Shape Param: Edge slope)",
            "Curved rise & sharp fall (Shape Param: Peak skew)",
            "Quantized staircase (Shape Param: 2..32 steps)",
            "Hybrid Triangle <-> Square (Shape Param: Morph)",
            "Fundamental + Octave (Shape Param: Octave mix)",
            "Windowed vocal formant burst (Shape Param: Harmonic)",
            "Additive Fundamental + Octave + Fifth (Shape Param: Mix)",
            "Stepped random value per cycle (deterministic seed)",
            "Linear ramp between random cycle targets",
            "Smooth S-curve interpolation between random targets",
            "Bounded Brownian random walk per cycle",
            "Deterministic Lorenz chaotic attractor orbit",
            "Probabilistic rhythmic trigger gate (Shape Param: Density & Width)"
        };
        if (index >= 0 && index < static_cast<int>(kMaxTotalShapes)) {
            return kDescriptions[index];
        }
        return {};
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const int selectedIndex = getSelectedIndex();
        const std::size_t count = totalShapeCount();
        const bool isBarModulated = static_cast<bool>(getProperties().getWithDefault("isModulated", false));

        for (std::size_t i = 0; i < count; ++i) {
            const int idx = static_cast<int>(i);
            const auto rawCell = getCellBounds(idx);
            const float x0 = std::round(rawCell.getX());
            const float y0 = std::round(rawCell.getY());
            const float x1 = std::round(rawCell.getRight());
            const float y1 = std::round(rawCell.getBottom());
            const auto cell = juce::Rectangle<float>(x0, y0, x1 - x0, y1 - y0);

            const bool isSelected  = (idx == selectedIndex);
            const bool isHovered   = (idx == hoveredIndex_);
            const bool isModTarget = (isBarModulated && idx == modulatedIndex_ && !isSelected);

            const auto activeCol = (idx >= static_cast<int>(kBaseShapesCount)) ? c.modAmber : c.accentCyan;

            if (isHovered && !isSelected) {
                g.setColour(c.borderMid);
                g.drawRect(cell.reduced(0.5f), 1.0f);
            }

            const float padX = juce::jmin(3.0f, cell.getWidth() * 0.14f);
            const float padY = juce::jmin(2.5f, cell.getHeight() * 0.14f);
            const auto plot = cell.reduced(padX, padY);
            juce::Path wavePath = thumbnails_[i];
            wavePath.scaleToFit(plot.getX(), plot.getY(), plot.getWidth(), plot.getHeight(), false);

            g.setColour(isSelected ? activeCol
                                   : (isModTarget ? c.modAmber
                                                  : (isHovered ? c.textSecondary : c.textMuted)));
            g.strokePath(wavePath, juce::PathStrokeType((isSelected || isModTarget) ? 1.8f : 1.3f,
                                                        juce::PathStrokeType::curved,
                                                        juce::PathStrokeType::rounded));
        }

        if (isBarModulated) {
            g.setColour(c.modAmber.withAlpha(0.85f));
            g.drawRect(getLocalBounds().toFloat(), 1.5f);
        }
    }
    void mouseMove(const juce::MouseEvent& e) override {
        updateHover(e.position);
    }

    void mouseExit(const juce::MouseEvent&) override {
        if (hoveredIndex_ != -1) {
            hoveredIndex_ = -1;
            repaint();
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        const int idx = indexAt(e.position);
        if (idx >= 0 && idx < static_cast<int>(totalShapeCount())) {
            selectShape(idx);
        }
    }

    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override {
        if (std::abs(wheel.deltaY) < 0.01f) {
            return;
        }
        const int total = static_cast<int>(totalShapeCount());
        const int cur = getSelectedIndex();
        const int step = (wheel.deltaY > 0.0f) ? -1 : 1;
        const int next = (cur + step + total) % total;
        selectShape(next);
    }

    void updateModulatedIndex(int modIndex) noexcept {
        if (modulatedIndex_ != modIndex) {
            modulatedIndex_ = modIndex;
            repaint();
        }
    }

private:
    void buildThumbnails() {
        constexpr std::size_t kPoints = 64;
        for (std::size_t s = 0; s < kBaseShapesCount; ++s) {
            const auto type = static_cast<dsp::BaseShapeType>(s);
            const Sample param = (type == dsp::BaseShapeType::Trapezoid) ? 0.35f
                               : (type == dsp::BaseShapeType::Stepped)   ? 0.1f
                               : 0.5f;

            juce::Path path;
            for (std::size_t i = 0; i < kPoints; ++i) {
                const Sample phase = static_cast<Sample>(i) / static_cast<Sample>(kPoints - 1);
                const Sample val = dsp::BaseShapes::evaluate(type, phase, param, 0.0f, false);
                const float x = phase;
                const float y = (1.0f - val) * 0.5f;
                if (i == 0) path.startNewSubPath(x, y);
                else        path.lineTo(x, y);
            }
            thumbnails_[s] = std::move(path);
        }

        static constexpr std::array<KnobIconType, kStochasticCount> kStochasticIcons = {
            KnobIconType::LfoSampleAndHold,
            KnobIconType::LfoSampleAndGlide,
            KnobIconType::LfoSmoothRandom,
            KnobIconType::LfoRandomWalk,
            KnobIconType::LfoChaos,
            KnobIconType::LfoBernoulliGate
        };
        for (std::size_t idx = 0; idx < kStochasticCount; ++idx) {
            thumbnails_[kBaseShapesCount + idx] = ShieldIconFactory::createIconPath(kStochasticIcons[idx]);
        }
    }

    juce::Rectangle<float> getCellBounds(int index) const noexcept {
        const int total = static_cast<int>(totalShapeCount());
        const float w = static_cast<float>(juce::jmax(1, getWidth()));
        const float h = static_cast<float>(juce::jmax(1, getHeight()));

        constexpr float kIdealCellRatio = 1.8f;
        int bestCols = 1;
        int bestRows = total;
        float bestScore = 1e9f;

        for (int c = 1; c <= total; ++c) {
            const int r = (total + c - 1) / c;
            if ((r - 1) * c >= total) {
                continue;
            }
            const float cellRatio = (w / static_cast<float>(c)) / (h / static_cast<float>(r));
            const float score = std::abs(std::log(cellRatio / kIdealCellRatio));
            if (score < bestScore) {
                bestScore = score;
                bestCols = c;
                bestRows = r;
            }
        }

        const float cellW = w / static_cast<float>(bestCols);
        const float cellH = h / static_cast<float>(bestRows);
        const int col = index % bestCols;
        const int row = index / bestCols;

        return { static_cast<float>(col) * cellW, static_cast<float>(row) * cellH, cellW, cellH };
    }

    int indexAt(juce::Point<float> pos) const noexcept {
        const int total = static_cast<int>(totalShapeCount());
        for (int i = 0; i < total; ++i) {
            if (getCellBounds(i).contains(pos)) {
                return i;
            }
        }
        return -1;
    }

    void updateHover(juce::Point<float> pos) {
        const int idx = indexAt(pos);
        if (idx != hoveredIndex_) {
            hoveredIndex_ = idx;
            repaint();
        }
    }

    void selectShape(int index) {
        if (ids_.categoryId.has_value()) {
            if (index >= static_cast<int>(kBaseShapesCount)) {
                const int stochCat = (index - static_cast<int>(kBaseShapesCount)) + 1;
                store_.commitBaseValueFromUi(*ids_.categoryId, static_cast<float>(stochCat));
            } else {
                store_.commitBaseValueFromUi(*ids_.categoryId, 0.0f);
                store_.commitBaseValueFromUi(ids_.shape, static_cast<float>(index));
            }
        } else {
            store_.commitBaseValueFromUi(ids_.shape, static_cast<float>(index));
        }

        repaint();
        if (onShapeChanged) {
            onShapeChanged();
        }
    }

    params::ParameterStore& store_;
    ShapeParamIds ids_;
    std::array<juce::Path, kMaxTotalShapes> thumbnails_{};
    int hoveredIndex_{ -1 };
    int modulatedIndex_{ -1 };
};

} // namespace shield::ui
