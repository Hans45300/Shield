#pragma once

#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "UI/theme/ShieldThemeColors.h"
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

        const auto& c = theme::current();
        const int selectedIndex = getSelectedIndex();
        const bool isBarModulated = static_cast<bool>(getProperties().getWithDefault("isModulated", false));
        const auto barBounds = getLocalBounds().toFloat();
        const float cellW = barBounds.getWidth() / static_cast<float>(count);
        const float cellH = barBounds.getHeight();

        for (int i = 0; i < count; ++i) {
            const float x0 = std::round(static_cast<float>(i) * cellW);
            const float x1 = std::round(static_cast<float>(i + 1) * cellW);
            const auto cell = juce::Rectangle<float>(x0, 0.0f, x1 - x0, cellH);

            const bool isSelected  = (i == selectedIndex);
            const bool isHovered   = (i == hoveredIndex_);
            const bool isModTarget = (isBarModulated && i == modulatedIndex_ && !isSelected);

            g.setColour(isSelected ? c.controlHover
                                   : (isHovered ? c.subPanelBg : c.plotBg));
            g.fillRect(cell);

            if (i > 0) {
                g.setColour(c.borderSubtle);
                g.drawLine(x0, 0.0f, x0, cellH, 1.0f);
            }

            if (isSelected || isModTarget) {
                g.setColour(isSelected ? c.accentCyan : c.modAmber);
                g.drawRect(cell.reduced(0.5f), 1.5f);
            }

            const auto& item = items_[static_cast<std::size_t>(i)];
            if (!item.iconPath.isEmpty()) {
                const float padX = juce::jmin(3.0f, cell.getWidth() * 0.14f);
                const float padY = juce::jmin(2.5f, cell.getHeight() * 0.14f);
                const auto plot = cell.reduced(padX, padY);
                juce::Path p = item.iconPath;
                p.scaleToFit(plot.getX(), plot.getY(), plot.getWidth(), plot.getHeight(), item.preserveAspect);

                g.setColour(isSelected ? c.accentCyan
                                       : (isModTarget ? c.modAmber
                                                      : (isHovered ? c.textSecondary : c.textMuted)));
                g.strokePath(p, juce::PathStrokeType((isSelected || isModTarget) ? 1.7f : 1.3f,
                                                     juce::PathStrokeType::curved,
                                                     juce::PathStrokeType::rounded));
            }
        }

        g.setColour(isBarModulated ? c.modAmber : c.borderSubtle);
        g.drawRect(barBounds, isBarModulated ? 1.5f : 1.0f);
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
        store_.commitBaseValueFromUi(paramId_, static_cast<float>(idx));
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
