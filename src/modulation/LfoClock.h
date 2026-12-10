#pragma once

#include "common/Math.h"
#include "common/Types.h"
#include "dsp/core/PhaseAccumulator.h"
#include "modulation/LfoTypes.h"
#include <cstddef>

namespace shield::mod {

// Horloge unifiée du LFO gérant Free, Retrigger, SyncToPlayhead et TempoSync.
class LfoClock {
public:
    LfoClock() noexcept = default;

    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > static_cast<Sample>(0.0)) ? sampleRate : static_cast<Sample>(48000.0);
        invSampleRate_ = static_cast<Sample>(1.0) / sampleRate_;
        reset();
    }

    void reset(Sample startPhase = static_cast<Sample>(0.0)) noexcept {
        phaseAcc_.reset(startPhase);
        oneShotFinished_ = false;
    }

    void noteOn(const AdvancedLfoParams& params) noexcept {
        if (params.triggerMode == LfoTriggerMode::Retrigger) {
            phaseAcc_.reset(params.startPhase);
            oneShotFinished_ = false;
        }
    }

    Sample currentPhase() const noexcept { return phaseAcc_.currentPhase(); }

    // Calcule l'incrément de phase par échantillon selon le mode de vitesse
    Sample computePhaseIncrement(const AdvancedLfoParams& params, const TransportInfo& transport) const noexcept {
        switch (params.rateMode) {
            case LfoRateMode::Seconds: {
                const Sample sec = math::clamp(params.periodSeconds, static_cast<Sample>(0.002), static_cast<Sample>(1000.0));
                return invSampleRate_ / sec;
            }
            case LfoRateMode::TempoSync: {
                const double bpm = (transport.bpm > 1.0) ? transport.bpm : 120.0;
                const double beatsPerCycle = getCycleBeats(params.division, params.modifier);
                const double cyclesPerSec = (bpm / 60.0) / beatsPerCycle;
                return static_cast<Sample>(cyclesPerSec) * invSampleRate_;
            }
            case LfoRateMode::FrequencyHz:
            default: {
                const Sample hz = math::clamp(params.rateHz, static_cast<Sample>(0.001), static_cast<Sample>(500.0));
                return hz * invSampleRate_;
            }
        }
    }

    // Remplit alignedPhases sur numSamples
    void fillPhases(const AdvancedLfoParams& params,
                    const TransportInfo& transport,
                    Sample* alignedPhases,
                    std::size_t numSamples) noexcept {
        const Sample dt = computePhaseIncrement(params, transport);

        // Mode verrouillé sur la tête de lecture du DAW
        if (params.triggerMode == LfoTriggerMode::SyncToPlayhead && transport.isPlaying) {
            const double beatsPerCycle = getCycleBeats(params.division, params.modifier);
            const double startCycle = (transport.ppqPosition / beatsPerCycle) + static_cast<double>(params.startPhase);
            Sample p = math::wrapPhase(static_cast<Sample>(startCycle - std::floor(startCycle)));

            for (std::size_t i = 0; i < numSamples; ++i) {
                alignedPhases[i] = p;
                p = math::wrapPhase(p + dt);
            }
            phaseAcc_.reset(p);
            return;
        }

        // Mode OneShot (s'arrête à 0.999999 en fin de cycle)
        if (params.oneShot) {
            Sample p = phaseAcc_.currentPhase();
            for (std::size_t i = 0; i < numSamples; ++i) {
                if (oneShotFinished_) {
                    alignedPhases[i] = static_cast<Sample>(0.999999);
                } else {
                    alignedPhases[i] = p;
                    p += dt;
                    if (p >= static_cast<Sample>(1.0)) {
                        p = static_cast<Sample>(0.999999);
                        oneShotFinished_ = true;
                    }
                }
            }
            phaseAcc_.reset(p);
            return;
        }

        // Mode cyclique continu standard (Free ou Retrigger)
        for (std::size_t i = 0; i < numSamples; ++i) {
            alignedPhases[i] = phaseAcc_.tick(dt);
        }
    }

private:
    Sample sampleRate_{ static_cast<Sample>(48000.0) };
    Sample invSampleRate_{ static_cast<Sample>(1.0 / 48000.0) };
    dsp::PhaseAccumulator phaseAcc_{};
    bool oneShotFinished_{ false };
};

} // namespace shield::mod
