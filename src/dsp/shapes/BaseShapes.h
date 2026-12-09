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

    // 5. Pulse : largeur d'impulsion variable (width dans [0.01, 0.99]) avec PolyBLEP
    template <typename T>
    static T evalPulse(const T& phase, const T& width, const T& dt, bool bandLimited) noexcept {
        const T w = math::clamp(width, T(static_cast<Sample>(0.01)), T(static_cast<Sample>(0.99)));
        const T one(static_cast<Sample>(1.0));
        T out = math::select(phase < w, one, -one);

        if (bandLimited) {
            out += polyBlep(phase, dt);
            out -= polyBlep(math::wrapPhase(phase - w + one), dt);
        }
        return out;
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
    static T evalTrapezoid(const T& phase, const T& slope) noexcept {
        const T s = math::clamp(slope, T(static_cast<Sample>(0.005)), T(static_cast<Sample>(0.5)));
        const T one(static_cast<Sample>(1.0));
        const T half(static_cast<Sample>(0.5));

        // Montée sur [0, s], plateau haut sur [s, 0.5], descente sur [0.5, 0.5 + s], plateau bas ensuite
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
            out -= polyBlamp(math::wrapPhase(phase - k + one), dt) * (two / (one - k));
        }
        return out;
    }

    // 9. Stepped : quantification en N paliers (steps dans)
    template <typename T>
    static T evalStepped(const T& phase, const T& stepsParam) noexcept {
        const T steps = math::floor(math::clamp(stepsParam, T(static_cast<Sample>(2.0)), T(static_cast<Sample>(32.0))));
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
            case BaseShapeType::Pulse:         return evalPulse(phase, shapeParam, dt, bandLimited);
            case BaseShapeType::Supersaw:      return evalSupersaw(phase, shapeParam);
            case BaseShapeType::HalfSine:      return evalHalfSine(phase);
            case BaseShapeType::Trapezoid:     return evalTrapezoid(phase, shapeParam);
            case BaseShapeType::Sharkfin:      return evalSharkfin(phase, shapeParam, dt, bandLimited);
            case BaseShapeType::Stepped:       return evalStepped(phase, shapeParam);
            case BaseShapeType::PulseTriangle: return evalPulseTriangle(phase, shapeParam);
            default:                           return evalSine(phase);
        }
    }
};

} // namespace shield::dsp
