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
    Transparent = 0, Punch = 1, WarmClip = 2
};

struct LimiterParams {
    bool enabled{ true };
    LimiterMode mode{ LimiterMode::Transparent };
    Sample thresholdDb{ -2.0f };
    Sample ceilingDb{ -0.3f };
    Sample releaseSec{ 0.08f };
    Sample stereoLink{ 1.0f };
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
        linkSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        fastRelCoeff_ = 1.0f - std::exp(-1.0f / std::max(8.0f, 0.015f * sampleRate_));
        reset();
    }

    void reset() noexcept {
        delayL_.fill(0.0f); delayR_.fill(0.0f);
        dequeL_.reset(); dequeR_.reset();
        sampleCounter_ = writePos_ = 0;
        histL_.fill(0.0f); histR_.fill(0.0f);
        envL_ = envR_ = slowEnvL_ = slowEnvR_ = 1.0f;
        gainReductionDb_ = 0.0f;
        bypassMix_.reset(0.0f);
        thresholdSmoother_.reset(std::pow(10.0f, -2.0f / 20.0f));
        ceilingSmoother_.reset(std::pow(10.0f, -0.3f / 20.0f));
        releaseCoeffSmoother_.reset(1.0f - std::exp(-1.0f / std::max(8.0f, 0.08f * sampleRate_)));
        linkSmoother_.reset(1.0f);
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
        linkSmoother_.setTarget(math::clamp(p.stereoLink, 0.0f, 1.0f));

        const Sample attScale = (p.mode == LimiterMode::Punch) ? 2.2f : 0.65f;
        const Sample attCoeff = 1.0f - std::exp(-1.0f / std::max(2.0f, static_cast<Sample>(lookaheadSamples_) * attScale));
        Sample maxGrDb = 0.0f;

        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample threshLin = thresholdSmoother_.next();
            const Sample ceilLin = ceilingSmoother_.next();
            const Sample makeupGain = ceilLin / std::max(0.01f, threshLin);
            const Sample relCoeff = releaseCoeffSmoother_.next();
            const Sample link = linkSmoother_.next();

            const Sample inL = outL[i], inR = outR[i];
            delayL_[writePos_] = inL; delayR_[writePos_] = inR;

            const std::uint64_t idx = sampleCounter_++;
            const Sample heldL = dequeL_.push(idx, truePeak4x(histL_, inL), lookaheadSamples_);
            const Sample heldR = dequeR_.push(idx, truePeak4x(histR_, inR), lookaheadSamples_);

            const Sample tgL = computeTargetGain(p.enabled, p.mode, heldL, threshLin);
            const Sample tgR = computeTargetGain(p.enabled, p.mode, heldR, threshLin);
            updateEnv(tgL, attCoeff, relCoeff, fastRelCoeff_, envL_, slowEnvL_);
            updateEnv(tgR, attCoeff, relCoeff, fastRelCoeff_, envR_, slowEnvR_);

            const Sample linkedEnv = std::min(envL_, envR_);
            const Sample effEnvL = envL_ + link * (linkedEnv - envL_);
            const Sample effEnvR = envR_ + link * (linkedEnv - envR_);

            const std::size_t readPos = (writePos_ + kMaxLookahead - lookaheadSamples_) % kMaxLookahead;
            const Sample bypass = bypassMix_.next();
            Sample procL = delayL_[readPos] * effEnvL * makeupGain;
            Sample procR = delayR_[readPos] * effEnvR * makeupGain;

            if (p.mode == LimiterMode::WarmClip) {
                procL = ceilLin * math::fastTanh(procL / std::max(1e-4f, ceilLin));
                procR = ceilLin * math::fastTanh(procR / std::max(1e-4f, ceilLin));
            } else {
                procL = softCeiling(procL, ceilLin);
                procR = softCeiling(procR, ceilLin);
            }

            outL[i] = procL + bypass * (delayL_[readPos] - procL);
            outR[i] = procR + bypass * (delayR_[readPos] - procR);

            const Sample grDb = -20.0f * std::log10(std::max(1e-4f, std::min(effEnvL, effEnvR)));
            if (grDb > maxGrDb) maxGrDb = grDb;
            writePos_ = (writePos_ + 1) % kMaxLookahead;
        }
        gainReductionDb_ = p.enabled ? maxGrDb : static_cast<Sample>(0.0);
    }

