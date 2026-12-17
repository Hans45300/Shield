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

enum class DelayMode : std::uint8_t { Stereo = 0, PingPong = 1, Tape = 2 };

struct DelayParams {
    bool enabled{ false };
    DelayMode mode{ DelayMode::PingPong };
    bool tempoSync{ true };
    Sample timeMs{ 375.0f };
    std::uint8_t division{ 4 }; // 0:1/1, 1:1/2, 2:1/4., 3:1/4, 4:1/8., 5:1/8, 6:1/8T, 7:1/16, 8:1/32
    Sample feedback{ 0.42f };
    Sample toneHz{ 5500.0f };
    Sample mix{ 0.35f };
    double bpm{ 120.0 };
};

class StereoDelayEffect {
public:
    static constexpr std::size_t kMaxDelaySamples = 384000; // 2 s jusqu'à 192 kHz

    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > 0.0f) ? sampleRate : 48000.0f;
        mixSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        feedbackSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        toneCoeffSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        modeFade_.prepare(sampleRate_, static_cast<Sample>(5.0));
        reset();
    }

    void reset() noexcept {
        lineL_.fill(0.0f);
        lineR_.fill(0.0f);
        writePos_ = 0;
        lpL_ = lpR_ = smoothedDelaySamples_ = 0.0f;
        mixSmoother_.reset(0.0f);
        feedbackSmoother_.reset(0.0f);
        toneCoeffSmoother_.reset(0.5f);
        modeFade_.reset(1.0f);
        activeMode_ = DelayMode::PingPong;
        pendingMode_ = DelayMode::PingPong;
        hadWetSignal_ = false;
    }

    void processBlock(const DelayParams& p, Sample* outL, Sample* outR, std::size_t numSamples) noexcept {
        if (numSamples == 0) {
            return;
        }

        mixSmoother_.setTarget(p.enabled
            ? math::clamp(p.mix, 0.0f, 1.0f)
            : 0.0f);
        pendingMode_ = p.mode;
        feedbackSmoother_.setTarget(
            math::clamp(p.feedback, 0.0f, 0.96f));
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
        const Sample cut = math::clamp(p.toneHz, 250.0f, sampleRate_ * 0.45f);
        const Sample targetToneCoeff =
            1.0f - std::exp(-2.0f * 3.14159265f * cut / sampleRate_);
        toneCoeffSmoother_.setTarget(targetToneCoeff);

        const Sample targetMs = p.tempoSync ? divisionToMs(p.division, p.bpm) : math::clamp(p.timeMs, 10.0f, 2000.0f);
        const Sample targetSamples = std::clamp(targetMs * 0.001f * sampleRate_, 4.0f, static_cast<Sample>(kMaxDelaySamples - 4));
        if (smoothedDelaySamples_ <= 1.0f) smoothedDelaySamples_ = targetSamples;

        auto readLine = [](const std::array<Sample, kMaxDelaySamples>& line, std::size_t wPos, Sample dSamp) noexcept -> Sample {
            const auto dInt = static_cast<std::size_t>(dSamp);
            const Sample frac = dSamp - static_cast<Sample>(dInt);
            const std::size_t i0 = (wPos + kMaxDelaySamples - dInt) % kMaxDelaySamples;
            const std::size_t i1 = (i0 + kMaxDelaySamples - 1) % kMaxDelaySamples;
            return line[i0] + frac * (line[i1] - line[i0]);
        };

        for (std::size_t i = 0; i < numSamples; ++i) {
            smoothedDelaySamples_ += 0.0015f * (targetSamples - smoothedDelaySamples_);
            const Sample dL = smoothedDelaySamples_;
            const Sample dR = (activeMode_ == DelayMode::Stereo) ? std::min<Sample>(kMaxDelaySamples - 4, dL * 1.018f) : dL;

            Sample tapL = readLine(lineL_, writePos_, dL);
            Sample tapR = readLine(lineR_, writePos_, dR);

            const Sample lpG = toneCoeffSmoother_.next();
            lpL_ += lpG * (tapL - lpL_);
            lpR_ += lpG * (tapR - lpR_);
            if (activeMode_ == DelayMode::Tape) {
                lpL_ = math::fastTanh(lpL_ * 1.25f) * 0.88f;
                lpR_ = math::fastTanh(lpR_ * 1.25f) * 0.88f;
            }

            const Sample dryL = outL[i], dryR = outR[i];
            const Sample fb = feedbackSmoother_.next();
            if (activeMode_ == DelayMode::PingPong) {
                const Sample monoIn = 0.5f * (dryL + dryR);
                lineL_[writePos_] = monoIn + lpR_ * fb;
                lineR_[writePos_] = lpL_ * fb;
            } else {
                lineL_[writePos_] = dryL + lpL_ * fb;
                lineR_[writePos_] = dryR + lpR_ * fb;
            }

            const Sample mix = mixSmoother_.next() * modeFade_.next();
            outL[i] = dryL + mix * (lpL_ - dryL);
            outR[i] = dryR + mix * (lpR_ - dryR);
            writePos_ = (writePos_ + 1) % kMaxDelaySamples;
        }

        if (activeMode_ != pendingMode_
            && modeFade_.getCurrent() <= 1e-4f) {
            activeMode_ = pendingMode_;
            modeFade_.reset(0.0f);
        }
        if (!p.enabled && mixSmoother_.getCurrent() <= 1e-4f && hadWetSignal_) {
            lineL_.fill(0.0f);
            lineR_.fill(0.0f);
            writePos_ = 0;
            lpL_ = lpR_ = smoothedDelaySamples_ = 0.0f;
            hadWetSignal_ = false;
        }
    }

private:
    static Sample divisionToMs(std::uint8_t div, double bpm) noexcept {
        constexpr std::array<Sample, 9> kBeats = { 4.0f, 2.0f, 1.5f, 1.0f, 0.75f, 0.5f, 0.3333333f, 0.25f, 0.125f };
        const double safeBpm = std::clamp(bpm, 20.0, 300.0);
        const Sample beats = kBeats[std::min<std::size_t>(div, kBeats.size() - 1)];
        return static_cast<Sample>((60000.0 / safeBpm) * beats);
    }

    Sample sampleRate_{ 48000.0f };
    std::array<Sample, kMaxDelaySamples> lineL_{}, lineR_{};
    std::size_t writePos_{ 0 };
    Sample lpL_{ 0.0f }, lpR_{ 0.0f }, smoothedDelaySamples_{ 0.0f };
    ParameterSmoother mixSmoother_{};
    ParameterSmoother feedbackSmoother_{};
    ParameterSmoother toneCoeffSmoother_{};
    ParameterSmoother modeFade_{};
    DelayMode activeMode_{ DelayMode::PingPong };
    DelayMode pendingMode_{ DelayMode::PingPong };
    bool hadWetSignal_{ false };
};

} // namespace shield::dsp
