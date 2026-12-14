#pragma once

#include "ui/theme/ShieldThemeColors.h"
#include "modulation/ModulationTypes.h"
#include "ui/components/ModulationDragOverlay.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class ModSourceBadge : public juce::Component {
public:
    ModSourceBadge(ModulationDragOverlay& overlay, mod::ModSource source, juce::String label)
        : overlay_(overlay), source_(source), label_(std::move(label)) {
        setRepaintsOnMouseActivity(true);
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    }

    void setHasActiveRoutes(bool active) noexcept {
        if (hasActiveRoutes_ != active) {
            hasActiveRoutes_ = active;
            repaint();
        }
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto bounds = getLocalBounds().toFloat().reduced(0.5f);

        const bool hovered = isMouseOver();
        g.setColour(hasActiveRoutes_ ? c.modAmberFill : (hovered ? c.controlHover : c.controlBg));
        g.fillRoundedRectangle(bounds, 4.5f);

        g.setColour(hasActiveRoutes_ ? c.modAmber : (hovered ? c.accentCyan : c.borderMid));
        g.drawRoundedRectangle(bounds, 4.5f, hasActiveRoutes_ ? 1.4f : 1.0f);

        // Poignée de glissement (6 points) à gauche
        g.setColour(hasActiveRoutes_ ? c.modAmber : c.textMuted);
        const float gx = bounds.getX() + 5.0f;
        const float cy = bounds.getCentreY();
        for (int row = -1; row <= 1; ++row) {
            for (int col = 0; col < 2; ++col) {
                g.fillEllipse(gx + static_cast<float>(col) * 3.0f, cy + static_cast<float>(row) * 3.0f - 1.0f, 1.8f, 1.8f);
            }
        }

        // Texte de la source
        g.setColour(hasActiveRoutes_ ? c.modAmber : c.textPrimary);
        g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
        g.drawText(label_, bounds.withTrimmedLeft(12.0f).reduced(2.0f, 0.0f), juce::Justification::centred);
    }

    void mouseDown(const juce::MouseEvent&) override {
        const auto centreInOverlay = overlay_.getLocalPoint(this, getLocalBounds().getCentre().toFloat());
        overlay_.beginSourceDrag(source_, centreInOverlay);
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        const auto posInOverlay = overlay_.getLocalPoint(this, e.position);
        overlay_.updateSourceDrag(posInOverlay);
    }

    void mouseUp(const juce::MouseEvent& e) override {
        const auto posInOverlay = overlay_.getLocalPoint(this, e.position);
        overlay_.endSourceDrag(posInOverlay);
    }

private:
    ModulationDragOverlay& overlay_;
    mod::ModSource source_;
    juce::String label_;
    bool hasActiveRoutes_{ false };
};

} // namespace shield::ui
