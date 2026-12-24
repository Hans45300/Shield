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

enum class LimiterMode : std::uint8_t {
    Transparent = 0,
    Punch = 1,
    WarmClip = 2
};

struct LimiterParams {
    bool enabled{ true };
    LimiterMode mode{ LimiterMode::Transparent };
    Sample thresholdDb{ -2.0f };
    Sample ceilingDb{ -0.3f };
    Sample releaseSec{ 0.08f };
};

class LimiterEffect {
public:
    static constexpr std::size_t kMaxLookahead = 512;

    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > 0.0f) ? sampleRate : 48000.0f;
        lookaheadSamples_ = std::clamp<std::size_t>(static_cast<std::size_t>(0.002f * sampleRate_), 8, kMaxLookahead - 1);
        bypassMix_.prepare(sampleRate_, static_cast<Sample>(5.0));
        thresholdSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        ceilingSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        releaseCoeffSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        fastRelCoeff_ = 1.0f - std::exp(-1.0f / std::max(8.0f, 0.015f * sampleRate_));
        reset();
    }

    void reset() noexcept {
        delayL_.fill(0.0f);
        delayR_.fill(0.0f);
        dequeIdx_.fill(0);
        dequeVal_.fill(0.0f);
        dequeHead_ = dequeTail_ = 0;
        sampleCounter_ = 0;
        writePos_ = 0;
        histL_.fill(0.0f);
        histR_.fill(0.0f);
        envelope_ = 1.0f;
        slowEnv_ = 1.0f;
        gainReductionDb_ = 0.0f;
        bypassMix_.reset(0.0f);
        thresholdSmoother_.reset(std::pow(10.0f, -2.0f / 20.0f));
        ceilingSmoother_.reset(std::pow(10.0f, -0.3f / 20.0f));
        releaseCoeffSmoother_.reset(1.0f - std::exp(-1.0f / std::max(8.0f, 0.08f * sampleRate_)));
    }

    Sample gainReductionDb() const noexcept { return gainReductionDb_; }
    int latencySamples() const noexcept { return static_cast<int>(lookaheadSamples_); }

    void processBlock(const LimiterParams& p, Sample* outL, Sample* outR, std::size_t numSamples) noexcept {
        if (numSamples == 0) return;

        bypassMix_.setTarget(p.enabled ? static_cast<Sample>(0.0) : static_cast<Sample>(1.0));
        const Sample targetThreshLin = std::pow(10.0f, std::clamp(p.thresholdDb, -24.0f, 0.0f) / 20.0f);
        const Sample targetCeilLin = std::pow(10.0f, std::clamp(p.ceilingDb, -12.0f, 0.0f) / 20.0f);
        const Sample targetRelCoeff = 1.0f - std::exp(-1.0f / std::max(8.0f, p.releaseSec * sampleRate_));
        thresholdSmoother_.setTarget(targetThreshLin);
        ceilingSmoother_.setTarget(targetCeilLin);
        releaseCoeffSmoother_.setTarget(targetRelCoeff);

        const Sample attScale = (p.mode == LimiterMode::Punch) ? 2.2f : 0.65f;
        const Sample attCoeff = 1.0f - std::exp(-1.0f / std::max(2.0f, static_cast<Sample>(lookaheadSamples_) * attScale));
        Sample maxGrDb = 0.0f;
        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample threshLin = thresholdSmoother_.next();
            const Sample ceilLin = ceilingSmoother_.next();
            const Sample makeupGain = ceilLin / std::max(0.01f, threshLin);
            const Sample relCoeff = releaseCoeffSmoother_.next();

            const Sample inL = outL[i];
            const Sample inR = outR[i];
            delayL_[writePos_] = inL;
            delayR_[writePos_] = inR;

            const Sample instPeak = std::max(truePeak4x(histL_, inL), truePeak4x(histR_, inR));
            const Sample heldPeak = pushSlidingMax(instPeak);

            Sample targetGain = 1.0f;
            if (p.enabled && heldPeak > threshLin * 0.707f) {
                if (p.mode == LimiterMode::Punch) {
                    const Sample kneeStart = threshLin * 0.707f;
                    if (heldPeak < threshLin * 1.414f) {
                        const Sample over = (heldPeak - kneeStart) / (threshLin * 0.707f);
                        const Sample softPeak = kneeStart + over * over * (threshLin * 0.35f);
                        targetGain = std::min<Sample>(1.0f, threshLin / std::max(1e-5f, softPeak));
                    } else {
                        targetGain = threshLin / heldPeak;
                    }
                } else if (heldPeak > threshLin) {
                    targetGain = threshLin / heldPeak;
                }
            }

            if (targetGain < envelope_) {
                envelope_ += attCoeff * (targetGain - envelope_);
                slowEnv_ += (attCoeff * 0.25f) * (targetGain - slowEnv_);
            } else {
                const Sample transientGap = std::max<Sample>(0.0f, slowEnv_ - envelope_);
                const Sample adaptiveRel = relCoeff + transientGap * (fastRelCoeff_ - relCoeff);
                envelope_ += adaptiveRel * (targetGain - envelope_);
                slowEnv_ += relCoeff * (targetGain - slowEnv_);
            }

            const std::size_t readPos = (writePos_ + kMaxLookahead - lookaheadSamples_) % kMaxLookahead;
            const Sample finalGain = envelope_ * makeupGain;
            const Sample bypass = bypassMix_.next();

            Sample procL = delayL_[readPos] * finalGain;
            Sample procR = delayR_[readPos] * finalGain;

            if (p.mode == LimiterMode::WarmClip) {
                procL = ceilLin * math::fastTanh(procL / std::max(1e-4f, ceilLin));
                procR = ceilLin * math::fastTanh(procR / std::max(1e-4f, ceilLin));
            } else {
                procL = softCeiling(procL, ceilLin);
                procR = softCeiling(procR, ceilLin);
            }

            outL[i] = procL + bypass * (delayL_[readPos] - procL);
            outR[i] = procR + bypass * (delayR_[readPos] - procR);

            const Sample grDb = -20.0f * std::log10(std::max(1e-4f, envelope_));
            if (grDb > maxGrDb) maxGrDb = grDb;

            writePos_ = (writePos_ + 1) % kMaxLookahead;
        }

        gainReductionDb_ = p.enabled ? maxGrDb : static_cast<Sample>(0.0);
    }

