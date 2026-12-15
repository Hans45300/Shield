#pragma once

#include "UI/theme/ShieldThemeColors.h"
#include <algorithm>
#include <cmath>
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class ShieldSliderLookAndFeel : public juce::LookAndFeel_V4 {
public:

void drawRotarySlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPos,
                          float rotaryStartAngle,
                          float rotaryEndAngle,
                          juce::Slider& slider) override {
        const auto bounds   = juce::Rectangle<int>(x, y, width, height).toFloat().reduced(2.0f);
        const float radius  = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
        if (radius <= 2.0f) return;

        const auto centre   = bounds.getCentre();
        const float strokeW = juce::jmax(1.5f, radius * 0.13f);
        const float modW    = juce::jmax(1.2f, radius * 0.10f);
        const float arcRad  = radius - strokeW * 1.4f;
        const float modRad  = radius - modW * 0.5f;

        const float angle   = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
        const bool isBipolar = static_cast<bool>(slider.getProperties().getWithDefault("bipolar", false));
        const float modOffset = static_cast<float>(slider.getProperties().getWithDefault("modOffset", 0.0f));

        // 1. Fond du bouton
        g.setColour(theme::current().controlBg);
        g.fillEllipse(centre.x - arcRad, centre.y - arcRad, arcRad * 2.0f, arcRad * 2.0f);

        // 2. Piste de fond
        juce::Path bgArc;
        bgArc.addCentredArc(centre.x, centre.y, arcRad, arcRad, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour(theme::current().trackBg);
        g.strokePath(bgArc, juce::PathStrokeType(strokeW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // 3. Arc actif (cyan)
        const float originAngle = isBipolar ? (rotaryStartAngle + rotaryEndAngle) * 0.5f : rotaryStartAngle;
        if (std::abs(angle - originAngle) > 0.005f) {
            juce::Path valArc;
            valArc.addCentredArc(centre.x, centre.y, arcRad, arcRad, 0.0f,
                                 std::min(originAngle, angle), std::max(originAngle, angle), true);
            g.setColour(theme::current().accentCyan);
            g.strokePath(valArc, juce::PathStrokeType(strokeW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // 4. Anneau externe de modulation dynamique (ambre)
        if (std::abs(modOffset) > 0.002f) {
            const float modPos   = juce::jlimit(0.0f, 1.0f, sliderPos + modOffset);
            const float modAngle = rotaryStartAngle + modPos * (rotaryEndAngle - rotaryStartAngle);
            if (std::abs(modAngle - angle) > 0.005f) {
                juce::Path modArc;
                modArc.addCentredArc(centre.x, centre.y, modRad, modRad, 0.0f,
                                     std::min(angle, modAngle), std::max(angle, modAngle), true);
                g.setColour(theme::current().modAmber);
                g.strokePath(modArc, juce::PathStrokeType(modW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
        }

        // 5. Aiguille indicatrice
        juce::Path pointer;
        pointer.addRoundedRectangle(-strokeW * 0.45f, -arcRad + 1.5f, strokeW * 0.9f, arcRad * 0.48f, 1.0f);
        g.setColour(theme::current().textPrimary);
        g.fillPath(pointer, juce::AffineTransform::rotation(angle).translated(centre.x, centre.y));
    }

    void drawLinearSlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPos,
                          float /*minSliderPos*/,
                          float /*maxSliderPos*/,
                          const juce::Slider::SliderStyle style,
                          juce::Slider& slider) override {
        const bool isVertical = (style == juce::Slider::LinearVertical || style == juce::Slider::LinearBarVertical);
        const bool isBipolar  = static_cast<bool>(slider.getProperties().getWithDefault("bipolar", false));
        const float modOffset = static_cast<float>(slider.getProperties().getWithDefault("modOffset", 0.0f));

        if (isVertical) {
            const float padY   = static_cast<float>(getSliderThumbRadius(slider));
            const float trackW = juce::jmax(3.0f, static_cast<float>(width) * 0.22f);
            const float modW   = juce::jmax(2.0f, trackW * 0.65f);
            const float cx     = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
            const float topY   = static_cast<float>(y) + padY;
            const float botY   = static_cast<float>(y + height) - padY;
            const float len    = juce::jmax(1.0f, botY - topY);

            g.setColour(theme::current().trackBg);
            g.fillRoundedRectangle(cx - trackW * 0.5f, topY, trackW, len, trackW * 0.5f);

            const float originY = isBipolar ? (topY + len * 0.5f) : botY;
            const float valY    = juce::jlimit(topY, botY, sliderPos);
            if (std::abs(valY - originY) > 0.5f) {
                g.setColour(theme::current().accentCyan);
                g.fillRoundedRectangle(cx - trackW * 0.5f, std::min(originY, valY), trackW, std::abs(valY - originY), trackW * 0.5f);
            }

            if (std::abs(modOffset) > 0.002f) {
                const float curProp = static_cast<float>(slider.valueToProportionOfLength(slider.getValue()));
                const float modProp = juce::jlimit(0.0f, 1.0f, curProp + modOffset);
                const float modY    = botY - modProp * len;
                if (std::abs(modY - valY) > 0.5f) {
                    const float modX = cx + trackW * 0.5f + modW * 0.6f;
                    g.setColour(theme::current().modAmber);
                    g.fillRoundedRectangle(modX, std::min(valY, modY), modW, std::abs(modY - valY), modW * 0.5f);
                }
            }

            const float thumbW = juce::jmin(static_cast<float>(width) - 4.0f, trackW * 3.2f);
            const float thumbH = juce::jmax(4.0f, trackW * 1.1f);
            g.setColour(theme::current().controlBg);
            g.fillRoundedRectangle(cx - thumbW * 0.5f, valY - thumbH * 0.5f, thumbW, thumbH, 2.0f);
            g.setColour(theme::current().textPrimary);
            g.drawRoundedRectangle(cx - thumbW * 0.5f, valY - thumbH * 0.5f, thumbW, thumbH, 2.0f, 1.2f);
        } else {
            const float trackH = juce::jmax(3.0f, static_cast<float>(height) * 0.22f);
            const float modH   = juce::jmax(2.0f, trackH * 0.65f);
            const float cy     = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
            const float leftX  = static_cast<float>(x) + 4.0f;
            const float rightX = static_cast<float>(x + width) - 4.0f;
            const float len    = juce::jmax(1.0f, rightX - leftX);

            g.setColour(theme::current().trackBg);
            g.fillRoundedRectangle(leftX, cy - trackH * 0.5f, len, trackH, trackH * 0.5f);

            const float originX = isBipolar ? (leftX + len * 0.5f) : leftX;
            const float valX    = juce::jlimit(leftX, rightX, sliderPos);
            if (std::abs(valX - originX) > 0.5f) {
                g.setColour(theme::current().accentCyan);
                g.fillRoundedRectangle(std::min(originX, valX), cy - trackH * 0.5f, std::abs(valX - originX), trackH, trackH * 0.5f);
            }

            if (std::abs(modOffset) > 0.002f) {
                const float curProp = static_cast<float>(slider.valueToProportionOfLength(slider.getValue()));
                const float modProp = juce::jlimit(0.0f, 1.0f, curProp + modOffset);
                const float modX    = leftX + modProp * len;
                if (std::abs(modX - valX) > 0.5f) {
                    const float modY = cy - trackH * 0.5f - modH * 1.4f;
                    g.setColour(theme::current().modAmber);
                    g.fillRoundedRectangle(std::min(valX, modX), modY, std::abs(modX - valX), modH, modH * 0.5f);
                }
            }

            const float thumbW = juce::jmax(4.0f, trackH * 1.1f);
            const float thumbH = juce::jmin(static_cast<float>(height) - 4.0f, trackH * 3.2f);
            g.setColour(theme::current().controlBg);
            g.fillRoundedRectangle(valX - thumbW * 0.5f, cy - thumbH * 0.5f, thumbW, thumbH, 2.0f);
            g.setColour(theme::current().textPrimary);
            g.drawRoundedRectangle(valX - thumbW * 0.5f, cy - thumbH * 0.5f, thumbW, thumbH, 2.0f, 1.2f);
        }
    }
};

} // namespace shield::ui
