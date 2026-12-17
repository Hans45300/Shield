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

enum class ChorusMode : std::uint8_t { Classic2Voice = 0, Ensemble4Voice = 1, Flanger = 2 };

struct ChorusParams {
    bool enabled{ false };
    ChorusMode mode{ ChorusMode::Classic2Voice };
    Sample rateHz{ 0.65f };
    Sample depth{ 0.45f };
    Sample feedback{ 0.15f };
    Sample mix{ 0.45f };
};

class ChorusEffect {
public:
    static constexpr std::size_t kBufferSize = 4096;

    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > 0.0f) ? sampleRate : 48000.0f;
        mixSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        feedbackSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        delaySmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        spanSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        modeFade_.prepare(sampleRate_, static_cast<Sample>(5.0));
        reset();
    }

    void reset() noexcept {
        bufL_.fill(0.0f);
        bufR_.fill(0.0f);
        writePos_ = 0;
        phase_ = 0.0f;
        fbL_ = fbR_ = 0.0f;
        hadWetSignal_ = false;
        mixSmoother_.reset(0.0f);
        feedbackSmoother_.reset(0.0f);
        delaySmoother_.reset(11.0f);
        spanSmoother_.reset(0.0f);
        modeFade_.reset(1.0f);
        activeMode_ = ChorusMode::Classic2Voice;
        pendingMode_ = ChorusMode::Classic2Voice;
    }

    void processBlock(const ChorusParams& p, Sample* outL, Sample* outR, std::size_t numSamples) noexcept {
        if (numSamples == 0) {
            return;
        }

        const Sample phaseInc = math::clamp(p.rateHz, 0.02f, 15.0f) / sampleRate_;
        const bool isEnsemble = (activeMode_ == ChorusMode::Ensemble4Voice);

        mixSmoother_.setTarget(p.enabled ? math::clamp(p.mix, 0.0f, 1.0f) : 0.0f);
        pendingMode_ = p.mode;
        feedbackSmoother_.setTarget(math::clamp(p.feedback, -0.88f, 0.88f));
        delaySmoother_.setTarget(activeMode_ == ChorusMode::Flanger ? 1.8f : 11.0f);
        spanSmoother_.setTarget(
            (activeMode_ == ChorusMode::Flanger ? 1.5f : 5.5f)
            * math::clamp(p.depth, 0.0f, 1.0f));
        modeFade_.setTarget(activeMode_ == pendingMode_
            ? static_cast<Sample>(1.0)
            : static_cast<Sample>(0.0));
        if (!p.enabled
            && !mixSmoother_.isSmoothing()
            && mixSmoother_.getCurrent() <= 1e-5f) {
            activeMode_ = p.mode;
            pendingMode_ = p.mode;
            modeFade_.reset(1.0f);
            return;
        }
        hadWetSignal_ = true;

        auto readInterp = [](const std::array<Sample, kBufferSize>& buf, std::size_t wPos, Sample delaySamples) noexcept -> Sample {
            const Sample clamped = std::clamp(delaySamples, 1.0f, static_cast<Sample>(kBufferSize - 3));
            const auto dInt = static_cast<std::size_t>(clamped);
            const Sample frac = clamped - static_cast<Sample>(dInt);
            const std::size_t i0 = (wPos + kBufferSize - dInt) % kBufferSize;
            const std::size_t i1 = (i0 + kBufferSize - 1) % kBufferSize;
            return buf[i0] + frac * (buf[i1] - buf[i0]);
        };

        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample dryL = outL[i], dryR = outR[i];
            const Sample fb = feedbackSmoother_.next();
            const Sample baseDelayMs = delaySmoother_.next();
            const Sample modSpanMs = spanSmoother_.next();
            bufL_[writePos_] = dryL + fbL_ * fb;
            bufR_[writePos_] = dryR + fbR_ * fb;

            const Sample lfo1 = 0.5f + 0.5f * std::sin(2.0f * 3.14159265f * phase_);
            const Sample lfo2 = 0.5f + 0.5f * std::cos(2.0f * 3.14159265f * phase_);

            Sample wetL = readInterp(bufL_, writePos_, (baseDelayMs + lfo1 * modSpanMs) * 0.001f * sampleRate_);
            Sample wetR = readInterp(bufR_, writePos_, (baseDelayMs + lfo2 * modSpanMs) * 0.001f * sampleRate_);

            if (isEnsemble) {
                const Sample lfo3 = 0.5f + 0.5f * std::sin(2.0f * 3.14159265f * (phase_ * 1.37f + 0.25f));
                const Sample lfo4 = 0.5f + 0.5f * std::cos(2.0f * 3.14159265f * (phase_ * 1.37f + 0.75f));
                wetL = 0.5f * (wetL + readInterp(bufL_, writePos_, (baseDelayMs * 1.35f + lfo3 * modSpanMs) * 0.001f * sampleRate_));
                wetR = 0.5f * (wetR + readInterp(bufR_, writePos_, (baseDelayMs * 1.35f + lfo4 * modSpanMs) * 0.001f * sampleRate_));
            }

            fbL_ = math::fastTanh(wetL);
            fbR_ = math::fastTanh(wetR);

            const Sample mix = mixSmoother_.next() * modeFade_.next();
            outL[i] = dryL + mix * (wetL - dryL);
            outR[i] = dryR + mix * (wetR - dryR);

            writePos_ = (writePos_ + 1) % kBufferSize;
            phase_ += phaseInc;
            if (phase_ >= 1.0f) phase_ -= 1.0f;
        }

        if (activeMode_ != pendingMode_
            && modeFade_.getCurrent() <= 1e-4f) {
            activeMode_ = pendingMode_;
            modeFade_.reset(0.0f);
        }
        if (!p.enabled && mixSmoother_.getCurrent() <= 1e-4f && hadWetSignal_) {
            bufL_.fill(0.0f);
            bufR_.fill(0.0f);
            writePos_ = 0;
            fbL_ = fbR_ = 0.0f;
            hadWetSignal_ = false;
        }
    }

private:
    Sample sampleRate_{ 48000.0f };
    std::array<Sample, kBufferSize> bufL_{}, bufR_{};
    std::size_t writePos_{ 0 };
    Sample phase_{ 0.0f }, fbL_{ 0.0f }, fbR_{ 0.0f };
    ParameterSmoother mixSmoother_{};
    ParameterSmoother feedbackSmoother_{};
    ParameterSmoother delaySmoother_{};
    ParameterSmoother spanSmoother_{};
    ParameterSmoother modeFade_{};
    ChorusMode activeMode_{ ChorusMode::Classic2Voice };
    ChorusMode pendingMode_{ ChorusMode::Classic2Voice };
    bool hadWetSignal_{ false };
};

} // namespace shield::dsp
