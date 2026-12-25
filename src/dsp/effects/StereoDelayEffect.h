#pragma once

#include "common/Math.h"
#include "common/Types.h"
#include "dsp/core/ParameterSmoother.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace shield::dsp {

enum class DelayMode : std::uint8_t {
    Stereo = 0, PingPong = 1, Tape = 2,
    DualPoly34 = 3, GoldenRatio = 4, Diffusion = 5
};

struct DelayParams {
    bool enabled{ false };
    DelayMode mode{ DelayMode::PingPong };
    bool tempoSync{ true };
    Sample timeMs{ 375.0f };
    std::uint8_t division{ 4 };
    Sample feedback{ 0.42f };
    Sample toneHz{ 5500.0f };
    Sample mix{ 0.35f };
    Sample modDepth{ 0.0f };
    double bpm{ 120.0 };
};

class StereoDelayEffect {
public:
    static constexpr std::size_t kMaxDelaySamples = 384000;
    static constexpr std::size_t kDiffBufLen = 1024;

    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > 0.0f) ? sampleRate : 48000.0f;
        const Sample scale = sampleRate_ / 48000.0f;
        constexpr std::array<std::size_t, 4> kBaseDiffL = { 131, 197, 283, 389 };
        constexpr std::array<std::size_t, 4> kBaseDiffR = { 149, 211, 307, 409 };
        for (std::size_t s = 0; s < 4; ++s) {
            diffLenL_[s] = std::clamp<std::size_t>(static_cast<std::size_t>(kBaseDiffL[s] * scale), 16, kDiffBufLen - 2);
            diffLenR_[s] = std::clamp<std::size_t>(static_cast<std::size_t>(kBaseDiffR[s] * scale), 16, kDiffBufLen - 2);
        }
        lineL_.assign(kMaxDelaySamples, 0.0f);
        lineR_.assign(kMaxDelaySamples, 0.0f);
        hpfCoeff_ = 1.0f - std::exp(-2.0f * 3.14159265f * 110.0f / sampleRate_);
        mixSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        feedbackSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        toneCoeffSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        modSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        modeFade_.prepare(sampleRate_, static_cast<Sample>(5.0));
        reset();
    }

    void reset() noexcept {
        std::fill(lineL_.begin(), lineL_.end(), 0.0f);
        std::fill(lineR_.begin(), lineR_.end(), 0.0f);
        for (auto& d : diffBufL_) d.fill(0.0f);
        for (auto& d : diffBufR_) d.fill(0.0f);
        diffPosL_.fill(0); diffPosR_.fill(0);
        writePos_ = 0;
        lpL_ = lpR_ = hpStateL_ = hpStateR_ = smoothedDelaySamples_ = 0.0f;
        tapeHystL_ = tapeHystR_ = tapeDispL_ = tapeDispR_ = wowPhase_ = flutterPhase_ = 0.0f;
        mixSmoother_.reset(0.0f); feedbackSmoother_.reset(0.0f);
        toneCoeffSmoother_.reset(0.5f); modSmoother_.reset(0.0f);
        modeFade_.reset(1.0f);
        activeMode_ = pendingMode_ = DelayMode::PingPong;
        hadWetSignal_ = false;
    }
    void processBlock(const DelayParams& p, Sample* outL, Sample* outR, std::size_t numSamples) noexcept {
        if (numSamples == 0 || lineL_.size() < kMaxDelaySamples || lineR_.size() < kMaxDelaySamples) return;

        mixSmoother_.setTarget(p.enabled ? math::clamp(p.mix, 0.0f, 1.0f) : 0.0f);
        pendingMode_ = p.mode;
        feedbackSmoother_.setTarget(math::clamp(p.feedback, 0.0f, 0.96f));
        modSmoother_.setTarget(math::clamp(p.modDepth, 0.0f, 1.0f));
        modeFade_.setTarget(activeMode_ == pendingMode_ ? static_cast<Sample>(1.0) : static_cast<Sample>(0.0));

        if (!p.enabled && !mixSmoother_.isSmoothing() && mixSmoother_.getCurrent() <= 1e-5f) {
            activeMode_ = pendingMode_ = p.mode;
            modeFade_.reset(1.0f);
            return;
        }
        hadWetSignal_ = true;

        const Sample cut = math::clamp(p.toneHz, 250.0f, sampleRate_ * 0.45f);
        toneCoeffSmoother_.setTarget(1.0f - std::exp(-2.0f * 3.14159265f * cut / sampleRate_));

        const Sample targetMs = p.tempoSync ? divisionToMs(p.division, p.bpm) : math::clamp(p.timeMs, 10.0f, 2000.0f);
        const Sample targetSamples = std::clamp(targetMs * 0.001f * sampleRate_, 4.0f, static_cast<Sample>(kMaxDelaySamples - 6));
        if (smoothedDelaySamples_ <= 1.0f) smoothedDelaySamples_ = targetSamples;

        const Sample wowInc = 0.55f / sampleRate_, flutterInc = 5.8f / sampleRate_;
        const Sample tapeDepthSamples = 2.6f * (sampleRate_ / 48000.0f);

        for (std::size_t i = 0; i < numSamples; ++i) {
            smoothedDelaySamples_ += 0.0015f * (targetSamples - smoothedDelaySamples_);
            Sample dL = smoothedDelaySamples_, dR = dL;

            if (activeMode_ == DelayMode::Stereo || activeMode_ == DelayMode::Diffusion) {
                dR = std::min<Sample>(static_cast<Sample>(kMaxDelaySamples - 6), dL * 1.018f);
            } else if (activeMode_ == DelayMode::DualPoly34) {
                dR = std::max<Sample>(4.0f, dL * 0.75f);
            } else if (activeMode_ == DelayMode::GoldenRatio) {
                dR = std::max<Sample>(4.0f, dL * 0.61803399f);
            }

            const Sample effMod = std::max(modSmoother_.next(), (activeMode_ == DelayMode::Tape) ? 0.35f : 0.0f);
            if (effMod > 1e-4f) {
                const Sample modL = std::sin(6.2831853f * wowPhase_) + 0.25f * std::sin(6.2831853f * flutterPhase_);
                const Sample modR = std::cos(6.2831853f * wowPhase_) + 0.25f * std::cos(6.2831853f * flutterPhase_);
                dL = std::clamp(dL + modL * tapeDepthSamples * effMod * 2.2f, 4.0f, static_cast<Sample>(kMaxDelaySamples - 6));
                dR = std::clamp(dR + modR * tapeDepthSamples * effMod * 2.2f, 4.0f, static_cast<Sample>(kMaxDelaySamples - 6));
            }
            wowPhase_ += wowInc; if (wowPhase_ >= 1.0f) wowPhase_ -= 1.0f;
            flutterPhase_ += flutterInc; if (flutterPhase_ >= 1.0f) flutterPhase_ -= 1.0f;

            const Sample tapL = readHermite(lineL_, writePos_, dL), tapR = readHermite(lineR_, writePos_, dR);
            hpStateL_ += hpfCoeff_ * (tapL - hpStateL_);
            hpStateR_ += hpfCoeff_ * (tapR - hpStateR_);

            const Sample lpG = toneCoeffSmoother_.next();
            lpL_ += lpG * ((tapL - hpStateL_) - lpL_);
            lpR_ += lpG * ((tapR - hpStateR_) - lpR_);
            Sample wetL = lpL_, wetR = lpR_;

            if (activeMode_ == DelayMode::Tape) {
                tapeHystL_ += 0.0025f * (std::abs(wetL) - tapeHystL_);
                tapeHystR_ += 0.0025f * (std::abs(wetR) - tapeHystR_);
                const Sample bL = 0.06f * std::min<Sample>(1.0f, tapeHystL_), bR = 0.06f * std::min<Sample>(1.0f, tapeHystR_);
                const Sample sL = (math::fastTanh((wetL + bL) * 1.28f) - math::fastTanh(bL * 1.28f)) * 0.86f;
                const Sample sR = (math::fastTanh((wetR + bR) * 1.28f) - math::fastTanh(bR * 1.28f)) * 0.86f;
                const Sample dispL = 0.35f * sL + tapeDispL_; tapeDispL_ = sL - 0.35f * dispL;
                const Sample dispR = 0.35f * sR + tapeDispR_; tapeDispR_ = sR - 0.35f * dispR;
                lpL_ = wetL = dispL; lpR_ = wetR = dispR;
            } else if (activeMode_ == DelayMode::Diffusion) {
                constexpr Sample kDiffG = 0.56f;
                for (std::size_t s = 0; s < 4; ++s) {
                    const Sample bL = diffBufL_[s][diffPosL_[s]], vL = wetL + kDiffG * bL;
                    diffBufL_[s][diffPosL_[s]] = vL; wetL = bL - kDiffG * vL; diffPosL_[s] = (diffPosL_[s] + 1) % diffLenL_[s];
                    const Sample bR = diffBufR_[s][diffPosR_[s]], vR = wetR + kDiffG * bR;
                    diffBufR_[s][diffPosR_[s]] = vR; wetR = bR - kDiffG * vR; diffPosR_[s] = (diffPosR_[s] + 1) % diffLenR_[s];
                }
            }

            const Sample dryL = outL[i], dryR = outR[i], fb = feedbackSmoother_.next();
            if (activeMode_ == DelayMode::PingPong) {
                lineL_[writePos_] = 0.5f * (dryL + dryR) + wetR * fb; lineR_[writePos_] = wetL * fb;
            } else if (activeMode_ == DelayMode::DualPoly34 || activeMode_ == DelayMode::GoldenRatio) {
                lineL_[writePos_] = dryL + (0.78f * wetL + 0.22f * wetR) * fb;
                lineR_[writePos_] = dryR + (0.78f * wetR + 0.22f * wetL) * fb;
            } else if (activeMode_ == DelayMode::Diffusion) {
                lineL_[writePos_] = dryL + (0.72f * wetL + 0.28f * wetR) * fb;
                lineR_[writePos_] = dryR + (0.72f * wetR + 0.28f * wetL) * fb;
            } else {
                lineL_[writePos_] = dryL + wetL * fb; lineR_[writePos_] = dryR + wetR * fb;
            }

            const Sample mix = mixSmoother_.next() * modeFade_.next();
            outL[i] = dryL + mix * (wetL - dryL);
            outR[i] = dryR + mix * (wetR - dryR);
            writePos_ = (writePos_ + 1) % kMaxDelaySamples;
        }

        if (activeMode_ != pendingMode_ && modeFade_.getCurrent() <= 1e-4f) { activeMode_ = pendingMode_; modeFade_.reset(0.0f); }
        if (!p.enabled && mixSmoother_.getCurrent() <= 1e-4f && hadWetSignal_) reset();
    }

