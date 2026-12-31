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

    void setOffIcon(KnobIconType offIconType) {
        offPath_ = ShieldLookAndFeel::createIconPath(offIconType);
        repaint();
    }

    void setOffText(juce::String text) {
        if (offText_ != text) {
            offText_ = std::move(text);
            repaint();
        }
    }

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
        g.fillRect(bounds);

        g.setColour(isOn_ ? c.accentCyan : (hovered ? c.borderMid : c.borderSubtle));
        g.drawRect(bounds, isOn_ ? 1.5f : 1.0f);

        if (!isOn_ && offText_.isNotEmpty()) {
            const float fontH = juce::jlimit(10.0f, 18.0f, bounds.getHeight() * 0.56f);
            g.setColour(hovered ? c.textSecondary : c.textMuted);
            g.setFont(juce::Font(juce::FontOptions(fontH)));
            g.drawText(offText_, bounds, juce::Justification::centred, false);
            return;
        }

        const auto plot = bounds.reduced(bounds.getWidth() * 0.20f, bounds.getHeight() * 0.18f);
        const auto& activePath = (!isOn_ && !offPath_.isEmpty()) ? offPath_ : path_;
        g.setColour(isOn_ ? c.accentCyan : (hovered ? c.textSecondary : c.textMuted));
        ShieldLookAndFeel::drawIconPath(g, activePath, plot, preserveAspect_, 1.0f);
    }

private:
    juce::Path path_;
    juce::Path offPath_;
    juce::String offText_;
    bool preserveAspect_{ true };
    bool isOn_{ false };
};

} // namespace shield::ui
