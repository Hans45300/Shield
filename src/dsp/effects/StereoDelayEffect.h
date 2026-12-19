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

enum class DelayMode : std::uint8_t {
    Stereo = 0,
    PingPong = 1,
    Tape = 2,
    DualPoly34 = 3,
    GoldenRatio = 4
};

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
        hpfCoeff_ = 1.0f - std::exp(-2.0f * 3.14159265f * 110.0f / sampleRate_);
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
        lpL_ = lpR_ = hpStateL_ = hpStateR_ = smoothedDelaySamples_ = 0.0f;
        wowPhase_ = flutterPhase_ = 0.0f;
        mixSmoother_.reset(0.0f);
        feedbackSmoother_.reset(0.0f);
        toneCoeffSmoother_.reset(0.5f);
        modeFade_.reset(1.0f);
        activeMode_ = DelayMode::PingPong;
        pendingMode_ = DelayMode::PingPong;
        hadWetSignal_ = false;
    }
    void processBlock(const DelayParams& p, Sample* outL, Sample* outR, std::size_t numSamples) noexcept {
        if (numSamples == 0) return;

        mixSmoother_.setTarget(p.enabled ? math::clamp(p.mix, 0.0f, 1.0f) : 0.0f);
        pendingMode_ = p.mode;
        feedbackSmoother_.setTarget(math::clamp(p.feedback, 0.0f, 0.96f));
        modeFade_.setTarget(activeMode_ == pendingMode_ ? static_cast<Sample>(1.0) : static_cast<Sample>(0.0));

        if (!p.enabled && !mixSmoother_.isSmoothing() && mixSmoother_.getCurrent() <= 1e-5f) {
            activeMode_ = p.mode;
            pendingMode_ = p.mode;
            modeFade_.reset(1.0f);
            return;
        }
        hadWetSignal_ = true;

        const Sample cut = math::clamp(p.toneHz, 250.0f, sampleRate_ * 0.45f);
        toneCoeffSmoother_.setTarget(1.0f - std::exp(-2.0f * 3.14159265f * cut / sampleRate_));

        const Sample targetMs = p.tempoSync ? divisionToMs(p.division, p.bpm) : math::clamp(p.timeMs, 10.0f, 2000.0f);
        const Sample targetSamples = std::clamp(targetMs * 0.001f * sampleRate_, 4.0f, static_cast<Sample>(kMaxDelaySamples - 6));
        if (smoothedDelaySamples_ <= 1.0f) smoothedDelaySamples_ = targetSamples;

        const Sample wowInc = 0.55f / sampleRate_;
        const Sample flutterInc = 5.8f / sampleRate_;
        const Sample tapeDepthSamples = 2.6f * (sampleRate_ / 48000.0f);

        for (std::size_t i = 0; i < numSamples; ++i) {
            smoothedDelaySamples_ += 0.0015f * (targetSamples - smoothedDelaySamples_);
            Sample dL = smoothedDelaySamples_;
            Sample dR = dL;

            if (activeMode_ == DelayMode::Stereo) {
                dR = std::min<Sample>(static_cast<Sample>(kMaxDelaySamples - 6), dL * 1.018f);
            } else if (activeMode_ == DelayMode::DualPoly34) {
                dR = std::max<Sample>(4.0f, dL * 0.75f);
            } else if (activeMode_ == DelayMode::GoldenRatio) {
                dR = std::max<Sample>(4.0f, dL * 0.61803399f);
            } else if (activeMode_ == DelayMode::Tape) {
                const Sample modL = std::sin(6.2831853f * wowPhase_) + 0.25f * std::sin(6.2831853f * flutterPhase_);
                const Sample modR = std::cos(6.2831853f * wowPhase_) + 0.25f * std::cos(6.2831853f * flutterPhase_);
                dL = std::clamp(dL + modL * tapeDepthSamples, 4.0f, static_cast<Sample>(kMaxDelaySamples - 6));
                dR = std::clamp(dR + modR * tapeDepthSamples, 4.0f, static_cast<Sample>(kMaxDelaySamples - 6));
            }
            wowPhase_ += wowInc; if (wowPhase_ >= 1.0f) wowPhase_ -= 1.0f;
            flutterPhase_ += flutterInc; if (flutterPhase_ >= 1.0f) flutterPhase_ -= 1.0f;

            const Sample tapL = readHermite(lineL_, writePos_, dL);
            const Sample tapR = readHermite(lineR_, writePos_, dR);

            // Filtre passe-haut anti-boue (110 Hz) + passe-bas Tone dans la boucle
            hpStateL_ += hpfCoeff_ * (tapL - hpStateL_);
            hpStateR_ += hpfCoeff_ * (tapR - hpStateR_);
            const Sample cleanL = tapL - hpStateL_;
            const Sample cleanR = tapR - hpStateR_;

            const Sample lpG = toneCoeffSmoother_.next();
            lpL_ += lpG * (cleanL - lpL_);
            lpR_ += lpG * (cleanR - lpR_);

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
            } else if (activeMode_ == DelayMode::DualPoly34 || activeMode_ == DelayMode::GoldenRatio) {
                lineL_[writePos_] = dryL + (0.78f * lpL_ + 0.22f * lpR_) * fb;
                lineR_[writePos_] = dryR + (0.78f * lpR_ + 0.22f * lpL_) * fb;
            } else {
                lineL_[writePos_] = dryL + lpL_ * fb;
                lineR_[writePos_] = dryR + lpR_ * fb;
            }

            const Sample mix = mixSmoother_.next() * modeFade_.next();
            outL[i] = dryL + mix * (lpL_ - dryL);
            outR[i] = dryR + mix * (lpR_ - dryR);
            writePos_ = (writePos_ + 1) % kMaxDelaySamples;
        }

        if (activeMode_ != pendingMode_ && modeFade_.getCurrent() <= 1e-4f) {
            activeMode_ = pendingMode_;
            modeFade_.reset(0.0f);
        }
        if (!p.enabled && mixSmoother_.getCurrent() <= 1e-4f && hadWetSignal_) {
            reset();
        }
    }

