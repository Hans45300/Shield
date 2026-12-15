#pragma once

#include "UI/theme/ShieldLookAndFeel.h"
#include "UI/theme/ShieldThemeColors.h"
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class IconToggleButton : public juce::Component {
public:
    explicit IconToggleButton(KnobIconType iconType, bool preserveAspect = true)
        : path_(ShieldLookAndFeel::createIconPath(iconType)),
          preserveAspect_(preserveAspect) {
        setRepaintsOnMouseActivity(true);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    std::function<void(bool)> onToggleChanged;

    void setToggleState(bool shouldBeOn, juce::NotificationType notification = juce::sendNotificationAsync) {
        if (isOn_ != shouldBeOn) {
            isOn_ = shouldBeOn;
            repaint();
            if (notification != juce::dontSendNotification && onToggleChanged) {
                onToggleChanged(isOn_);
            }
        }
    }

    bool getToggleState() const noexcept { return isOn_; }

    void mouseDown(const juce::MouseEvent& e) override {
        if (e.mods.isLeftButtonDown()) {
            setToggleState(!isOn_, juce::sendNotificationSync);
        }
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto bounds = getLocalBounds().toFloat().reduced(1.0f);
        const bool hovered = isMouseOver();

        g.setColour(isOn_ ? c.controlHover : (hovered ? c.subPanelBg : c.plotBg));
        g.fillRoundedRectangle(bounds, 4.0f);

        g.setColour(isOn_ ? c.accentCyan : (hovered ? c.borderMid : c.borderSubtle));
        g.drawRoundedRectangle(bounds, 4.0f, isOn_ ? 1.5f : 1.0f);

        const auto plot = bounds.reduced(bounds.getWidth() * 0.20f, bounds.getHeight() * 0.18f);
        if (plot.getWidth() > 2.0f && plot.getHeight() > 2.0f) {
            juce::Path scaled = path_;
            scaled.scaleToFit(plot.getX(), plot.getY(), plot.getWidth(), plot.getHeight(), preserveAspect_);

            const float strokeW = juce::jlimit(1.3f, 2.4f, bounds.getHeight() * 0.085f);
            g.setColour(isOn_ ? c.accentCyan : (hovered ? c.textSecondary : c.textMuted));
            g.strokePath(scaled, juce::PathStrokeType(strokeW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

private:
    juce::Path path_;
    bool preserveAspect_{ true };
    bool isOn_{ false };
};

} // namespace shield::ui
