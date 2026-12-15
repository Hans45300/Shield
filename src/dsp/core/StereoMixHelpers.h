#pragma once

#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"
#include <cmath>
#include <cstddef>

namespace shield::dsp::mix {

// Applique un panoramique à puissance constante (-1 = Gauche, 0 = Centre, +1 = Droite) sur un buffer stéréo aligné SIMD
inline void applyConstantPowerPan(Sample* alignedL, Sample* alignedR, std::size_t numSamples, Sample pan) noexcept {
    if (std::abs(pan) <= static_cast<Sample>(1e-5)) {
        return;
    }

    const Sample clamped = math::clamp(pan, static_cast<Sample>(-1.0), static_cast<Sample>(1.0));
    constexpr Sample kSqrt2 = static_cast<Sample>(1.41421356237309504880);

    Sample gainL = static_cast<Sample>(1.0);
    Sample gainR = static_cast<Sample>(1.0);

    if (clamped >= static_cast<Sample>(0.9999)) {
        gainL = static_cast<Sample>(0.0);
        gainR = kSqrt2;
    } else if (clamped <= static_cast<Sample>(-0.9999)) {
        gainL = kSqrt2;
        gainR = static_cast<Sample>(0.0);
    } else {
        const Sample angle = (clamped + static_cast<Sample>(1.0)) * static_cast<Sample>(0.78539816339744830962);
        gainL = std::cos(angle) * kSqrt2;
        gainR = std::sin(angle) * kSqrt2;
    }

    const simd::Batch<Sample> bL(gainL);
    const simd::Batch<Sample> bR(gainR);
    std::size_t i = 0;
    const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
    for (; i < vecEnd; i += simd::kWidth) {
        simd::store(&alignedL[i], simd::load(&alignedL[i]) * bL);
        simd::store(&alignedR[i], simd::load(&alignedR[i]) * bR);
    }
    for (; i < numSamples; ++i) {
        alignedL[i] *= gainL;
        alignedR[i] *= gainR;
    }
}

// Additionne un buffer stéréo source dans un buffer stéréo destination (SIMD)
inline void accumulateStereo(const Sample* srcL, const Sample* srcR,
                             Sample* dstL, Sample* dstR,
                             std::size_t numSamples) noexcept {
    std::size_t i = 0;
    const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
    for (; i < vecEnd; i += simd::kWidth) {
        simd::store(&dstL[i], simd::load(&dstL[i]) + simd::load(&srcL[i]));
        simd::store(&dstR[i], simd::load(&dstR[i]) + simd::load(&srcR[i]));
    }
    for (; i < numSamples; ++i) {
        dstL[i] += srcL[i];
        dstR[i] += srcR[i];
    }
}

// Duplique un buffer mono vers deux canaux stéréo avec gain et pan intégrés (idéal pour Sub & Noise mono-source)
inline void mixMonoToStereoPanned(const Sample* monoSrc,
                                  Sample* dstL, Sample* dstR,
                                  std::size_t numSamples,
                                  Sample level,
                                  Sample pan) noexcept {
    if (level <= static_cast<Sample>(1e-5)) {
        return;
    }

    const Sample clamped = math::clamp(pan, static_cast<Sample>(-1.0), static_cast<Sample>(1.0));
    constexpr Sample kSqrt2 = static_cast<Sample>(1.41421356237309504880);
    const Sample angle = (clamped + static_cast<Sample>(1.0)) * static_cast<Sample>(0.78539816339744830962);

    const Sample gainL = level * std::cos(angle) * kSqrt2;
    const Sample gainR = level * std::sin(angle) * kSqrt2;

    const simd::Batch<Sample> bL(gainL);
    const simd::Batch<Sample> bR(gainR);
    std::size_t i = 0;
    const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
    for (; i < vecEnd; i += simd::kWidth) {
        const auto s = simd::load(&monoSrc[i]);
        simd::store(&dstL[i], simd::load(&dstL[i]) + s * bL);
        simd::store(&dstR[i], simd::load(&dstR[i]) + s * bR);
    }
    for (; i < numSamples; ++i) {
        dstL[i] += monoSrc[i] * gainL;
        dstR[i] += monoSrc[i] * gainR;
    }
}

} // namespace shield::dsp::mix
