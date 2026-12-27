#pragma once

#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"
#include "dsp/core/ParameterSmoother.h"
#include "dsp/shapes/BaseShapes.h"
#include "dsp/shapes/EdgeConditioner.h"
#include "dsp/shapes/ShapeProcessors.h"
#include "dsp/shapes/ShapeTypes.h"
#include <array>
#include <cstddef>
#include <span>

namespace shield::dsp {

// Nombre maximal de processeurs dans une chaîne de forme (extensible sans changer l'architecture)
inline constexpr std::size_t kMaxShapeProcessors = 8;

// Configuration d'un étage de transformation dans la chaîne
struct ShapeProcessorSlot {
    ShapeProcessorType type{ ShapeProcessorType::PhaseOffset };
    bool enabled{ false };
    Sample param1{ static_cast<Sample>(0.0) }; // Ex: Offset, Stretch (1.0), Bend, Fold (1.0), Skew (0.5), Rectify, Clip Drive (1.0), PD, Sync Ratio (1.0)
    Sample param2{ static_cast<Sample>(0.0) }; // Paramètre secondaire (ex: Clip Softness)
};

// Buffers optionnels de modulation AUDIO-RATE pour un bloc d'échantillons
struct ShapeAudioRateMod {
    const Sample* phaseStretch{ nullptr }; // nullptr = utilise la valeur de base du slot
    const Sample* bend{ nullptr };
    const Sample* fold{ nullptr };
};

// État complet d'une instance de ShapeEngine (un par oscillateur ou source temporelle)
struct ShapeChainConfig {
    BaseShapeParams base{};
    Sample edgeSlewTimeSeconds{ static_cast<Sample>(0.0) }; // Temps de micro-slew audio (ex: 0.00015f = 150 µs)
    Sample edgeSlewPreviewAmount{ static_cast<Sample>(0.0) }; // Équivalent normalisé [0..1] pour le rendu graphique
    std::array<ShapeProcessorSlot, kMaxShapeProcessors> processors{};
};

// Moteur unifié de génération et de transformation de formes.
// Utilisé en temps réel SIMD par les Oscillateurs/LFO et en évaluation statique par l'UI.
class ShapeEngine {
public:
    ShapeEngine() noexcept = default;

    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = sampleRate;
        edgeConditioner_.reset();
        shapeParamSmoother_.prepare(sampleRate, static_cast<Sample>(5.0));
        shapeParamInitialized_ = false;
    }

    void reset() noexcept {
        edgeConditioner_.reset();
        shapeParamInitialized_ = false;
    }

    // =========================================================================
    // 1. TRAITEMENT TEMPS RÉEL PAR BLOC (SIMD FIRST, ZÉRO ALLOCATION)
    // =========================================================================
    void processBlock(const ShapeChainConfig& config,
                      const Sample* alignedPhases,
                      const Sample* alignedPhaseIncrements,
                      Sample* alignedOutput,
                      std::size_t numSamples,
                      const ShapeAudioRateMod& audioMod = {}) noexcept {
        if (numSamples == 0) {
            return;
        }

        // Étape 1 : Copie des phases et application des processeurs de DOMAINE PHASE (SIMD)
        copyAlignedBuffer(alignedPhases, alignedOutput, numSamples);
        applyPhaseProcessorsBlock(config, alignedOutput, numSamples, audioMod);

        // Étape 2 : Évaluation de la Base Shape (SIMD + reliquat scalaire)
        evaluateBaseShapeBlock(config.base, alignedOutput, alignedPhaseIncrements, numSamples);

        // Étape 3 : Conditionnement des fronts (Micro-Slew) avant les non-linéarités
        edgeConditioner_.setSlewTime(config.edgeSlewTimeSeconds, sampleRate_);
        edgeConditioner_.processBlock(alignedOutput, numSamples);

        // Étape 4 : Application des processeurs de DOMAINE AMPLITUDE (SIMD)
        applyAmplitudeProcessorsBlock(config, alignedOutput, numSamples, audioMod);
    }