private:
    struct SlidingMaxDeque {
        std::array<std::uint64_t, kMaxLookahead> idx{};
        std::array<Sample, kMaxLookahead> val{};
        std::size_t head{ 0 }, tail{ 0 };
        void reset() noexcept { idx.fill(0); val.fill(0.0f); head = tail = 0; }
        Sample push(std::uint64_t curIdx, Sample v, std::size_t win) noexcept {
            while (head != tail) {
                const std::size_t back = (tail + kMaxLookahead - 1) % kMaxLookahead;
                if (val[back] <= v) tail = back; else break;
            }
            idx[tail] = curIdx; val[tail] = v; tail = (tail + 1) % kMaxLookahead;
            while (head != tail && curIdx >= idx[head] + win) head = (head + 1) % kMaxLookahead;
            return val[head];
        }
    };

    static Sample computeTargetGain(bool enabled, LimiterMode mode, Sample heldPeak, Sample threshLin) noexcept {
        if (!enabled || heldPeak <= threshLin * 0.707f) return 1.0f;
        if (mode == LimiterMode::Punch) {
            const Sample kneeStart = threshLin * 0.707f;
            if (heldPeak < threshLin * 1.414f) {
                const Sample over = (heldPeak - kneeStart) / (threshLin * 0.707f);
                const Sample softPeak = kneeStart + over * over * (threshLin * 0.35f);
                return std::min<Sample>(1.0f, threshLin / std::max(1e-5f, softPeak));
            }
            return threshLin / heldPeak;
        }
        return (heldPeak > threshLin) ? (threshLin / heldPeak) : 1.0f;
    }

    static void updateEnv(Sample tg, Sample att, Sample rel, Sample fastRel, Sample& env, Sample& slow) noexcept {
        if (tg < env) {
            env += att * (tg - env); slow += (att * 0.25f) * (tg - slow);
        } else {
            const Sample adaptive = rel + std::max<Sample>(0.0f, slow - env) * (fastRel - rel);
            env += adaptive * (tg - env); slow += rel * (tg - slow);
        }
    }

    static Sample truePeak4x(std::array<Sample, 3>& h, Sample x3) noexcept {
        const Sample x0 = h[0], x1 = h[1], x2 = h[2]; h[0] = x1; h[1] = x2; h[2] = x3;
        const Sample c1 = 0.5f * (x2 - x0), c2 = x0 - 2.5f * x1 + 2.0f * x2 - 0.5f * x3, c3 = 0.5f * (x3 - x0) + 1.5f * (x1 - x2);
        const Sample p25 = ((c3 * 0.25f + c2) * 0.25f + c1) * 0.25f + x1;
        const Sample p50 = ((c3 * 0.50f + c2) * 0.50f + c1) * 0.50f + x1;
        const Sample p75 = ((c3 * 0.75f + c2) * 0.75f + c1) * 0.75f + x1;
        return std::max({ std::abs(x2), std::abs(x3), std::abs(p25), std::abs(p50), std::abs(p75) });
    }

    static Sample softCeiling(Sample x, Sample ceilLin) noexcept {
        const Sample knee = ceilLin * 0.92f, ax = std::abs(x);
        if (ax <= knee) return x;
        const Sample excess = ax - knee, margin = std::max(1e-5f, ceilLin - knee);
        const Sample shaped = knee + margin * (excess / (excess + margin));
        return (x >= 0.0f) ? shaped : -shaped;
    }

    Sample sampleRate_{ 48000.0f };
    std::array<Sample, kMaxLookahead> delayL_{}, delayR_{};
    SlidingMaxDeque dequeL_{}, dequeR_{};
    std::size_t lookaheadSamples_{ 96 }, writePos_{ 0 };
    std::uint64_t sampleCounter_{ 0 };
    std::array<Sample, 3> histL_{}, histR_{};
    Sample envL_{ 1.0f }, envR_{ 1.0f }, slowEnvL_{ 1.0f }, slowEnvR_{ 1.0f }, fastRelCoeff_{ 0.002f }, gainReductionDb_{ 0.0f };
    ParameterSmoother bypassMix_{}, thresholdSmoother_{}, ceilingSmoother_{}, releaseCoeffSmoother_{}, linkSmoother_{};
};

} // namespace shield::dsp

