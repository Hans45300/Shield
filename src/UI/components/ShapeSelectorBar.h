#pragma once

#include "dsp/shapes/BaseShapes.h"
#include "dsp/shapes/ShapeTypes.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include <array>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <utility>

namespace shield::ui {

class ShapeSelectorBar : public juce::Component {
public:
    static constexpr std::size_t kNumShapes = static_cast<std::size_t>(dsp::BaseShapeType::Count);
    static constexpr int kColumns = 6;
    static constexpr int kRows = 2;

    explicit ShapeSelectorBar(params::ParameterStore& store) : store_(store) {
        setRepaintsOnMouseActivity(true);
        buildThumbnails();
    }

    std::function<void()> onShapeChanged;

    juce::String getHoveredOrSelectedName() const {
        const int idx = (hoveredIndex_ >= 0)
            ? hoveredIndex_
            : static_cast<int>(store_.getBaseValue(params::ParamId::Osc1Shape));
        return getShapeName(idx);
    }

    static juce::String getShapeName(int index) {
        static constexpr const char* kNames[kNumShapes] = {
            "Sine", "Triangle", "Saw", "Square", "SawTriangle",
            "Supersaw", "Half-Sine", "Trapezoid", "Sharkfin", "Stepped", "Pulse-Triangle", "OctaveSine", "FormantSync"
        };
        if (index >= 0 && index < static_cast<int>(kNumShapes)) {
            return kNames[index];
        }
        return "Unknown";
    }

    void paint(juce::Graphics& g) override {
        const int selectedIndex = static_cast<int>(store_.getBaseValue(params::ParamId::Osc1Shape));

        for (std::size_t i = 0; i < kNumShapes; ++i) {
            const int idx = static_cast<int>(i);
            const auto cell = getCellBounds(idx).reduced(1.5f);

            const bool isSelected = (idx == selectedIndex);
            const bool isHovered  = (idx == hoveredIndex_);

            if (isSelected) {
                g.setColour(juce::Colour(0xff1e293b));
            } else if (isHovered) {
                g.setColour(juce::Colour(0xff18202c));
            } else {
                g.setColour(juce::Colour(0xff11161d));
            }
            g.fillRoundedRectangle(cell, 4.0f);

            g.setColour(isSelected ? juce::Colour(0xff38bdf8)
                                   : (isHovered ? juce::Colour(0xff475569) : juce::Colour(0xff212832)));
            g.drawRoundedRectangle(cell, 4.0f, isSelected ? 1.5f : 1.0f);

            const auto plot = cell.reduced(5.0f, 3.5f);
            juce::Path wavePath = thumbnails_[i];
            wavePath.scaleToFit(plot.getX(), plot.getY(), plot.getWidth(), plot.getHeight(), false);

            g.setColour(isSelected ? juce::Colour(0xff38bdf8)
                                   : (isHovered ? juce::Colour(0xffe2e8f0) : juce::Colour(0xff64748b)));
            g.strokePath(wavePath, juce::PathStrokeType(isSelected ? 1.8f : 1.3f,
                                                        juce::PathStrokeType::curved,
                                                        juce::PathStrokeType::rounded));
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
        if (idx >= 0 && idx < static_cast<int>(kNumShapes)) {
            selectShape(idx);
        }
    }

    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override {
        if (std::abs(wheel.deltaY) < 0.01f) {
            return;
        }
        const int cur = static_cast<int>(store_.getBaseValue(params::ParamId::Osc1Shape));
        const int step = (wheel.deltaY > 0.0f) ? -1 : 1;
        const int next = (cur + step + static_cast<int>(kNumShapes)) % static_cast<int>(kNumShapes);
        selectShape(next);
    }

private:
    void buildThumbnails() {
        constexpr std::size_t kPoints = 64;
        for (std::size_t s = 0; s < kNumShapes; ++s) {
            const auto type = static_cast<dsp::BaseShapeType>(s);
            const Sample param = (type == dsp::BaseShapeType::Trapezoid) ? 0.2f
                               : (type == dsp::BaseShapeType::Stepped) ? 5.0f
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
    }

    juce::Rectangle<float> getCellBounds(int index) const noexcept {
        const int total = static_cast<int>(kNumShapes);
        const float w = static_cast<float>(juce::jmax(1, getWidth()));
        const float h = static_cast<float>(juce::jmax(1, getHeight()));

        // 1 ligne si la barre est large (ratio >= 8), sinon 2 lignes
        const int rows = ((w / h) >= 8.0f) ? 1 : 2;
        const int cols = (total + rows - 1) / rows;

        const float cellW = w / static_cast<float>(cols);
        const float cellH = h / static_cast<float>(rows);

        const int col = index % cols;
        const int row = index / cols;

        return { static_cast<float>(col) * cellW, static_cast<float>(row) * cellH, cellW, cellH };
    }

    int indexAt(juce::Point<float> pos) const noexcept {
        for (int i = 0; i < static_cast<int>(kNumShapes); ++i) {
            if (getCellBounds(i).contains(pos)) {
                return i;
            }
        }
        return -1;
    }

    std::pair<int, int> computeGridDimensions() const noexcept {
        const int total = static_cast<int>(kNumShapes);
        const float w = static_cast<float>(juce::jmax(1, getWidth()));
        const float h = static_cast<float>(juce::jmax(1, getHeight()));
        const float ratio = w / h;

        const int rows = (ratio >= 8.0f) ? 1 : (ratio >= 2.2f ? 2 : 3);
        const int cols = (total + rows - 1) / rows;
        return { rows, cols };
    }

    void updateHover(juce::Point<float> pos) {
        const int idx = indexAt(pos);
        if (idx != hoveredIndex_) {
            hoveredIndex_ = idx;
            repaint();
        }
    }

    void selectShape(int index) {
        store_.setBaseValue(params::ParamId::Osc1Shape, static_cast<float>(index));
        repaint();
        if (onShapeChanged) {
            onShapeChanged();
        }
    }

    params::ParameterStore& store_;
    std::array<juce::Path, kNumShapes> thumbnails_{};
    int hoveredIndex_{ -1 };
};

} // namespace shield::ui
