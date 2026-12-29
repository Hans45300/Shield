#pragma once

#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"
#include "dsp/core/ParameterSmoother.h"
#include "dsp/shapes/ShapeEngine.h"
#include "modulation/LfoClock.h"
#include "modulation/LfoTypes.h"
#include "modulation/StochasticShapes.h"
#include <array>
#include <cstddef>
#include <cstdint>

namespace shield::mod {

// LFO complet de Shield : Horloge DAW/Tempo + ShapeEngine + Formes Stochastiques + FadeIn + OutputSlew.
class AdvancedLfo {
public:
    AdvancedLfo() noexcept = default;

    void prepare(Sample sampleRate, std::uint64_t seed = 0x1F05EEDULL) noexcept {
        sampleRate_ = (sampleRate > static_cast<Sample>(0.0)) ? sampleRate : static_cast<Sample>(48000.0);
        invSampleRate_ = static_cast<Sample>(1.0) / sampleRate_;
        clock_.prepare(sampleRate_);
        shapeEngine_.prepare(sampleRate_);
        stochastic_.initSeed(seed);
        reset();
    }

    void reset(Sample startPhase = static_cast<Sample>(0.0)) noexcept {
        clock_.reset(startPhase);
        shapeEngine_.reset();
        stochastic_.reset();
        fadeInGain_ = static_cast<Sample>(1.0);
        slewState_  = static_cast<Sample>(0.0);
        lastValue_  = static_cast<Sample>(0.0);
    }

    void noteOn(const AdvancedLfoParams& params) noexcept {
        clock_.noteOn(params);
        if (params.triggerMode == LfoTriggerMode::Retrigger) {
            shapeEngine_.reset();
            stochastic_.reset();
            fadeInGain_ = (params.fadeInSeconds > static_cast<Sample>(1e-4))
                ? static_cast<Sample>(0.0)
                : static_cast<Sample>(1.0);
        }
    }

    Sample currentPhase() const noexcept { return clock_.currentPhase(); }
    Sample currentValue() const noexcept { return lastValue_; }

