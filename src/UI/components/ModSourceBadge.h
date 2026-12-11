#pragma once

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
        const auto b = getLocalBounds().toFloat().reduced(1.0f);
        const auto amber = juce::Colour(0xfff59e0b);

        g.setColour(isMouseOverOrDragging() ? juce::Colour(0xff262f3d) : juce::Colour(0xff19202b));
        g.fillRoundedRectangle(b, 4.0f);

        g.setColour(hasActiveRoutes_ ? amber : juce::Colour(0xff384454));
        g.drawRoundedRectangle(b, 4.0f, hasActiveRoutes_ ? 1.3f : 1.0f);

        // Petite poignée de drag (4 points) à gauche
        const float dotX = b.getX() + 5.0f;
        const float midY = b.getCentreY();
        g.setColour(hasActiveRoutes_ ? amber : juce::Colour(0xff94a3b8));
        g.fillEllipse(dotX, midY - 2.5f, 2.0f, 2.0f);
        g.fillEllipse(dotX, midY + 0.5f, 2.0f, 2.0f);
        g.fillEllipse(dotX + 3.5f, midY - 2.5f, 2.0f, 2.0f);
        g.fillEllipse(dotX + 3.5f, midY + 0.5f, 2.0f, 2.0f);

        // Libellé compact de la source
        auto textArea = b.withTrimmedLeft(11.0f);
        g.setColour(hasActiveRoutes_ ? amber : juce::Colour(0xffe2e8f0));
        g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
        g.drawText(label_, textArea.toNearestInt(), juce::Justification::centredLeft, false);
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
