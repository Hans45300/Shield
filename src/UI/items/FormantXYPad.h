#pragma once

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
        const auto ix = static_cast<std::size_t>(params::ParamId::FormantX);
        const auto iy = static_cast<std::size_t>(params::ParamId::FormantY);
        modX_ = snap.modulation.modulatedValues[ix];
        modY_ = snap.modulation.modulatedValues[iy];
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

        g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
        g.setColour(juce::Colour(c.textMuted));
        g.drawText("EE", plot.reduced(2.0f), juce::Justification::topLeft);
        g.drawText("EH", plot.reduced(2.0f), juce::Justification::topRight);
        g.drawText("AH", plot.reduced(2.0f), juce::Justification::bottomLeft);
        g.drawText("OO", plot.reduced(2.0f), juce::Justification::bottomRight);

        auto toPt = [&](float nx, float ny) {
            return juce::Point<float>(plot.getX() + nx * plot.getWidth(),
                                      plot.getY() + (1.0f - ny) * plot.getHeight());
        };

        const auto basePt = toPt(store_.getBaseValue(params::ParamId::FormantX),
                                 store_.getBaseValue(params::ParamId::FormantY));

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

    void mouseDrag(const juce::MouseEvent& e) override {
        applyMouse(e.position);
    }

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
        const float curShift = store_.getBaseValue(params::ParamId::FormantShift);
        store_.commitBaseValueFromUi(params::ParamId::FormantShift, curShift + wheel.deltaY * 4.0f);
        if (onParameterChanged) onParameterChanged();
    }

private:
    void applyMouse(juce::Point<float> pos) {
        const auto plot = getLocalBounds().toFloat().reduced(10.0f);
        if (plot.getWidth() <= 0.0f || plot.getHeight() <= 0.0f) return;

        const float nx = juce::jlimit(0.0f, 1.0f, (pos.x - plot.getX()) / plot.getWidth());
        const float ny = juce::jlimit(0.0f, 1.0f, 1.0f - (pos.y - plot.getY()) / plot.getHeight());
        store_.setBaseValueFromUi(params::ParamId::FormantX, nx);
        store_.setBaseValueFromUi(params::ParamId::FormantY, ny);
        if (onParameterChanged) onParameterChanged();
        repaint();
    }

    params::ParameterStore& store_;
    float modX_{ 0.5f };
    float modY_{ 0.5f };
    bool hasModulation_{ false };
    bool gestureActive_{ false };
};

} // namespace shield::ui
