#pragma once

#include "UI/theme/ShieldThemeColors.h"
#include <algorithm>
#include <cmath>
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class ShieldSliderLookAndFeel : public juce::LookAndFeel_V4 {
public:
    int getSliderThumbRadius(juce::Slider&) override { return 0; }

    void drawRotarySlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPos,
                          float rotaryStartAngle,
                          float rotaryEndAngle,
                          juce::Slider& slider) override {
        const auto& c       = theme::current();
        const auto bounds   = juce::Rectangle<int>(x, y, width, height).toFloat().reduced(2.0f);
        const float radius  = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
        if (radius <= 2.0f) return;

        const auto centre   = bounds.getCentre();
        const float strokeW = juce::jmax(1.5f, radius * 0.13f);
        const float modW    = juce::jmax(1.2f, radius * 0.10f);
        const float arcRad  = radius - strokeW * 1.4f;
        const float modRad  = radius - modW * 0.5f;

        const float angle     = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
        const bool isBipolar  = static_cast<bool>(slider.getProperties().getWithDefault("bipolar", false));
        const float modOffset = static_cast<float>(slider.getProperties().getWithDefault("modOffset", 0.0f));

        g.setColour(c.controlBg);
        g.fillEllipse(centre.x - arcRad, centre.y - arcRad, arcRad * 2.0f, arcRad * 2.0f);

        juce::Path bgArc;
        bgArc.addCentredArc(centre.x, centre.y, arcRad, arcRad, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour(c.trackBg);
        g.strokePath(bgArc, juce::PathStrokeType(strokeW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const float originAngle = isBipolar ? (rotaryStartAngle + rotaryEndAngle) * 0.5f : rotaryStartAngle;
        if (std::abs(angle - originAngle) > 0.005f) {
            juce::Path valArc;
            valArc.addCentredArc(centre.x, centre.y, arcRad, arcRad, 0.0f,
                                 std::min(originAngle, angle), std::max(originAngle, angle), true);
            juce::ColourGradient valGrad(c.accentCyanDeep, bounds.getX(), bounds.getBottom(),
                                         c.accentCyan,     bounds.getRight(), bounds.getY(), false);
            g.setGradientFill(valGrad);
            g.strokePath(valArc, juce::PathStrokeType(strokeW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        if (std::abs(modOffset) > 0.002f) {
            const float modPos   = juce::jlimit(0.0f, 1.0f, sliderPos + modOffset);
            const float modAngle = rotaryStartAngle + modPos * (rotaryEndAngle - rotaryStartAngle);
            if (std::abs(modAngle - angle) > 0.005f) {
                juce::Path modArc;
                modArc.addCentredArc(centre.x, centre.y, modRad, modRad, 0.0f,
                                     std::min(angle, modAngle), std::max(angle, modAngle), true);
                juce::ColourGradient modGrad(c.modAmberDeep, bounds.getX(), bounds.getBottom(),
                                             c.modAmber,     bounds.getRight(), bounds.getY(), false);
                g.setGradientFill(modGrad);
                g.strokePath(modArc, juce::PathStrokeType(modW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
        }

        juce::Path pointer;
        pointer.addRoundedRectangle(-strokeW * 0.45f, -arcRad + 1.5f, strokeW * 0.9f, arcRad * 0.48f, 1.0f);
        g.setColour(c.textPrimary);
        g.fillPath(pointer, juce::AffineTransform::rotation(angle).translated(centre.x, centre.y));
    }
    void drawLinearSlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPos,
                          float /*minSliderPos*/,
                          float /*maxSliderPos*/,
                          const juce::Slider::SliderStyle style,
                          juce::Slider& slider) override {
        const auto& c         = theme::current();
        const bool isVertical = (style == juce::Slider::LinearVertical || style == juce::Slider::LinearBarVertical);
        const bool isBipolar  = static_cast<bool>(slider.getProperties().getWithDefault("bipolar", false));
        const float modOffset = static_cast<float>(slider.getProperties().getWithDefault("modOffset", 0.0f));

        if (isVertical) {
            const float trackW = juce::jlimit(5.0f, 14.0f, static_cast<float>(width) * 0.34f);
            const float modW   = juce::jmax(2.5f, trackW * 0.45f);
            const float cx     = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
            const float topY   = static_cast<float>(y) + 2.0f;
            const float botY   = static_cast<float>(y + height) - 2.0f;
            const float len    = juce::jmax(1.0f, botY - topY);

            g.setColour(c.trackBg);
            g.fillRoundedRectangle(cx - trackW * 0.5f, topY, trackW, len, 2.5f);

            const float originY = isBipolar ? (topY + len * 0.5f) : botY;
            const float valY    = juce::jlimit(topY, botY, sliderPos);
            if (std::abs(valY - originY) > 0.5f) {
                juce::ColourGradient grad(c.accentCyan, cx, valY, c.accentCyanDeep, cx, originY, false);
                g.setGradientFill(grad);
                g.fillRoundedRectangle(cx - trackW * 0.5f, std::min(originY, valY), trackW, std::abs(valY - originY), 2.5f);
            }
            g.setColour(c.textPrimary);
            g.fillRect(cx - trackW * 0.5f, valY - 0.75f, trackW, 1.5f);

            if (std::abs(modOffset) > 0.002f) {
                const float curProp = static_cast<float>(slider.valueToProportionOfLength(slider.getValue()));
                const float modProp = juce::jlimit(0.0f, 1.0f, curProp + modOffset);
                const float modY    = botY - modProp * len;
                if (std::abs(modY - valY) > 0.5f) {
                    const float modX = cx + trackW * 0.5f + 2.0f;
                    juce::ColourGradient mGrad(c.modAmber, modX, modY, c.modAmberDeep, modX, valY, false);
                    g.setGradientFill(mGrad);
                    g.fillRoundedRectangle(modX, std::min(valY, modY), modW, std::abs(modY - valY), 1.5f);
                }
            }
        } else {
            const float trackH = juce::jlimit(5.0f, 12.0f, static_cast<float>(height) * 0.42f);
            const float modH   = juce::jmax(2.5f, trackH * 0.45f);
            const float cy     = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
            const float leftX  = static_cast<float>(x) + 2.0f;
            const float rightX = static_cast<float>(x + width) - 2.0f;
            const float len    = juce::jmax(1.0f, rightX - leftX);

            g.setColour(c.trackBg);
            g.fillRoundedRectangle(leftX, cy - trackH * 0.5f, len, trackH, 2.5f);

            const float originX = isBipolar ? (leftX + len * 0.5f) : leftX;
            const float valX    = juce::jlimit(leftX, rightX, sliderPos);
            if (std::abs(valX - originX) > 0.5f) {
                juce::ColourGradient grad(c.accentCyanDeep, originX, cy, c.accentCyan, valX, cy, false);
                g.setGradientFill(grad);
                g.fillRoundedRectangle(std::min(originX, valX), cy - trackH * 0.5f, std::abs(valX - originX), trackH, 2.5f);
            }
            g.setColour(c.textPrimary);
            g.fillRect(valX - 0.75f, cy - trackH * 0.5f, 1.5f, trackH);

            if (std::abs(modOffset) > 0.002f) {
                const float curProp = static_cast<float>(slider.valueToProportionOfLength(slider.getValue()));
                const float modProp = juce::jlimit(0.0f, 1.0f, curProp + modOffset);
                const float modX    = leftX + modProp * len;
                if (std::abs(modX - valX) > 0.5f) {
                    const float modY = cy - trackH * 0.5f - modH - 1.5f;
                    juce::ColourGradient mGrad(c.modAmberDeep, valX, modY, c.modAmber, modX, modY, false);
                    g.setGradientFill(mGrad);
                    g.fillRoundedRectangle(std::min(valX, modX), modY, std::abs(modX - valX), modH, 1.5f);
                }
            }
        }
    }
};

} // namespace shield::ui
