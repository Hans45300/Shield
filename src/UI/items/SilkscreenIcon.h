#pragma once

#include "UI/theme/ShieldLookAndFeel.h"
#include "UI/theme/ShieldThemeColors.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class SilkscreenIcon : public juce::Component {
public:
    explicit SilkscreenIcon(KnobIconType type) : path_(ShieldLookAndFeel::createIconPath(type)) {
        setInterceptsMouseClicks(false, false);
    }

    void paint(juce::Graphics& g) override {
        const auto area = getLocalBounds().toFloat().reduced(1.5f);
        if (area.getWidth() <= 2.0f || area.getHeight() <= 2.0f) {
            return;
        }

        const float iconH = area.getHeight();
        const float iconW = juce::jmin(area.getWidth(), iconH * 1.55f);
        const auto iconArea = area.withSizeKeepingCentre(iconW, iconH);

        juce::Path scaled = path_;
        scaled.scaleToFit(iconArea.getX(), iconArea.getY(), iconArea.getWidth(), iconArea.getHeight(), false);

        constexpr float strokeW = 1.0f;
        g.setColour(theme::current().textMuted);
        g.strokePath(scaled, juce::PathStrokeType(strokeW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

private:
    juce::Path path_;
};

} // namespace shield::ui
