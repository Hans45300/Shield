#pragma once

#include "UI/svg/IconNames.h"
#include "UI/svg/SvgIconLibrary.h"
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
    PitchBend,
    UnisonVoices,
    UnisonDetune,
    UnisonHarmonize,
    Cutoff,
    Resonance,
    Drive,
    Width,
    ThemeDark,
    ThemeLight,
    KeyTrack,
    EnvDelay,
    EnvAttack,
    EnvHold,
    EnvDecay,
    EnvSustain,
    EnvRelease,
    Bipolar,
    OneShot,
    Level,
    Pan,
    Formant,
    Arp,
    Cathedral,
    Bloom,
    Fuzz,
    BbdVintage,
    Diffusion,
    PunchFet,
    DistTube,
    DistTape,
    DistDiode,
    DistHardClip,
    DistBitcrush,
    FxBias,
    FxStereoSpread,
    FxTapeMod,
    FxLowCut,
    FxAttack,
    FxStereoLink,
    OscDrift,
    IconView,
    FilterRoutingSerial,
    FilterRoutingParallel,
    FilterRoutingSplit,
    FilterSlope12,
    FilterSlope18,
    FilterSlope24,
    FilterSlope36,
    FilterTypeMorph,
    FilterTypeNotch,
    FilterTypeLadder,
    FilterTypeDiode,
    FilterTypeSteiner,
    FilterTypeComb,
    LfoSampleAndHold,
    LfoSampleAndGlide,
    LfoSmoothRandom,
    LfoRandomWalk,
    LfoChaos,
    LfoBernoulliGate,
    ChorusTwoVoice, ChorusEnsemble, ChorusFlanger, ChorusPhaser, ChorusDimension, ChorusVibrato,
    DelayStereo, DelayPingPong, DelayTape, DelayDual, DelayGolden,
    ReverbHall, ReverbPlate, ReverbShimmer, ReverbFreeze,
    CompVca, CompOpto, CompConsole,
    LimiterTransparent, LimiterPunch, LimiterWarm
};

static_assert(svg::kIconNames.size() == static_cast<std::size_t>(KnobIconType::LimiterWarm) + 1);

struct ShieldIconFactory {
    static juce::Path createIconPath(KnobIconType type) {
        const auto* name = svg::kIconNames[static_cast<std::size_t>(type)];
        if (const auto* icon = svg::SvgIconLibrary::instance().find(name)) return icon->path;
        return createBuiltInPath(type);
    }

