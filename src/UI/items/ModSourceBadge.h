#pragma once

#include "UI/items/ModulationDragOverlay.h"
#include "UI/theme/ShieldThemeColors.h"
#include "modulation/ModulationTypes.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class ModSourceBadge : public juce::Component {
public:
    enum class LabelPlacement { Right = 0, Left, Top, Bottom };

    ModSourceBadge(ModulationDragOverlay& overlay, mod::ModSource source, juce::String label,
                   LabelPlacement placement = LabelPlacement::Right)
        : overlay_(overlay), source_(source), label_(std::move(label)), placement_(placement) {
        setRepaintsOnMouseActivity(true);
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    }

    void setLabelPlacement(LabelPlacement placement) noexcept {
        if (placement_ != placement) {
            placement_ = placement;
            repaint();
        }
    }

    void setHasActiveRoutes(bool active) noexcept {
        if (hasActiveRoutes_ != active) {
            hasActiveRoutes_ = active;
            repaint();
        }
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto bounds = getLocalBounds().toFloat().reduced(1.0f);
        if (bounds.getWidth() <= 2.0f || bounds.getHeight() <= 2.0f) return;

        const bool vertical = (placement_ == LabelPlacement::Top || placement_ == LabelPlacement::Bottom);
        const float gap = vertical ? 2.0f : 4.0f;
        const float discSize = vertical
            ? juce::jlimit(6.0f, 16.0f, juce::jmin(bounds.getWidth() * 0.55f, bounds.getHeight() * 0.48f))
            : juce::jlimit(6.0f, 16.0f, juce::jmin(bounds.getHeight() * 0.72f, bounds.getWidth() * 0.36f));

        juce::Rectangle<float> discArea, textArea;
        if (placement_ == LabelPlacement::Right) {
            discArea = bounds.withWidth(discSize).withSizeKeepingCentre(discSize, discSize);
            textArea = bounds.withTrimmedLeft(discSize + gap);
        } else if (placement_ == LabelPlacement::Left) {
            discArea = bounds.withX(bounds.getRight() - discSize).withSizeKeepingCentre(discSize, discSize);
            textArea = bounds.withTrimmedRight(discSize + gap);
        } else if (placement_ == LabelPlacement::Top) {
            discArea = bounds.withY(bounds.getBottom() - discSize).withSizeKeepingCentre(discSize, discSize);
            textArea = bounds.withTrimmedBottom(discSize + gap);
        } else {
            discArea = bounds.withHeight(discSize).withSizeKeepingCentre(discSize, discSize);
            textArea = bounds.withTrimmedTop(discSize + gap);
        }

        const bool hovered = isMouseOver();
        g.setColour(hasActiveRoutes_ ? c.modAmber : (hovered ? c.accentCyan : c.textMuted));
        g.fillEllipse(discArea);
        g.setColour(hasActiveRoutes_ ? c.modAmberDeep : (hovered ? c.textPrimary : c.borderMid));
        g.drawEllipse(discArea, 1.0f);

        const float maxFontH = vertical ? textArea.getHeight() * 0.88f : juce::jmin(13.0f, bounds.getHeight() * 0.68f);
        auto font = juce::Font(juce::FontOptions(juce::jlimit(6.0f, 13.0f, maxFontH), juce::Font::bold));
        const float textW = juce::GlyphArrangement::getStringWidth(font, label_);
        if (textW > textArea.getWidth() && textW > 0.0f) {
            font.setHeight(font.getHeight() * juce::jmax(0.45f, textArea.getWidth() / textW));
        }
        g.setColour(hasActiveRoutes_ ? c.modAmber : (hovered ? c.textPrimary : c.textSecondary));
        g.setFont(font);
        const auto align = (placement_ == LabelPlacement::Right) ? juce::Justification::centredLeft
                         : (placement_ == LabelPlacement::Left)  ? juce::Justification::centredRight
                                                                 : juce::Justification::centred;
        g.drawText(label_, textArea, align, false);
    }

    void mouseDown(const juce::MouseEvent& e) override {
        if (e.mods.isPopupMenu()) { overlay_.openSourceContextMenu(source_); return; }
        overlay_.beginSourceDrag(source_, overlay_.getLocalPoint(this, getLocalBounds().getCentre().toFloat()));
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        if (!e.mods.isPopupMenu()) overlay_.updateSourceDrag(overlay_.getLocalPoint(this, e.position));
    }

    void mouseUp(const juce::MouseEvent& e) override {
        if (!e.mods.isPopupMenu()) overlay_.endSourceDrag(overlay_.getLocalPoint(this, e.position));
    }

private:
    ModulationDragOverlay& overlay_;
    mod::ModSource source_;
    juce::String label_;
    LabelPlacement placement_{ LabelPlacement::Right };
    bool hasActiveRoutes_{ false };
};

} // namespace shield::ui
