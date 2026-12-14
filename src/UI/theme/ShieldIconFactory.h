#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>


namespace shield::ui {

enum class KnobIconType {
    Bend,
    Fold,
    FoldOffset,
    Phase,
    Stretch,
    Slew,
    ShapeParam,
    Skew,
    Rectify,
    Transpose,
    Tune,
    UnisonVoices,
    UnisonDetune,
    UnisonHarmonize,
    Cutoff,
    Resonance,
    Drive,
    Width,
    ThemeDark,
    ThemeLight,
    KeyTrack
};

struct ShieldIconFactory {
    static juce::Path createIconPath(KnobIconType type) {
        juce::Path p;
        switch (type) {
            case KnobIconType::Bend:
                p.startNewSubPath(0.0f, 1.0f);
                p.quadraticTo(0.75f, 0.85f, 1.0f, 0.0f);
                break;

            case KnobIconType::Fold:
                p.startNewSubPath(0.0f, 0.8f);
                p.lineTo(0.25f, 0.1f);
                p.lineTo(0.5f, 0.75f);
                p.lineTo(0.75f, 0.1f);
                p.lineTo(1.0f, 0.8f);
                break;

            case KnobIconType::FoldOffset:
                p.startNewSubPath(0.0f, 0.85f); p.lineTo(1.0f, 0.85f);
                p.startNewSubPath(0.0f, 0.65f);
                p.lineTo(0.25f, 0.05f); p.lineTo(0.5f, 0.45f);
                p.lineTo(0.75f, 0.05f); p.lineTo(1.0f, 0.65f);
                break;

            case KnobIconType::Phase:
                p.startNewSubPath(0.15f, 0.25f); p.lineTo(0.85f, 0.25f);
                p.startNewSubPath(0.0f, 0.75f);  p.lineTo(0.70f, 0.75f);
                break;

            case KnobIconType::Stretch:
                p.startNewSubPath(0.0f, 0.2f); p.lineTo(0.35f, 0.5f); p.lineTo(0.0f, 0.8f);
                p.startNewSubPath(1.0f, 0.2f); p.lineTo(0.65f, 0.5f); p.lineTo(1.0f, 0.8f);
                break;

            case KnobIconType::Slew:
                p.startNewSubPath(0.0f, 0.85f); p.lineTo(0.3f, 0.85f);
                p.lineTo(0.7f, 0.15f);  p.lineTo(1.0f, 0.15f);
                break;

            case KnobIconType::ShapeParam:
                p.startNewSubPath(0.1f, 0.15f); p.lineTo(0.1f, 0.85f);
                p.startNewSubPath(0.9f, 0.15f); p.lineTo(0.9f, 0.85f);
                p.startNewSubPath(0.3f, 0.5f);  p.lineTo(0.7f, 0.5f);
                break;

            case KnobIconType::Skew:
                p.startNewSubPath(0.0f, 0.85f); p.lineTo(0.82f, 0.15f); p.lineTo(1.0f, 0.85f);
                break;

            case KnobIconType::Rectify:
                p.startNewSubPath(0.0f, 0.85f);
                p.quadraticTo(0.25f, 0.0f, 0.5f, 0.85f);
                p.quadraticTo(0.75f, 0.0f, 1.0f, 0.85f);
                break;

            case KnobIconType::Transpose:
                p.startNewSubPath(0.05f, 0.8f); p.lineTo(0.45f, 0.8f);
                p.lineTo(0.45f, 0.2f); p.lineTo(0.95f, 0.2f);
                p.startNewSubPath(0.75f, 0.05f); p.lineTo(0.95f, 0.2f); p.lineTo(0.75f, 0.35f);
                break;

            case KnobIconType::Tune:
                p.startNewSubPath(0.5f, 0.1f); p.lineTo(0.5f, 0.9f);
                p.startNewSubPath(0.2f, 0.3f); p.lineTo(0.2f, 0.7f);
                p.startNewSubPath(0.8f, 0.3f); p.lineTo(0.8f, 0.7f);
                break;

            case KnobIconType::UnisonVoices:
                p.startNewSubPath(0.0f, 0.8f);  p.quadraticTo(0.35f, 0.05f, 0.7f, 0.8f);
                p.startNewSubPath(0.15f, 0.8f); p.quadraticTo(0.5f, 0.05f, 0.85f, 0.8f);
                p.startNewSubPath(0.3f, 0.8f);  p.quadraticTo(0.65f, 0.05f, 1.0f, 0.8f);
                break;

            case KnobIconType::UnisonDetune:
                p.startNewSubPath(0.0f, 0.5f);
                p.quadraticTo(0.25f, 0.05f, 0.5f, 0.5f);
                p.quadraticTo(0.75f, 0.95f, 1.0f, 0.4f);
                p.startNewSubPath(0.0f, 0.55f);
                p.quadraticTo(0.3f, 0.15f, 0.6f, 0.55f);
                p.quadraticTo(0.8f, 0.85f, 1.0f, 0.65f);
                break;

            case KnobIconType::UnisonHarmonize:
                p.startNewSubPath(0.05f, 0.8f); p.lineTo(0.95f, 0.8f);
                p.startNewSubPath(0.2f, 0.5f);  p.lineTo(0.95f, 0.5f);
                p.startNewSubPath(0.35f, 0.2f); p.lineTo(0.95f, 0.2f);
                break;

            case KnobIconType::Cutoff:
                p.startNewSubPath(0.0f, 0.25f); p.lineTo(0.55f, 0.25f); p.lineTo(1.0f, 0.9f);
                break;

            case KnobIconType::Resonance:
                p.startNewSubPath(0.0f, 0.75f); p.lineTo(0.35f, 0.75f);
                p.lineTo(0.5f, 0.1f);   p.lineTo(0.65f, 0.75f); p.lineTo(1.0f, 0.9f);
                break;

            case KnobIconType::Drive:
                p.startNewSubPath(0.0f, 0.9f);
                p.cubicTo(0.45f, 0.9f, 0.55f, 0.1f, 1.0f, 0.1f);
                break;

            case KnobIconType::Width:
                p.startNewSubPath(0.25f, 0.25f); p.lineTo(0.0f, 0.5f); p.lineTo(0.25f, 0.75f);
                p.startNewSubPath(0.0f, 0.5f);   p.lineTo(1.0f, 0.5f);
                p.startNewSubPath(0.75f, 0.25f); p.lineTo(1.0f, 0.5f); p.lineTo(0.75f, 0.75f);
                break;

            case KnobIconType::ThemeDark:
                // Croissant de lune net (deux arcs Bézier jointifs)
                p.startNewSubPath(0.68f, 0.14f);
                p.cubicTo(0.28f, 0.18f, 0.28f, 0.82f, 0.68f, 0.86f);
                p.cubicTo(0.46f, 0.72f, 0.46f, 0.28f, 0.68f, 0.14f);
                p.closeSubPath();
                break;

            case KnobIconType::ThemeLight: {
                // Soleil rayonnant
                p.addEllipse(0.32f, 0.32f, 0.36f, 0.36f);
                constexpr float kPi = 3.14159265f;
                for (int i = 0; i < 8; ++i) {
                    const float a = static_cast<float>(i) * (kPi * 0.25f);
                    const float c = std::cos(a);
                    const float s = std::sin(a);
                    p.startNewSubPath(0.5f + c * 0.24f, 0.5f + s * 0.24f);
                    p.lineTo(0.5f + c * 0.42f, 0.5f + s * 0.42f);
                }
                break;
            }
            case KnobIconType::KeyTrack:
                // Mini clavier (touches blanches + 2 touches noires)
                p.addRectangle(0.1f, 0.15f, 0.8f, 0.7f);
                p.startNewSubPath(0.37f, 0.15f); p.lineTo(0.37f, 0.85f);
                p.startNewSubPath(0.63f, 0.15f); p.lineTo(0.63f, 0.85f);
                p.addRectangle(0.28f, 0.15f, 0.16f, 0.42f);
                p.addRectangle(0.56f, 0.15f, 0.16f, 0.42f);
                break;
        }
        return p;
    }
};

} // namespace shield::ui