private:
    static Sample truePeak4x(std::array<Sample, 3>& h, Sample x3) noexcept {
        const Sample x0 = h[0], x1 = h[1], x2 = h[2];
        h[0] = x1; h[1] = x2; h[2] = x3;
        const Sample c0 = x1;
        const Sample c1 = 0.5f * (x2 - x0);
        const Sample c2 = x0 - 2.5f * x1 + 2.0f * x2 - 0.5f * x3;
        const Sample c3 = 0.5f * (x3 - x0) + 1.5f * (x1 - x2);
        const Sample p25 = ((c3 * 0.25f + c2) * 0.25f + c1) * 0.25f + c0;
        const Sample p50 = ((c3 * 0.50f + c2) * 0.50f + c1) * 0.50f + c0;
        const Sample p75 = ((c3 * 0.75f + c2) * 0.75f + c1) * 0.75f + c0;
        return std::max({ std::abs(x2), std::abs(x3), std::abs(p25), std::abs(p50), std::abs(p75) });
    }

    Sample pushSlidingMax(Sample val) noexcept {
        const std::uint64_t idx = sampleCounter_++;
        while (dequeHead_ != dequeTail_) {
            const std::size_t back = (dequeTail_ + kMaxLookahead - 1) % kMaxLookahead;
            if (dequeVal_[back] <= val) dequeTail_ = back;
            else break;
        }
        dequeIdx_[dequeTail_] = idx;
        dequeVal_[dequeTail_] = val;
        dequeTail_ = (dequeTail_ + 1) % kMaxLookahead;
        while (dequeHead_ != dequeTail_ && idx >= dequeIdx_[dequeHead_] + lookaheadSamples_) {
            dequeHead_ = (dequeHead_ + 1) % kMaxLookahead;
        }
        return dequeVal_[dequeHead_];
    }

    static Sample softCeiling(Sample x, Sample ceilLin) noexcept {
        const Sample knee = ceilLin * 0.92f;
        const Sample ax = std::abs(x);
        if (ax <= knee) return x;
        const Sample excess = ax - knee;
        const Sample margin = std::max(1e-5f, ceilLin - knee);
        const Sample shaped = knee + margin * (excess / (excess + margin));
        return (x >= 0.0f) ? shaped : -shaped;
    }

    Sample sampleRate_{ 48000.0f };
    std::array<Sample, kMaxLookahead> delayL_{}, delayR_{}, dequeVal_{};
    std::array<std::uint64_t, kMaxLookahead> dequeIdx_{};
    std::size_t lookaheadSamples_{ 96 }, writePos_{ 0 }, dequeHead_{ 0 }, dequeTail_{ 0 };
    std::uint64_t sampleCounter_{ 0 };
    std::array<Sample, 3> histL_{}, histR_{};
    Sample envelope_{ 1.0f }, slowEnv_{ 1.0f }, fastRelCoeff_{ 0.002f }, gainReductionDb_{ 0.0f };
    ParameterSmoother bypassMix_{}, thresholdSmoother_{}, ceilingSmoother_{}, releaseCoeffSmoother_{};
};

} // namespace shield::dsp
