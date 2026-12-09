#pragma once

#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"
#include <array>

namespace shield::dsp {

// Accumulateur de phase normalisée [0.0, 1.0[ compatible scalaires et SIMD.
// Partagé entre Oscillateurs (audio-rate) et LFO/Modulateurs (control-rate).
class PhaseAccumulator {
public:
    PhaseAccumulator() noexcept = default;

    void reset(Sample initialPhase = static_cast<Sample>(0.0)) noexcept {
        phase_ = math::wrapPhase(initialPhase);
    }

    Sample currentPhase() const noexcept {
        return phase_;
    }

    // --- Mode Scalaire (reliquat de bloc ou LFO sample-by-sample) ---

    // Avance d'un échantillon à fréquence fixe (dt = freq / sampleRate)
    Sample tick(Sample phaseIncrement) noexcept {
        const Sample out = phase_;
        phase_ = math::wrapPhase(phase_ + phaseIncrement);
        return out;
    }

    // Avance d'un échantillon et indique si un cycle vient de boucler (utile pour Hard Sync / Random S&H)
    Sample tickWithWrap(Sample phaseIncrement, bool& wrapped) noexcept {
        const Sample out = phase_;
        const Sample next = phase_ + phaseIncrement;
        wrapped = (next >= static_cast<Sample>(1.0)) || (next < static_cast<Sample>(0.0));
        phase_ = math::wrapPhase(next);
        return out;
    }

    // --- Mode SIMD (Traitement vectoriel par bloc) ---

    // Génère un registre SIMD de phases à fréquence constante sur le registre :
    // [phase, phase + dt, phase + 2*dt, ...]
    simd::Batch<Sample> tickBatchConstant(Sample phaseIncrement) noexcept {
        alignas(simd::kAlignment) std::array<Sample, simd::kWidth> offsets{};
        for (std::size_t i = 0; i < simd::kWidth; ++i) {
            offsets[i] = static_cast<Sample>(i) * phaseIncrement;
        }

        const auto offsetBatch = simd::Batch<Sample>::load_aligned(offsets.data());
        const auto rawPhases = simd::Batch<Sample>(phase_) + offsetBatch;

        // Mise à jour de la phase interne pour le prochain registre
        phase_ = math::wrapPhase(phase_ + static_cast<Sample>(simd::kWidth) * phaseIncrement);

        return math::wrapPhase(rawPhases);
    }

    // Génère un registre SIMD de phases avec incréments modulés en AUDIO-RATE (ex: Pitch / FM)
    // phaseIncrements contient [dt_0, dt_1, dt_2, ..., dt_{kWidth-1}]
    simd::Batch<Sample> tickBatchAudioRate(const simd::Batch<Sample>& phaseIncrements) noexcept {
        alignas(simd::kAlignment) std::array<Sample, simd::kWidth> dts{};
        alignas(simd::kAlignment) std::array<Sample, simd::kWidth> phases{};
        phaseIncrements.store_aligned(dts.data());

        Sample p = phase_;
        for (std::size_t i = 0; i < simd::kWidth; ++i) {
            phases[i] = p;
            p = math::wrapPhase(p + dts[i]);
        }
        phase_ = p;

        return simd::Batch<Sample>::load_aligned(phases.data());
    }

private:
    Sample phase_{ static_cast<Sample>(0.0) };
};

} // namespace shield::dsp
