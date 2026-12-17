#pragma once

#include "common/Math.h"
#include "common/Types.h"
#include "dsp/core/ParameterSmoother.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace shield::dsp {

enum class DistortionMode : std::uint8_t { Tube = 0, HardClip = 1, Wavefold = 2, Bitcrush = 3 };

struct DistortionParams {
    bool enabled{ false };
    DistortionMode mode{ DistortionMode::Tube };
    Sample drive{ 2.5f };
    Sample toneHz{ 8500.0f };
    Sample mix{ 0.5f };
};

class DistortionEffect {
public:
    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > 0.0f) ? sampleRate : 48000.0f;
        mixSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        driveSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        toneCoeffSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        modeFade_.prepare(sampleRate_, static_cast<Sample>(5.0));
        reset();
    }

    void reset() noexcept {
        lpL_ = lpR_ = holdL_ = holdR_ = crushPhase_ = 0.0f;
        mixSmoother_.reset(0.0f);
        driveSmoother_.reset(2.5f);
        toneCoeffSmoother_.reset(0.65f);
        modeFade_.reset(1.0f);
        activeMode_ = DistortionMode::Tube;
        pendingMode_ = DistortionMode::Tube;
    }

    void processBlock(const DistortionParams& p, Sample* bufL, Sample* bufR, std::size_t numSamples) noexcept {
        if (numSamples == 0) {
            return;
        }

        mixSmoother_.setTarget(p.enabled
            ? math::clamp(p.mix, 0.0f, 1.0f)
            : 0.0f);
        if (!p.enabled
            && !mixSmoother_.isSmoothing()
            && mixSmoother_.getCurrent() <= 1e-5f) {
            activeMode_ = p.mode;
            pendingMode_ = p.mode;
            modeFade_.reset(1.0f);
            return;
        }
        pendingMode_ = p.mode;
        modeFade_.setTarget(activeMode_ == pendingMode_
            ? static_cast<Sample>(1.0)
            : static_cast<Sample>(0.0));
        const Sample cut = math::clamp(p.toneHz, 200.0f, sampleRate_ * 0.45f);
        const Sample targetToneCoeff =
            1.0f - std::exp(-2.0f * 3.14159265f * cut / sampleRate_);
        driveSmoother_.setTarget(std::max(1.0f, p.drive));
        toneCoeffSmoother_.setTarget(targetToneCoeff);

        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample drive = driveSmoother_.next();
            const Sample g = toneCoeffSmoother_.next();
            const Sample dryL = bufL[i], dryR = bufR[i];
            Sample wetL = dryL, wetR = dryR;

            switch (activeMode_) {
                case DistortionMode::HardClip:
                    wetL = std::clamp(dryL * drive, -1.0f, 1.0f);
                    wetR = std::clamp(dryR * drive, -1.0f, 1.0f);
                    break;
                case DistortionMode::Wavefold:
                    wetL = std::sin(dryL * drive * 1.35f);
                    wetR = std::sin(dryR * drive * 1.35f);
                    break;
                case DistortionMode::Bitcrush: {
                    const Sample crushStep = std::max(1.0f, (drive - 1.0f) * 1.4f);
                    const Sample quantSteps = std::max(4.0f, 64.0f / std::sqrt(drive));
                    crushPhase_ += 1.0f;
                    if (crushPhase_ >= crushStep) {
                        crushPhase_ -= crushStep;
                        holdL_ = std::round(std::clamp(dryL, -1.0f, 1.0f) * quantSteps) / quantSteps;
                        holdR_ = std::round(std::clamp(dryR, -1.0f, 1.0f) * quantSteps) / quantSteps;
                    }
                    wetL = holdL_;
                    wetR = holdR_;
                    break;
                }
                case DistortionMode::Tube:
                default:
                    wetL = math::fastTanh(dryL * drive + 0.12f * dryL * dryL * drive) / (1.0f + 0.15f * std::log(drive));
                    wetR = math::fastTanh(dryR * drive + 0.12f * dryR * dryR * drive) / (1.0f + 0.15f * std::log(drive));
                    break;
            }

            lpL_ += g * (wetL - lpL_);
            lpR_ += g * (wetR - lpR_);

            const Sample mix = mixSmoother_.next();
            const Sample modeFade = modeFade_.next();
            bufL[i] = dryL + mix * modeFade * (lpL_ - dryL);
            bufR[i] = dryR + mix * modeFade * (lpR_ - dryR);
        }

        if (activeMode_ != pendingMode_
            && modeFade_.getCurrent() <= 1e-4f) {
            activeMode_ = pendingMode_;
            modeFade_.reset(0.0f);
        }
        if (!p.enabled && mixSmoother_.getCurrent() <= 1e-4f) {
            lpL_ = lpR_ = holdL_ = holdR_ = crushPhase_ = 0.0f;
        }
    }

private:
    Sample sampleRate_{ 48000.0f };
    Sample lpL_{ 0.0f }, lpR_{ 0.0f }, holdL_{ 0.0f }, holdR_{ 0.0f }, crushPhase_{ 0.0f };
    ParameterSmoother mixSmoother_{};
    ParameterSmoother driveSmoother_{};
    ParameterSmoother toneCoeffSmoother_{};
    ParameterSmoother modeFade_{};
    DistortionMode activeMode_{ DistortionMode::Tube };
    DistortionMode pendingMode_{ DistortionMode::Tube };
};

} // namespace shield::dsp
