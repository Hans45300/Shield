#pragma once

#include "common/Math.h"
#include "common/Types.h"
#include "dsp/core/ParameterSmoother.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace shield::dsp {

enum class DistortionMode : std::uint8_t {
    Tube = 0,
    Tape = 1,
    Diode = 2,
    HardClip = 3,
    Wavefold = 4,
    Bitcrush = 5
};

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

        // Filtre anti-aliasing 2 pôles à 0.42 * Fs (fonctionnant à 2x Fs)
        const Sample osRate = sampleRate_ * 2.0f;
        const Sample fc = sampleRate_ * 0.42f;
        const Sample k = std::tan(3.14159265f * fc / osRate);
        const Sample norm = 1.0f / (1.0f + 1.41421356f * k + k * k);
        aaB0_ = k * k * norm;
        aaB1_ = 2.0f * aaB0_;
        aaB2_ = aaB0_;
        aaA1_ = 2.0f * (k * k - 1.0f) * norm;
        aaA2_ = (1.0f - 1.41421356f * k + k * k) * norm;

        reset();
    }

    void reset() noexcept {
        lpL_ = lpR_ = holdL_ = holdR_ = crushPhase_ = 0.0f;
        prevInL_ = prevInR_ = 0.0f;
        aaZ1L_ = aaZ2L_ = aaZ1R_ = aaZ2R_ = 0.0f;
        tapeEnvL_ = tapeEnvR_ = 0.0f;
        mixSmoother_.reset(0.0f);
        driveSmoother_.reset(2.5f);
        toneCoeffSmoother_.reset(0.65f);
        modeFade_.reset(1.0f);
        activeMode_ = DistortionMode::Tube;
        pendingMode_ = DistortionMode::Tube;
    }

    void processBlock(const DistortionParams& p, Sample* bufL, Sample* bufR, std::size_t numSamples) noexcept {
        if (numSamples == 0) return;

        mixSmoother_.setTarget(p.enabled ? math::clamp(p.mix, 0.0f, 1.0f) : 0.0f);
        if (!p.enabled && !mixSmoother_.isSmoothing() && mixSmoother_.getCurrent() <= 1e-5f) {
            activeMode_ = p.mode;
            pendingMode_ = p.mode;
            modeFade_.reset(1.0f);
            return;
        }

        pendingMode_ = p.mode;
        modeFade_.setTarget(activeMode_ == pendingMode_ ? static_cast<Sample>(1.0) : static_cast<Sample>(0.0));
        const Sample cut = math::clamp(p.toneHz, 200.0f, sampleRate_ * 0.45f);
        toneCoeffSmoother_.setTarget(1.0f - std::exp(-2.0f * 3.14159265f * cut / sampleRate_));
        driveSmoother_.setTarget(std::max(1.0f, p.drive));

        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample drive = driveSmoother_.next();
            const Sample g = toneCoeffSmoother_.next();
            const Sample dryL = bufL[i], dryR = bufR[i];
            Sample wetL = dryL, wetR = dryR;

            if (activeMode_ == DistortionMode::Bitcrush) {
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
            } else {
                // Sur-échantillonnage 2x (étape intermédiaire + échantillon courant) + filtre anti-aliasing
                const Sample midL = 0.5f * (prevInL_ + dryL);
                const Sample midR = 0.5f * (prevInR_ + dryR);
                prevInL_ = dryL;
                prevInR_ = dryR;

                const Sample s0L = shapeSample(midL, drive, tapeEnvL_, activeMode_);
                const Sample s1L = shapeSample(dryL, drive, tapeEnvL_, activeMode_);
                (void)filterAntiAlias(s0L, aaZ1L_, aaZ2L_);
                wetL = filterAntiAlias(s1L, aaZ1L_, aaZ2L_);

                const Sample s0R = shapeSample(midR, drive, tapeEnvR_, activeMode_);
                const Sample s1R = shapeSample(dryR, drive, tapeEnvR_, activeMode_);
                (void)filterAntiAlias(s0R, aaZ1R_, aaZ2R_);
                wetR = filterAntiAlias(s1R, aaZ1R_, aaZ2R_);
            }

            lpL_ += g * (wetL - lpL_);
            lpR_ += g * (wetR - lpR_);

            const Sample mix = mixSmoother_.next();
            const Sample fade = modeFade_.next();
            bufL[i] = dryL + mix * fade * (lpL_ - dryL);
            bufR[i] = dryR + mix * fade * (lpR_ - dryR);
        }

        if (activeMode_ != pendingMode_ && modeFade_.getCurrent() <= 1e-4f) {
            activeMode_ = pendingMode_;
            modeFade_.reset(0.0f);
        }
        if (!p.enabled && mixSmoother_.getCurrent() <= 1e-4f) {
            lpL_ = lpR_ = holdL_ = holdR_ = crushPhase_ = 0.0f;
            prevInL_ = prevInR_ = aaZ1L_ = aaZ2L_ = aaZ1R_ = aaZ2R_ = tapeEnvL_ = tapeEnvR_ = 0.0f;
        }
    }

private:
    static Sample shapeSample(Sample x, Sample drive, Sample& tapeEnv, DistortionMode mode) noexcept {
        switch (mode) {
            case DistortionMode::Tape: {
                const Sample pre = x * (0.75f + 0.35f * drive);
                tapeEnv += 0.002f * (std::abs(pre) - tapeEnv);
                const Sample bias = 0.08f * std::min<Sample>(1.0f, tapeEnv);
                return (math::fastTanh(pre + bias) - math::fastTanh(bias)) * 1.12f;
            }
            case DistortionMode::Diode: {
                const Sample scaled = x * (0.6f + 0.55f * drive);
                const Sample pos = scaled >= 0.0f ? (scaled / (1.0f + 1.4f * scaled)) : (math::fastTanh(scaled * 1.8f) * 0.55f);
                return pos * 1.15f;
            }
            case DistortionMode::HardClip:
                return std::clamp(x * drive, -1.0f, 1.0f);
            case DistortionMode::Wavefold:
                return math::fastTanh(std::sin(x * drive * 1.35f) * 1.2f);
            case DistortionMode::Tube:
            default:
                return math::fastTanh(x * drive + 0.14f * x * x * drive) / (1.0f + 0.16f * std::log(drive));
        }
    }

    Sample filterAntiAlias(Sample in, Sample& z1, Sample& z2) const noexcept {
        const Sample out = aaB0_ * in + z1;
        z1 = aaB1_ * in - aaA1_ * out + z2;
        z2 = aaB2_ * in - aaA2_ * out;
        return out;
    }

    Sample sampleRate_{ 48000.0f };
    Sample lpL_{ 0.0f }, lpR_{ 0.0f }, holdL_{ 0.0f }, holdR_{ 0.0f }, crushPhase_{ 0.0f };
    Sample prevInL_{ 0.0f }, prevInR_{ 0.0f };
    Sample aaB0_{ 1.0f }, aaB1_{ 0.0f }, aaB2_{ 0.0f }, aaA1_{ 0.0f }, aaA2_{ 0.0f };
    Sample aaZ1L_{ 0.0f }, aaZ2L_{ 0.0f }, aaZ1R_{ 0.0f }, aaZ2R_{ 0.0f };
    Sample tapeEnvL_{ 0.0f }, tapeEnvR_{ 0.0f };
    ParameterSmoother mixSmoother_{}, driveSmoother_{}, toneCoeffSmoother_{}, modeFade_{};
    DistortionMode activeMode_{ DistortionMode::Tube };
    DistortionMode pendingMode_{ DistortionMode::Tube };
};

} // namespace shield::dsp

