#pragma once

#include "UI/theme/ShieldThemeColors.h"
#include "modulation/ModulationTypes.h"
#include "UI/items/ModulationDragOverlay.h"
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
        const float h = bounds.getHeight();
        const float radius = juce::jlimit(3.5f, 8.0f, h * 0.20f);

        const bool hovered = isMouseOver();
        g.setColour(hasActiveRoutes_ ? c.modAmberFill : (hovered ? c.controlHover : c.controlBg));
        g.fillRoundedRectangle(bounds, radius);

        g.setColour(hasActiveRoutes_ ? c.modAmber : (hovered ? c.accentCyan : c.borderMid));
        g.drawRoundedRectangle(bounds, radius, hasActiveRoutes_ ? 1.4f : 1.0f);

        // Poignée de glissement (6 points) proportionnelle à la hauteur
        g.setColour(hasActiveRoutes_ ? c.modAmber : c.textMuted);
        const float dotR   = juce::jlimit(1.4f, 3.2f, h * 0.08f);
        const float stepX  = dotR * 1.8f;
        const float stepY  = dotR * 1.8f;
        const float gx     = bounds.getX() + h * 0.22f;
        const float cy     = bounds.getCentreY();

        for (int row = -1; row <= 1; ++row) {
            for (int col = 0; col < 2; ++col) {
                g.fillEllipse(gx + static_cast<float>(col) * stepX - dotR * 0.5f,
                              cy + static_cast<float>(row) * stepY - dotR * 0.5f,
                              dotR, dotR);
            }
        }

        // Texte proportionnel à la hauteur de la pastille
        const float leftPad = gx + stepX + h * 0.16f;
        const float fontSize = juce::jlimit(9.5f, 22.0f, h * 0.46f);
        g.setColour(hasActiveRoutes_ ? c.modAmber : c.textPrimary);
        g.setFont(juce::FontOptions(fontSize, juce::Font::bold));
        g.drawText(label_, bounds.withTrimmedLeft(leftPad).reduced(2.0f, 0.0f), juce::Justification::centred);
    }

    void mouseDown(const juce::MouseEvent& e) override {
        if (e.mods.isPopupMenu()) {
            overlay_.openSourceContextMenu(source_);
            return;
        }
        const auto centreInOverlay = overlay_.getLocalPoint(this, getLocalBounds().getCentre().toFloat());
        overlay_.beginSourceDrag(source_, centreInOverlay);
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        if (e.mods.isPopupMenu()) {
            return;
        }
        const auto posInOverlay = overlay_.getLocalPoint(this, e.position);
        overlay_.updateSourceDrag(posInOverlay);
    }

    void mouseUp(const juce::MouseEvent& e) override {
        if (e.mods.isPopupMenu()) {
            return;
        }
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
