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

enum class ReverbMode : std::uint8_t {
    Hall = 0, Plate = 1, Shimmer = 2,
    Freeze = 3, Cathedral = 4, Bloom = 5
};

struct ReverbParams {
    bool enabled{ false };
    ReverbMode mode{ ReverbMode::Hall };
    Sample size{ 0.62f };
    Sample preDelaySec{ 0.015f };
    Sample damping{ 0.45f };
    Sample width{ 0.90f };
    Sample mix{ 0.32f };
    Sample lowCutHz{ 85.0f };
};

class ReverbEffect {
public:
    static constexpr std::size_t kNumChannels = 8;
    static constexpr std::size_t kMaxPreDelay = 32768;
    static constexpr std::size_t kMaxTankLen  = 16384;
    static constexpr std::size_t kDiffLen     = 2048;
    static constexpr std::size_t kPitchBufLen = 16384;

    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > 0.0f) ? sampleRate : 48000.0f;
        const Sample scale = sampleRate_ / 48000.0f;
        constexpr std::array<std::size_t, kNumChannels> kBaseLens = { 1481, 1777, 2087, 2411, 2749, 3109, 3491, 3889 };
        constexpr std::array<std::size_t, 4> kBaseDiff = { 149, 223, 337, 467 };
        for (std::size_t c = 0; c < kNumChannels; ++c) {
            baseTankLens_[c] = std::clamp<std::size_t>(static_cast<std::size_t>(kBaseLens[c] * scale), 128, kMaxTankLen - 64);
            tanks_[c].assign(kMaxTankLen, 0.0f);
        }
        for (std::size_t d = 0; d < 4; ++d) {
            baseDiffLens_[d] = std::clamp<std::size_t>(static_cast<std::size_t>(kBaseDiff[d] * scale), 16, kDiffLen - 4);
        }
        preLineL_.assign(kMaxPreDelay, 0.0f);
        preLineR_.assign(kMaxPreDelay, 0.0f);
        pitchBufL_.assign(kPitchBufLen, 0.0f);
        pitchBufR_.assign(kPitchBufLen, 0.0f);
        shimLpCoeff_ = 1.0f - std::exp(-2.0f * 3.14159265f * 5500.0f / sampleRate_);
        mixSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        sizeSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        preDelaySmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        dampingSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        widthSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        hpCoeffSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        shimmerSmoother_.prepare(sampleRate_, static_cast<Sample>(15.0));
        freezeSmoother_.prepare(sampleRate_, static_cast<Sample>(15.0));
        reset();
    }

    void reset() noexcept {
        std::fill(preLineL_.begin(), preLineL_.end(), 0.0f);
        std::fill(preLineR_.begin(), preLineR_.end(), 0.0f);
        for (auto& t : tanks_) std::fill(t.begin(), t.end(), 0.0f);
        for (auto& d : diffL_) d.fill(0.0f);
        for (auto& d : diffR_) d.fill(0.0f);
        std::fill(pitchBufL_.begin(), pitchBufL_.end(), 0.0f);
        std::fill(pitchBufR_.begin(), pitchBufR_.end(), 0.0f);
        lpState_.fill(0.0f); hpState_.fill(0.0f);
        tankPos_.fill(0); diffPos_.fill(0);
        prePos_ = pitchWritePos_ = 0;
        modPhase_ = pitchPhase_ = shimLpL_ = shimLpR_ = 0.0f;
        mixSmoother_.reset(0.0f); sizeSmoother_.reset(0.62f);
        preDelaySmoother_.reset(0.015f); dampingSmoother_.reset(0.45f);
        widthSmoother_.reset(0.90f);
        hpCoeffSmoother_.reset(1.0f - std::exp(-2.0f * 3.14159265f * 85.0f / sampleRate_));
        shimmerSmoother_.reset(0.0f); freezeSmoother_.reset(0.0f);
        hadWetSignal_ = false;
    }
    void processBlock(const ReverbParams& p, Sample* outL, Sample* outR, std::size_t numSamples) noexcept {
        if (numSamples == 0 || preLineL_.size() < kMaxPreDelay || tanks_[0].size() < kMaxTankLen || pitchBufL_.size() < kPitchBufLen) return;

        mixSmoother_.setTarget(p.enabled ? math::clamp(p.mix, 0.0f, 1.0f) : 0.0f);
        sizeSmoother_.setTarget(math::clamp(p.size, 0.05f, 1.0f));
        preDelaySmoother_.setTarget(math::clamp(p.preDelaySec, 0.0f, 0.15f));
        dampingSmoother_.setTarget(math::clamp(p.damping, 0.0f, 1.0f));
        widthSmoother_.setTarget(math::clamp(p.width, 0.0f, 1.0f));
        const Sample cutHz = math::clamp(p.lowCutHz, 20.0f, 600.0f);
        hpCoeffSmoother_.setTarget(1.0f - std::exp(-2.0f * 3.14159265f * cutHz / sampleRate_));
        shimmerSmoother_.setTarget(p.mode == ReverbMode::Shimmer ? 0.36f : 0.0f);
        freezeSmoother_.setTarget(p.mode == ReverbMode::Freeze ? 1.0f : 0.0f);

        if (!p.enabled && !mixSmoother_.isSmoothing() && mixSmoother_.getCurrent() <= 1e-5f) return;
        hadWetSignal_ = true;

        const bool isPlate = (p.mode == ReverbMode::Plate);
        const bool isCathedral = (p.mode == ReverbMode::Cathedral);
        const bool isBloom = (p.mode == ReverbMode::Bloom);
        const Sample tankScale = isPlate ? 0.72f : (isCathedral ? 1.48f : (isBloom ? 1.25f : 1.0f));
        const Sample diffScale = isBloom ? 2.8f : (isCathedral ? 1.35f : 1.0f);
        const Sample modRateInc = (isPlate ? 0.45f : (isCathedral ? 0.32f : 0.72f)) / sampleRate_;
        const Sample modDepthSamples = (isPlate ? 3.2f : (isCathedral ? 13.5f : 8.5f)) * (sampleRate_ / 48000.0f);
        const Sample winSamp = std::min<Sample>(0.072f * sampleRate_, static_cast<Sample>(kPitchBufLen - 6));
        const Sample pitchInc = 1.0f / std::max<Sample>(64.0f, winSamp);

        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample mix = mixSmoother_.next(), sz = sizeSmoother_.next();
            const Sample freeze = freezeSmoother_.next(), shimAmt = shimmerSmoother_.next();
            const Sample hpCoeff = hpCoeffSmoother_.next(), width = widthSmoother_.next();
            const Sample baseFb = isPlate ? (0.68f + sz * 0.27f) : (isCathedral ? (0.82f + sz * 0.172f) : (0.74f + sz * 0.245f));
            const Sample fbGain = baseFb + freeze * (0.9995f - baseFb);
            const Sample dampG = (isPlate ? 0.28f : 0.15f) + (1.0f - dampingSmoother_.next() * (1.0f - freeze)) * 0.70f;

            const Sample preDelaySamp = std::clamp(preDelaySmoother_.next() * sampleRate_, 1.0f, static_cast<Sample>(kMaxPreDelay - 3));
            const auto preInt = static_cast<std::size_t>(preDelaySamp);
            const Sample preFrac = preDelaySamp - static_cast<Sample>(preInt);
            const Sample dryL = outL[i], dryR = outR[i];
            preLineL_[prePos_] = dryL; preLineR_[prePos_] = dryR;
            const std::size_t rPre0 = (prePos_ + kMaxPreDelay - preInt) % kMaxPreDelay;
            const std::size_t rPre1 = (rPre0 + kMaxPreDelay - 1) % kMaxPreDelay;
            Sample inL = (preLineL_[rPre0] + preFrac * (preLineL_[rPre1] - preLineL_[rPre0])) * (1.0f - freeze);
            Sample inR = (preLineR_[rPre0] + preFrac * (preLineR_[rPre1] - preLineR_[rPre0])) * (1.0f - freeze);
            prePos_ = (prePos_ + 1) % kMaxPreDelay;

            const Sample diffG = isBloom ? 0.68f : (isPlate ? 0.62f : 0.50f);
            for (std::size_t s = 0; s < 4; ++s) {
                const std::size_t dLen = std::clamp<std::size_t>(static_cast<std::size_t>(baseDiffLens_[s] * diffScale), 8, kDiffLen - 1);
                const std::size_t pos = diffPos_[s] % dLen;
                const Sample bufL = diffL_[s][pos], bufR = diffR_[s][pos];
                const Sample vL = inL + diffG * bufL, vR = inR + diffG * bufR;
                diffL_[s][pos] = vL; diffR_[s][pos] = vR;
                inL = bufL - diffG * vL; inR = bufR - diffG * vR;
                diffPos_[s] = (pos + 1) % dLen;
            }

            std::array<Sample, kNumChannels> d{};
            for (std::size_t c = 0; c < kNumChannels; ++c) {
                const std::size_t len = std::clamp<std::size_t>(static_cast<std::size_t>(baseTankLens_[c] * tankScale), 64, kMaxTankLen - 4);
                const Sample lfo = std::sin(6.2831853f * (modPhase_ + static_cast<Sample>(c) * 0.125f));
                const Sample delaySamp = std::clamp(static_cast<Sample>(len) - modDepthSamples - 6.0f + lfo * modDepthSamples, 2.0f, static_cast<Sample>(len - 3));
                const auto dInt = static_cast<std::size_t>(delaySamp);
                const Sample frac = delaySamp - static_cast<Sample>(dInt);
                const std::size_t curPos = tankPos_[c] % len, r0 = (curPos + len - dInt) % len, r1 = (r0 + len - 1) % len;
                const Sample raw = tanks_[c][r0] + frac * (tanks_[c][r1] - tanks_[c][r0]);
                hpState_[c] += hpCoeff * (raw - hpState_[c]);
                lpState_[c] += dampG * ((raw - hpState_[c] * (1.0f - freeze)) - lpState_[c]);
                d[c] = lpState_[c];
            }

            const Sample wetL = 0.35f * (d[0] + d[2] - d[4] + d[6]), wetR = 0.35f * (d[1] - d[3] + d[5] + d[7]);
            pitchBufL_[pitchWritePos_] = wetL; pitchBufR_[pitchWritePos_] = wetR;
            const Sample pB = (pitchPhase_ >= 0.5f) ? (pitchPhase_ - 0.5f) : (pitchPhase_ + 0.5f);
            const Sample wA = 0.5f - 0.5f * std::cos(6.2831853f * pitchPhase_), wB = 1.0f - wA;
            shimLpL_ += shimLpCoeff_ * (readPitchHermite(pitchBufL_, pitchWritePos_, (1.0f - pitchPhase_) * winSamp) * wA
                                      + readPitchHermite(pitchBufL_, pitchWritePos_, (1.0f - pB) * winSamp) * wB - shimLpL_);
            shimLpR_ += shimLpCoeff_ * (readPitchHermite(pitchBufR_, pitchWritePos_, (1.0f - pB) * winSamp) * wB
                                      + readPitchHermite(pitchBufR_, pitchWritePos_, (1.0f - pitchPhase_) * winSamp) * wA - shimLpR_);
            pitchWritePos_ = (pitchWritePos_ + 1) % kPitchBufLen;
            pitchPhase_ += pitchInc; if (pitchPhase_ >= 1.0f) pitchPhase_ -= 1.0f;

            const auto mixed = fastHadamard8(d);
            for (std::size_t c = 0; c < kNumChannels; ++c) {
                const std::size_t len = std::clamp<std::size_t>(static_cast<std::size_t>(baseTankLens_[c] * tankScale), 64, kMaxTankLen - 4);
                const std::size_t curPos = tankPos_[c] % len;
                const Sample inj = (((c & 1) == 0) ? (inL + shimLpL_ * shimAmt) : (inR + shimLpR_ * shimAmt)) * 0.35f;
                tanks_[c][curPos] = math::fastTanh((inj + mixed[c] * fbGain) * 0.85f) * (1.0f / 0.85f);
                tankPos_[c] = (curPos + 1) % len;
            }

            modPhase_ += modRateInc; if (modPhase_ >= 1.0f) modPhase_ -= 1.0f;
            const Sample mid = 0.5f * (wetL + wetR), side = 0.5f * (wetL - wetR) * width;
            outL[i] = dryL + mix * ((mid + side) - dryL);
            outR[i] = dryR + mix * ((mid - side) - dryR);
        }
        if (!p.enabled && mixSmoother_.getCurrent() <= 1e-4f && hadWetSignal_) reset();
    }

