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

    void drawRotarySlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPosProportional,
                          float rotaryStartAngle,
                          float rotaryEndAngle,
                          juce::Slider& slider) override {
        const auto bounds = juce::Rectangle<int>(x, y, width, height).toFloat().reduced(4.0f);
        const float radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto centre = bounds.getCentre();

        const float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
        const bool isBipolar = static_cast<bool>(slider.getProperties().getWithDefault("bipolar", false));
        const float zeroAngle = rotaryStartAngle + 0.5f * (rotaryEndAngle - rotaryStartAngle);

        // 1. Fond subtil du corps du potentiomètre
        const float bodyRadius = radius - 6.0f;
        g.setColour(juce::Colour(0xff161b22));
        g.fillEllipse(centre.x - bodyRadius, centre.y - bodyRadius, bodyRadius * 2.0f, bodyRadius * 2.0f);
        g.setColour(juce::Colour(0xff262e3a));
        g.drawEllipse(centre.x - bodyRadius, centre.y - bodyRadius, bodyRadius * 2.0f, bodyRadius * 2.0f, 1.0f);

        // 2. Piste de fond très fine (1.8 px)
        const float trackRadius = radius - 3.5f;
        juce::Path trackPath;
        trackPath.addCentredArc(centre.x, centre.y, trackRadius, trackRadius,
                                0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour(juce::Colour(0xff2d3748));
        g.strokePath(trackPath, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // 3. Partie inférieure à la valeur beaucoup plus visible (3.5 px lumineux)
        const float activeStart = isBipolar ? juce::jmin(zeroAngle, angle) : rotaryStartAngle;
        const float activeEnd   = isBipolar ? juce::jmax(zeroAngle, angle) : angle;

        if (std::abs(activeEnd - activeStart) > 0.005f) {
            juce::Path valuePath;
            valuePath.addCentredArc(centre.x, centre.y, trackRadius, trackRadius,
                                    0.0f, activeStart, activeEnd, true);
            g.setColour(juce::Colour(0xff38bdf8));
            g.strokePath(valuePath, juce::PathStrokeType(3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // 4. Second Path externe dédié à l'affichage des modulations
        const float modOffset = static_cast<float>(slider.getProperties().getWithDefault("modOffset", 0.0f));
        if (std::abs(modOffset) > 0.002f) {
            const float modPos = juce::jlimit(0.0f, 1.0f, sliderPosProportional + modOffset);
            const float modAngle = rotaryStartAngle + modPos * (rotaryEndAngle - rotaryStartAngle);
            const float modRadius = radius - 0.5f;

            juce::Path modPath;
            modPath.addCentredArc(centre.x, centre.y, modRadius, modRadius,
                                  0.0f, juce::jmin(angle, modAngle), juce::jmax(angle, modAngle), true);
            g.setColour(juce::Colour(0xfff59e0b)); // Ambre lumineux pour la modulation
            g.strokePath(modPath, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // 5. Curseur rectangulaire fin (remplace le cercle bleu)
        juce::Path pointer;
        const float pointerLength = bodyRadius * 0.58f;
        const float pointerThickness = 2.0f;
        pointer.addRectangle(-pointerThickness * 0.5f, -bodyRadius + 2.0f, pointerThickness, pointerLength);

        g.setColour(juce::Colour(0xfff8fafc));
        g.fillPath(pointer, juce::AffineTransform::rotation(angle).translated(centre.x, centre.y));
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
