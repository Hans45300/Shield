#pragma once

#include "UI/theme/ShieldLookAndFeel.h"
#include "UI/theme/ShieldThemeColors.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class SilkscreenIcon : public juce::Component {
public:
    explicit SilkscreenIcon(KnobIconType type)
        : path_(ShieldLookAndFeel::createIconPath(type)) {
        setInterceptsMouseClicks(false, false);
    }

    void setShortLabel(juce::String label) {
        if (shortLabel_ != label) {
            shortLabel_ = std::move(label);
            repaint();
        }
    }

    void paint(juce::Graphics& g) override {
        const auto area = getLocalBounds().toFloat().reduced(1.0f);
        if (area.getWidth() <= 2.0f || area.getHeight() <= 2.0f) {
            return;
        }

        g.setColour(theme::current().textMuted);

        if (theme::isLabelMode() && shortLabel_.isNotEmpty()) {
            const float baseH = juce::jlimit(6.5f, 11.5f, area.getHeight() * 0.88f);
            auto font = juce::Font(juce::FontOptions(baseH));
            const float textW = juce::GlyphArrangement::getStringWidth(font, shortLabel_);
            if (textW > area.getWidth() && textW > 0.0f) {
                font.setHeight(juce::jmax(5.5f, font.getHeight() * (area.getWidth() / textW)));
            }
            g.setFont(font);
            g.drawText(shortLabel_, getLocalBounds(), juce::Justification::centred, false);
            return;
        }

        const auto iconArea = area.reduced(0.5f);
        const float iconH = iconArea.getHeight();
        const float iconW = juce::jmin(iconArea.getWidth(), iconH * 1.55f);
        const auto fitted = iconArea.withSizeKeepingCentre(iconW, iconH);

        juce::Path scaled = path_;
        scaled.scaleToFit(fitted.getX(), fitted.getY(), fitted.getWidth(), fitted.getHeight(), false);

        constexpr float strokeW = 1.0f;
        g.strokePath(scaled, juce::PathStrokeType(strokeW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

private:
    juce::Path path_;
    juce::String shortLabel_;
};

} // namespace shield::ui
