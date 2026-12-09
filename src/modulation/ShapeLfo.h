#pragma once

#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"
#include "dsp/core/PhaseAccumulator.h"
#include "dsp/shapes/ShapeEngine.h"
#include <array>
#include <cstddef>

namespace shield::mod {

struct ShapeLfoParams {
    dsp::ShapeChainConfig shapeChain{};
    Sample rateHz{ static_cast<Sample>(1.0) };
    Sample startPhase{ static_cast<Sample>(0.0) };
    bool bipolar{ true };     // true = [-1, +1], false = [0, +1]
    bool retrigger{ true };   // Redémarre à startPhase sur NoteOn
    bool oneShot{ false };    // S'arrête à la fin d'un cycle unique
};

// LFO piloté par le ShapeEngine unifié de Shield.
// Génère des buffers alignés SIMD utilisables en control-rate ou audio-rate.
class ShapeLfo {
public:
    ShapeLfo() noexcept = default;

    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > static_cast<Sample>(0.0)) ? sampleRate : static_cast<Sample>(48000.0);
        invSampleRate_ = static_cast<Sample>(1.0) / sampleRate_;
        shapeEngine_.prepare(sampleRate_);
        reset();
    }

    void reset(Sample phase = static_cast<Sample>(0.0)) noexcept {
        phaseAcc_.reset(phase);
        shapeEngine_.reset();
        oneShotFinished_ = false;
        lastValue_ = static_cast<Sample>(0.0);
    }

    void noteOn(const ShapeLfoParams& params) noexcept {
        if (params.retrigger) {
            phaseAcc_.reset(params.startPhase);
            shapeEngine_.reset();
            oneShotFinished_ = false;
        }
    }

    Sample currentPhase() const noexcept { return phaseAcc_.currentPhase(); }
    Sample currentValue() const noexcept { return lastValue_; }

    // Remplit alignedDest avec le signal du LFO sur numSamples (SIMD)
    void fillBuffer(const ShapeLfoParams& params, Sample* alignedDest, std::size_t numSamples) noexcept {
        if (numSamples == 0) {
            return;
        }

        const Sample clampedRate = math::clamp(params.rateHz, static_cast<Sample>(0.001), static_cast<Sample>(500.0));
        const Sample dt = clampedRate * invSampleRate_;

        // 1. Génération des phases du bloc
        if (params.oneShot) {
            Sample p = phaseAcc_.currentPhase();
            for (std::size_t i = 0; i < numSamples; ++i) {
                if (oneShotFinished_) {
                    phaseBuffer_[i] = static_cast<Sample>(0.999999);
                } else {
                    phaseBuffer_[i] = p;
                    p += dt;
                    if (p >= static_cast<Sample>(1.0)) {
                        p = static_cast<Sample>(0.999999);
                        oneShotFinished_ = true;
                    }
                }
                dtBuffer_[i] = static_cast<Sample>(0.0);
            }
            phaseAcc_.reset(p);
        } else {
            std::size_t i = 0;
            const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
            const simd::Batch<Sample> zeroDt(static_cast<Sample>(0.0));
            for (; i < vecEnd; i += simd::kWidth) {
                simd::store(&phaseBuffer_[i], phaseAcc_.tickBatchConstant(dt));
                simd::store(&dtBuffer_[i], zeroDt);
            }
            for (; i < numSamples; ++i) {
                phaseBuffer_[i] = phaseAcc_.tick(dt);
                dtBuffer_[i] = static_cast<Sample>(0.0);
            }
        }

        // 2. Évaluation via le ShapeEngine unifié (sans PolyBLEP)
        dsp::ShapeChainConfig lfoChain = params.shapeChain;
        lfoChain.base.bandLimited = false;

        shapeEngine_.processBlock(lfoChain,
                                  phaseBuffer_.data(),
                                  dtBuffer_.data(),
                                  alignedDest,
                                  numSamples);

        // 3. Conversion unipolaire [0, 1] si demandée (SIMD)
        if (!params.bipolar) {
            const simd::Batch<Sample> one(static_cast<Sample>(1.0));
            const simd::Batch<Sample> half(static_cast<Sample>(0.5));
            std::size_t i = 0;
            const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
            for (; i < vecEnd; i += simd::kWidth) {
                const auto v = (simd::load(&alignedDest[i]) + one) * half;
                simd::store(&alignedDest[i], v);
            }
            for (; i < numSamples; ++i) {
                alignedDest[i] = (alignedDest[i] + static_cast<Sample>(1.0)) * static_cast<Sample>(0.5);
            }
        }

        lastValue_ = alignedDest[numSamples - 1];
    }

private:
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

    dsp::PhaseAccumulator phaseAcc_{};
    dsp::ShapeEngine shapeEngine_{};

    Sample lastValue_{ static_cast<Sample>(0.0) };
    bool oneShotFinished_{ false };
};

} // namespace shield::mod
