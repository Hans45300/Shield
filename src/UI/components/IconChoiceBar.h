#pragma once

#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

namespace shield::ui {

struct IconChoiceItem {
    juce::String name;
    juce::Path iconPath;
    bool preserveAspect{ true };
};

// Barre de sélection compacte à vignettes vectorielles (compatible modulation visuelle & molette)
class IconChoiceBar : public juce::Component {
public:
    IconChoiceBar(params::ParameterStore& store, params::ParamId paramId, std::vector<IconChoiceItem> items)
        : store_(store), paramId_(paramId), items_(std::move(items)) {
        setRepaintsOnMouseActivity(true);
    }

    std::function<void()> onSelectionChanged;

    int getSelectedIndex() const noexcept {
        return static_cast<int>(store_.getBaseValue(paramId_));
    }

    juce::String getHoveredOrSelectedName() const {
        const int idx = (hoveredIndex_ >= 0) ? hoveredIndex_ : getSelectedIndex();
        if (idx >= 0 && idx < static_cast<int>(items_.size())) {
            return items_[static_cast<std::size_t>(idx)].name;
        }
        return {};
    }

    void updateModulatedIndex(int modIndex) noexcept {
        if (modulatedIndex_ != modIndex) {
            modulatedIndex_ = modIndex;
            repaint();
        }
    }

    void paint(juce::Graphics& g) override {
        const int count = static_cast<int>(items_.size());
        if (count == 0) {
            return;
        }

        const int selectedIndex = getSelectedIndex();
        const bool isBarModulated = static_cast<bool>(getProperties().getWithDefault("isModulated", false));
        const float cellW = static_cast<float>(getWidth()) / static_cast<float>(count);
        const float cellH = static_cast<float>(getHeight());

        const auto cyanCol  = juce::Colour(0xff38bdf8);
        const auto amberCol = juce::Colour(0xfff59e0b);

        for (int i = 0; i < count; ++i) {
            const auto cell = juce::Rectangle<float>(static_cast<float>(i) * cellW, 0.0f, cellW, cellH).reduced(1.5f);
            const bool isSelected  = (i == selectedIndex);
            const bool isHovered   = (i == hoveredIndex_);
            const bool isModTarget = (isBarModulated && i == modulatedIndex_ && !isSelected);

            g.setColour(isSelected ? juce::Colour(0xff1e293b)
                                   : (isHovered ? juce::Colour(0xff18202c) : juce::Colour(0xff11161d)));
            g.fillRoundedRectangle(cell, 4.0f);

            g.setColour(isSelected ? cyanCol
                                   : (isModTarget ? amberCol
                                                  : (isHovered ? juce::Colour(0xff475569) : juce::Colour(0xff212832))));
            g.drawRoundedRectangle(cell, 4.0f, (isSelected || isModTarget) ? 1.4f : 1.0f);

            const auto& item = items_[static_cast<std::size_t>(i)];
            if (!item.iconPath.isEmpty()) {
                const auto plot = cell.reduced(4.0f, 3.5f);
                juce::Path p = item.iconPath;
                p.scaleToFit(plot.getX(), plot.getY(), plot.getWidth(), plot.getHeight(), item.preserveAspect);

                g.setColour(isSelected ? cyanCol
                                       : (isModTarget ? amberCol
                                                      : (isHovered ? juce::Colour(0xffe2e8f0) : juce::Colour(0xff64748b))));
                g.strokePath(p, juce::PathStrokeType((isSelected || isModTarget) ? 1.7f : 1.3f,
                                                     juce::PathStrokeType::curved,
                                                     juce::PathStrokeType::rounded));
            }
        }

        if (isBarModulated) {
            g.setColour(amberCol.withAlpha(0.75f));
            g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.5f), 4.5f, 1.3f);
        }
    }

    void mouseMove(const juce::MouseEvent& e) override {
        const int idx = indexAt(e.position.x);
        if (idx != hoveredIndex_) {
            hoveredIndex_ = idx;
            repaint();
        }
    }

    void mouseExit(const juce::MouseEvent&) override {
        if (hoveredIndex_ != -1) {
            hoveredIndex_ = -1;
            repaint();
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        if (e.mods.isPopupMenu()) {
            return; // Laisse ModulationDragOverlay gérer le clic droit
        }
        const int idx = indexAt(e.position.x);
        if (idx >= 0 && idx < static_cast<int>(items_.size())) {
            selectIndex(idx);
        }
    }

    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override {
        if (e.mods.isShiftDown() || std::abs(wheel.deltaY) < 0.01f || items_.empty()) {
            return; // Shift+Molette réservé au réglage de profondeur de modulation
        }
        const int total = static_cast<int>(items_.size());
        const int step = (wheel.deltaY > 0.0f) ? -1 : 1;
        selectIndex((getSelectedIndex() + step + total) % total);
    }

private:
    int indexAt(float x) const noexcept {
        if (items_.empty() || getWidth() <= 0) {
            return -1;
        }
        const float cellW = static_cast<float>(getWidth()) / static_cast<float>(items_.size());
        const int idx = static_cast<int>(x / cellW);
        return (idx >= 0 && idx < static_cast<int>(items_.size())) ? idx : -1;
    }

    void selectIndex(int idx) {
        store_.setBaseValue(paramId_, static_cast<float>(idx));
        repaint();
        if (onSelectionChanged) {
            onSelectionChanged();
        }
    }

    params::ParameterStore& store_;
    params::ParamId paramId_;
    std::vector<IconChoiceItem> items_;
    int hoveredIndex_{ -1 };
    int modulatedIndex_{ -1 };
};

} // namespace shield::ui