    // =========================================================================
    // 2. ÉVALUATION STATIQUE POUR L'INTERFACE GRAPHIQUE (UI PREVIEW)
    // =========================================================================
    static void evaluatePreview(const ShapeChainConfig& config, std::span<Sample> destCurve) noexcept {
        const std::size_t numPoints = destCurve.size();
        if (numPoints == 0) {
            return;
        }

        const Sample invPoints = static_cast<Sample>(1.0) / static_cast<Sample>(numPoints);

        // Étape 1 : Phase normalisée [0, 1[ -> Processeurs de phase -> Base Shape (sans PolyBLEP)
        for (std::size_t i = 0; i < numPoints; ++i) {
            Sample phase = static_cast<Sample>(i) * invPoints;
            phase = applyPhaseProcessorsScalar(config, phase);
            destCurve[i] = BaseShapes::evaluate(config.base.type,
                                                phase,
                                                config.base.shapeParam,
                                                static_cast<Sample>(0.0),
                                                false);
        }

        // Étape 2 : Micro-Slew circulaire pour que l'UI affiche fidèlement l'action du Fold sur le Square
        EdgeConditioner::processPeriodicPreview(destCurve.data(), numPoints, config.edgeSlewPreviewAmount);

        // Étape 3 : Processeurs d'amplitude
        for (std::size_t i = 0; i < numPoints; ++i) {
            destCurve[i] = applyAmplitudeProcessorsScalar(config, destCurve[i]);
        }
    }

    void prepareSample(const ShapeChainConfig& config) noexcept {
        edgeConditioner_.setSlewTime(config.edgeSlewTimeSeconds, sampleRate_);
    }

    Sample processSample(const ShapeChainConfig& config,
                         Sample phase,
                         Sample phaseIncrement,
                         std::size_t sampleIdx,
                         const ShapeAudioRateMod& audioMod = {}) noexcept {
        for (const auto& slot : config.processors) {
            if (!slot.enabled || !isPhaseProcessor(slot.type)) continue;
            const Sample p1 = (slot.type == ShapeProcessorType::PhaseStretch && audioMod.phaseStretch != nullptr)
                ? audioMod.phaseStretch[sampleIdx] : slot.param1;
            phase = applySinglePhaseProcessor(slot, phase, p1);
        }

        Sample sp = config.base.shapeParam;
        if (config.base.shapeParamMod != nullptr) {
            sp = config.base.shapeParamMod[sampleIdx];
            shapeParamSmoother_.reset(sp);
            shapeParamInitialized_ = true;
        } else {
            if (!shapeParamInitialized_) {
                shapeParamSmoother_.reset(sp);
                shapeParamInitialized_ = true;
            } else {
                shapeParamSmoother_.setTarget(sp);
            }
            sp = shapeParamSmoother_.next();
        }

        Sample y = BaseShapes::evaluate(config.base.type, phase, sp, phaseIncrement, config.base.bandLimited);

        if (config.edgeSlewTimeSeconds > static_cast<Sample>(0.0)) {
            edgeConditioner_.processBlock(&y, 1);
        }

        for (const auto& slot : config.processors) {
            if (!slot.enabled || isPhaseProcessor(slot.type)) continue;
            Sample p1 = slot.param1;
            if (slot.type == ShapeProcessorType::Bend && audioMod.bend != nullptr) p1 = audioMod.bend[sampleIdx];
            else if (slot.type == ShapeProcessorType::Fold && audioMod.fold != nullptr) p1 = audioMod.fold[sampleIdx];
            y = applySingleAmplitudeProcessor(slot, y, p1);
        }
        return y;
    }


private:
    static bool isPhaseProcessor(ShapeProcessorType type) noexcept {
        switch (type) {
            case ShapeProcessorType::PhaseOffset:
            case ShapeProcessorType::PhaseStretch:
            case ShapeProcessorType::Skew:
            case ShapeProcessorType::PhaseDistortion:
            case ShapeProcessorType::HardSync:
                return true;
            default:
                return false;
        }
    }