    static juce::Path createBuiltInPath(KnobIconType type) {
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

            case KnobIconType::PitchBend:
                p.startNewSubPath(0.25f, 0.25f); p.lineTo(0.0f, 0.5f); p.lineTo(0.25f, 0.75f);
                p.startNewSubPath(0.0f, 0.5f);   p.lineTo(1.0f, 0.5f);
                p.startNewSubPath(0.75f, 0.25f); p.lineTo(1.0f, 0.5f); p.lineTo(0.75f, 0.75f);
                p.applyTransform(juce::AffineTransform::rotation(-juce::MathConstants<float>::halfPi,
                                                                  0.5f, 0.5f));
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
                p.startNewSubPath(0.32f, 0.12f);
                p.cubicTo(0.5299f, 0.12f, 0.70f, 0.2901f, 0.70f, 0.50f);
                p.cubicTo(0.70f, 0.7099f, 0.5299f, 0.88f, 0.32f, 0.88f);
                p.cubicTo(0.56f, 0.72f, 0.56f, 0.28f, 0.32f, 0.12f);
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
            case KnobIconType::EnvDelay:
                // Attente initiale au niveau zéro + début de montée d'attaque
                p.startNewSubPath(0.05f, 0.85f); p.lineTo(0.55f, 0.85f);
                p.lineTo(0.95f, 0.15f);
                p.startNewSubPath(0.55f, 0.65f); p.lineTo(0.55f, 0.92f);
                break;

            case KnobIconType::EnvAttack:
                // Rampe montante d'attaque + amorce du sommet
                p.startNewSubPath(0.08f, 0.85f); p.lineTo(0.82f, 0.15f);
                p.lineTo(0.95f, 0.35f);
                break;

            case KnobIconType::EnvHold:
                // Montée rapide + plateau de maintien au sommet + amorce de descente
                p.startNewSubPath(0.05f, 0.75f); p.lineTo(0.24f, 0.15f);
                p.lineTo(0.78f, 0.15f); p.lineTo(0.95f, 0.45f);
                break;

            case KnobIconType::EnvDecay:
                // Sommet + pente descendante de déclin + plateau de sustain
                p.startNewSubPath(0.05f, 0.15f); p.lineTo(0.22f, 0.15f);
                p.lineTo(0.68f, 0.65f); p.lineTo(0.95f, 0.65f);
                break;

            case KnobIconType::EnvSustain:
                // Ligne de base + palier de maintien intermédiaire
                p.startNewSubPath(0.05f, 0.85f); p.lineTo(0.95f, 0.85f);
                p.startNewSubPath(0.15f, 0.40f); p.lineTo(0.85f, 0.40f);
                p.startNewSubPath(0.50f, 0.25f); p.lineTo(0.50f, 0.55f);
                break;

            case KnobIconType::EnvRelease:
                // Palier de maintien + pente descendante de relâchement jusqu'à zéro
                p.startNewSubPath(0.05f, 0.35f); p.lineTo(0.32f, 0.35f);
                p.lineTo(0.95f, 0.85f);
                break;
            case KnobIconType::Bipolar:
                // Axe zéro horizontal + onde qui oscille au-dessus et en dessous (+/-)
                p.startNewSubPath(0.05f, 0.50f); p.lineTo(0.95f, 0.50f);
                p.startNewSubPath(0.10f, 0.50f);
                p.quadraticTo(0.30f, 0.08f, 0.50f, 0.50f);
                p.quadraticTo(0.70f, 0.92f, 0.90f, 0.50f);
                break;

            case KnobIconType::OneShot:
                // Cycle unique terminé par un arrêt net vertical (->|)
                p.startNewSubPath(0.08f, 0.75f);
                p.quadraticTo(0.32f, 0.12f, 0.58f, 0.75f);
                p.lineTo(0.80f, 0.75f);
                p.startNewSubPath(0.84f, 0.20f);
                p.lineTo(0.84f, 0.80f);
                break;

            case KnobIconType::Level:
                // Haut-parleur / triangle de gain croissant
                p.startNewSubPath(0.10f, 0.80f);
                p.lineTo(0.90f, 0.80f);
                p.lineTo(0.90f, 0.20f);
                p.closeSubPath();
                break;

            case KnobIconType::Pan:
                // Balance gauche/droite (flèche double avec repère central)
                p.startNewSubPath(0.50f, 0.15f); p.lineTo(0.50f, 0.85f);
                p.startNewSubPath(0.10f, 0.50f); p.lineTo(0.90f, 0.50f);
                p.startNewSubPath(0.25f, 0.30f); p.lineTo(0.10f, 0.50f); p.lineTo(0.25f, 0.70f);
                p.startNewSubPath(0.75f, 0.30f); p.lineTo(0.90f, 0.50f); p.lineTo(0.75f, 0.70f);
                break;

            case KnobIconType::Formant:
                // Trois pics de résonance vocale (F1, F2, F3)
                p.startNewSubPath(0.05f, 0.85f);
                p.quadraticTo(0.18f, 0.85f, 0.25f, 0.15f);
                p.quadraticTo(0.32f, 0.85f, 0.42f, 0.72f);
                p.quadraticTo(0.49f, 0.25f, 0.56f, 0.75f);
                p.quadraticTo(0.68f, 0.85f, 0.76f, 0.35f);
                p.quadraticTo(0.84f, 0.85f, 0.95f, 0.85f);
                break;

            case KnobIconType::Arp:
                // Trois marches ascendantes d'arpège
                p.startNewSubPath(0.08f, 0.80f); p.lineTo(0.36f, 0.80f);
                p.startNewSubPath(0.36f, 0.50f); p.lineTo(0.64f, 0.50f);
                p.startNewSubPath(0.64f, 0.20f); p.lineTo(0.92f, 0.20f);
                p.addEllipse(0.16f, 0.72f, 0.14f, 0.14f);
                p.addEllipse(0.44f, 0.42f, 0.14f, 0.14f);
                p.addEllipse(0.72f, 0.12f, 0.14f, 0.14f);
                break;

            case KnobIconType::Cathedral:
                p.startNewSubPath(0.18f, 0.85f);
                p.lineTo(0.18f, 0.45f);
                p.quadraticTo(0.50f, 0.08f, 0.82f, 0.45f);
                p.lineTo(0.82f, 0.85f);
                p.startNewSubPath(0.36f, 0.85f);
                p.lineTo(0.36f, 0.56f);
                p.quadraticTo(0.50f, 0.34f, 0.64f, 0.56f);
                p.lineTo(0.64f, 0.85f);
                break;

            case KnobIconType::Bloom:
                p.startNewSubPath(0.10f, 0.82f);
                p.cubicTo(0.45f, 0.82f, 0.60f, 0.25f, 0.88f, 0.18f);
                p.startNewSubPath(0.10f, 0.62f);
                p.cubicTo(0.38f, 0.62f, 0.55f, 0.38f, 0.90f, 0.36f);
                break;

            case KnobIconType::Fuzz:
                p.startNewSubPath(0.05f, 0.80f);
                p.lineTo(0.22f, 0.18f); p.lineTo(0.32f, 0.55f);
                p.lineTo(0.45f, 0.15f); p.lineTo(0.58f, 0.65f);
                p.lineTo(0.72f, 0.18f); p.lineTo(0.95f, 0.22f);
                break;

            case KnobIconType::BbdVintage:
                p.startNewSubPath(0.08f, 0.72f);
                p.lineTo(0.28f, 0.72f); p.lineTo(0.28f, 0.28f);
                p.lineTo(0.50f, 0.28f); p.lineTo(0.50f, 0.65f);
                p.lineTo(0.72f, 0.65f); p.lineTo(0.72f, 0.35f);
                p.lineTo(0.92f, 0.35f);
                break;

            case KnobIconType::Diffusion:
                p.startNewSubPath(0.10f, 0.50f); p.lineTo(0.32f, 0.50f);
                p.startNewSubPath(0.32f, 0.50f); p.lineTo(0.62f, 0.22f); p.lineTo(0.92f, 0.16f);
                p.startNewSubPath(0.32f, 0.50f); p.lineTo(0.65f, 0.50f); p.lineTo(0.92f, 0.50f);
                p.startNewSubPath(0.32f, 0.50f); p.lineTo(0.62f, 0.78f); p.lineTo(0.92f, 0.84f);
                break;

            case KnobIconType::PunchFet:
                p.startNewSubPath(0.10f, 0.80f);
                p.lineTo(0.26f, 0.14f);
                p.lineTo(0.45f, 0.42f);
                p.lineTo(0.90f, 0.42f);
                break;

            case KnobIconType::DistTube:
                p.startNewSubPath(0.1f, 0.8f);
                p.quadraticTo(0.45f, 0.2f, 0.9f, 0.2f);
                break;

            case KnobIconType::DistTape:
                p.startNewSubPath(0.1f, 0.82f);
                p.cubicTo(0.35f, 0.72f, 0.55f, 0.25f, 0.9f, 0.22f);
                break;

            case KnobIconType::DistDiode:
                p.startNewSubPath(0.1f, 0.85f);
                p.lineTo(0.45f, 0.55f);
                p.quadraticTo(0.6f, 0.25f, 0.9f, 0.25f);
                break;

            case KnobIconType::DistHardClip:
                p.startNewSubPath(0.1f, 0.8f);
                p.lineTo(0.35f, 0.2f);
                p.lineTo(0.9f, 0.2f);
                break;

            case KnobIconType::DistBitcrush:
                p.startNewSubPath(0.1f, 0.8f);
                p.lineTo(0.35f, 0.2f);
                p.lineTo(0.35f, 0.6f);
                p.lineTo(0.75f, 0.6f);
                p.lineTo(0.75f, 0.2f);
                break;

            case KnobIconType::FxBias:
                p.startNewSubPath(0.10f, 0.65f); p.lineTo(0.90f, 0.65f);
                p.startNewSubPath(0.15f, 0.65f); p.quadraticTo(0.35f, 0.12f, 0.55f, 0.65f);
                p.quadraticTo(0.72f, 0.88f, 0.88f, 0.65f);
                break;

            case KnobIconType::FxStereoSpread:
                p.addEllipse(0.15f, 0.25f, 0.45f, 0.50f);
                p.addEllipse(0.40f, 0.25f, 0.45f, 0.50f);
                break;

            case KnobIconType::FxTapeMod:
                p.startNewSubPath(0.08f, 0.50f);
                p.quadraticTo(0.20f, 0.15f, 0.32f, 0.50f);
                p.quadraticTo(0.45f, 0.85f, 0.58f, 0.50f);
                p.quadraticTo(0.74f, 0.22f, 0.92f, 0.50f);
                break;

            case KnobIconType::FxLowCut:
                p.startNewSubPath(0.10f, 0.90f);
                p.lineTo(0.45f, 0.25f);
                p.lineTo(0.90f, 0.25f);
                break;

            case KnobIconType::FxAttack:
                p.startNewSubPath(0.10f, 0.85f);
                p.lineTo(0.38f, 0.15f);
                p.lineTo(0.90f, 0.55f);
                break;

            case KnobIconType::FxStereoLink:
                p.addRoundedRectangle(0.12f, 0.34f, 0.44f, 0.32f, 0.14f);
                p.addRoundedRectangle(0.44f, 0.34f, 0.44f, 0.32f, 0.14f);
                break;

            case KnobIconType::OscDrift:
                p.startNewSubPath(0.08f, 0.55f);
                p.cubicTo(0.28f, 0.15f, 0.44f, 0.85f, 0.62f, 0.35f);
                p.quadraticTo(0.76f, 0.12f, 0.92f, 0.48f);
                break;

            case KnobIconType::IconView: {
                // Triangle équilatéral (sommet haut + base horizontale) + 3 segments vers le centre géométrique
                constexpr float topX = 0.50f, topY = 0.12f;
                constexpr float leftX = 0.10f, leftY = 0.82f;
                constexpr float rightX = 0.90f, rightY = 0.82f;
                constexpr float centerX = (topX + leftX + rightX) / 3.0f;
                constexpr float centerY = (topY + leftY + rightY) / 3.0f;

                p.startNewSubPath(topX, topY);
                p.lineTo(rightX, rightY);
                p.lineTo(leftX, leftY);
                p.closeSubPath();

                p.startNewSubPath(topX, topY);     p.lineTo(centerX, centerY);
                p.startNewSubPath(leftX, leftY);   p.lineTo(centerX, centerY);
                p.startNewSubPath(rightX, rightY); p.lineTo(centerX, centerY);
                break;
            }

            case KnobIconType::FilterRoutingSerial:
                p.startNewSubPath(0.10f, 0.50f); p.lineTo(0.42f, 0.50f);
                p.startNewSubPath(0.58f, 0.50f); p.lineTo(0.90f, 0.50f);
                p.addRectangle(0.36f, 0.35f, 0.28f, 0.30f);
                break;

            case KnobIconType::FilterRoutingParallel:
                p.startNewSubPath(0.10f, 0.30f); p.lineTo(0.90f, 0.30f);
                p.startNewSubPath(0.10f, 0.70f); p.lineTo(0.90f, 0.70f);
                break;

            case KnobIconType::FilterRoutingSplit:
                p.startNewSubPath(0.15f, 0.25f); p.lineTo(0.50f, 0.50f); p.lineTo(0.85f, 0.25f);
                p.startNewSubPath(0.50f, 0.50f); p.lineTo(0.50f, 0.85f);
                break;

            case KnobIconType::FilterSlope12:
                p.startNewSubPath(0.10f, 0.25f); p.lineTo(0.42f, 0.25f); p.lineTo(0.92f, 0.88f);
                break;

            case KnobIconType::FilterSlope18:
                p.startNewSubPath(0.10f, 0.25f); p.lineTo(0.42f, 0.25f); p.lineTo(0.76f, 0.88f);
                break;

            case KnobIconType::FilterSlope24:
                p.startNewSubPath(0.10f, 0.25f); p.lineTo(0.42f, 0.25f); p.lineTo(0.62f, 0.88f);
                break;

            case KnobIconType::FilterSlope36:
                p.startNewSubPath(0.10f, 0.25f); p.lineTo(0.42f, 0.25f); p.lineTo(0.49f, 0.88f);
                break;

            case KnobIconType::FilterTypeMorph:
                p.startNewSubPath(0.00f, 0.30f); p.lineTo(0.45f, 0.30f); p.lineTo(0.85f, 0.90f);
                p.startNewSubPath(0.15f, 0.90f); p.lineTo(0.55f, 0.30f); p.lineTo(1.00f, 0.30f);
                break;

            case KnobIconType::FilterTypeNotch:
                p.startNewSubPath(0.00f, 0.25f); p.lineTo(0.35f, 0.25f); p.lineTo(0.50f, 0.95f);
                p.lineTo(0.65f, 0.25f); p.lineTo(1.00f, 0.25f);
                break;

            case KnobIconType::FilterTypeLadder:
                p.startNewSubPath(0.00f, 0.35f); p.lineTo(0.42f, 0.35f);
                p.quadraticTo(0.55f, 0.05f, 0.65f, 0.95f);
                break;

            case KnobIconType::FilterTypeDiode:
                p.startNewSubPath(0.00f, 0.45f); p.lineTo(0.38f, 0.45f);
                p.lineTo(0.50f, 0.05f); p.lineTo(0.62f, 0.95f);
                break;

            case KnobIconType::FilterTypeSteiner:
                p.startNewSubPath(0.00f, 0.35f); p.lineTo(0.42f, 0.35f);
                p.lineTo(0.52f, 0.05f); p.lineTo(0.85f, 0.90f);
                break;

            case KnobIconType::FilterTypeComb:
                p.startNewSubPath(0.05f, 0.85f); p.lineTo(0.20f, 0.15f); p.lineTo(0.35f, 0.85f);
                p.lineTo(0.50f, 0.15f); p.lineTo(0.65f, 0.85f); p.lineTo(0.80f, 0.15f);
                p.lineTo(0.95f, 0.85f);
                break;

            case KnobIconType::LfoSampleAndHold:
                p.startNewSubPath(0.0f, 0.7f);  p.lineTo(0.25f, 0.7f);
                p.lineTo(0.25f, 0.2f);          p.lineTo(0.5f, 0.2f);
                p.lineTo(0.5f, 0.85f);          p.lineTo(0.75f, 0.85f);
                p.lineTo(0.75f, 0.35f);         p.lineTo(1.0f, 0.35f);
                break;

            case KnobIconType::LfoSampleAndGlide:
                p.startNewSubPath(0.0f, 0.75f);
                p.lineTo(0.28f, 0.2f);
                p.lineTo(0.58f, 0.85f);
                p.lineTo(0.82f, 0.3f);
                p.lineTo(1.0f, 0.55f);
                break;

            case KnobIconType::LfoSmoothRandom:
                p.startNewSubPath(0.0f, 0.7f);
                p.cubicTo(0.15f, 0.7f, 0.2f, 0.15f, 0.35f, 0.15f);
                p.cubicTo(0.5f, 0.15f, 0.55f, 0.85f, 0.7f, 0.85f);
                p.cubicTo(0.85f, 0.85f, 0.9f, 0.35f, 1.0f, 0.35f);
                break;

            case KnobIconType::LfoRandomWalk:
                p.startNewSubPath(0.0f, 0.6f);
                p.lineTo(0.16f, 0.45f);
                p.lineTo(0.33f, 0.55f);
                p.lineTo(0.5f, 0.3f);
                p.lineTo(0.66f, 0.4f);
                p.lineTo(0.83f, 0.15f);
                p.lineTo(1.0f, 0.25f);
                break;

            case KnobIconType::LfoChaos:
                p.startNewSubPath(0.0f, 0.55f);
                p.cubicTo(0.12f, 0.10f, 0.25f, 0.10f, 0.34f, 0.48f);
                p.cubicTo(0.42f, 0.85f, 0.55f, 0.88f, 0.65f, 0.42f);
                p.cubicTo(0.75f, 0.05f, 0.88f, 0.25f, 1.0f, 0.68f);
                break;

            case KnobIconType::LfoBernoulliGate:
                p.startNewSubPath(0.0f, 0.80f);
                p.lineTo(0.12f, 0.80f);
                p.lineTo(0.12f, 0.20f);
                p.lineTo(0.34f, 0.20f);
                p.lineTo(0.34f, 0.80f);
                p.lineTo(0.66f, 0.80f);
                p.lineTo(0.66f, 0.20f);
                p.lineTo(0.82f, 0.20f);
                p.lineTo(0.82f, 0.80f);
                p.lineTo(1.0f, 0.80f);
                break;
            case KnobIconType::ChorusTwoVoice:  return createBuiltInPath(KnobIconType::UnisonDetune);
            case KnobIconType::ChorusEnsemble:
            case KnobIconType::ReverbShimmer:   return createBuiltInPath(KnobIconType::UnisonVoices);
            case KnobIconType::ChorusFlanger:   return createBuiltInPath(KnobIconType::Phase);
            case KnobIconType::ChorusPhaser:    return createBuiltInPath(KnobIconType::Resonance);
            case KnobIconType::ChorusDimension:
            case KnobIconType::DelayStereo:
            case KnobIconType::ReverbHall:      return createBuiltInPath(KnobIconType::Width);
            case KnobIconType::ChorusVibrato:
            case KnobIconType::LimiterPunch:    return createBuiltInPath(KnobIconType::Bend);
            case KnobIconType::DelayPingPong:   return createBuiltInPath(KnobIconType::Pan);
            case KnobIconType::DelayTape:
            case KnobIconType::CompOpto:        return createBuiltInPath(KnobIconType::Slew);
            case KnobIconType::DelayDual:       return createBuiltInPath(KnobIconType::Skew);
            case KnobIconType::DelayGolden:
            case KnobIconType::ReverbPlate:     return createBuiltInPath(KnobIconType::Stretch);
            case KnobIconType::ReverbFreeze:    return createBuiltInPath(KnobIconType::EnvHold);
            case KnobIconType::CompVca:         return createBuiltInPath(KnobIconType::Fold);
            case KnobIconType::CompConsole:
            case KnobIconType::LimiterWarm:     return createBuiltInPath(KnobIconType::Drive);
            case KnobIconType::LimiterTransparent: return createBuiltInPath(KnobIconType::Level);
            }
        return p;
    }
};

} // namespace shield::ui
