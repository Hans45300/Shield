#pragma once

#include "common/Math.h"
#include "common/Types.h"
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
        reset();
    }

    void reset() noexcept {
        delayL_.fill(0.0f);
        delayR_.fill(0.0f);
        writePos_ = 0;
        envelope_ = 1.0f;
        gainReductionDb_ = 0.0f;
    }

    Sample gainReductionDb() const noexcept { return gainReductionDb_; }

    void processBlock(const LimiterParams& p, Sample* outL, Sample* outR, std::size_t numSamples) noexcept {
        if (!p.enabled || numSamples == 0) {
            gainReductionDb_ = 0.0f;
            return;
        }

        const Sample threshLin  = std::pow(10.0f, std::clamp(p.thresholdDb, -24.0f, 0.0f) / 20.0f);
        const Sample ceilLin    = std::pow(10.0f, std::clamp(p.ceilingDb, -12.0f, 0.0f) / 20.0f);
        const Sample makeupGain = ceilLin / std::max(0.01f, threshLin);
        const Sample attCoeff   = 1.0f - std::exp(-1.0f / static_cast<Sample>(lookaheadSamples_));
        const Sample relCoeff   = 1.0f - std::exp(-1.0f / std::max(8.0f, p.releaseSec * sampleRate_));

        Sample maxGrDb = 0.0f;

        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample inL = outL[i];
            const Sample inR = outR[i];
            delayL_[writePos_] = inL;
            delayR_[writePos_] = inR;

            const Sample peak = std::max(std::abs(inL), std::abs(inR));
            const Sample targetGain = (peak > threshLin) ? (threshLin / peak) : 1.0f;

            if (targetGain < envelope_) {
                envelope_ += attCoeff * (targetGain - envelope_);
            } else {
                envelope_ += relCoeff * (targetGain - envelope_);
            }

            const std::size_t readPos = (writePos_ + kMaxLookahead - lookaheadSamples_) % kMaxLookahead;
            const Sample finalGain = envelope_ * makeupGain;

            outL[i] = std::clamp(delayL_[readPos] * finalGain, -ceilLin, ceilLin);
            outR[i] = std::clamp(delayR_[readPos] * finalGain, -ceilLin, ceilLin);

            const Sample grDb = -20.0f * std::log10(std::max(1e-4f, envelope_));
            if (grDb > maxGrDb) maxGrDb = grDb;

            writePos_ = (writePos_ + 1) % kMaxLookahead;
        }

        gainReductionDb_ = maxGrDb;
    }

private:
    Sample sampleRate_{ 48000.0f };
    std::array<Sample, kMaxLookahead> delayL_{}, delayR_{};
    std::size_t lookaheadSamples_{ 96 };
    std::size_t writePos_{ 0 };
    Sample envelope_{ 1.0f };
    Sample gainReductionDb_{ 0.0f };
};

} // namespace shield::dsp
