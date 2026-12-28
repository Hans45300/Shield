#pragma once

#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"
#include "dsp/core/PolyBlep.h"
#include "dsp/shapes/ShapeTypes.h"

namespace shield::dsp {

// Évaluateur mathématique pur des 11 Base Shapes de Shield.
// Compatible avec T = Sample (scalaire / UI) et T = simd::Batch<Sample> (vectorisé).
class BaseShapes {
public:
    // 1. Sine : sin(2 * pi * phase)
    template <typename T>
    static T evalSine(const T& phase) noexcept {
        if constexpr (math::isBatch<T>) {
            return xsimd::sin(phase * T(math::kTwoPi));
        } else {
            return std::sin(phase * math::kTwoPi);
        }
    }

    // 2. Triangle : rampe linéaire bipolaire [-1, 1]
    template <typename T>
    static T evalTriangle(const T& phase) noexcept {
        // 1 - 4 * |phase - 0.5|
        return T(static_cast<Sample>(1.0)) -
               T(static_cast<Sample>(4.0)) * math::abs(phase - T(static_cast<Sample>(0.5)));
    }

    // 3. Saw : rampe montante [-1, 1] avec PolyBLEP optionnel à phase = 0
    template <typename T>
    static T evalSaw(const T& phase, const T& dt, bool bandLimited) noexcept {
        T out = T(static_cast<Sample>(2.0)) * phase - T(static_cast<Sample>(1.0));
        if (bandLimited) {
            out -= polyBlep(phase, dt);
        }
        return out;
    }

    // 4. Square : onde carrée symétrique (50%) avec PolyBLEP aux fronts 0 et 0.5
    template <typename T>
    static T evalSquare(const T& phase, const T& dt, bool bandLimited) noexcept {
        const T half(static_cast<Sample>(0.5));
        const T one(static_cast<Sample>(1.0));
        T out = math::select(phase < half, one, -one);

        if (bandLimited) {
            out += polyBlep(phase, dt);
            out -= polyBlep(math::wrapPhase(phase + half), dt);
        }
        return out;
    }

    // 5. SawTriangle : morphing continu Triangle <-> Saw (morph dans)
    template <typename T>
    static T evalSawTriangle(const T& phase, const T& morph, const T& dt, bool bandLimited) noexcept {
        const T m = math::clamp(morph, T(static_cast<Sample>(0.0)), T(static_cast<Sample>(1.0)));
        return math::lerp(evalTriangle(phase), evalSaw(phase, dt, bandLimited), m);
    }

    // 6. Half-Sine : arche sinusoïdale positive normalisée dans [-1, 1]
    template <typename T>
    static T evalHalfSine(const T& phase) noexcept {
        T s{};
        if constexpr (math::isBatch<T>) {
            s = xsimd::sin(phase * T(math::kPi));
        } else {
            s = std::sin(phase * math::kPi);
        }
        return s * T(static_cast<Sample>(2.0)) - T(static_cast<Sample>(1.0));
    }

    // 7. Trapezoid : trapèze symétrique contrôlé par slopeWidth (0 = Square, 0.5 = Triangle)
    template <typename T>
    static T evalTrapezoid(const T& phase, const T& morph) noexcept {
        // Étale [0.0, 1.0] sur la largeur de pente [0.005, 0.5]
        const T m = math::clamp(morph, T(static_cast<Sample>(0.0)), T(static_cast<Sample>(1.0)));
        const T s = T(static_cast<Sample>(0.005)) + m * T(static_cast<Sample>(0.495));

        const T one(static_cast<Sample>(1.0));
        const T half(static_cast<Sample>(0.5));

        const T rise = (phase / s) * T(static_cast<Sample>(2.0)) - one;
        const T fall = one - ((phase - half) / s) * T(static_cast<Sample>(2.0));

        T out = math::select(phase < s, rise, one);
        out = math::select(phase >= half, fall, out);
        out = math::select(phase >= (half + s), -one, out);
        return out;
    }

