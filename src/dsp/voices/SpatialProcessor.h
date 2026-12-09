#pragma once

#include "common/Math.h"
#include "common/Random.h"
#include "common/Simd.h"
#include "common/Types.h"
#include <cmath>

namespace shield::dsp {

// Spatial Engine intégré par voix (SIMD-first, déterministe, zéro allocation).
// Gère : Pan par voix, Width stéréo (Mid/Side), et Voice Random Position.
class SpatialProcessor {
public:
    SpatialProcessor() noexcept = default;

    // Initialise la graine déterministe de cette voix (ex: voiceIndex)
    void initVoiceSeed(std::uint64_t seed) noexcept {
        rng_.setSeed(seed);
        currentRandomOffset_ = static_cast<Sample>(0.0);
    }

    // Appelé à chaque NoteOn : tire une nouvelle position aléatoire reproductible dans [-1, +1]
    void triggerNote() noexcept {
        currentRandomOffset_ = rng_.nextBipolar();
    }

    // Calcule le panoramique effectif final [-1, +1] (utile aussi pour remplir SpatialSnapshot)
    Sample computeEffectivePan(Sample basePan, Sample randomSpreadAmount) const noexcept {
        const Sample spread = math::clamp(randomSpreadAmount, static_cast<Sample>(0.0), static_cast<Sample>(1.0));
        return math::clamp(basePan + currentRandomOffset_ * spread,
                           static_cast<Sample>(-1.0),
                           static_cast<Sample>(1.0));
    }

    // Applique Width (Mid/Side) puis Equal-Power Pan en place sur les buffers alignés L et R
    void processBlock(Sample* alignedL,
                      Sample* alignedR,
                      std::size_t numSamples,
                      Sample basePan,
                      Sample width,
                      Sample randomSpreadAmount) const noexcept {
        if (numSamples == 0) {
            return;
        }

        const Sample w = math::clamp(width, static_cast<Sample>(0.0), static_cast<Sample>(2.0));
        const Sample effectivePan = computeEffectivePan(basePan, randomSpreadAmount);

        // Loi de panoramique à puissance constante : angle dans [0, pi/2]
        const Sample panNorm = (effectivePan + static_cast<Sample>(1.0)) * static_cast<Sample>(0.5);
        const Sample angle = panNorm * math::kHalfPi;
        const Sample gainL = std::cos(angle);
        const Sample gainR = std::sin(angle);

        const simd::Batch<Sample> halfBatch(static_cast<Sample>(0.5));
        const simd::Batch<Sample> widthBatch(w);
        const simd::Batch<Sample> gainLBatch(gainL);
        const simd::Batch<Sample> gainRBatch(gainR);

        std::size_t i = 0;
        const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);

        for (; i < vecEnd; i += simd::kWidth) {
            const auto l = simd::load(&alignedL[i]);
            const auto r = simd::load(&alignedR[i]);

            // Décodage Mid / Side + application de Width
            const auto mid = (l + r) * halfBatch;
            const auto side = (l - r) * halfBatch * widthBatch;

            const auto wideL = mid + side;
            const auto wideR = mid - side;

            // Panoramique final par voix
            simd::store(&alignedL[i], wideL * gainLBatch);
            simd::store(&alignedR[i], wideR * gainRBatch);
        }

        for (; i < numSamples; ++i) {
            const Sample l = alignedL[i];
            const Sample r = alignedR[i];
            const Sample mid = (l + r) * static_cast<Sample>(0.5);
            const Sample side = (l - r) * static_cast<Sample>(0.5) * w;

            alignedL[i] = (mid + side) * gainL;
            alignedR[i] = (mid - side) * gainR;
        }
    }

private:
    DeterministicRandom rng_{};
    Sample currentRandomOffset_{ static_cast<Sample>(0.0) };
};

} // namespace shield::dsp
