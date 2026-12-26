#pragma once

#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"
#include "dsp/filters/FilterTypes.h"
#include "dsp/filters/MultiModeFilter.h"
#include <array>
#include <cmath>
#include <cstddef>

namespace shield::dsp {

struct FilterStageParams {
    bool enabled{ true };
    FilterType type{ FilterType::SvfMorph };
    Sample cutoffHz{ static_cast<Sample>(20000.0) };
    Sample resonance{ static_cast<Sample>(0.0) };
    Sample drive{ static_cast<Sample>(1.0) };
    const Sample* cutoffModHz{ nullptr };
    const Sample* resonanceMod{ nullptr };
    const Sample* driveMod{ nullptr };
    FilterSlope slope{ FilterSlope::Slope12dB };
    Sample keyTrack{ static_cast<Sample>(0.0) };
    Sample cutoffSpreadSemis{ static_cast<Sample>(0.0) };
    Sample morph{ static_cast<Sample>(0.0) };
    const Sample* morphMod{ nullptr };
};

class StereoFilterStage {
public:
    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > static_cast<Sample>(0.0)) ? sampleRate : static_cast<Sample>(48000.0);
        cutoffSlewCoeff_ = static_cast<Sample>(1.0) - std::exp(static_cast<Sample>(-1.0) / (sampleRate_ * static_cast<Sample>(0.003)));
        controlSlewCoeff_ = static_cast<Sample>(1.0) - std::exp(static_cast<Sample>(-1.0) / (sampleRate_ * static_cast<Sample>(0.005)));
        filterL_.prepare(sampleRate_);
        filterR_.prepare(sampleRate_);
        reset();
    }

    void reset() noexcept {
        filterL_.reset();
        filterR_.reset();
        resetControls();
    }

    void resetControls() noexcept {
        smoothedCutoffHz_ = static_cast<Sample>(0.0);
        smoothedResonance_ = static_cast<Sample>(0.0);
        smoothedDrive_ = static_cast<Sample>(1.0);
        cutoffInitialized_ = false;
        resonanceInitialized_ = false;
        driveInitialized_ = false;
    }

    void processBlock(const FilterStageParams& p, Sample effectiveNote,
                      Sample* alignedL, Sample* alignedR, std::size_t numSamples) noexcept {
        if (!p.enabled || numSamples == 0) {
            resetControls();
            return;
        }

        const Sample keyFactor = (std::abs(p.keyTrack) > static_cast<Sample>(1e-5))
            ? std::exp2(p.keyTrack * (effectiveNote - static_cast<Sample>(60.0)) * (static_cast<Sample>(1.0) / static_cast<Sample>(12.0)))
            : static_cast<Sample>(1.0);

        const Sample smoothCutoffHz = sanitize(p.cutoffHz * keyFactor, 20.0f, 20.0f, 20000.0f);
        const bool usesCutoffBuf = smoothBuffer(smoothCutoffHz, p.cutoffModHz, keyFactor, 20.0f, 20000.0f,
                                                cutoffSlewCoeff_, smoothedCutoffHz_, cutoffInitialized_, cutoffBuf_.data(), numSamples);

        const Sample smoothRes = sanitize(p.resonance, 0.0f, 0.0f, 1.0f);
        const bool usesResBuf = smoothBuffer(smoothRes, p.resonanceMod, 1.0f, 0.0f, 1.0f,
                                             controlSlewCoeff_, smoothedResonance_, resonanceInitialized_, resBuf_.data(), numSamples);

        const Sample smoothDrive = sanitize(p.drive, 1.0f, 0.1f, 10.0f);
        const bool usesDriveBuf = smoothBuffer(smoothDrive, p.driveMod, 1.0f, 0.1f, 10.0f,
                                               controlSlewCoeff_, smoothedDrive_, driveInitialized_, driveBuf_.data(), numSamples);

        const Sample clampedSpread = math::clamp(p.cutoffSpreadSemis, -12.0f, 12.0f);
        const bool hasSpread = std::abs(clampedSpread) > 1e-5f;
        const Sample spreadFactorR = hasSpread ? std::exp2(clampedSpread * (0.5f / 12.0f)) : 1.0f;
        const Sample spreadFactorL = hasSpread ? (1.0f / spreadFactorR) : 1.0f;

        const Sample cutoffL = math::clamp(smoothedCutoffHz_ * spreadFactorL, 20.0f, 20000.0f);
        const Sample cutoffR = math::clamp(smoothedCutoffHz_ * spreadFactorR, 20.0f, 20000.0f);

        const Sample* modBufL = nullptr;
        const Sample* modBufR = nullptr;
        if (usesCutoffBuf) {
            if (hasSpread) {
                for (std::size_t i = 0; i < numSamples; ++i) {
                    cutoffBufL_[i] = math::clamp(cutoffBuf_[i] * spreadFactorL, 20.0f, 20000.0f);
                    cutoffBufR_[i] = math::clamp(cutoffBuf_[i] * spreadFactorR, 20.0f, 20000.0f);
                }
                modBufL = cutoffBufL_.data();
                modBufR = cutoffBufR_.data();
            } else {
                modBufL = modBufR = cutoffBuf_.data();
            }
        }

        filterL_.processBlock(p.type, cutoffL, smoothedResonance_, smoothedDrive_, modBufL, alignedL, numSamples,
                              p.slope, p.morph, p.morphMod, usesResBuf ? resBuf_.data() : nullptr, usesDriveBuf ? driveBuf_.data() : nullptr);
        filterR_.processBlock(p.type, cutoffR, smoothedResonance_, smoothedDrive_, modBufR, alignedR, numSamples,
                              p.slope, p.morph, p.morphMod, usesResBuf ? resBuf_.data() : nullptr, usesDriveBuf ? driveBuf_.data() : nullptr);
    }

private:
    static Sample sanitize(Sample value, Sample fallback, Sample minVal, Sample maxVal) noexcept {
        return math::clamp(std::isfinite(value) ? value : fallback, minVal, maxVal);
    }

    static bool smoothBuffer(Sample baseTarget, const Sample* targetBuf, Sample scale,
                             Sample minVal, Sample maxVal, Sample coeff, Sample& current,
                             bool& initialized, Sample* alignedDest, std::size_t numSamples) noexcept {
        if (numSamples == 0) return false;
        const Sample firstTarget = (targetBuf != nullptr) ? sanitize(targetBuf[0] * scale, baseTarget, minVal, maxVal) : baseTarget;
        if (!initialized) { current = firstTarget; initialized = true; }

        if (targetBuf == nullptr && std::abs(baseTarget - current) <= 1e-6f) {
            current = baseTarget;
            for (std::size_t i = 0; i < numSamples; ++i) alignedDest[i] = current;
            return false;
        }
        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample raw = (targetBuf != nullptr) ? (targetBuf[i] * scale) : baseTarget;
            current += coeff * (sanitize(raw, baseTarget, minVal, maxVal) - current);
            alignedDest[i] = current;
        }
        return true;
    }

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324)
#endif
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> cutoffBuf_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> cutoffBufL_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> cutoffBufR_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> resBuf_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> driveBuf_{};
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

    MultiModeFilter filterL_{}, filterR_{};
    Sample sampleRate_{ 48000.0f };
    Sample cutoffSlewCoeff_{ 0.00692f }, controlSlewCoeff_{ 0.004158f };
    Sample smoothedCutoffHz_{ 0.0f }, smoothedResonance_{ 0.0f }, smoothedDrive_{ 1.0f };
    bool cutoffInitialized_{ false }, resonanceInitialized_{ false }, driveInitialized_{ false };
};

} // namespace shield::dsp

