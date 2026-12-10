#pragma once

#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"
#include "modulation/ModulationTypes.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include <array>
#include <cstddef>

namespace shield::mod {

// Buffers d'entrée des sources disponibles pour un bloc audio d'une voix
struct VoiceModSources {
    const Sample* env1Buffer{ nullptr }; // [0.0, 1.0] par échantillon
    const Sample* lfo1Buffer{ nullptr }; // [-1.0, +1.0] ou [0.0, 1.0] par échantillon
    Sample velocity{ static_cast<Sample>(1.0) };
    Sample modWheel{ static_cast<Sample>(0.0) };
};

// Résolveur temps réel de la matrice de modulation (SIMD-first, zéro allocation).
class ModulationMatrix {
public:
    ModulationMatrix() noexcept = default;

    // Évalue la somme des modulations actives pour une destination donnée sur numSamples.
    // Retourne true si au moins un slot actif cible cette destination (permet d'éviter le calcul inutile sinon).
    bool resolveAudioRateTarget(const ModulationRoutingTable& table,
                                const params::ParameterStore& store,
                                const VoiceModSources& sources,
                                params::ParamId targetId,
                                Sample* alignedDestBuffer,
                                std::size_t numSamples) const noexcept {
        if (numSamples == 0) {
            return false;
        }

        const auto& meta = store.getMeta(targetId);
        const Sample baseVal = store.getBaseValue(targetId);
        const Sample range = meta.maxValue - meta.minValue;

        bool hasModulation = false;

        // 1. Initialise le buffer cible avec la valeur de base (SIMD)
        const simd::Batch<Sample> baseBatch(baseVal);
        std::size_t i = 0;
        const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
        for (; i < vecEnd; i += simd::kWidth) {
            simd::store(&alignedDestBuffer[i], baseBatch);
        }
        for (; i < numSamples; ++i) {
            alignedDestBuffer[i] = baseVal;
        }

        // 2. Accumule la contribution de chaque slot actif ciblant targetId
        for (std::size_t s = 0; s < kMaxModulationSlots; ++s) {
            const ModSlotState slot = table.getSlot(s);
            if (!slot.enabled || slot.source == ModSource::None || slot.destination != targetId) {
                continue;
            }
            if (math::abs(slot.depth) < static_cast<Sample>(1e-5)) {
                continue;
            }

            hasModulation = true;
            const Sample scaledDepth = slot.depth * range;
            accumulateSource(slot.source, sources, scaledDepth, alignedDestBuffer, numSamples);
        }

        if (!hasModulation) {
            return false;
        }

        // 3. Clamp final aux bornes légales du paramètre (SIMD)
        const simd::Batch<Sample> minBatch(meta.minValue);
        const simd::Batch<Sample> maxBatch(meta.maxValue);
        i = 0;
        for (; i < vecEnd; i += simd::kWidth) {
            const auto v = simd::load(&alignedDestBuffer[i]);
            simd::store(&alignedDestBuffer[i], math::clamp(v, minBatch, maxBatch));
        }
        for (; i < numSamples; ++i) {
            alignedDestBuffer[i] = math::clamp(alignedDestBuffer[i], meta.minValue, meta.maxValue);
        }

        return true;
    }

    // Calcule le tableau complet des valeurs modulées instantanées (pour ModulationSnapshot / arcs UI)
    void computeSnapshotValues(const ModulationRoutingTable& table,
                               const params::ParameterStore& store,
                               const VoiceModSources& sources,
                               std::size_t sampleIndex,
                               std::array<Sample, params::kNumParameters>& outModulated) const noexcept {
        for (std::size_t p = 0; p < params::kNumParameters; ++p) {
            outModulated[p] = store.getBaseValue(static_cast<params::ParamId>(p));
        }

        for (std::size_t s = 0; s < kMaxModulationSlots; ++s) {
            const ModSlotState slot = table.getSlot(s);
            if (!slot.enabled || slot.source == ModSource::None) {
                continue;
            }

            const auto dstIdx = static_cast<std::size_t>(slot.destination);
            if (dstIdx >= params::kNumParameters) {
                continue;
            }

            const auto& meta = store.getMeta(slot.destination);
            const Sample srcVal = readScalarSource(slot.source, sources, sampleIndex);
            outModulated[dstIdx] += srcVal * slot.depth * (meta.maxValue - meta.minValue);
        }

        for (std::size_t p = 0; p < params::kNumParameters; ++p) {
            const auto& meta = store.getMeta(static_cast<params::ParamId>(p));
            outModulated[p] = math::clamp(outModulated[p], meta.minValue, meta.maxValue);
        }
    }

private:
    static Sample readScalarSource(ModSource src, const VoiceModSources& sources, std::size_t idx) noexcept {
        switch (src) {
            case ModSource::Env1:     return (sources.env1Buffer != nullptr) ? sources.env1Buffer[idx] : static_cast<Sample>(0.0);
            case ModSource::Lfo1:     return (sources.lfo1Buffer != nullptr) ? sources.lfo1Buffer[idx] : static_cast<Sample>(0.0);
            case ModSource::Velocity: return sources.velocity;
            case ModSource::ModWheel: return sources.modWheel;
            default:                  return static_cast<Sample>(0.0);
        }
    }

    static void accumulateSource(ModSource src,
                                 const VoiceModSources& sources,
                                 Sample scaledDepth,
                                 Sample* alignedDest,
                                 std::size_t numSamples) noexcept {
        const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
        const simd::Batch<Sample> depthBatch(scaledDepth);

        const Sample* srcBuf = nullptr;
        Sample scalarVal = static_cast<Sample>(0.0);

        if (src == ModSource::Env1) {
            srcBuf = sources.env1Buffer;
        } else if (src == ModSource::Lfo1) {
            srcBuf = sources.lfo1Buffer;
        } else if (src == ModSource::Velocity) {
            scalarVal = sources.velocity;
        } else if (src == ModSource::ModWheel) {
            scalarVal = sources.modWheel;
        }

        if (srcBuf != nullptr) {
            std::size_t i = 0;
            for (; i < vecEnd; i += simd::kWidth) {
                const auto cur = simd::load(&alignedDest[i]);
                const auto mod = simd::load(&srcBuf[i]) * depthBatch;
                simd::store(&alignedDest[i], cur + mod);
            }
            for (; i < numSamples; ++i) {
                alignedDest[i] += srcBuf[i] * scaledDepth;
            }
        } else if (math::abs(scalarVal) > static_cast<Sample>(1e-6)) {
            const simd::Batch<Sample> addBatch(scalarVal * scaledDepth);
            std::size_t i = 0;
            for (; i < vecEnd; i += simd::kWidth) {
                simd::store(&alignedDest[i], simd::load(&alignedDest[i]) + addBatch);
            }
            for (; i < numSamples; ++i) {
                alignedDest[i] += scalarVal * scaledDepth;
            }
        }
    }
};

} // namespace shield::mod
