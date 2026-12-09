#pragma once

#include "common/Simd.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <type_traits>

namespace shield::math {

inline constexpr Sample kPi = std::numbers::pi_v<Sample>;
inline constexpr Sample kTwoPi = static_cast<Sample>(2.0) * kPi;
inline constexpr Sample kHalfPi = static_cast<Sample>(0.5) * kPi;

// Détecte si T est un registre vectoriel xsimd
template <typename T>
inline constexpr bool isBatch = xsimd::is_batch<T>::value;

// Sélection conditionnelle unifiée (scalaires et SIMD)
template <typename Cond, typename T>
inline constexpr T select(const Cond& cond, const T& ifTrue, const T& ifFalse) noexcept {
    if constexpr (isBatch<T>) {
        return xsimd::select(cond, ifTrue, ifFalse);
    } else {
        return cond ? ifTrue : ifFalse;
    }
}

// Floor unifié (évite les branches en DSP)
template <typename T>
inline T floor(const T& x) noexcept {
    if constexpr (isBatch<T>) {
        return xsimd::floor(x);
    } else {
        return std::floor(x);
    }
}

// Clamp unifié
template <typename T>
inline constexpr T clamp(const T& x, const T& minVal, const T& maxVal) noexcept {
    if constexpr (isBatch<T>) {
        return xsimd::clip(x, minVal, maxVal);
    } else {
        return std::clamp(x, minVal, maxVal);
    }
}

// Valeur absolue unifiée
template <typename T>
inline T abs(const T& x) noexcept {
    if constexpr (isBatch<T>) {
        return xsimd::abs(x);
    } else {
        return std::abs(x);
    }
}

// Enroulement de phase déterministe dans [0, 1[ sans branchement (fonctionne même pour phases négatives)
template <typename T>
inline T wrapPhase(const T& phase) noexcept {
    return phase - floor(phase);
}

// Interpolation linéaire exacte (sans perte de précision aux extrémités)
template <typename T>
inline constexpr T lerp(const T& a, const T& b, const T& t) noexcept {
    return a + t * (b - a);
}

// Approximation rationnelle rapide de tanh(x) (précise et vectorisable sans libm)
template <typename T>
inline T fastTanh(const T& x) noexcept {
    const T xClamped = clamp(x, T(static_cast<Sample>(-3.0)), T(static_cast<Sample>(3.0)));
    const T x2 = xClamped * xClamped;
    return xClamped * (T(static_cast<Sample>(27.0)) + x2) /
           (T(static_cast<Sample>(27.0)) + T(static_cast<Sample>(9.0)) * x2);
}

} // namespace shield::math
