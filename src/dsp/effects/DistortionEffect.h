#pragma once

#include "common/Math.h"
#include "common/Types.h"
#include "dsp/core/ParameterSmoother.h"
#include <algorithm>
#include <array>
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
    Bitcrush = 5,
    Fuzz = 6,
    Rectify = 7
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
        preHpCoeff_ = 1.0f - std::exp(-2.0f * 3.14159265f * 65.0f / sampleRate_);
        mixSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        driveSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        toneCoeffSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        modeFade_.prepare(sampleRate_, static_cast<Sample>(5.0));

        // Cascade Butterworth 4 pôles (2 biquads) à 0.42 * Fs fonctionnant à 4x Fs
        const Sample osRate = sampleRate_ * 4.0f;
        const Sample fc = sampleRate_ * 0.42f;
        const Sample k = std::tan(3.14159265f * fc / osRate);
        constexpr std::array<Sample, 2> kQ = { 0.54119610f, 1.30656296f };
        for (std::size_t s = 0; s < 2; ++s) {
            const Sample norm = 1.0f / (1.0f + k / kQ[s] + k * k);
            aaB0_[s] = k * k * norm;
            aaB1_[s] = 2.0f * aaB0_[s];
            aaB2_[s] = aaB0_[s];
            aaA1_[s] = 2.0f * (k * k - 1.0f) * norm;
            aaA2_[s] = (1.0f - k / kQ[s] + k * k) * norm;
        }
        reset();
    }

    void reset() noexcept {
        lpL_ = lpR_ = preHpL_ = preHpR_ = holdL_ = holdR_ = crushPhase_ = 0.0f;
        prevInL_ = prevInR_ = 0.0f;
        aaZ1L_.fill(0.0f); aaZ2L_.fill(0.0f);
        aaZ1R_.fill(0.0f); aaZ2R_.fill(0.0f);
        envL_ = envR_ = 0.0f;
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
                preHpL_ += preHpCoeff_ * (dryL - preHpL_);
                preHpR_ += preHpCoeff_ * (dryR - preHpR_);
                const Sample srcL = dryL - preHpL_;
                const Sample srcR = dryR - preHpR_;

                for (int os = 1; os <= 4; ++os) {
                    const Sample t = static_cast<Sample>(os) * 0.25f;
                    const Sample xL = prevInL_ + t * (srcL - prevInL_);
                    const Sample xR = prevInR_ + t * (srcR - prevInR_);
                    const Sample sL = shapeSample(xL, drive, envL_, activeMode_);
                    const Sample sR = shapeSample(xR, drive, envR_, activeMode_);
                    const Sample fL = filterAntiAlias(sL, aaZ1L_, aaZ2L_);
                    const Sample fR = filterAntiAlias(sR, aaZ1R_, aaZ2R_);
                    if (os == 4) { wetL = fL; wetR = fR; }
                }
                prevInL_ = srcL;
                prevInR_ = srcR;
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
            lpL_ = lpR_ = preHpL_ = preHpR_ = holdL_ = holdR_ = crushPhase_ = 0.0f;
            prevInL_ = prevInR_ = envL_ = envR_ = 0.0f;
            aaZ1L_.fill(0.0f); aaZ2L_.fill(0.0f);
            aaZ1R_.fill(0.0f); aaZ2R_.fill(0.0f);
        }
    }

private:
    static Sample shapeSample(Sample x, Sample drive, Sample& env, DistortionMode mode) noexcept {
        switch (mode) {
            case DistortionMode::Tape: {
                const Sample pre = x * (0.75f + 0.35f * drive);
                env += 0.001f * (std::abs(pre) - env);
                const Sample bias = 0.08f * std::min<Sample>(1.0f, env);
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
            case DistortionMode::Fuzz: {
                const Sample pre = x * (1.2f + 0.85f * drive);
                env += 0.0008f * (std::abs(pre) - env);
                const Sample sag = 0.14f * std::min<Sample>(1.0f, env);
                const Sample gated = (std::abs(pre) < 0.02f) ? 0.0f : pre;
                const Sample asym = (gated >= 0.0f) ? math::fastTanh((gated + sag) * 1.6f)
                                                    : math::fastTanh((gated - sag * 0.5f) * 2.2f) * 0.82f;
                return asym * 1.05f;
            }
            case DistortionMode::Rectify: {
                const Sample blend = std::clamp((drive - 1.0f) / 11.0f, 0.0f, 1.0f);
                const Sample rect = std::abs(x) * 2.0f - std::abs(x) * 0.5f;
                const Sample mixed = x + blend * (rect - x);
                return math::fastTanh(mixed * (1.0f + 0.25f * drive));
            }
            case DistortionMode::Tube:
            default:
                return math::fastTanh(x * drive + 0.14f * x * x * drive) / (1.0f + 0.16f * std::log(drive));
        }
    }

    Sample filterAntiAlias(Sample in, std::array<Sample, 2>& z1, std::array<Sample, 2>& z2) const noexcept {
        Sample sig = in;
        for (std::size_t s = 0; s < 2; ++s) {
            const Sample out = aaB0_[s] * sig + z1[s];
            z1[s] = aaB1_[s] * sig - aaA1_[s] * out + z2[s];
            z2[s] = aaB2_[s] * sig - aaA2_[s] * out;
            sig = out;
        }
        return sig;
    }

    Sample sampleRate_{ 48000.0f }, preHpCoeff_{ 0.008f };
    Sample lpL_{ 0.0f }, lpR_{ 0.0f }, preHpL_{ 0.0f }, preHpR_{ 0.0f };
    Sample holdL_{ 0.0f }, holdR_{ 0.0f }, crushPhase_{ 0.0f };
    Sample prevInL_{ 0.0f }, prevInR_{ 0.0f };
    std::array<Sample, 2> aaB0_{}, aaB1_{}, aaB2_{}, aaA1_{}, aaA2_{};
    std::array<Sample, 2> aaZ1L_{}, aaZ2L_{}, aaZ1R_{}, aaZ2R_{};
    Sample envL_{ 0.0f }, envR_{ 0.0f };
    ParameterSmoother mixSmoother_{}, driveSmoother_{}, toneCoeffSmoother_{}, modeFade_{};
    DistortionMode activeMode_{ DistortionMode::Tube };
    DistortionMode pendingMode_{ DistortionMode::Tube };
};

} // namespace shield::dsp

