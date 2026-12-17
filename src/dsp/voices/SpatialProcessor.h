#pragma once

#include "common/Math.h"
#include "common/Random.h"
#include "common/Types.h"
#include <cmath>

namespace shield::dsp {

// Spatial Engine intégré par voix (déterministe, zéro allocation).
// Gère : Pan par voix, Width stéréo (Mid/Side), et Voice Random Position.
class SpatialProcessor {
public:
    SpatialProcessor() noexcept = default;

    void prepare(Sample sampleRate) noexcept {
        const Sample sr = (sampleRate > static_cast<Sample>(0.0))
            ? sampleRate
            : static_cast<Sample>(48000.0);
        slewCoeff_ = static_cast<Sample>(1.0) -
                     std::exp(static_cast<Sample>(-1.0) /
                              (sr * static_cast<Sample>(0.005)));
        reset();
    }

    void reset() noexcept {
        targetRandomOffset_ = static_cast<Sample>(0.0);
        currentGainL_ = static_cast<Sample>(0.70710678118654752440);
        currentGainR_ = static_cast<Sample>(0.70710678118654752440);
        currentWidth_ = static_cast<Sample>(1.0);
        initialized_ = false;
    }

    // Initialise la graine déterministe de cette voix (ex: voiceIndex)
    void initVoiceSeed(std::uint64_t seed) noexcept {
        rng_.setSeed(seed);
        reset();
    }

    // Appelé à chaque NoteOn : tire une nouvelle position aléatoire reproductible dans [-1, +1]
    void triggerNote(bool resetPosition = false) noexcept {
        targetRandomOffset_ = rng_.nextBipolar();
        if (resetPosition) {
            initialized_ = false;
        }
    }

    // Calcule le panoramique effectif final [-1, +1] (utile aussi pour remplir SpatialSnapshot)
    Sample computeEffectivePan(Sample basePan, Sample randomSpreadAmount) const noexcept {
        const Sample safeBasePan = std::isfinite(basePan) ? basePan : static_cast<Sample>(0.0);
        const Sample safeSpread = std::isfinite(randomSpreadAmount)
            ? randomSpreadAmount
            : static_cast<Sample>(0.0);
        const Sample spread = math::clamp(safeSpread, static_cast<Sample>(0.0), static_cast<Sample>(1.0));
        return math::clamp(safeBasePan + targetRandomOffset_ * spread,
                           static_cast<Sample>(-1.0),
                           static_cast<Sample>(1.0));
    }

    // Applique Width puis un panoramique Equal-Power lissé, sans changement abrupt de gains.
    void processBlock(Sample* alignedL,
                      Sample* alignedR,
                      std::size_t numSamples,
                      Sample basePan,
                      Sample width,
                      Sample randomSpreadAmount) noexcept {
        if (numSamples == 0) {
            return;
        }

        const Sample safeWidth = std::isfinite(width) ? width : static_cast<Sample>(1.0);
        const Sample targetWidth = math::clamp(safeWidth, static_cast<Sample>(0.0), static_cast<Sample>(2.0));
        const Sample effectivePan = computeEffectivePan(basePan, randomSpreadAmount);

        // Loi de panoramique à puissance constante : angle dans [0, pi/2]
        const Sample panNorm = (effectivePan + static_cast<Sample>(1.0)) * static_cast<Sample>(0.5);
        const Sample angle = panNorm * math::kHalfPi;
        const Sample targetGainL = std::cos(angle);
        const Sample targetGainR = std::sin(angle);

        if (!initialized_) {
            currentGainL_ = targetGainL;
            currentGainR_ = targetGainR;
            currentWidth_ = targetWidth;
            initialized_ = true;
        }

        for (std::size_t i = 0; i < numSamples; ++i) {
            currentGainL_ += slewCoeff_ * (targetGainL - currentGainL_);
            currentGainR_ += slewCoeff_ * (targetGainR - currentGainR_);
            currentWidth_ += slewCoeff_ * (targetWidth - currentWidth_);

            const Sample l = alignedL[i];
            const Sample r = alignedR[i];
            const Sample mid = (l + r) * static_cast<Sample>(0.5);
            const Sample side = (l - r) * static_cast<Sample>(0.5) * currentWidth_;

            alignedL[i] = (mid + side) * currentGainL_;
            alignedR[i] = (mid - side) * currentGainR_;
        }
    }

private:
    DeterministicRandom rng_{};
    Sample targetRandomOffset_{ static_cast<Sample>(0.0) };
    Sample currentGainL_{ static_cast<Sample>(0.70710678118654752440) };
    Sample currentGainR_{ static_cast<Sample>(0.70710678118654752440) };
    Sample currentWidth_{ static_cast<Sample>(1.0) };
    Sample slewCoeff_{ static_cast<Sample>(0.004158) };
    bool initialized_{ false };
};

} // namespace shield::dsp
