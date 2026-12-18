#pragma once

#include "UI/theme/ShieldThemeColors.h"
#include <algorithm>
#include <cmath>
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class ShieldSliderLookAndFeel : public juce::LookAndFeel_V4 {
public:
    void setDefaultKnobRadius(int radius) noexcept {
        defaultKnobRadius_ = juce::jmax(1, radius);
    }

    int getSliderThumbRadius(juce::Slider& slider) override {
        return slider.isRotary() ? defaultKnobRadius_ : 0;
    }

    static void drawModulationLimitIndicators(juce::Graphics& g,
                                              const juce::Slider& slider,
                                              juce::Rectangle<float> lowerBounds,
                                              juce::Rectangle<float> upperBounds) {
        const auto& properties = slider.getProperties();
        g.setColour(theme::current().modAmber);
        if (static_cast<bool>(properties.getWithDefault("modBelowMinimum", false))) {
            g.fillRect(lowerBounds);
        }
        if (static_cast<bool>(properties.getWithDefault("modAboveMaximum", false))) {
            g.fillRect(upperBounds);
        }
    }

    void drawRotarySlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPos,
                          float rotaryStartAngle,
                          float rotaryEndAngle,
                          juce::Slider& slider) override {
        const float diameter = static_cast<float>(juce::jmin(width, height));
        if (diameter <= 0.0f) return;

        // Scale the complete drawing, including strokes and padding, to preserve the 1.5x ratio.
        const juce::Graphics::ScopedSaveState savedState(g);
        g.addTransform(juce::AffineTransform::scale(diameter / 24.0f)
                           .translated(static_cast<float>(x) + (static_cast<float>(width) - diameter) * 0.5f,
                                       static_cast<float>(y) + (static_cast<float>(height) - diameter) * 0.5f));

        const auto& c       = theme::current();
        const auto bounds   = juce::Rectangle<float>(0.0f, 0.0f, 24.0f, 24.0f).reduced(2.0f);
        const float radius  = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
        if (radius <= 2.0f) return;

        const auto centre   = bounds.getCentre();
        const float strokeW = juce::jmax(1.0f, radius * 0.08f);
        const float modW    = juce::jmax(0.8f, radius * 0.07f);
        const float modRad  = radius - strokeW * 1.0f;
        const float bodyRad = modRad - 0.75f;
        const float arcRad  = bodyRad - strokeW * 0.5f;
        if (arcRad <= strokeW) return;

        const float angle     = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
        const bool isBipolar  = static_cast<bool>(slider.getProperties().getWithDefault("bipolar", false));
        const bool isModulated = static_cast<bool>(slider.getProperties().getWithDefault("isModulated", false));
        const float modOffset = static_cast<float>(slider.getProperties().getWithDefault("modOffset", 0.0f));

        const auto bodyBounds = juce::Rectangle<float>(centre.x - bodyRad, centre.y - bodyRad,
                                                       bodyRad * 2.0f, bodyRad * 2.0f);

        g.setColour(c.controlBg);
        g.fillEllipse(bodyBounds);

        g.setColour(c.borderMid);
        g.drawEllipse(bodyBounds, 0.75f);

        // Create background arc for the rotary slider track
        juce::Path bgArc;
        bgArc.addCentredArc(centre.x, centre.y, arcRad, arcRad, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour(c.trackBg);
        g.strokePath(bgArc, juce::PathStrokeType(strokeW, juce::PathStrokeType::curved, juce::PathStrokeType::butt));

        // Create the origin angle for the rotary slider
        const float originAngle = isBipolar ? (rotaryStartAngle + rotaryEndAngle) * 0.5f : rotaryStartAngle;
        if (std::abs(angle - originAngle) > 0.005f) {
            juce::Path valArc;
            valArc.addCentredArc(centre.x, centre.y, arcRad, arcRad, 0.0f,
                                 std::min(originAngle, angle), std::max(originAngle, angle), true);
            const auto originPoint = centre.getPointOnCircumference(arcRad, originAngle);
            const auto valuePoint = centre.getPointOnCircumference(arcRad, angle);
            const auto grad = theme::makeGradient(c.accentCyanDeep, originPoint,
                                                  c.accentCyan, valuePoint);
            g.setGradientFill(grad);
            g.strokePath(valArc, juce::PathStrokeType(strokeW, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
        }

        // Draw modulation offset arc if applicable
        if (std::abs(modOffset) > 0.001f) {
            const float modPos   = juce::jlimit(0.0f, 1.0f, sliderPos + modOffset);
            const float modAngle = rotaryStartAngle + modPos * (rotaryEndAngle - rotaryStartAngle);
            if (std::abs(modAngle - angle) > 0.005f) {
                juce::Path modArc;
                modArc.addCentredArc(centre.x, centre.y, modRad, modRad, 0.0f,
                                     std::min(angle, modAngle), std::max(angle, modAngle), true);
                const auto valuePoint = centre.getPointOnCircumference(modRad, angle);
                const auto modPoint = centre.getPointOnCircumference(modRad, modAngle);
                const auto grad = theme::makeGradient(c.modAmberDeep, valuePoint,
                                                      c.modAmber, modPoint);
                g.setGradientFill(grad);
                g.strokePath(modArc, juce::PathStrokeType(modW, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
            }
        }

        juce::Path pointer;
        const float pointerW = 1.2f;
        pointer.addRectangle(-pointerW * 0.5f, -bodyRad + 0.25f,
                             pointerW, bodyRad * 0.75f - 0.25f);
        g.setColour(isModulated ? c.modAmber : c.accentCyan);
        g.strokePath(pointer, juce::PathStrokeType(0.5f, juce::PathStrokeType::mitered,
                                                 juce::PathStrokeType::butt),
                     juce::AffineTransform::rotation(angle).translated(centre.x, centre.y));

        drawModulationLimitIndicators(g, slider,
            { bounds.getX(), bounds.getBottom() - 2.0f, 2.0f, 2.0f },
            { bounds.getRight() - 2.0f, bounds.getBottom() - 2.0f, 2.0f, 2.0f });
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
        const float right = static_cast<float>(x + width) - 2.0f;
        const float bottom = static_cast<float>(y + height) - 2.0f;

        if (isVertical) {
            const float trackW = juce::jlimit(5.0f, 14.0f, static_cast<float>(width) * 0.34f);
            const float modW   = juce::jmax(2.5f, trackW * 0.45f);
            const float cx     = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
            const float topY   = static_cast<float>(y) + 2.0f;
            const float botY   = static_cast<float>(y + height) - 2.0f;
            const float len    = juce::jmax(1.0f, botY - topY);

            g.setColour(c.trackBg);
            g.fillRect(cx - trackW * 0.5f, topY, trackW, len);

            const float originY = isBipolar ? (topY + len * 0.5f) : botY;
            const float valY    = juce::jlimit(topY, botY, sliderPos);
            if (std::abs(valY - originY) > 0.5f) {
                const auto grad = theme::makeGradient(c.accentCyan, { cx, valY },
                                                      c.accentCyanDeep, { cx, originY });
                g.setGradientFill(grad);
                g.fillRect(cx - trackW * 0.5f, std::min(originY, valY), trackW, std::abs(valY - originY));
            }
            g.setColour(c.textPrimary);
            g.fillRect(cx - trackW * 0.5f, valY - 0.75f, trackW, 1.5f);

            if (std::abs(modOffset) > 0.002f) {
                const float curProp = static_cast<float>(slider.valueToProportionOfLength(slider.getValue()));
                const float modProp = juce::jlimit(0.0f, 1.0f, curProp + modOffset);
                const float modY    = botY - modProp * len;
                if (std::abs(modY - valY) > 0.5f) {
                    const float modX = cx + trackW * 0.5f + 2.0f;
                    const auto mGrad = theme::makeGradient(c.modAmber, { modX, modY },
                                                           c.modAmberDeep, { modX, valY });
                    g.setGradientFill(mGrad);
                    g.fillRect(modX, std::min(valY, modY), modW, std::abs(modY - valY));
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
            g.fillRect(leftX, cy - trackH * 0.5f, len, trackH);

            const float originX = isBipolar ? (leftX + len * 0.5f) : leftX;
            const float valX    = juce::jlimit(leftX, rightX, sliderPos);
            if (std::abs(valX - originX) > 0.5f) {
                const auto grad = theme::makeGradient(c.accentCyanDeep, { originX, cy },
                                                      c.accentCyan, { valX, cy });
                g.setGradientFill(grad);
                g.fillRect(std::min(originX, valX), cy - trackH * 0.5f, std::abs(valX - originX), trackH);
            }
            g.setColour(c.textPrimary);
            g.fillRect(valX - 0.75f, cy - trackH * 0.5f, 1.5f, trackH);

            if (std::abs(modOffset) > 0.002f) {
                const float curProp = static_cast<float>(slider.valueToProportionOfLength(slider.getValue()));
                const float modProp = juce::jlimit(0.0f, 1.0f, curProp + modOffset);
                const float modX    = leftX + modProp * len;
                if (std::abs(modX - valX) > 0.5f) {
                    const float modY = cy - trackH * 0.5f - modH - 1.5f;
                    const auto mGrad = theme::makeGradient(c.modAmberDeep, { valX, modY },
                                                           c.modAmber, { modX, modY });
                    g.setGradientFill(mGrad);
                    g.fillRect(std::min(valX, modX), modY, std::abs(modX - valX), modH);
                }
            }
        }

        if (isVertical) {
            drawModulationLimitIndicators(g, slider,
                { right, bottom, 2.0f, 2.0f },
                { right, static_cast<float>(y), 2.0f, 2.0f });
        } else {
            drawModulationLimitIndicators(g, slider,
                { static_cast<float>(x), static_cast<float>(y), 2.0f, 2.0f },
                { right, static_cast<float>(y), 2.0f, 2.0f });
        }
    }
private:
    int defaultKnobRadius_{ 12 };
};

} // namespace shield::ui