    static void copyAlignedBuffer(const Sample* src, Sample* dst, std::size_t numSamples) noexcept {
        std::size_t i = 0;
        const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
        for (; i < vecEnd; i += simd::kWidth) {
            simd::store(&dst[i], simd::load(&src[i]));
        }
        for (; i < numSamples; ++i) {
            dst[i] = src[i];
        }
    }

    template <typename T>
    static T applySinglePhaseProcessor(const ShapeProcessorSlot& slot, const T& phase, const T& p1) noexcept {
        switch (slot.type) {
            case ShapeProcessorType::PhaseOffset:     return ShapeProcessors::processPhaseOffset(phase, p1);
            case ShapeProcessorType::PhaseStretch:    return ShapeProcessors::processPhaseStretch(phase, p1);
            case ShapeProcessorType::Skew:            return ShapeProcessors::processSkew(phase, p1);
            case ShapeProcessorType::PhaseDistortion: return ShapeProcessors::processPhaseDistortion(phase, p1);
            case ShapeProcessorType::HardSync:        return ShapeProcessors::processHardSync(phase, p1);
            default:                                  return phase;
        }
    }

    template <typename T>
    static T applySingleAmplitudeProcessor(const ShapeProcessorSlot& slot, const T& sample, const T& p1) noexcept {
        switch (slot.type) {
            case ShapeProcessorType::Bend:    return ShapeProcessors::processBend(sample, p1);
            case ShapeProcessorType::Fold:    return ShapeProcessors::processFold(sample + T(slot.param2), p1);
            case ShapeProcessorType::Rectify: return ShapeProcessors::processRectify(sample, p1);
            case ShapeProcessorType::Clip:    return ShapeProcessors::processClip(sample, p1, T(slot.param2));
            default:                          return sample;
        }
    }

    static void applyPhaseProcessorsBlock(const ShapeChainConfig& config,
                                          Sample* buffer,
                                          std::size_t numSamples,
                                          const ShapeAudioRateMod& audioMod) noexcept {
        const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);

