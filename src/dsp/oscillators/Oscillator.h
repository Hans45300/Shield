#pragma once

#include "common/Simd.h"
#include "common/Types.h"
#include "dsp/core/PhaseAccumulator.h"
#include "dsp/core/PitchUtils.h"
#include "dsp/shapes/ShapeEngine.h"
#include <array>
#include <cstddef>

namespace shield::dsp {

// Paramètres d'entrée d'un bloc pour l'Oscillateur
struct OscillatorBlockInput {
    Sample baseMidiNote{ static_cast<Sample>(60.0) };

    // Valeurs de base (utilisées si les pointeurs audio-rate ci-dessous sont nullptr)
    Sample pitchSemis{ static_cast<Sample>(0.0) };
    Sample pitchCents{ static_cast<Sample>(0.0) };
    Sample phaseOffset{ static_cast<Sample>(0.0) };
    Sample phaseStretch{ static_cast<Sample>(1.0) };
    Sample bend{ static_cast<Sample>(0.0) };
    Sample fold{ static_cast<Sample>(1.0) };
    Sample level{ static_cast<Sample>(0.8) };
    Sample stereoPhaseOffset{ static_cast<Sample>(0.0) }; // Décalage de phase L/R [0.0, 1.0[
    Sample skew{ static_cast<Sample>(0.5) };
    Sample rectify{ static_cast<Sample>(0.0) };

    // Buffers optionnels modulés en AUDIO-RATE (taille >= numSamples, alignés simd::kAlignment)
    const Sample* pitchModSemis{ nullptr };
    const Sample* phaseMod{ nullptr };
    const Sample* phaseStretchMod{ nullptr };
    const Sample* bendMod{ nullptr };
    const Sample* foldMod{ nullptr };
};

// Oscillateur VA complet piloté par le ShapeEngine unifié.
// Zéro allocation, SIMD-first, supporte la modulation audio-rate sur tous les paramètres critiques.
class Oscillator {
public:
    Oscillator() noexcept = default;

    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = sampleRate;
        invSampleRate_ = (sampleRate > static_cast<Sample>(0.0))
            ? (static_cast<Sample>(1.0) / sampleRate)
            : static_cast<Sample>(0.0);
        shapeEngine_.prepare(sampleRate);
        shapeEngineR_.prepare(sampleRate);
        reset();
    }

    void reset(Sample startPhase = static_cast<Sample>(0.0)) noexcept {
        phaseAcc_.reset(startPhase);
        shapeEngine_.reset();
        shapeEngineR_.reset();
    }

    Sample currentPhase() const noexcept {
        return phaseAcc_.currentPhase();
    }

    // Génère un bloc mono dans alignedOutput (taille <= kMaxBlockSize)
    void processBlock(const BaseShapeParams& baseShape,
                      Sample edgeSlewAmount,
                      const OscillatorBlockInput& in,
                      Sample* alignedOutput,
                      std::size_t numSamples) noexcept {
        if (numSamples == 0) {
            return;
        }

        // 1. Calcul des incréments de phase (dt) et des phases sur le bloc
        computePhasesAndIncrements(in, numSamples);

        // 2. Préparation de la configuration du ShapeEngine
        ShapeChainConfig chain{};
        chain.base = baseShape;
        chain.base.bandLimited = true;
        // Conversion normalisée [0..1] -> temps de slew (0 à 400 µs)
        chain.edgeSlewTimeSeconds = edgeSlewAmount * static_cast<Sample>(0.0004);

        chain.processors[0] = { ShapeProcessorType::PhaseOffset,  in.phaseOffset != 0.0f,                                     in.phaseOffset,  0.0f };
        chain.processors[1] = { ShapeProcessorType::PhaseStretch, in.phaseStretch != 1.0f || in.phaseStretchMod != nullptr, in.phaseStretch, 0.0f };
        chain.processors[2] = { ShapeProcessorType::Skew,         std::abs(in.skew - 0.5f) > 1e-4f,                         in.skew,         0.0f };
        chain.processors[3] = { ShapeProcessorType::Bend,         in.bend != 0.0f || in.bendMod != nullptr,                 in.bend,         0.0f };
        chain.processors[4] = { ShapeProcessorType::Fold,         in.fold > 1.001f || in.foldMod != nullptr,                in.fold,         0.0f };
        chain.processors[5] = { ShapeProcessorType::Rectify,      in.rectify > 1e-4f,                                       in.rectify,      0.0f };

        ShapeAudioRateMod audioMod{};
        audioMod.phaseStretch = in.phaseStretchMod;
        audioMod.bend = in.bendMod;
        audioMod.fold = in.foldMod;

        // 3. Exécution du ShapeEngine vectorisé
        shapeEngine_.processBlock(chain,
                                  phaseBuffer_.data(),
                                  dtBuffer_.data(),
                                  alignedOutput,
                                  numSamples,
                                  audioMod);

        // 4. Application du niveau de sortie (SIMD)
        applyGain(alignedOutput, in.level, numSamples);
    }

