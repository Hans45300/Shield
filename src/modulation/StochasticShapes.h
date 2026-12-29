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
        gateActive_ = (rng_.nextUnipolar() < static_cast<Sample>(0.5));
        gateWidth_  = static_cast<Sample>(0.5);
        chaosX_ = static_cast<Sample>(0.1) + rng_.nextBipolar() * static_cast<Sample>(0.05);
        chaosY_ = static_cast<Sample>(0.0);
        chaosZ_ = static_cast<Sample>(25.0);
        prevChaosPhase_ = static_cast<Sample>(0.0);
    }

    // Évalue un échantillon selon la phase courante [0, 1[ et détecte le franchissement de cycle
    Sample tick(LfoShapeCategory category,
                Sample phase,
                Sample shapeParam = static_cast<Sample>(0.5)) noexcept {
        const Sample clampedParam = math::clamp(shapeParam, static_cast<Sample>(0.0), static_cast<Sample>(1.0));
        if (lastPhase_ < static_cast<Sample>(0.0)) {
            lastPhase_ = phase;
            cycleStartPhase_ = phase;
        } else if (phase < lastPhase_) {
            advanceCycle(clampedParam);
            cycleStartPhase_ = phase;
        }
        lastPhase_ = phase;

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
            case LfoShapeCategory::Chaos:
                return tickChaos(phase);
            case LfoShapeCategory::BernoulliGate:
                return (gateActive_ && t < gateWidth_)
                    ? static_cast<Sample>(1.0)
                    : static_cast<Sample>(-1.0);
            default:
                return nextTarget_;
        }
    }

private:
    void advanceCycle(Sample shapeParam) noexcept {
        prevTarget_ = nextTarget_;
        nextTarget_ = rng_.nextBipolar();

        const Sample prob = static_cast<Sample>(0.15) + shapeParam * static_cast<Sample>(0.75);
        gateActive_ = (rng_.nextUnipolar() < prob);
        gateWidth_  = static_cast<Sample>(0.15) + shapeParam * static_cast<Sample>(0.70);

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
    bool gateActive_{ true };
    Sample gateWidth_{ static_cast<Sample>(0.5) };

    Sample tickChaos(Sample phase) noexcept {
        Sample dPhase = phase - prevChaosPhase_;
        if (dPhase < static_cast<Sample>(0.0)) {
            dPhase += static_cast<Sample>(1.0);
        }
        prevChaosPhase_ = phase;

        const Sample dt = math::clamp(dPhase * static_cast<Sample>(0.35),
                                      static_cast<Sample>(0.0002),
                                      static_cast<Sample>(0.015));
        constexpr Sample kSigma = static_cast<Sample>(10.0);
        constexpr Sample kRho   = static_cast<Sample>(28.0);
        constexpr Sample kBeta  = static_cast<Sample>(8.0 / 3.0);

        const Sample dx = kSigma * (chaosY_ - chaosX_);
        const Sample dy = chaosX_ * (kRho - chaosZ_) - chaosY_;
        const Sample dz = chaosX_ * chaosY_ - kBeta * chaosZ_;

        chaosX_ += dx * dt;
        chaosY_ += dy * dt;
        chaosZ_ += dz * dt;

        return math::clamp(chaosX_ * static_cast<Sample>(0.052),
                           static_cast<Sample>(-1.0),
                           static_cast<Sample>(1.0));
    }

    Sample prevChaosPhase_{ static_cast<Sample>(0.0) };
    Sample chaosX_{ static_cast<Sample>(0.1) };
    Sample chaosY_{ static_cast<Sample>(0.0) };
    Sample chaosZ_{ static_cast<Sample>(25.0) };
};

} // namespace shield::mod
