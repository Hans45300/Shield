#pragma once

#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"

namespace shield::dsp {

// Résidu PolyBLEP (2 points) pour éliminer l'aliasing aux discontinuités de phase.
// t  : phase normalisée [0, 1[ (ou distance relative à une discontinuité dans [0, 1[)
// dt : incrément de phase par échantillon (freq / sampleRate)
// Fonctionne indifféremment avec T = Sample ou T = simd::Batch<Sample>.
template <typename T>
inline T polyBlep(const T& t, const T& dt) noexcept {
    const T zero(static_cast<Sample>(0.0));
    const T one(static_cast<Sample>(1.0));
    const T two(static_cast<Sample>(2.0));

    // Cas 1 : juste après la discontinuité (0 <= t < dt)
    const auto isAfter = (t < dt);
    const T tAfter = t / dt;
    const T resAfter = two * tAfter - tAfter * tAfter - one;

    // Cas 2 : juste avant la discontinuité (1 - dt < t < 1)
    const auto isBefore = (t > (one - dt));
    const T tBefore = (t - one) / dt;
    const T resBefore = tBefore * tBefore + two * tBefore + one;

    return math::select(isAfter, resAfter, math::select(isBefore, resBefore, zero));
}

// Variante PolyBLAMP (Polynomial Band-Limited Ramp) pour adoucir les cassures de pente
// (ex: Triangle, Sharkfin, Fold, Hard Clip).
template <typename T>
inline T polyBlamp(const T& t, const T& dt) noexcept {
    const T zero(static_cast<Sample>(0.0));
    const T one(static_cast<Sample>(1.0));
    const T three(static_cast<Sample>(3.0));
    const T third = one / three;

    const auto isAfter = (t < dt);
    const T uAfter = t / dt;
    const T resAfter = uAfter * uAfter * uAfter * third - uAfter * uAfter + uAfter - third;

    const auto isBefore = (t > (one - dt));
    const T uBefore = (t - one) / dt;
    const T resBefore = -uBefore * uBefore * uBefore * third - uBefore * uBefore - uBefore - third;

    return math::select(isAfter, resAfter, math::select(isBefore, resBefore, zero));
}

} // namespace shield::dsp
