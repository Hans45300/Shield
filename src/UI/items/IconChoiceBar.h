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
    enum class Orientation { Horizontal, Vertical };

    IconChoiceBar(params::ParameterStore& store, params::ParamId paramId,
                  std::vector<IconChoiceItem> items,
                  Orientation orientation = Orientation::Horizontal)
        : store_(store), paramId_(paramId), items_(std::move(items)), orientation_(orientation) {
        setRepaintsOnMouseActivity(true);
    }

    std::function<void()> onSelectionChanged;

    int getSelectedIndex() const noexcept { return static_cast<int>(store_.getBaseValue(paramId_)); }
    int getItemCount() const noexcept { return static_cast<int>(items_.size()); }

    juce::String getHoveredOrSelectedName() const {
        const int idx = (hoveredIndex_ >= 0) ? hoveredIndex_ : getSelectedIndex();
        if (idx >= 0 && idx < static_cast<int>(items_.size()))
            return items_[static_cast<std::size_t>(idx)].name;
        return {};
    }

    void updateModulatedIndex(int modIndex) noexcept {
        if (modulatedIndex_ != modIndex) { modulatedIndex_ = modIndex; repaint(); }
    }

    void paint(juce::Graphics& g) override {
        const int count = static_cast<int>(items_.size());
        if (count == 0) return;

        const auto& c = theme::current();
        const int selectedIndex = getSelectedIndex();
        const bool isBarModulated = static_cast<bool>(getProperties().getWithDefault("isModulated", false));
        const auto barBounds = getLocalBounds().toFloat();
        const bool isVert = (orientation_ == Orientation::Vertical);
        const float step = (isVert ? barBounds.getHeight() : barBounds.getWidth()) / static_cast<float>(count);

        for (int i = 0; i < count; ++i) {
            const float p0 = std::round(static_cast<float>(i) * step);
            const float p1 = std::round(static_cast<float>(i + 1) * step);
            const auto cell = isVert ? juce::Rectangle<float>(0.0f, p0, barBounds.getWidth(), p1 - p0)
                                     : juce::Rectangle<float>(p0, 0.0f, p1 - p0, barBounds.getHeight());

            const bool isSelected  = (i == selectedIndex);
            const bool isHovered   = (i == hoveredIndex_);
            const bool isModTarget = (isBarModulated && i == modulatedIndex_ && !isSelected);

            g.setColour(isHovered ? c.subPanelBg : c.plotBg);
            g.fillRect(cell);
            if (isHovered && !isSelected) {
                g.setColour(c.borderMid);
                g.drawRect(cell.reduced(0.5f), 1.0f);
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
                g.strokePath(p, juce::PathStrokeType(1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
        }
        g.setColour(isBarModulated ? c.modAmber : c.borderSubtle);
        g.drawRect(barBounds, isBarModulated ? 1.5f : 1.0f);
    }

    void mouseMove(const juce::MouseEvent& e) override {
        const int idx = indexAt(e.position);
        if (idx != hoveredIndex_) { hoveredIndex_ = idx; repaint(); }
    }

    void mouseExit(const juce::MouseEvent&) override {
        if (hoveredIndex_ != -1) { hoveredIndex_ = -1; repaint(); }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        if (e.mods.isPopupMenu()) return;
        const int idx = indexAt(e.position);
        if (idx >= 0 && idx < static_cast<int>(items_.size())) selectIndex(idx);
    }

    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override {
        if (e.mods.isShiftDown() || std::abs(wheel.deltaY) < 0.01f || items_.empty()) return;
        const int total = static_cast<int>(items_.size());
        const int step = (wheel.deltaY > 0.0f) ? -1 : 1;
        selectIndex((getSelectedIndex() + step + total) % total);
    }

private:
    int indexAt(juce::Point<float> pos) const noexcept {
        const bool isVert = (orientation_ == Orientation::Vertical);
        const int dim = isVert ? getHeight() : getWidth();
        if (items_.empty() || dim <= 0) return -1;
        const float cellSize = static_cast<float>(dim) / static_cast<float>(items_.size());
        const int idx = static_cast<int>((isVert ? pos.y : pos.x) / cellSize);
        return (idx >= 0 && idx < static_cast<int>(items_.size())) ? idx : -1;
    }

    void selectIndex(int idx) {
        store_.commitBaseValueFromUi(paramId_, static_cast<float>(idx));
        repaint();
        if (onSelectionChanged) onSelectionChanged();
    }

    params::ParameterStore& store_;
    params::ParamId paramId_;
    std::vector<IconChoiceItem> items_;
    Orientation orientation_{ Orientation::Horizontal };
    int hoveredIndex_{ -1 };
    int modulatedIndex_{ -1 };
};

} // namespace shield::ui