    // Génère un bloc aligné SIMD du signal LFO
    void fillBuffer(const AdvancedLfoParams& params,
                    const TransportInfo& transport,
                    Sample* alignedDest,
                    std::size_t numSamples) noexcept {
        if (numSamples == 0) {
            return;
        }

        // 1. Génération des phases selon le mode de synchro / tempo
        clock_.fillPhases(params, transport, phaseBuffer_.data(), numSamples);

        // 2. Évaluation de la forme (ShapeEngine ou StochasticShapes)
        if (params.category == LfoShapeCategory::DeterministicWave) {
            dsp::ShapeChainConfig chain = params.shapeChain;
            chain.base.bandLimited = false;
            zeroBuffer(dtBuffer_.data(), numSamples);

            shapeEngine_.processBlock(chain,
                                      phaseBuffer_.data(),
                                      dtBuffer_.data(),
                                      alignedDest,
                                      numSamples);
        } else {
            for (std::size_t i = 0; i < numSamples; ++i) {
                Sample p = phaseBuffer_[i];
                for (const auto& proc : params.shapeChain.processors) {
                    if (!proc.enabled) continue;
                    if (proc.type == dsp::ShapeProcessorType::PhaseOffset)  p = dsp::ShapeProcessors::processPhaseOffset(p, proc.param1);
                    if (proc.type == dsp::ShapeProcessorType::PhaseStretch) p = dsp::ShapeProcessors::processPhaseStretch(p, proc.param1);
                    if (proc.type == dsp::ShapeProcessorType::Skew)         p = dsp::ShapeProcessors::processSkew(p, proc.param1);
                }

                Sample val = stochastic_.tick(params.category, p, params.shapeChain.base.shapeParam);

                for (const auto& proc : params.shapeChain.processors) {
                    if (!proc.enabled) continue;
                    if (proc.type == dsp::ShapeProcessorType::Bend)    val = dsp::ShapeProcessors::processBend(val, proc.param1);
                    if (proc.type == dsp::ShapeProcessorType::Fold) val = dsp::ShapeProcessors::processFold(val, proc.param1, proc.param2);
                    if (proc.type == dsp::ShapeProcessorType::Rectify) val = dsp::ShapeProcessors::processRectify(val, proc.param1);
                }
                alignedDest[i] = val;
            }
        }

        // 3. Application du Fade-In progressif et du OutputSlew (lissage de sortie)
        applyFadeAndSlew(params, alignedDest, numSamples);

        // 4. Conversion unipolaire [0, 1] si demandée (SIMD)
        if (!params.bipolar) {
            const simd::Batch<Sample> one(static_cast<Sample>(1.0));
            const simd::Batch<Sample> half(static_cast<Sample>(0.5));
            std::size_t i = 0;
            const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
            for (; i < vecEnd; i += simd::kWidth) {
                simd::store(&alignedDest[i], (simd::load(&alignedDest[i]) + one) * half);
            }
            for (; i < numSamples; ++i) {
                alignedDest[i] = (alignedDest[i] + static_cast<Sample>(1.0)) * static_cast<Sample>(0.5);
            }
        }

        // 5. Application de l'amplitude globale (Depth)
        if (std::abs(params.amplitude - static_cast<Sample>(1.0)) > static_cast<Sample>(1e-5)) {
            const simd::Batch<Sample> ampBatch(params.amplitude);
            std::size_t i = 0;
            const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
            for (; i < vecEnd; i += simd::kWidth) {
                simd::store(&alignedDest[i], simd::load(&alignedDest[i]) * ampBatch);
            }
            for (; i < numSamples; ++i) {
                alignedDest[i] *= params.amplitude;
            }
        }

        lastValue_ = alignedDest[numSamples - 1];
    }

private:
    void applyFadeAndSlew(const AdvancedLfoParams& params, Sample* buffer, std::size_t numSamples) noexcept {
        const Sample fadeStep = (params.fadeInSeconds > invSampleRate_)
            ? (invSampleRate_ / params.fadeInSeconds)
            : static_cast<Sample>(1.0);

        const bool hasSlew = (params.outputSlewMs > static_cast<Sample>(0.05));
        const Sample slewCoeff = hasSlew
            ? (static_cast<Sample>(1.0) - std::exp(static_cast<Sample>(-1.0) / (params.outputSlewMs * static_cast<Sample>(0.001) * sampleRate_)))
            : static_cast<Sample>(1.0);

        for (std::size_t i = 0; i < numSamples; ++i) {
            if (fadeInGain_ < static_cast<Sample>(1.0)) {
                fadeInGain_ = std::min(static_cast<Sample>(1.0), fadeInGain_ + fadeStep);
            }
            Sample val = buffer[i] * fadeInGain_;
            if (hasSlew) {
                slewState_ += slewCoeff * (val - slewState_);
                val = slewState_;
            } else {
                slewState_ = val;
            }
            buffer[i] = val;
        }
    }

    static void zeroBuffer(Sample* dst, std::size_t numSamples) noexcept {
        const simd::Batch<Sample> zero(static_cast<Sample>(0.0));
        std::size_t i = 0;
        const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
        for (; i < vecEnd; i += simd::kWidth) {
            simd::store(&dst[i], zero);
        }
        for (; i < numSamples; ++i) {
            dst[i] = static_cast<Sample>(0.0);
        }
    }

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324)
#endif
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> phaseBuffer_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> dtBuffer_{};
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

    Sample sampleRate_{ static_cast<Sample>(48000.0) };
    Sample invSampleRate_{ static_cast<Sample>(1.0 / 48000.0) };

    LfoClock clock_{};
    dsp::ShapeEngine shapeEngine_{};
    StochasticShapes stochastic_{};

    Sample fadeInGain_{ static_cast<Sample>(1.0) };
    Sample slewState_{ static_cast<Sample>(0.0) };
    Sample lastValue_{ static_cast<Sample>(0.0) };
};

} // namespace shield::mod
