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

enum class ReverbMode : std::uint8_t { Hall = 0, Plate = 1, Shimmer = 2, Freeze = 3 };

struct ReverbParams {
    bool enabled{ false };
    ReverbMode mode{ ReverbMode::Hall };
    Sample size{ 0.62f };
    Sample preDelaySec{ 0.015f };
    Sample damping{ 0.45f };
    Sample width{ 0.90f };
    Sample mix{ 0.32f };
};

class ReverbEffect {
public:
    static constexpr std::size_t kNumChannels = 8;
    static constexpr std::size_t kMaxPreDelay = 32768;
    static constexpr std::size_t kMaxTankLen  = 16384;
    static constexpr std::size_t kDiffLen     = 1024;
    static constexpr std::size_t kPitchBufLen = 16384;

    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > 0.0f) ? sampleRate : 48000.0f;
        const Sample scale = sampleRate_ / 48000.0f;
        constexpr std::array<std::size_t, kNumChannels> kBaseLens = { 1481, 1777, 2087, 2411, 2749, 3109, 3491, 3889 };
        constexpr std::array<std::size_t, 4> kBaseDiff = { 149, 223, 337, 467 };
        for (std::size_t c = 0; c < kNumChannels; ++c) {
            tankLens_[c] = std::clamp<std::size_t>(static_cast<std::size_t>(kBaseLens[c] * scale), 128, kMaxTankLen - 64);
        }
        for (std::size_t d = 0; d < 4; ++d) {
            diffLens_[d] = std::clamp<std::size_t>(static_cast<std::size_t>(kBaseDiff[d] * scale), 16, kDiffLen - 2);
        }
        mixSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        sizeSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        preDelaySmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        dampingSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        widthSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        shimmerSmoother_.prepare(sampleRate_, static_cast<Sample>(15.0));
        freezeSmoother_.prepare(sampleRate_, static_cast<Sample>(15.0));
        reset();
    }

    void reset() noexcept {
        preLineL_.fill(0.0f);
        preLineR_.fill(0.0f);
        for (auto& t : tanks_) t.fill(0.0f);
        for (auto& d : diffL_) d.fill(0.0f);
        for (auto& d : diffR_) d.fill(0.0f);
        pitchBufL_.fill(0.0f);
        pitchBufR_.fill(0.0f);
        lpState_.fill(0.0f);
        tankPos_.fill(0);
        diffPos_.fill(0);
        prePos_ = pitchWritePos_ = 0;
        modPhase_ = pitchPhase_ = 0.0f;
        mixSmoother_.reset(0.0f);
        sizeSmoother_.reset(0.62f);
        preDelaySmoother_.reset(0.015f);
        dampingSmoother_.reset(0.45f);
        widthSmoother_.reset(0.90f);
        shimmerSmoother_.reset(0.0f);
        freezeSmoother_.reset(0.0f);
        hadWetSignal_ = false;
    }
    void processBlock(const ReverbParams& p, Sample* outL, Sample* outR, std::size_t numSamples) noexcept {
        if (numSamples == 0) return;

        mixSmoother_.setTarget(p.enabled ? math::clamp(p.mix, 0.0f, 1.0f) : 0.0f);
        sizeSmoother_.setTarget(math::clamp(p.size, 0.05f, 1.0f));
        preDelaySmoother_.setTarget(math::clamp(p.preDelaySec, 0.0f, 0.15f));
        dampingSmoother_.setTarget(math::clamp(p.damping, 0.0f, 1.0f));
        widthSmoother_.setTarget(math::clamp(p.width, 0.0f, 1.0f));
        shimmerSmoother_.setTarget(p.mode == ReverbMode::Shimmer ? 0.38f : 0.0f);
        freezeSmoother_.setTarget(p.mode == ReverbMode::Freeze ? 1.0f : 0.0f);

        if (!p.enabled && !mixSmoother_.isSmoothing() && mixSmoother_.getCurrent() <= 1e-5f) return;
        hadWetSignal_ = true;

        const bool isPlate = (p.mode == ReverbMode::Plate);
        const Sample modRateInc = (isPlate ? 0.45f : 0.75f) / sampleRate_;
        const Sample modDepthSamples = (isPlate ? 3.5f : 9.0f) * (sampleRate_ / 48000.0f);
        const Sample winSamp = std::min<Sample>(0.065f * sampleRate_, static_cast<Sample>(kPitchBufLen - 4));
        const Sample pitchInc = 1.0f / std::max<Sample>(64.0f, winSamp);

        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample mix = mixSmoother_.next();
            const Sample sz = sizeSmoother_.next();
            const Sample freeze = freezeSmoother_.next();
            const Sample shimAmt = shimmerSmoother_.next();
            const Sample baseFb = isPlate ? (0.68f + sz * 0.27f) : (0.74f + sz * 0.245f);
            const Sample fbGain = baseFb + freeze * (0.9995f - baseFb);
            const Sample rawDamp = dampingSmoother_.next() * (1.0f - freeze);
            const Sample dampG = (isPlate ? 0.28f : 0.15f) + (1.0f - rawDamp) * 0.70f;
            const Sample width = widthSmoother_.next();

            const Sample preDelaySamp = std::clamp(preDelaySmoother_.next() * sampleRate_, 1.0f, static_cast<Sample>(kMaxPreDelay - 3));
            const auto preInt = static_cast<std::size_t>(preDelaySamp);
            const Sample preFrac = preDelaySamp - static_cast<Sample>(preInt);
            const Sample dryL = outL[i], dryR = outR[i];
            preLineL_[prePos_] = dryL;
            preLineR_[prePos_] = dryR;
            const std::size_t rPre0 = (prePos_ + kMaxPreDelay - preInt) % kMaxPreDelay;
            const std::size_t rPre1 = (rPre0 + kMaxPreDelay - 1) % kMaxPreDelay;
            const Sample tapPreL = preLineL_[rPre0] + preFrac * (preLineL_[rPre1] - preLineL_[rPre0]);
            const Sample tapPreR = preLineR_[rPre0] + preFrac * (preLineR_[rPre1] - preLineR_[rPre0]);
            Sample inL = tapPreL * (1.0f - freeze);
            Sample inR = tapPreR * (1.0f - freeze);
            prePos_ = (prePos_ + 1) % kMaxPreDelay;

            const Sample diffG = isPlate ? 0.62f : 0.48f;
            for (std::size_t s = 0; s < 4; ++s) {
                const Sample bufL = diffL_[s][diffPos_[s]], bufR = diffR_[s][diffPos_[s]];
                const Sample vL = inL + diffG * bufL, vR = inR + diffG * bufR;
                diffL_[s][diffPos_[s]] = vL; diffR_[s][diffPos_[s]] = vR;
                inL = bufL - diffG * vL;     inR = bufR - diffG * vR;
                diffPos_[s] = (diffPos_[s] + 1) % diffLens_[s];
            }

            std::array<Sample, kNumChannels> d{};
            Sample sum = 0.0f;
            for (std::size_t c = 0; c < kNumChannels; ++c) {
                const std::size_t len = tankLens_[c];
                const Sample lfo = std::sin(6.2831853f * (modPhase_ + static_cast<Sample>(c) * 0.125f));
                const Sample centerDelay = static_cast<Sample>(len) - modDepthSamples - 6.0f;
                const Sample delaySamp = std::clamp(centerDelay + lfo * modDepthSamples, 2.0f, static_cast<Sample>(len - 3));
                const auto dInt = static_cast<std::size_t>(delaySamp);
                const Sample frac = delaySamp - static_cast<Sample>(dInt);
                const std::size_t r0 = (tankPos_[c] + len - dInt) % len;
                const std::size_t r1 = (r0 + len - 1) % len;
                const Sample raw = tanks_[c][r0] + frac * (tanks_[c][r1] - tanks_[c][r0]);
                lpState_[c] += dampG * (raw - lpState_[c]);
                d[c] = lpState_[c];
                sum += d[c];
            }

            const Sample wetL = 0.35f * (d[0] + d[2] - d[4] + d[6]);
            const Sample wetR = 0.35f * (d[1] - d[3] + d[5] + d[7]);

            pitchBufL_[pitchWritePos_] = wetL;
            pitchBufR_[pitchWritePos_] = wetR;
            const Sample pB = (pitchPhase_ >= 0.5f) ? (pitchPhase_ - 0.5f) : (pitchPhase_ + 0.5f);
            const Sample wA = 0.5f - 0.5f * std::cos(6.2831853f * pitchPhase_);
            const Sample wB = 1.0f - wA;
            const Sample shimL = readPitch(pitchBufL_, pitchWritePos_, (1.0f - pitchPhase_) * winSamp) * wA
                               + readPitch(pitchBufL_, pitchWritePos_, (1.0f - pB) * winSamp) * wB;
            const Sample shimR = readPitch(pitchBufR_, pitchWritePos_, (1.0f - pitchPhase_) * winSamp) * wA
                               + readPitch(pitchBufR_, pitchWritePos_, (1.0f - pB) * winSamp) * wB;
            pitchWritePos_ = (pitchWritePos_ + 1) % kPitchBufLen;
            pitchPhase_ += pitchInc; if (pitchPhase_ >= 1.0f) pitchPhase_ -= 1.0f;

            const Sample householder = sum * (2.0f / static_cast<Sample>(kNumChannels));
            for (std::size_t c = 0; c < kNumChannels; ++c) {
                const bool isLeft = ((c & 1) == 0);
                const Sample inj = (isLeft ? (inL + shimL * shimAmt) : (inR + shimR * shimAmt)) * 0.35f;
                tanks_[c][tankPos_[c]] = math::fastTanh((inj + (d[c] - householder) * fbGain) * 0.85f) * (1.0f / 0.85f);
                tankPos_[c] = (tankPos_[c] + 1) % tankLens_[c];
            }

            modPhase_ += modRateInc; if (modPhase_ >= 1.0f) modPhase_ -= 1.0f;
            const Sample mid  = 0.5f * (wetL + wetR);
            const Sample side = 0.5f * (wetL - wetR) * width;
            outL[i] = dryL + mix * ((mid + side) - dryL);
            outR[i] = dryR + mix * ((mid - side) - dryR);
        }

        if (!p.enabled && mixSmoother_.getCurrent() <= 1e-4f && hadWetSignal_) {
            reset();
        }
    }

