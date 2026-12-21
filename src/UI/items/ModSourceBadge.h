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

        const bool hovered = isMouseOver();
        g.setColour(hasActiveRoutes_ ? c.modAmberFill : (hovered ? c.controlHover : c.controlBg));
        g.fillRect(bounds);

        g.setColour(hasActiveRoutes_ ? c.modAmber : (hovered ? c.accentCyan : c.borderMid));
        g.drawRect(bounds, hasActiveRoutes_ ? 1.4f : 1.0f);

        // Poignée de glissement (6 points) proportionnelle à la hauteur
        g.setColour(hasActiveRoutes_ ? c.modAmber : c.textMuted);
        const float dotR   = juce::jlimit(1.0f, 2.4f, h * 0.08f);
        const float stepX  = dotR * 1.8f;
        const float stepY  = dotR * 1.8f;
        const float gx     = bounds.getX() + juce::jlimit(3.0f, 6.0f, h * 0.16f);
        const float cy     = bounds.getCentreY();

        for (int row = -1; row <= 1; ++row) {
            for (int col = 0; col < 2; ++col) {
                g.fillEllipse(gx + static_cast<float>(col) * stepX - dotR * 0.5f,
                              cy + static_cast<float>(row) * stepY - dotR * 0.5f,
                              dotR, dotR);
            }
        }

        // Texte proportionnel à la hauteur de la pastille
        const float leftPad = gx - bounds.getX() + stepX + 3.0f;
        const auto textBounds = bounds.withTrimmedLeft(leftPad).reduced(2.0f, 0.0f);
        const float fontSize = juce::jlimit(1.0f, 14.0f, h * 0.70f);
        auto font = juce::Font(juce::FontOptions(fontSize, juce::Font::bold));
        const float textWidth = juce::GlyphArrangement::getStringWidth(font, label_);
        if (textWidth > textBounds.getWidth() * 0.9f && textWidth > 0.0f) {
            font.setHeight(fontSize * juce::jmax(0.01f, textBounds.getWidth() * 0.9f / textWidth));
        }
        g.setColour(hasActiveRoutes_ ? c.modAmber : c.textPrimary);
        g.setFont(font);
        g.drawText(label_, textBounds, juce::Justification::centred);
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
