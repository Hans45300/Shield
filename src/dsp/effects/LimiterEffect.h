#pragma once

#include "common/Math.h"
#include "common/Types.h"
#include "dsp/core/ParameterSmoother.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace shield::dsp {

struct LimiterParams {
    bool enabled{ true };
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
        reset();
    }

    void reset() noexcept {
        delayL_.fill(0.0f);
        delayR_.fill(0.0f);
        writePos_ = 0;
        envelope_ = 1.0f;
        gainReductionDb_ = 0.0f;
        bypassMix_.reset(1.0f);
        thresholdSmoother_.reset(
            std::pow(10.0f, -2.0f / 20.0f));
        ceilingSmoother_.reset(
            std::pow(10.0f, -0.3f / 20.0f));
        releaseCoeffSmoother_.reset(
            1.0f - std::exp(-1.0f / std::max(8.0f, 0.08f * sampleRate_)));
    }

    Sample gainReductionDb() const noexcept { return gainReductionDb_; }
    int latencySamples() const noexcept { return static_cast<int>(lookaheadSamples_); }

    void processBlock(const LimiterParams& p, Sample* outL, Sample* outR, std::size_t numSamples) noexcept {
        if (numSamples == 0) {
            return;
        }

        bypassMix_.setTarget(p.enabled
            ? static_cast<Sample>(0.0)
            : static_cast<Sample>(1.0));
        const Sample targetThreshLin = std::pow(
            10.0f, std::clamp(p.thresholdDb, -24.0f, 0.0f) / 20.0f);
        const Sample targetCeilLin = std::pow(
            10.0f, std::clamp(p.ceilingDb, -12.0f, 0.0f) / 20.0f);
        const Sample targetRelCoeff = 1.0f - std::exp(
            -1.0f / std::max(8.0f, p.releaseSec * sampleRate_));
        thresholdSmoother_.setTarget(targetThreshLin);
        ceilingSmoother_.setTarget(targetCeilLin);
        releaseCoeffSmoother_.setTarget(targetRelCoeff);
        const Sample attCoeff   = 1.0f - std::exp(-1.0f / static_cast<Sample>(lookaheadSamples_));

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

            const Sample peak = std::max(std::abs(inL), std::abs(inR));
            const Sample targetGain = (!p.enabled || peak <= threshLin)
                ? static_cast<Sample>(1.0)
                : threshLin / peak;

            if (targetGain < envelope_) {
                envelope_ += attCoeff * (targetGain - envelope_);
            } else {
                envelope_ += relCoeff * (targetGain - envelope_);
            }

            const std::size_t readPos = (writePos_ + kMaxLookahead - lookaheadSamples_) % kMaxLookahead;
            const Sample finalGain = envelope_ * makeupGain;
            const Sample bypass = bypassMix_.next();

            const Sample limitedL = std::clamp(
                delayL_[readPos] * finalGain, -ceilLin, ceilLin);
            const Sample limitedR = std::clamp(
                delayR_[readPos] * finalGain, -ceilLin, ceilLin);
            outL[i] = limitedL + bypass * (delayL_[readPos] - limitedL);
            outR[i] = limitedR + bypass * (delayR_[readPos] - limitedR);

            const Sample grDb = -20.0f * std::log10(std::max(1e-4f, envelope_));
            if (grDb > maxGrDb) maxGrDb = grDb;

            writePos_ = (writePos_ + 1) % kMaxLookahead;
        }

        gainReductionDb_ = p.enabled ? maxGrDb : static_cast<Sample>(0.0);
    }

private:
    Sample sampleRate_{ 48000.0f };
    std::array<Sample, kMaxLookahead> delayL_{}, delayR_{};
    std::size_t lookaheadSamples_{ 96 };
    std::size_t writePos_{ 0 };
    Sample envelope_{ 1.0f };
    Sample gainReductionDb_{ 0.0f };
    ParameterSmoother bypassMix_{};
    ParameterSmoother thresholdSmoother_{};
    ParameterSmoother ceilingSmoother_{};
    ParameterSmoother releaseCoeffSmoother_{};
};

} // namespace shield::dsp