private:
    static Sample readPitch(const std::array<Sample, kPitchBufLen>& b, std::size_t w, Sample d) noexcept {
        const Sample clamped = std::clamp(d, 1.0f, static_cast<Sample>(kPitchBufLen - 3));
        const auto i = static_cast<std::size_t>(clamped);
        const Sample f = clamped - static_cast<Sample>(i);
        const std::size_t p0 = (w + kPitchBufLen - i) % kPitchBufLen;
        const std::size_t p1 = (p0 + kPitchBufLen - 1) % kPitchBufLen;
        return b[p0] + f * (b[p1] - b[p0]);
    }

    Sample sampleRate_{ 48000.0f };
    std::array<Sample, kMaxPreDelay> preLineL_{}, preLineR_{};
    std::array<std::array<Sample, kMaxTankLen>, kNumChannels> tanks_{};
    std::array<std::array<Sample, kDiffLen>, 4> diffL_{}, diffR_{};
    std::array<Sample, kPitchBufLen> pitchBufL_{}, pitchBufR_{};
    std::array<std::size_t, kNumChannels> tankLens_{}, tankPos_{};
    std::array<std::size_t, 4> diffLens_{}, diffPos_{};
    std::array<Sample, kNumChannels> lpState_{};
    std::size_t prePos_{ 0 }, pitchWritePos_{ 0 };
    Sample modPhase_{ 0.0f }, pitchPhase_{ 0.0f };
    ParameterSmoother mixSmoother_{}, sizeSmoother_{}, preDelaySmoother_{}, dampingSmoother_{}, widthSmoother_{}, shimmerSmoother_{}, freezeSmoother_{};
    bool hadWetSignal_{ false };
};

} // namespace shield::dsp
