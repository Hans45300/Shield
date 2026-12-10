#pragma once

#include "common/Math.h"
#include "common/Random.h"
#include "common/Types.h"
#include "modulation/LfoTypes.h"
#include <cstdint>

namespace shield::mod {

// Générateur de formes aléatoires 100% déterministes pour les LFO.
// Chaque franchissement de cycle (phase rebouclant de 1 -> 0) fait avancer l'état.
class StochasticShapes {
public:
    StochasticShapes() noexcept = default;

    void initSeed(std::uint64_t seed) noexcept {
        baseSeed_ = seed;
        reset();
    }

    void reset() noexcept {
        rng_.setSeed(baseSeed_);
        prevTarget_ = rng_.nextBipolar();
        nextTarget_ = rng_.nextBipolar();
        walkValue_  = static_cast<Sample>(0.0);
        lastPhase_  = static_cast<Sample>(-1.0);
        cycleStartPhase_ = static_cast<Sample>(0.0);
        prevWalkValue_ = static_cast<Sample>(0.0);
    }

    // Évalue un échantillon selon la phase courante [0, 1[ et détecte le franchissement de cycle
    Sample tick(LfoShapeCategory category, Sample phase) noexcept {
        if (lastPhase_ < static_cast<Sample>(0.0)) {
            lastPhase_ = phase;
            cycleStartPhase_ = phase;
        } else if (phase < lastPhase_) {
            advanceCycle();
            cycleStartPhase_ = phase;
        }
        lastPhase_ = phase;

        // Normalisation exacte [0, 1] depuis le point exact du wrap flottant
        const Sample denom = static_cast<Sample>(1.0) - cycleStartPhase_;
        const Sample t = (denom > static_cast<Sample>(1e-5))
            ? math::clamp((phase - cycleStartPhase_) / denom, static_cast<Sample>(0.0), static_cast<Sample>(1.0))
            : static_cast<Sample>(0.0);

        switch (category) {
            case LfoShapeCategory::SampleAndHold:
                return nextTarget_;

            case LfoShapeCategory::SampleAndGlide:
                return math::lerp(prevTarget_, nextTarget_, t);

            case LfoShapeCategory::SmoothRandom: {
                const Sample smoothT = t * t * (static_cast<Sample>(3.0) - static_cast<Sample>(2.0) * t);
                return math::lerp(prevTarget_, nextTarget_, smoothT);
            }

            case LfoShapeCategory::RandomWalk:
                return math::lerp(prevWalkValue_, walkValue_, t);

            default:
                return nextTarget_;
        }
    }

private:
    void advanceCycle() noexcept {
        prevTarget_ = nextTarget_;
        nextTarget_ = rng_.nextBipolar();

        prevWalkValue_ = walkValue_;
        const Sample step = nextTarget_ * static_cast<Sample>(0.35);
        Sample candidate = walkValue_ + step;
        if (candidate > static_cast<Sample>(1.0)) {
            candidate = static_cast<Sample>(2.0) - candidate;
        } else if (candidate < static_cast<Sample>(-1.0)) {
            candidate = static_cast<Sample>(-2.0) - candidate;
        }
        walkValue_ = math::clamp(candidate, static_cast<Sample>(-1.0), static_cast<Sample>(1.0));
    }

    std::uint64_t baseSeed_{ 0x1F05EEDULL };
    DeterministicRandom rng_{};

    Sample prevTarget_{ static_cast<Sample>(0.0) };
    Sample nextTarget_{ static_cast<Sample>(0.0) };
    Sample walkValue_{ static_cast<Sample>(0.0) };
    Sample lastPhase_{ static_cast<Sample>(-1.0) };
    Sample cycleStartPhase_{ static_cast<Sample>(0.0) };
    Sample prevWalkValue_{ static_cast<Sample>(0.0) };
};

} // namespace shield::mod