        // Génère un bloc stéréo (L & R) dès la sortie de l'oscillateur
    void processBlockStereo(const BaseShapeParams& baseShape,
                            Sample edgeSlewAmount,
                            const OscillatorBlockInput& in,
                            Sample* alignedOutL,
                            Sample* alignedOutR,
                            std::size_t numSamples) noexcept {
        if (numSamples == 0) {
            return;
        }

        // 1. Calcul des phases de base (L) et des incréments (dt)
        computePhasesAndIncrements(in, numSamples);

        ShapeChainConfig chain{};
        chain.base = baseShape;
        chain.base.bandLimited = true;
        chain.edgeSlewTimeSeconds = edgeSlewAmount * static_cast<Sample>(0.0004);

        chain.processors[0] = { ShapeProcessorType::PhaseOffset,  in.phaseOffset != 0.0f,  in.phaseOffset,  0.0f };
        chain.processors[1] = { ShapeProcessorType::PhaseStretch, in.phaseStretch != 1.0f || in.phaseStretchMod != nullptr, in.phaseStretch, 0.0f };
        chain.processors[2] = { ShapeProcessorType::Bend,         in.bend != 0.0f || in.bendMod != nullptr,                 in.bend,         0.0f };
        chain.processors[3] = { ShapeProcessorType::Fold,         in.fold > 1.001f || in.foldMod != nullptr,                in.fold,         0.0f };

        ShapeAudioRateMod audioMod{};
        audioMod.phaseStretch = in.phaseStretchMod;
        audioMod.bend = in.bendMod;
        audioMod.fold = in.foldMod;

        // 2. Génération du canal Gauche (L)
        shapeEngine_.processBlock(chain, phaseBuffer_.data(), dtBuffer_.data(), alignedOutL, numSamples, audioMod);
        applyGain(alignedOutL, in.level, numSamples);

        // 3. Génération du canal Droit (R)
        const bool hasStereoOffset = math::abs(in.stereoPhaseOffset) > static_cast<Sample>(1e-5);
        if (!hasStereoOffset) {
            // Optimisation : copie SIMD directe L -> R si aucun déphasage stéréo
            std::size_t i = 0;
            const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
            for (; i < vecEnd; i += simd::kWidth) {
                simd::store(&alignedOutR[i], simd::load(&alignedOutL[i]));
            }
            for (; i < numSamples; ++i) {
                alignedOutR[i] = alignedOutL[i];
            }
        } else {
            // Décalage de phase SIMD sur phaseBuffer_ pour le canal Droit
            const simd::Batch<Sample> offsetBatch(in.stereoPhaseOffset);
            std::size_t i = 0;
            const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
            for (; i < vecEnd; i += simd::kWidth) {
                const auto pR = math::wrapPhase(simd::load(&phaseBuffer_[i]) + offsetBatch);
                simd::store(&phaseBuffer_[i], pR);
            }
            for (; i < numSamples; ++i) {
                phaseBuffer_[i] = math::wrapPhase(phaseBuffer_[i] + in.stereoPhaseOffset);
            }

            shapeEngineR_.processBlock(chain, phaseBuffer_.data(), dtBuffer_.data(), alignedOutR, numSamples, audioMod);
            applyGain(alignedOutR, in.level, numSamples);
        }
    }

private:
    void computePhasesAndIncrements(const OscillatorBlockInput& in, std::size_t numSamples) noexcept {
        const Sample baseNote = in.baseMidiNote + in.pitchSemis + (in.pitchCents * static_cast<Sample>(0.01));
        const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);

