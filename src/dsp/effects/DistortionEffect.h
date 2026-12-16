#pragma once

#include "common/Math.h"
#include "common/Types.h"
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
        reset();
    }

    void reset() noexcept {
        lpL_ = lpR_ = holdL_ = holdR_ = crushPhase_ = 0.0f;
    }

    void processBlock(const DistortionParams& p, Sample* bufL, Sample* bufR, std::size_t numSamples) noexcept {
        if (!p.enabled || p.mix <= 1e-4f || numSamples == 0) return;

        const Sample drive = std::max(1.0f, p.drive);
        const Sample mix = math::clamp(p.mix, 0.0f, 1.0f);
        const Sample cut = math::clamp(p.toneHz, 200.0f, sampleRate_ * 0.45f);
        const Sample g = 1.0f - std::exp(-2.0f * 3.14159265f * cut / sampleRate_);

        // Paramètres Bitcrush / Sample-Rate Reduction dérivés de Drive (1..20)
        const Sample crushStep = std::max(1.0f, (drive - 1.0f) * 1.4f);
        const Sample quantSteps = std::max(4.0f, 64.0f / std::sqrt(drive));

        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample dryL = bufL[i], dryR = bufR[i];
            Sample wetL = dryL, wetR = dryR;

            switch (p.mode) {
                case DistortionMode::HardClip:
                    wetL = std::clamp(dryL * drive, -1.0f, 1.0f);
                    wetR = std::clamp(dryR * drive, -1.0f, 1.0f);
                    break;
                case DistortionMode::Wavefold:
                    wetL = std::sin(dryL * drive * 1.35f);
                    wetR = std::sin(dryR * drive * 1.35f);
                    break;
                case DistortionMode::Bitcrush: {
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

            bufL[i] = dryL + mix * (lpL_ - dryL);
            bufR[i] = dryR + mix * (lpR_ - dryR);
        }
    }

private:
    Sample sampleRate_{ 48000.0f };
    Sample lpL_{ 0.0f }, lpR_{ 0.0f }, holdL_{ 0.0f }, holdR_{ 0.0f }, crushPhase_{ 0.0f };
};

} // namespace shield::dsp