private:
    static std::array<Sample, 8> fastHadamard8(const std::array<Sample, 8>& x) noexcept {
        constexpr Sample kNorm = 0.35355339f;
        const Sample a0 = x[0] + x[1], a1 = x[0] - x[1], a2 = x[2] + x[3], a3 = x[2] - x[3];
        const Sample a4 = x[4] + x[5], a5 = x[4] - x[5], a6 = x[6] + x[7], a7 = x[6] - x[7];
        const Sample b0 = a0 + a2, b1 = a1 + a3, b2 = a0 - a2, b3 = a1 - a3;
        const Sample b4 = a4 + a6, b5 = a5 + a7, b6 = a4 - a6, b7 = a5 - a7;
        return { (b0 + b4) * kNorm, (b1 + b5) * kNorm, (b2 + b6) * kNorm, (b3 + b7) * kNorm,
                 (b0 - b4) * kNorm, (b1 - b5) * kNorm, (b2 - b6) * kNorm, (b3 - b7) * kNorm };
    }

    static Sample readPitchHermite(const std::vector<Sample>& b, std::size_t w, Sample d) noexcept {
        const Sample clamped = std::clamp(d, 2.0f, static_cast<Sample>(kPitchBufLen - 4));
        const auto dInt = static_cast<std::size_t>(clamped);
        const Sample t = clamped - static_cast<Sample>(dInt);
        const std::size_t i0 = (w + kPitchBufLen - dInt) % kPitchBufLen;
        const std::size_t im1 = (i0 + 1) % kPitchBufLen, i1 = (i0 + kPitchBufLen - 1) % kPitchBufLen, i2 = (i0 + kPitchBufLen - 2) % kPitchBufLen;
        const Sample ym1 = b[im1], y0 = b[i0], y1 = b[i1], y2 = b[i2];
        const Sample c1 = 0.5f * (y1 - ym1), c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2, c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
        return ((c3 * t + c2) * t + c1) * t + y0;
    }

    Sample sampleRate_{ 48000.0f }, shimLpCoeff_{ 0.51f };
    std::vector<Sample> preLineL_{}, preLineR_{};
    std::array<std::vector<Sample>, kNumChannels> tanks_{};
    std::array<std::array<Sample, kDiffLen>, 4> diffL_{}, diffR_{};
    std::vector<Sample> pitchBufL_{}, pitchBufR_{};
    std::array<std::size_t, kNumChannels> baseTankLens_{}, tankPos_{};
    std::array<std::size_t, 4> baseDiffLens_{}, diffPos_{};
    std::array<Sample, kNumChannels> lpState_{}, hpState_{};
    std::size_t prePos_{ 0 }, pitchWritePos_{ 0 };
    Sample modPhase_{ 0.0f }, pitchPhase_{ 0.0f }, shimLpL_{ 0.0f }, shimLpR_{ 0.0f };
    ParameterSmoother mixSmoother_{}, sizeSmoother_{}, preDelaySmoother_{}, dampingSmoother_{}, widthSmoother_{}, hpCoeffSmoother_{}, shimmerSmoother_{}, freezeSmoother_{};
    bool hadWetSignal_{ false };
};

} // namespace shield::dsp
