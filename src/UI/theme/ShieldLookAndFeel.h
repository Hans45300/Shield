#pragma once

#include <cmath>
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

enum class KnobIconType {
    Bend,
    Fold,
    Phase,
    Stretch,
    Slew,
    Cutoff,
    Resonance,
    Width,
    ShapeParam,
    Drive,
    Skew,
    Rectify
};

class ShieldLookAndFeel : public juce::LookAndFeel_V4 {
public:
    ShieldLookAndFeel() {
        setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff161b22));
        setColour(juce::ComboBox::outlineColourId,    juce::Colour(0xff30363d));
        setColour(juce::ComboBox::textColourId,       juce::Colour(0xffe2e8f0));
        setColour(juce::PopupMenu::backgroundColourId,            juce::Colour(0xff161b22));
        setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xff2563eb));
    }

    void drawComboBox(juce::Graphics& g,
                      int width, int height,
                      bool isButtonDown,
                      int buttonX, int buttonY, int buttonW, int buttonH,
                      juce::ComboBox& box) override {
        const auto bounds = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)).reduced(0.5f);
        const bool isModulated = static_cast<bool>(box.getProperties().getWithDefault("isModulated", false));

        g.setColour(isButtonDown ? juce::Colour(0xff232b38) : juce::Colour(0xff161b24));
        g.fillRoundedRectangle(bounds, 4.0f);

        // Bordure ambrée si modulé, sinon gris bleuté discret
        g.setColour(isModulated ? juce::Colour(0xfff59e0b) : juce::Colour(0xff2d3748));
        g.drawRoundedRectangle(bounds, 4.0f, isModulated ? 1.5f : 1.0f);

        // Petite flèche déroulante à droite
        const float arrowX = static_cast<float>(buttonX) + static_cast<float>(buttonW) * 0.5f;
        const float arrowY = static_cast<float>(buttonY) + static_cast<float>(buttonH) * 0.5f;
        juce::Path arrow;
        arrow.addTriangle(arrowX - 3.5f, arrowY - 2.0f,
                          arrowX + 3.5f, arrowY - 2.0f,
                          arrowX,        arrowY + 2.5f);
        g.setColour(isModulated ? juce::Colour(0xfff59e0b) : juce::Colour(0xff94a3b8));
        g.fillPath(arrow);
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

        const auto cyanCol  = juce::Colour(0xff38bdf8);
        const auto amberCol = juce::Colour(0xfff59e0b);

        if (isVertical) {
            const float trackW = juce::jmax(3.0f, static_cast<float>(width) * 0.22f);
            const float modW   = juce::jmax(2.0f, trackW * 0.65f);
            const float cx     = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
            const float topY   = static_cast<float>(y) + 4.0f;
            const float botY   = static_cast<float>(y + height) - 4.0f;
            const float len    = juce::jmax(1.0f, botY - topY);

            // 1. Rail de fond
            g.setColour(juce::Colour(0xff262e3a));
            g.fillRoundedRectangle(cx - trackW * 0.5f, topY, trackW, len, trackW * 0.5f);

            // 2. Barre de valeur active (cyan)
            const float originY = isBipolar ? (topY + len * 0.5f) : botY;
            const float valY    = juce::jlimit(topY, botY, sliderPos);
            if (std::abs(valY - originY) > 0.5f) {
                g.setColour(cyanCol);
                g.fillRoundedRectangle(cx - trackW * 0.5f,
                                       std::min(originY, valY),
                                       trackW,
                                       std::abs(valY - originY),
                                       trackW * 0.5f);
            }

            // 3. Barre externe de modulation dynamique (ambre)
            if (std::abs(modOffset) > 0.002f) {
                const float curProp = static_cast<float>(slider.valueToProportionOfLength(slider.getValue()));
                const float modProp = juce::jlimit(0.0f, 1.0f, curProp + modOffset);
                const float modY    = botY - modProp * len;
                if (std::abs(modY - valY) > 0.5f) {
                    const float modX = cx + trackW * 0.5f + modW * 0.6f;
                    g.setColour(amberCol);
                    g.fillRoundedRectangle(modX, std::min(valY, modY), modW, std::abs(modY - valY), modW * 0.5f);
                }
            }

            // 4. Curseur horizontal (thumb)
            const float thumbW = juce::jmin(static_cast<float>(width) - 4.0f, trackW * 3.2f);
            const float thumbH = juce::jmax(4.0f, trackW * 1.1f);
            g.setColour(juce::Colour(0xff161b24));
            g.fillRoundedRectangle(cx - thumbW * 0.5f, valY - thumbH * 0.5f, thumbW, thumbH, 2.0f);
            g.setColour(juce::Colour(0xfff8fafc));
            g.drawRoundedRectangle(cx - thumbW * 0.5f, valY - thumbH * 0.5f, thumbW, thumbH, 2.0f, 1.2f);
        } else {
            const float trackH = juce::jmax(3.0f, static_cast<float>(height) * 0.22f);
            const float modH   = juce::jmax(2.0f, trackH * 0.65f);
            const float cy     = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
            const float leftX  = static_cast<float>(x) + 4.0f;
            const float rightX = static_cast<float>(x + width) - 4.0f;
            const float len    = juce::jmax(1.0f, rightX - leftX);

            // 1. Rail de fond
            g.setColour(juce::Colour(0xff262e3a));
            g.fillRoundedRectangle(leftX, cy - trackH * 0.5f, len, trackH, trackH * 0.5f);

            // 2. Barre de valeur active (cyan)
            const float originX = isBipolar ? (leftX + len * 0.5f) : leftX;
            const float valX    = juce::jlimit(leftX, rightX, sliderPos);
            if (std::abs(valX - originX) > 0.5f) {
                g.setColour(cyanCol);
                g.fillRoundedRectangle(std::min(originX, valX),
                                       cy - trackH * 0.5f,
                                       std::abs(valX - originX),
                                       trackH,
                                       trackH * 0.5f);
            }

            // 3. Barre parallèle de modulation dynamique (ambre)
            if (std::abs(modOffset) > 0.002f) {
                const float curProp = static_cast<float>(slider.valueToProportionOfLength(slider.getValue()));
                const float modProp = juce::jlimit(0.0f, 1.0f, curProp + modOffset);
                const float modX    = leftX + modProp * len;
                if (std::abs(modX - valX) > 0.5f) {
                    const float modY = cy - trackH * 0.5f - modH * 1.4f;
                    g.setColour(amberCol);
                    g.fillRoundedRectangle(std::min(valX, modX), modY, std::abs(modX - valX), modH, modH * 0.5f);
                }
            }

            // 4. Curseur vertical (thumb)
            const float thumbW = juce::jmax(4.0f, trackH * 1.1f);
            const float thumbH = juce::jmin(static_cast<float>(height) - 4.0f, trackH * 3.2f);
            g.setColour(juce::Colour(0xff161b24));
            g.fillRoundedRectangle(valX - thumbW * 0.5f, cy - thumbH * 0.5f, thumbW, thumbH, 2.0f);
            g.setColour(juce::Colour(0xfff8fafc));
            g.drawRoundedRectangle(valX - thumbW * 0.5f, cy - thumbH * 0.5f, thumbW, thumbH, 2.0f, 1.2f);
        }
    }

    void drawRotarySlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPosProportional,
                          float rotaryStartAngle,
                          float rotaryEndAngle,
                          juce::Slider& slider) override {
        const float boundsSize = static_cast<float>(juce::jmin(width, height));
        const float halfSize   = boundsSize * 0.5f;
        if (halfSize <= 4.0f) {
            return;
        }

        // Épaisseurs proportionnelles au diamètre
        const float trackThickness = juce::jmax(1.3f, halfSize * 0.11f);
        const float modThickness   = juce::jmax(1.1f, halfSize * 0.085f);

        // Réserve l'espace de l'anneau de modulation externe pour qu'il ne dépasse jamais des bounds
        const float radius     = halfSize - (modThickness * 2.0f) - 1.0f;
        const float modRadius  = radius + modThickness * 1.25f;
        const float bodyRadius = juce::jmax(3.0f, radius - trackThickness * 1.1f);
        if (radius <= 2.0f) {
            return;
        }

        const float centreX = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
        const float centreY = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
        const float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
        const bool isBipolar = static_cast<bool>(slider.getProperties().getWithDefault("bipolar", false));
        const float modOffset = static_cast<float>(slider.getProperties().getWithDefault("modOffset", 0.0f));

        // 1. Arc de fond (plage totale)
        juce::Path backgroundArc;
        backgroundArc.addCentredArc(centreX, centreY, radius, radius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour(juce::Colour(0xff262e3a));
        g.strokePath(backgroundArc, juce::PathStrokeType(trackThickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // 2. Arc de valeur active (cyan lumineux)
        const float originAngle = isBipolar
            ? (rotaryStartAngle + 0.5f * (rotaryEndAngle - rotaryStartAngle))
            : rotaryStartAngle;

        if (std::abs(angle - originAngle) > 0.005f) {
            juce::Path valueArc;
            valueArc.addCentredArc(centreX, centreY, radius, radius, 0.0f,
                                   std::min(originAngle, angle),
                                   std::max(originAngle, angle),
                                   true);
            g.setColour(juce::Colour(0xff38bdf8));
            g.strokePath(valueArc, juce::PathStrokeType(trackThickness * 1.15f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // 3. Arc externe de modulation dynamique (ambre lumineux)
        if (std::abs(modOffset) > 0.002f) {
            const float modProp = juce::jlimit(0.0f, 1.0f, sliderPosProportional + modOffset);
            const float modAngle = rotaryStartAngle + modProp * (rotaryEndAngle - rotaryStartAngle);

            if (std::abs(modAngle - angle) > 0.005f) {
                juce::Path modArc;
                modArc.addCentredArc(centreX, centreY, modRadius, modRadius, 0.0f,
                                     std::min(angle, modAngle),
                                     std::max(angle, modAngle),
                                     true);
                g.setColour(juce::Colour(0xfff59e0b));
                g.strokePath(modArc, juce::PathStrokeType(modThickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
        }

        // 4. Corps central sombre du bouton
        g.setColour(juce::Colour(0xff161b24));
        g.fillEllipse(centreX - bodyRadius, centreY - bodyRadius, bodyRadius * 2.0f, bodyRadius * 2.0f);
        g.setColour(juce::Colour(0xff2d3748));
        g.drawEllipse(centreX - bodyRadius, centreY - bodyRadius, bodyRadius * 2.0f, bodyRadius * 2.0f, 1.0f);

        // 5. Aiguille fine proportionnelle
        const float pointerThickness = juce::jmax(1.2f, radius * 0.09f);
        const float pointerLength    = bodyRadius * 0.72f;
        juce::Path pointer;
        pointer.addRoundedRectangle(-pointerThickness * 0.5f, -bodyRadius + 1.5f, pointerThickness, pointerLength, pointerThickness * 0.5f);
        pointer.applyTransform(juce::AffineTransform::rotation(angle).translated(centreX, centreY));

        g.setColour(juce::Colour(0xfff8fafc));
        g.fillPath(pointer);
    }

    // Générateur de sérigraphies vectorielles (juce::Path) pour chaque paramètre
    static juce::Path createIconPath(KnobIconType type) {
        juce::Path p;
        switch (type) {
            case KnobIconType::Bend:
                // Courbe exponentielle fléchée
                p.startNewSubPath(0.0f, 1.0f);
                p.quadraticTo(0.75f, 0.85f, 1.0f, 0.0f);
                break;

            case KnobIconType::Fold:
                // Onde repliée en M/W
                p.startNewSubPath(0.0f, 0.8f);
                p.lineTo(0.25f, 0.1f);
                p.lineTo(0.5f, 0.75f);
                p.lineTo(0.75f, 0.1f);
                p.lineTo(1.0f, 0.8f);
                break;

            case KnobIconType::Phase:
                // Deux barres décalées horizontalement
                p.startNewSubPath(0.15f, 0.25f);
                p.lineTo(0.85f, 0.25f);
                p.startNewSubPath(0.0f, 0.75f);
                p.lineTo(0.70f, 0.75f);
                break;

            case KnobIconType::Stretch:
                // Compression horizontale ><
                p.startNewSubPath(0.0f, 0.2f);
                p.lineTo(0.35f, 0.5f);
                p.lineTo(0.0f, 0.8f);
                p.startNewSubPath(1.0f, 0.2f);
                p.lineTo(0.65f, 0.5f);
                p.lineTo(1.0f, 0.8f);
                break;

            case KnobIconType::Slew:
                // Front raide adouci en rampe
                p.startNewSubPath(0.0f, 0.85f);
                p.lineTo(0.3f, 0.85f);
                p.lineTo(0.7f, 0.15f);
                p.lineTo(1.0f, 0.15f);
                break;

            case KnobIconType::Cutoff:
                // Pente passe-bas
                p.startNewSubPath(0.0f, 0.25f);
                p.lineTo(0.55f, 0.25f);
                p.lineTo(1.0f, 0.9f);
                break;

            case KnobIconType::Resonance:
                // Pic de résonance
                p.startNewSubPath(0.0f, 0.75f);
                p.lineTo(0.35f, 0.75f);
                p.lineTo(0.5f, 0.1f);
                p.lineTo(0.65f, 0.75f);
                p.lineTo(1.0f, 0.9f);
                break;

            case KnobIconType::Width:
                // Écartement stéréo <->
                p.startNewSubPath(0.25f, 0.25f);
                p.lineTo(0.0f, 0.5f);
                p.lineTo(0.25f, 0.75f);
                p.startNewSubPath(0.0f, 0.5f);
                p.lineTo(1.0f, 0.5f);
                p.startNewSubPath(0.75f, 0.25f);
                p.lineTo(1.0f, 0.5f);
                p.lineTo(0.75f, 0.75f);
                break;

            case KnobIconType::ShapeParam:
                // Double flèche de largeur d'impulsion [|<>|]
                p.startNewSubPath(0.1f, 0.15f); p.lineTo(0.1f, 0.85f);
                p.startNewSubPath(0.9f, 0.15f); p.lineTo(0.9f, 0.85f);
                p.startNewSubPath(0.3f, 0.5f);  p.lineTo(0.7f, 0.5f);
                break;

            case KnobIconType::Drive:
                // Courbe de saturation en S (tanh)
                p.startNewSubPath(0.0f, 0.9f);
                p.cubicTo(0.45f, 0.9f, 0.55f, 0.1f, 1.0f, 0.1f);
                break;

            case KnobIconType::Skew:
                // Triangle asymétrique penché vers la droite
                p.startNewSubPath(0.0f, 0.85f);
                p.lineTo(0.82f, 0.15f);
                p.lineTo(1.0f, 0.85f);
                break;

            case KnobIconType::Rectify:
                // Deux arches positives consécutives (redressement double alternance)
                p.startNewSubPath(0.0f, 0.85f);
                p.quadraticTo(0.25f, 0.0f, 0.5f, 0.85f);
                p.quadraticTo(0.75f, 0.0f, 1.0f, 0.85f);
                break;
            }
        return p;
    }
};

} // namespace shield::ui