        if (in.pitchModSemis == nullptr) {
            // Chemin rapide : fréquence constante sur le bloc
            const Sample dt = midiNoteToPhaseIncrement(baseNote, invSampleRate_);
            const simd::Batch<Sample> dtBatch(dt);

            std::size_t i = 0;
            for (; i < vecEnd; i += simd::kWidth) {
                const auto pBatch = phaseAcc_.tickBatchConstant(dt);
                simd::store(&phaseBuffer_[i], pBatch);
                simd::store(&dtBuffer_[i], dtBatch);
            }
            for (; i < numSamples; ++i) {
                phaseBuffer_[i] = phaseAcc_.tick(dt);
                dtBuffer_[i] = dt;
            }
        } else {
            // Chemin audio-rate : Pitch modulé à chaque échantillon (FM / Pitch Envelope)
            const simd::Batch<Sample> baseNoteBatch(baseNote);
            std::size_t i = 0;
            for (; i < vecEnd; i += simd::kWidth) {
                const auto modBatch = simd::load(&in.pitchModSemis[i]);
                const auto dtBatch = midiNoteToPhaseIncrement(baseNoteBatch + modBatch, invSampleRate_);
                const auto pBatch = phaseAcc_.tickBatchAudioRate(dtBatch);
                simd::store(&phaseBuffer_[i], pBatch);
                simd::store(&dtBuffer_[i], dtBatch);
            }
            for (; i < numSamples; ++i) {
                const Sample dt = midiNoteToPhaseIncrement(baseNote + in.pitchModSemis[i], invSampleRate_);
                phaseBuffer_[i] = phaseAcc_.tick(dt);
                dtBuffer_[i] = dt;
            }
        }

        // Ajout éventuel de la modulation de phase audio-rate (PM)
        if (in.phaseMod != nullptr) {
            std::size_t i = 0;
            for (; i < vecEnd; i += simd::kWidth) {
                const auto p = simd::load(&phaseBuffer_[i]);
                const auto pm = simd::load(&in.phaseMod[i]);
                simd::store(&phaseBuffer_[i], math::wrapPhase(p + pm));
            }
            for (; i < numSamples; ++i) {
                phaseBuffer_[i] = math::wrapPhase(phaseBuffer_[i] + in.phaseMod[i]);
            }
        }
    }

    static void applyGain(Sample* alignedBuffer, Sample gain, std::size_t numSamples) noexcept {
        const simd::Batch<Sample> gainBatch(gain);
        std::size_t i = 0;
        const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
        for (; i < vecEnd; i += simd::kWidth) {
            simd::store(&alignedBuffer[i], simd::load(&alignedBuffer[i]) * gainBatch);
        }
        for (; i < numSamples; ++i) {
            alignedBuffer[i] *= gain;
        }
    }

    Sample sampleRate_{ static_cast<Sample>(48000.0) };
    Sample invSampleRate_{ static_cast<Sample>(1.0 / 48000.0) };

    PhaseAccumulator phaseAcc_{};
    ShapeEngine shapeEngine_{};
    ShapeEngine shapeEngineR_{}; // Pour le canal Droit si déphasage stéréo

    // Buffers de travail internes pré-alloués et alignés SIMD (zéro allocation)
    #if defined(_MSC_VER)
    #pragma warning(push)
    #pragma warning(disable : 4324)
    #endif
     // Structure padding due to alignment specifier
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> phaseBuffer_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> dtBuffer_{};
    #if defined(_MSC_VER)
    #pragma warning(pop)
    #endif
};

} // namespace shield::dsp
