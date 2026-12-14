#pragma once

#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"

namespace shield::dsp {

// Collection des 9 Shape Processors de Shield (100% SIMD + Scalaire).
// Chaque fonction est pure, déterministe et sans allocation.
class ShapeProcessors {
public:
    // =========================================================================
    // 1. PROCESSEURS DE PHASE (Transformations avant évaluation de la forme)
    // =========================================================================

    // Phase Offset : décalage circulaire de phase (offset dans [-1, 1])
    template <typename T>
    static T processPhaseOffset(const T& phase, const T& offset) noexcept {
        return math::wrapPhase(phase + offset);
    }

    // Phase Stretch : compresse ou étire la forme dans la période (stretch > 0, 1.0 = neutre)
    template <typename T>
    static T processPhaseStretch(const T& phase, const T& stretch) noexcept {
        const T s = math::clamp(stretch, T(static_cast<Sample>(0.1)), T(static_cast<Sample>(8.0)));
        return math::clamp(phase * s, T(static_cast<Sample>(0.0)), T(static_cast<Sample>(0.999999)));
    }

    // Skew : déplace le point médian 0.5 vers pivot (pivot dans [0.05, 0.95], 0.5 = neutre)
    template <typename T>
    static T processSkew(const T& phase, const T& pivot) noexcept {
        const T p = math::clamp(pivot, T(static_cast<Sample>(0.05)), T(static_cast<Sample>(0.95)));
        const T half(static_cast<Sample>(0.5));
        const T one(static_cast<Sample>(1.0));

        const T left = (phase / p) * half;
        const T right = half + ((phase - p) / (one - p)) * half;
        return math::select(phase < p, left, right);
    }

    // Phase Distortion (style Casio CZ) : courbe la lecture de phase autour d'un point d'inflexion
    // amount dans [-0.95, 0.95] (0 = linéaire)
    template <typename T>
    static T processPhaseDistortion(const T& phase, const T& amount) noexcept {
        const T a = math::clamp(amount, T(static_cast<Sample>(-0.95)), T(static_cast<Sample>(0.95)));
        const T half(static_cast<Sample>(0.5));
        const T one(static_cast<Sample>(1.0));
        const T pivot = half + a * T(static_cast<Sample>(0.45));

        const T left = (phase / pivot) * half;
        const T right = half + ((phase - pivot) / (one - pivot)) * half;
        return math::select(phase < pivot, left, right);
    }

    // Hard Sync : multiplie la phase par ratio (ratio >= 1.0) et reboucle dans [0, 1[
    template <typename T>
    static T processHardSync(const T& phase, const T& ratio) noexcept {
        const T r = math::clamp(ratio, T(static_cast<Sample>(1.0)), T(static_cast<Sample>(16.0)));
        return math::wrapPhase(phase * r);
    }

    // =========================================================================
    // 2. PROCESSEURS D'AMPLITUDE (Transformations après évaluation de la forme)
    // =========================================================================

    // Bend : courbure exponentielle/puissance asymétrique ou symétrique de l'amplitude
    // amount dans [-1, 1] (0 = linéaire)
    template <typename T>
    static T processBend(const T& sample, const T& amount) noexcept {
        const T a = math::clamp(amount, T(static_cast<Sample>(-0.98)), T(static_cast<Sample>(0.98)));
        const T one(static_cast<Sample>(1.0));
        // Courbe rationnelle rapide préservant exactement les bornes [-1, 1] et le passage par 0
        const T absX = math::abs(sample);
        const T denom = one + a * (absX - one);
        return sample / denom;
    }

    // Fold : wavefolder triangulaire continu dans [-1, 1]
    // drive >= 1.0 (1.0 = aucun repliement, > 1.0 replie aux seuils ±1)
    template <typename T>
    static T processFold(const T& sample, const T& drive, const T& offset = T(0.0)) noexcept {
        const T d = math::clamp(drive, T(static_cast<Sample>(1.0)), T(static_cast<Sample>(12.0)));
        const T x = (sample + offset) * d;

        // Repliement triangulaire exact sans boucle (wavefolder Serge/Buchla mathématique)
        // Transforme x en onde triangulaire bornée dans [-1, 1]
        const T quarter(static_cast<Sample>(0.25));
        const T one(static_cast<Sample>(1.0));
        const T four(static_cast<Sample>(4.0));

        const T phase = x * quarter + quarter;
        const T wrapped = phase - math::floor(phase);
        return one - four * math::abs(wrapped - T(static_cast<Sample>(0.5)));
    }

    // Rectify : redressement progressif (0 = bipolaire normal, 0.5 = demi-onde, 1.0 = double alternance)
    template <typename T>
    static T processRectify(const T& sample, const T& amount) noexcept {
        const T a = math::clamp(amount, T(static_cast<Sample>(0.0)), T(static_cast<Sample>(1.0)));
        const T fullRect = math::abs(sample) * T(static_cast<Sample>(2.0)) - T(static_cast<Sample>(1.0));
        return math::lerp(sample, fullRect, a);
    }

    // Clip : saturation / écrêtage progressif (drive >= 1.0, softness dans)
    template <typename T>
    static T processClip(const T& sample, const T& drive, const T& softness) noexcept {
        const T d = math::clamp(drive, T(static_cast<Sample>(1.0)), T(static_cast<Sample>(16.0)));
        const T s = math::clamp(softness, T(static_cast<Sample>(0.0)), T(static_cast<Sample>(1.0)));
        const T x = sample * d;

        const T hardClipped = math::clamp(x, T(static_cast<Sample>(-1.0)), T(static_cast<Sample>(1.0)));
        const T softClipped = math::fastTanh(x);
        return math::lerp(hardClipped, softClipped, s);
    }
};

} // namespace shield::dsp