private:
    static Sample readHermite(const std::vector<Sample>& line, std::size_t wPos, Sample dSamp) noexcept {
        const auto dInt = static_cast<std::size_t>(dSamp);
        const Sample t = dSamp - static_cast<Sample>(dInt);
        const std::size_t i0 = (wPos + kMaxDelaySamples - dInt) % kMaxDelaySamples;
        const std::size_t im1 = (i0 + 1) % kMaxDelaySamples, i1 = (i0 + kMaxDelaySamples - 1) % kMaxDelaySamples, i2 = (i0 + kMaxDelaySamples - 2) % kMaxDelaySamples;
        const Sample ym1 = line[im1], y0 = line[i0], y1 = line[i1], y2 = line[i2];
        const Sample c1 = 0.5f * (y1 - ym1), c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2, c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
        return ((c3 * t + c2) * t + c1) * t + y0;
    }

    static Sample divisionToMs(std::uint8_t div, double bpm) noexcept {
        constexpr std::array<Sample, 9> kBeats = { 4.0f, 2.0f, 1.5f, 1.0f, 0.75f, 0.5f, 0.3333333f, 0.25f, 0.125f };
        const double safeBpm = std::clamp(bpm, 20.0, 300.0);
        return static_cast<Sample>((60000.0 / safeBpm) * kBeats[std::min<std::size_t>(div, kBeats.size() - 1)]);
    }

    Sample sampleRate_{ 48000.0f }, hpfCoeff_{ 0.014f };
    std::vector<Sample> lineL_{}, lineR_{};
    std::array<std::array<Sample, kDiffBufLen>, 4> diffBufL_{}, diffBufR_{};
    std::array<std::size_t, 4> diffLenL_{}, diffLenR_{}, diffPosL_{}, diffPosR_{};
    std::size_t writePos_{ 0 };
    Sample lpL_{ 0.0f }, lpR_{ 0.0f }, hpStateL_{ 0.0f }, hpStateR_{ 0.0f }, smoothedDelaySamples_{ 0.0f };
    Sample tapeHystL_{ 0.0f }, tapeHystR_{ 0.0f }, tapeDispL_{ 0.0f }, tapeDispR_{ 0.0f }, wowPhase_{ 0.0f }, flutterPhase_{ 0.0f };
    ParameterSmoother mixSmoother_{}, feedbackSmoother_{}, toneCoeffSmoother_{}, modSmoother_{}, modeFade_{};
    DelayMode activeMode_{ DelayMode::PingPong }, pendingMode_{ DelayMode::PingPong };
    bool hadWetSignal_{ false };
};

} // namespace shield::dsp