        for (const auto& slot : config.processors) {
            if (!slot.enabled || !isPhaseProcessor(slot.type)) {
                continue;
            }

            const Sample* modPtr = (slot.type == ShapeProcessorType::PhaseStretch) ? audioMod.phaseStretch : nullptr;
            std::size_t i = 0;

            if (modPtr != nullptr) {
                for (; i < vecEnd; i += simd::kWidth) {
                    const auto p = simd::load(&buffer[i]);
                    const auto m = simd::load(&modPtr[i]);
                    simd::store(&buffer[i], applySinglePhaseProcessor(slot, p, m));
                }
                for (; i < numSamples; ++i) {
                    buffer[i] = applySinglePhaseProcessor(slot, buffer[i], modPtr[i]);
                }
            } else {
                const simd::Batch<Sample> p1Batch(slot.param1);
                for (; i < vecEnd; i += simd::kWidth) {
                    const auto p = simd::load(&buffer[i]);
                    simd::store(&buffer[i], applySinglePhaseProcessor(slot, p, p1Batch));
                }
                for (; i < numSamples; ++i) {
                    buffer[i] = applySinglePhaseProcessor(slot, buffer[i], slot.param1);
                }
            }
        }
    }

    void evaluateBaseShapeBlock(const BaseShapeParams& base,
                                Sample* phaseInPlaceOut,
                                const Sample* alignedPhaseIncrements,
                                std::size_t numSamples) noexcept {
        if (base.shapeParamMod != nullptr) {
            shapeParamSmoother_.reset(base.shapeParamMod[numSamples - 1]);
            shapeParamInitialized_ = true;
            const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
            std::size_t i = 0;
            for (; i < vecEnd; i += simd::kWidth) {
                const auto p = simd::load(&phaseInPlaceOut[i]);
                const auto sp = simd::load(&base.shapeParamMod[i]);
                const auto dt = simd::load(&alignedPhaseIncrements[i]);
                simd::store(&phaseInPlaceOut[i], BaseShapes::evaluate(base.type, p, sp, dt, base.bandLimited));
            }
            for (; i < numSamples; ++i) {
                phaseInPlaceOut[i] = BaseShapes::evaluate(
                    base.type, phaseInPlaceOut[i], base.shapeParamMod[i],
                    alignedPhaseIncrements[i], base.bandLimited);
            }
            return;
        }

        if (!shapeParamInitialized_) {
            shapeParamSmoother_.reset(base.shapeParam);
            shapeParamInitialized_ = true;
        } else {
            shapeParamSmoother_.setTarget(base.shapeParam);
        }

        if (!shapeParamSmoother_.isSmoothing()) {
            const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
            const simd::Batch<Sample> shapeParamBatch(shapeParamSmoother_.getCurrent());
            std::size_t i = 0;
            for (; i < vecEnd; i += simd::kWidth) {
                const auto p = simd::load(&phaseInPlaceOut[i]);
                const auto dt = simd::load(&alignedPhaseIncrements[i]);
                simd::store(&phaseInPlaceOut[i], BaseShapes::evaluate(base.type, p, shapeParamBatch, dt, base.bandLimited));
            }
            for (; i < numSamples; ++i) {
                phaseInPlaceOut[i] = BaseShapes::evaluate(
                    base.type, phaseInPlaceOut[i], shapeParamSmoother_.getCurrent(),
                    alignedPhaseIncrements[i], base.bandLimited);
            }
            return;
        }

        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample sp = shapeParamSmoother_.next();
            phaseInPlaceOut[i] = BaseShapes::evaluate(
                base.type, phaseInPlaceOut[i], sp, alignedPhaseIncrements[i], base.bandLimited);
        }
    }

    static void applyAmplitudeProcessorsBlock(const ShapeChainConfig& config,
    Sample* buffer,
    std::size_t numSamples,
    const ShapeAudioRateMod& audioMod) noexcept {
    const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
    for (const auto& slot : config.processors) {
        if (!slot.enabled || isPhaseProcessor(slot.type)) {
            continue;
        }
        const Sample* modPtr = nullptr;
        if (slot.type == ShapeProcessorType::Bend) {
            modPtr = audioMod.bend;
        } else if (slot.type == ShapeProcessorType::Fold) {
            modPtr = audioMod.fold;
        }
        std::size_t i = 0;
        if (modPtr != nullptr) {
            for (; i < vecEnd; i += simd::kWidth) {
                const auto y = simd::load(&buffer[i]);
                const auto m = simd::load(&modPtr[i]);
                simd::store(&buffer[i], applySingleAmplitudeProcessor(slot, y, m));
            }
            for (; i < numSamples; ++i) {
                buffer[i] = applySingleAmplitudeProcessor(slot, buffer[i], modPtr[i]);
            }
        } else {
            const simd::Batch<Sample> p1Batch(slot.param1);
            for (; i < vecEnd; i += simd::kWidth) {
                const auto y = simd::load(&buffer[i]);
                simd::store(&buffer[i], applySingleAmplitudeProcessor(slot, y, p1Batch));
            }
            for (; i < numSamples; ++i) {
                buffer[i] = applySingleAmplitudeProcessor(slot, buffer[i], slot.param1);
            }
        }
    }
}

    Sample sampleRate_{ static_cast<Sample>(48000.0) };
    EdgeConditioner edgeConditioner_{};
    ParameterSmoother shapeParamSmoother_{};
    bool shapeParamInitialized_{ false };


static Sample applyPhaseProcessorsScalar(const ShapeChainConfig& config, Sample phase) noexcept {
    for (const auto& slot : config.processors) {
        if (slot.enabled && isPhaseProcessor(slot.type)) {
            phase = applySinglePhaseProcessor(slot, phase, slot.param1);
        }
    }
    return phase;
}

static Sample applyAmplitudeProcessorsScalar(const ShapeChainConfig& config, Sample sample) noexcept {
    for (const auto& slot : config.processors) {
        if (slot.enabled && !isPhaseProcessor(slot.type)) {
            sample = applySingleAmplitudeProcessor(slot, sample, slot.param1);
        }
    }
    return sample;
}
};
} // namespace shield::dsp