    // 8. Sharkfin : montée exponentielle/courbe suivie d'une chute rapide (ou inverse selon skew)
    template <typename T>
    static T evalSharkfin(const T& phase, const T& skew, const T& dt, bool bandLimited) noexcept {
        const T k = math::clamp(skew, T(static_cast<Sample>(0.05)), T(static_cast<Sample>(0.99)));
        const T one(static_cast<Sample>(1.0));
        const T two(static_cast<Sample>(2.0));

        // Montée quadratique douce sur [0, k[, descente linéaire rapide sur [k, 1[
        const T uRise = phase / k;
        const T riseVal = two * (uRise * (two - uRise)) - one;

        const T uFall = (phase - k) / (one - k);
        const T fallVal = one - two * uFall;

        T out = math::select(phase < k, riseVal, fallVal);

        if (bandLimited) {
            // polyBlamp est l'intégrale (signée -) du résidu polyBlep, normalisé pour un saut de 2 :
            // une cassure de pente de dS (par unité de phase) se corrige par -0.5 * dS * dt * polyBlamp.
            // Sommet (phase = k)     : dS = -2 / (1 - k)
            // Rebouclage (phase = 0) : dS = 4 / k + 2 / (1 - k)
            const T halfPeakSlopeChange = one / (one - k);
            const T halfWrapSlopeChange = two / k + halfPeakSlopeChange;

            out += polyBlamp(math::wrapPhase(phase - k + one), dt) * dt * halfPeakSlopeChange;
            out -= polyBlamp(phase, dt) * dt * halfWrapSlopeChange;
        }
        return out;
    }

    // 9. Stepped : quantification en N paliers (steps dans)
    template <typename T>
    static T evalStepped(const T& phase, const T& stepsParam) noexcept {
        const T normalized = math::clamp(
            stepsParam,
            T(static_cast<Sample>(0.0)),
            T(static_cast<Sample>(1.0)));
        const T steps = math::floor(
            T(static_cast<Sample>(2.0)) +
            normalized * T(static_cast<Sample>(30.0)));
        const T stepIndex = math::floor(phase * steps);
        // Normalisation exacte dans [-1, 1]
        return (stepIndex / (steps - T(static_cast<Sample>(1.0)))) * T(static_cast<Sample>(2.0)) -
               T(static_cast<Sample>(1.0));
    }

    // 10. Pulse-Triangle : hybride impulsion + triangle sur chaque demi-cycle
    template <typename T>
    static T evalPulseTriangle(const T& phase, const T& morph) noexcept {
        const T tri = evalTriangle(phase);
        const T sq = math::select(phase < T(static_cast<Sample>(0.5)),
                                  T(static_cast<Sample>(1.0)),
                                  T(static_cast<Sample>(-1.0)));
        return math::lerp(tri, sq, math::clamp(morph, T(static_cast<Sample>(0.0)), T(static_cast<Sample>(1.0))));
    }

    // 11. Supersaw : somme déterministe de 7 dents de scie désaccordées (sans état externe requis)
    // Note : en mode oscillateur multi-voix complet, un Supersaw à accumulateurs indépendants est encore plus riche,
    // mais cette version analytique permet d'utiliser Supersaw partout (y compris dans un LFO ou une preview UI statique !).
    template <typename T>
    static T evalSupersaw(const T& phase, const T& spread) noexcept {
        const T s = math::clamp(spread, T(static_cast<Sample>(0.0)), T(static_cast<Sample>(1.0))) *
                    T(static_cast<Sample>(0.15));

        constexpr Sample ratios[7] = { -1.0f, -0.62f, -0.25f, 0.0f, 0.25f, 0.62f, 1.0f };
        constexpr Sample gains[7]  = { 0.11f,  0.13f,  0.15f, 0.22f, 0.15f, 0.13f, 0.11f };

        T sum(static_cast<Sample>(0.0));
        for (int i = 0; i < 7; ++i) {
            const T p = math::wrapPhase(phase * (T(static_cast<Sample>(1.0)) + s * T(ratios[i])));
            const T saw = T(static_cast<Sample>(2.0)) * p - T(static_cast<Sample>(1.0));
            sum += saw * T(gains[i]);
        }
        return sum;
    }

