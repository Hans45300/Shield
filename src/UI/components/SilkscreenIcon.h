#pragma once

#include "ui/theme/ShieldLookAndFeel.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class SilkscreenIcon : public juce::Component {
public:
    explicit SilkscreenIcon(KnobIconType type) : path_(ShieldLookAndFeel::createIconPath(type)) {
        setInterceptsMouseClicks(false, false);
    }

    void paint(juce::Graphics& g) override {
        const auto area = getLocalBounds().toFloat().reduced(2.0f);
        const auto iconArea = area.withSizeKeepingCentre(16.0f, 11.0f);

        juce::Path scaled = path_;
        scaled.scaleToFit(iconArea.getX(), iconArea.getY(), iconArea.getWidth(), iconArea.getHeight(), false);

        g.setColour(juce::Colour(0xff94a3b8));
        g.strokePath(scaled, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

private:
    juce::Path path_;
};

} // namespace shield::ui