private:
    static Sample readHermite(const std::array<Sample, kMaxDelaySamples>& line, std::size_t wPos, Sample dSamp) noexcept {
        const auto dInt = static_cast<std::size_t>(dSamp);
        const Sample t = dSamp - static_cast<Sample>(dInt);
        const std::size_t i0 = (wPos + kMaxDelaySamples - dInt) % kMaxDelaySamples;
        const std::size_t im1 = (i0 + 1) % kMaxDelaySamples;
        const std::size_t i1 = (i0 + kMaxDelaySamples - 1) % kMaxDelaySamples;
        const std::size_t i2 = (i0 + kMaxDelaySamples - 2) % kMaxDelaySamples;
        const Sample ym1 = line[im1], y0 = line[i0], y1 = line[i1], y2 = line[i2];
        const Sample c1 = 0.5f * (y1 - ym1);
        const Sample c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
        const Sample c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
        return ((c3 * t + c2) * t + c1) * t + y0;
    }

    static Sample divisionToMs(std::uint8_t div, double bpm) noexcept {
        constexpr std::array<Sample, 9> kBeats = { 4.0f, 2.0f, 1.5f, 1.0f, 0.75f, 0.5f, 0.3333333f, 0.25f, 0.125f };
        const double safeBpm = std::clamp(bpm, 20.0, 300.0);
        const Sample beats = kBeats[std::min<std::size_t>(div, kBeats.size() - 1)];
        return static_cast<Sample>((60000.0 / safeBpm) * beats);
    }

    Sample sampleRate_{ 48000.0f }, hpfCoeff_{ 0.014f };
    std::array<Sample, kMaxDelaySamples> lineL_{}, lineR_{};
    std::size_t writePos_{ 0 };
    Sample lpL_{ 0.0f }, lpR_{ 0.0f }, hpStateL_{ 0.0f }, hpStateR_{ 0.0f }, smoothedDelaySamples_{ 0.0f };
    Sample wowPhase_{ 0.0f }, flutterPhase_{ 0.0f };
    ParameterSmoother mixSmoother_{}, feedbackSmoother_{}, toneCoeffSmoother_{}, modeFade_{};
    DelayMode activeMode_{ DelayMode::PingPong };
    DelayMode pendingMode_{ DelayMode::PingPong };
    bool hadWetSignal_{ false };
};

} // namespace shield::dsp