    // 12. OctaveSine : fondamentale + octave (sub-warmth / organ)
    template <typename T>
    static T evalOctaveSine(const T& phase, const T& octaveMix) noexcept {
        const T m = math::clamp(octaveMix, T(static_cast<Sample>(0.0)), T(static_cast<Sample>(1.0)));
        T s1{}, s2{};
        if constexpr (math::isBatch<T>) {
            s1 = xsimd::sin(phase * T(math::kTwoPi));
            s2 = xsimd::sin(phase * T(static_cast<Sample>(2.0) * math::kTwoPi));
        } else {
            s1 = std::sin(phase * math::kTwoPi);
            s2 = std::sin(phase * static_cast<Sample>(2.0) * math::kTwoPi);
        }
        return (s1 + m * s2) / (T(static_cast<Sample>(1.0)) + m);
    }

    // 13. FormantSync : harmonique fenêtrée (timbre vocal / résonant sans saut DC ni clic)
    template <typename T>
    static T evalFormantSync(const T& phase, const T& harmonic) noexcept {
        const T h = T(static_cast<Sample>(1.5)) + math::clamp(harmonic, T(static_cast<Sample>(0.0)), T(static_cast<Sample>(1.0))) * T(static_cast<Sample>(6.5));
        const T one(static_cast<Sample>(1.0));
        const T invP = one - phase;
        T envSin{}, carrier{};
        if constexpr (math::isBatch<T>) {
            envSin = xsimd::sin(phase * T(math::kPi));
            carrier = xsimd::sin(phase * h * T(math::kTwoPi));
        } else {
            envSin = std::sin(phase * math::kPi);
            carrier = std::sin(phase * h * math::kTwoPi);
        }
        return carrier * envSin * invP * T(static_cast<Sample>(1.35));
    }

    // 14. HarmonicOrgan : fondamentale + octave + quinte (0 = Fond+Oct, 0.5 = Trio équilibré, 1 = Fond+Quinte)
    template <typename T>
    static T evalHarmonicOrgan(const T& phase, const T& mixParam) noexcept {
        const T m = math::clamp(mixParam, T(static_cast<Sample>(0.0)), T(static_cast<Sample>(1.0)));
        const T one(static_cast<Sample>(1.0));
        const T wOct = one - m * T(static_cast<Sample>(0.5));
        const T wFifth = m;

        T s1{}, s2{}, s3{};
        if constexpr (math::isBatch<T>) {
            s1 = xsimd::sin(phase * T(math::kTwoPi));
            s2 = xsimd::sin(phase * T(static_cast<Sample>(2.0) * math::kTwoPi));
            s3 = xsimd::sin(phase * T(static_cast<Sample>(3.0) * math::kTwoPi));
        } else {
            s1 = std::sin(phase * math::kTwoPi);
            s2 = std::sin(phase * static_cast<Sample>(2.0) * math::kTwoPi);
            s3 = std::sin(phase * static_cast<Sample>(3.0) * math::kTwoPi);
        }
        return (s1 + wOct * s2 + wFifth * s3) / (one + wOct + wFifth);
    }

    // Point d'entrée unifié (dispatch par type)
    template <typename T>
    static T evaluate(BaseShapeType type,
                      const T& phase,
                      const T& shapeParam,
                      const T& dt,
                      bool bandLimited) noexcept {
        switch (type) {
            case BaseShapeType::Sine:          return evalSine(phase);
            case BaseShapeType::Triangle:      return evalTriangle(phase);
            case BaseShapeType::Saw:           return evalSaw(phase, dt, bandLimited);
            case BaseShapeType::Square:        return evalSquare(phase, dt, bandLimited);
            case BaseShapeType::SawTriangle:         return evalSawTriangle(phase, shapeParam, dt, bandLimited);
            case BaseShapeType::Supersaw:      return evalSupersaw(phase, shapeParam);
            case BaseShapeType::HalfSine:      return evalHalfSine(phase);
            case BaseShapeType::Trapezoid:     return evalTrapezoid(phase, shapeParam);
            case BaseShapeType::Sharkfin:      return evalSharkfin(phase, shapeParam, dt, bandLimited);
            case BaseShapeType::Stepped:       return evalStepped(phase, shapeParam);
            case BaseShapeType::PulseTriangle: return evalPulseTriangle(phase, shapeParam);
            case BaseShapeType::OctaveSine:    return evalOctaveSine(phase, shapeParam);
            case BaseShapeType::FormantSync:   return evalFormantSync(phase, shapeParam);
            case BaseShapeType::HarmonicOrgan: return evalHarmonicOrgan(phase, shapeParam);
            default:                           return evalSine(phase);
        }
    }
};

} // namespace shield::dsp
