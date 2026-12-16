#pragma once

#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"
#include <cmath>
#include <cstdint>

namespace shield::mod {

enum class EnvelopeStage : std::uint8_t {
    Idle = 0,
    Delay,
    Attack,
    Hold,
    Decay,
    Sustain,
    Release
};

struct DahdsrParams {
    Sample delaySec{ static_cast<Sample>(0.0) };
    Sample attackSec{ static_cast<Sample>(0.01) };
    Sample holdSec{ static_cast<Sample>(0.0) };
    Sample decaySec{ static_cast<Sample>(0.3) };
    Sample sustainLevel{ static_cast<Sample>(0.8) }; // [0.0, 1.0]
    Sample releaseSec{ static_cast<Sample>(0.25) };
    Sample curve{ static_cast<Sample>(0.0) };        // -1.0 (log) à +1.0 (exp), 0.0 = linéaire
};

// Générateur d'enveloppe DAHDSR sample-accurate et sans allocation.
class DahdsrEnvelope {
public:
    DahdsrEnvelope() noexcept = default;

    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > static_cast<Sample>(0.0)) ? sampleRate : static_cast<Sample>(48000.0);
        invSampleRate_ = static_cast<Sample>(1.0) / sampleRate_;
        reset();
    }

    void reset() noexcept {
        stage_ = EnvelopeStage::Idle;
        stagePhase_ = static_cast<Sample>(0.0);
        currentValue_ = static_cast<Sample>(0.0);
        releaseStartValue_ = static_cast<Sample>(0.0);
    }

    // Déclenche l'enveloppe (reprise douce depuis currentValue_ si la voix était encore active)
    void noteOn(const DahdsrParams& params, bool retrigger = true) noexcept {
        if (stage_ == EnvelopeStage::Idle) {
            currentValue_ = static_cast<Sample>(0.0);
            stagePhase_ = static_cast<Sample>(0.0);
            stage_ = (params.delaySec > static_cast<Sample>(1e-5)) ? EnvelopeStage::Delay : EnvelopeStage::Attack;
        } else if (retrigger) {
            // Reprise continue depuis le niveau courant (évite tout clic de saut d'enveloppe à 0)
            stagePhase_ = currentValue_;
            stage_ = (params.delaySec > static_cast<Sample>(1e-5)) ? EnvelopeStage::Delay : EnvelopeStage::Attack;
        } else if (stage_ == EnvelopeStage::Release) {
            stagePhase_ = currentValue_;
            stage_ = EnvelopeStage::Attack;
        }
    }

    void noteOff() noexcept {
        if (stage_ != EnvelopeStage::Idle && stage_ != EnvelopeStage::Release) {
            releaseStartValue_ = currentValue_;
            stagePhase_ = static_cast<Sample>(0.0);
            stage_ = EnvelopeStage::Release;
        }
    }

    bool isActive() const noexcept { return stage_ != EnvelopeStage::Idle; }
    EnvelopeStage stage() const noexcept { return stage_; }
    Sample currentValue() const noexcept { return currentValue_; }
    Sample stageProgress() const noexcept { return stagePhase_; }

    // Calcule un échantillon de l'enveloppe
    Sample tick(const DahdsrParams& p) noexcept {
        switch (stage_) {
            case EnvelopeStage::Idle:
                currentValue_ = static_cast<Sample>(0.0);
                break;

            case EnvelopeStage::Delay:
                currentValue_ = static_cast<Sample>(0.0);
                if (advanceTimer(p.delaySec)) {
                    stage_ = EnvelopeStage::Attack;
                }
                break;

            case EnvelopeStage::Attack: {
                const bool done = advanceTimer(p.attackSec);
                const Sample shaped = applyCurve(stagePhase_, p.curve);
                currentValue_ = shaped;
                if (done) {
                    currentValue_ = static_cast<Sample>(1.0);
                    stage_ = (p.holdSec > static_cast<Sample>(1e-5)) ? EnvelopeStage::Hold : EnvelopeStage::Decay;
                }
                break;
            }

            case EnvelopeStage::Hold:
                currentValue_ = static_cast<Sample>(1.0);
                if (advanceTimer(p.holdSec)) {
                    stage_ = EnvelopeStage::Decay;
                }
                break;

            case EnvelopeStage::Decay: {
                const bool done = advanceTimer(p.decaySec);
                const Sample shaped = applyCurve(stagePhase_, -p.curve);
                const Sample sus = math::clamp(p.sustainLevel, static_cast<Sample>(0.0), static_cast<Sample>(1.0));
                currentValue_ = math::lerp(static_cast<Sample>(1.0), sus, shaped);
                if (done) {
                    currentValue_ = sus;
                    stage_ = EnvelopeStage::Sustain;
                }
                break;
            }

            case EnvelopeStage::Sustain:
                currentValue_ = math::clamp(p.sustainLevel, static_cast<Sample>(0.0), static_cast<Sample>(1.0));
                break;

            case EnvelopeStage::Release: {
                const bool done = advanceTimer(p.releaseSec);
                const Sample shaped = applyCurve(stagePhase_, -p.curve);
                currentValue_ = releaseStartValue_ * (static_cast<Sample>(1.0) - shaped);
                if (done) {
                    currentValue_ = static_cast<Sample>(0.0);
                    stage_ = EnvelopeStage::Idle;
                }
                break;
            }
        }
        return currentValue_;
    }

    // Remplit un buffer aligné sur numSamples (utilisable directement par StereoVoice::ampEnvelopeBuffer)
    void fillBuffer(const DahdsrParams& p, Sample* alignedDest, std::size_t numSamples) noexcept {
        if (stage_ == EnvelopeStage::Idle) {
            const simd::Batch<Sample> zero(static_cast<Sample>(0.0));
            std::size_t i = 0;
            const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
            for (; i < vecEnd; i += simd::kWidth) {
                simd::store(&alignedDest[i], zero);
            }
            for (; i < numSamples; ++i) {
                alignedDest[i] = static_cast<Sample>(0.0);
            }
            return;
        }

        for (std::size_t i = 0; i < numSamples; ++i) {
            alignedDest[i] = tick(p);
        }
    }

private:
    bool advanceTimer(Sample durationSec) noexcept {
        if (durationSec <= invSampleRate_) {
            stagePhase_ = static_cast<Sample>(0.0);
            return true;
        }
        stagePhase_ += invSampleRate_ / durationSec;
        if (stagePhase_ >= static_cast<Sample>(1.0)) {
            stagePhase_ = static_cast<Sample>(0.0);
            return true;
        }
        return false;
    }

    // Courbe paramétrique dans [-1, 1] préservant exactement f(0)=0 et f(1)=1
    static Sample applyCurve(Sample t, Sample curve) noexcept {
        const Sample c = math::clamp(curve, static_cast<Sample>(-0.95), static_cast<Sample>(0.95));
        if (math::abs(c) < static_cast<Sample>(1e-4)) {
            return t;
        }
        const Sample k = c * static_cast<Sample>(4.0);
        return (std::exp(k * t) - static_cast<Sample>(1.0)) / (std::exp(k) - static_cast<Sample>(1.0));
    }

    Sample sampleRate_{ static_cast<Sample>(48000.0) };
    Sample invSampleRate_{ static_cast<Sample>(1.0 / 48000.0) };

    EnvelopeStage stage_{ EnvelopeStage::Idle };
    Sample stagePhase_{ static_cast<Sample>(0.0) };
    Sample currentValue_{ static_cast<Sample>(0.0) };
    Sample releaseStartValue_{ static_cast<Sample>(0.0) };
};

} // namespace shield::mod
