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

enum class ChorusMode : std::uint8_t {
    Classic2Voice = 0,
    Ensemble4Voice = 1,
    Flanger = 2,
    Phaser6Stage = 3,
    Dimension = 4,
    Vibrato = 5,
    BbdVintage = 6
};

struct ChorusParams {
    bool enabled{ false };
    ChorusMode mode{ ChorusMode::Classic2Voice };
    Sample rateHz{ 0.65f };
    Sample depth{ 0.45f };
    Sample feedback{ 0.15f };
    Sample mix{ 0.45f };
};

class ChorusEffect {
public:
    static constexpr std::size_t kBufferSize = 4096;
    static constexpr std::size_t kPhaserStages = 6;
    static constexpr Sample kEnsembleRateRatio = 1.37f;

    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > 0.0f) ? sampleRate : 48000.0f;
        flangerLpCoeff_ = 1.0f - std::exp(-2.0f * 3.14159265f * 6500.0f / sampleRate_);
        bbdLpCoeff_ = 1.0f - std::exp(-2.0f * 3.14159265f * 8500.0f / sampleRate_);
        mixSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        feedbackSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        delaySmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        spanSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        modeFade_.prepare(sampleRate_, static_cast<Sample>(5.0));
        reset();
    }

    void reset() noexcept {
        bufL_.fill(0.0f);
        bufR_.fill(0.0f);
        apStateL_.fill(0.0f);
        apStateR_.fill(0.0f);
        writePos_ = 0;
        phase_ = 0.0f;
        ensemblePhase_ = 0.0f;
        fbL_ = fbR_ = phaserFbL_ = phaserFbR_ = bbdLpL_ = bbdLpR_ = 0.0f;
        hadWetSignal_ = false;
        mixSmoother_.reset(0.0f);
        feedbackSmoother_.reset(0.0f);
        delaySmoother_.reset(11.0f);
        spanSmoother_.reset(0.0f);
        modeFade_.reset(1.0f);
        activeMode_ = ChorusMode::Classic2Voice;
        pendingMode_ = ChorusMode::Classic2Voice;
    }
    void processBlock(const ChorusParams& p, Sample* outL, Sample* outR, std::size_t numSamples) noexcept {
        if (numSamples == 0) return;

        const Sample phaseInc = math::clamp(p.rateHz, 0.02f, 15.0f) / sampleRate_;
        const Sample depth = math::clamp(p.depth, 0.0f, 1.0f);

        mixSmoother_.setTarget(p.enabled ? math::clamp(p.mix, 0.0f, 1.0f) : 0.0f);
        pendingMode_ = p.mode;
        feedbackSmoother_.setTarget(math::clamp(p.feedback, -0.88f, 0.88f));

        const Sample targetBaseMs = (activeMode_ == ChorusMode::Flanger) ? 1.6f
            : (activeMode_ == ChorusMode::Vibrato) ? 4.5f
            : (activeMode_ == ChorusMode::Dimension) ? 8.5f
            : (activeMode_ == ChorusMode::BbdVintage) ? 9.5f : 11.0f;
        const Sample targetSpanMs = (activeMode_ == ChorusMode::Flanger) ? (1.4f * depth)
            : (activeMode_ == ChorusMode::Vibrato) ? (3.8f * depth)
            : (activeMode_ == ChorusMode::Dimension) ? (3.2f * depth)
            : (activeMode_ == ChorusMode::BbdVintage) ? (4.2f * depth) : (5.5f * depth);
        delaySmoother_.setTarget(targetBaseMs);
        spanSmoother_.setTarget(targetSpanMs);
        modeFade_.setTarget(activeMode_ == pendingMode_ ? static_cast<Sample>(1.0) : static_cast<Sample>(0.0));

        if (!p.enabled && !mixSmoother_.isSmoothing() && mixSmoother_.getCurrent() <= 1e-5f) {
            activeMode_ = p.mode;
            pendingMode_ = p.mode;
            modeFade_.reset(1.0f);
            return;
        }
        hadWetSignal_ = true;

        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample dryL = outL[i], dryR = outR[i];
            const Sample fb = feedbackSmoother_.next();
            const Sample baseDelayMs = delaySmoother_.next();
            const Sample modSpanMs = spanSmoother_.next();

            const Sample s = std::sin(6.2831853f * phase_);
            const Sample c = std::cos(6.2831853f * phase_);
            const Sample lfo1 = 0.5f + 0.5f * s;
            const Sample lfo2 = 0.5f + 0.5f * c;

            Sample wetL = dryL, wetR = dryR;

            if (activeMode_ == ChorusMode::Phaser6Stage) {
                const Sample tri = 1.0f - 4.0f * std::abs(std::round(phase_ - 0.25f) - (phase_ - 0.25f));
                const Sample sweep = 0.65f * tri + 0.35f * s;
                const Sample centerHz = 620.0f;
                const Sample octSpan = 2.8f * depth;
                const Sample freqL = std::clamp(centerHz * std::exp2(sweep * octSpan), 75.0f, sampleRate_ * 0.42f);
                const Sample freqR = std::clamp(centerHz * std::exp2(-sweep * octSpan), 75.0f, sampleRate_ * 0.42f);
                const Sample gL = std::tan(3.14159265f * freqL / sampleRate_);
                const Sample gR = std::tan(3.14159265f * freqR / sampleRate_);
                const Sample kL = gL / (1.0f + gL);
                const Sample kR = gR / (1.0f + gR);

                Sample xL = dryL + phaserFbL_ * fb;
                Sample xR = dryR + phaserFbR_ * fb;
                for (std::size_t st = 0; st < kPhaserStages; ++st) {
                    const Sample vL = (xL - apStateL_[st]) * kL;
                    const Sample lpL = vL + apStateL_[st];
                    apStateL_[st] = lpL + vL;
                    xL = xL - 2.0f * lpL;

                    const Sample vR = (xR - apStateR_[st]) * kR;
                    const Sample lpR = vR + apStateR_[st];
                    apStateR_[st] = lpR + vR;
                    xR = xR - 2.0f * lpR;
                }
                phaserFbL_ = math::fastTanh(xL);
                phaserFbR_ = math::fastTanh(xR);
                wetL = 0.5f * (dryL + xL);
                wetR = 0.5f * (dryR + xR);
            } else {
                const Sample effFb = (activeMode_ == ChorusMode::Vibrato || activeMode_ == ChorusMode::Dimension) ? 0.0f : fb;
                bufL_[writePos_] = dryL + fbL_ * effFb;
                bufR_[writePos_] = dryR + fbR_ * effFb;

                const Sample tapL = readHermite(bufL_, writePos_, (baseDelayMs + lfo1 * modSpanMs) * 0.001f * sampleRate_);
                const Sample tapR = readHermite(bufR_, writePos_, (baseDelayMs + lfo2 * modSpanMs) * 0.001f * sampleRate_);

                if (activeMode_ == ChorusMode::Ensemble4Voice) {
                    const Sample lfo3 = 0.5f + 0.5f * std::sin(6.2831853f * (ensemblePhase_ + 0.25f));
                    const Sample lfo4 = 0.5f + 0.5f * std::cos(6.2831853f * (ensemblePhase_ + 0.75f));
                    wetL = 0.5f * (tapL + readHermite(bufL_, writePos_, (baseDelayMs * 1.35f + lfo3 * modSpanMs) * 0.001f * sampleRate_));
                    wetR = 0.5f * (tapR + readHermite(bufR_, writePos_, (baseDelayMs * 1.35f + lfo4 * modSpanMs) * 0.001f * sampleRate_));
                } else if (activeMode_ == ChorusMode::Dimension) {
                    const Sample tapL2 = readHermite(bufL_, writePos_, (baseDelayMs * 1.25f + (1.0f - lfo1) * modSpanMs) * 0.001f * sampleRate_);
                    const Sample tapR2 = readHermite(bufR_, writePos_, (baseDelayMs * 1.25f + (1.0f - lfo2) * modSpanMs) * 0.001f * sampleRate_);
                    const Sample diff = 0.5f * ((tapL - tapR2) - (tapR - tapL2));
                    wetL = dryL + diff * 0.85f;
                    wetR = dryR - diff * 0.85f;
                } else if (activeMode_ == ChorusMode::BbdVintage) {
                    const Sample tapL2 = readHermite(bufL_, writePos_, (baseDelayMs * 1.18f + (1.0f - lfo2) * modSpanMs) * 0.001f * sampleRate_);
                    const Sample tapR2 = readHermite(bufR_, writePos_, (baseDelayMs * 1.18f + (1.0f - lfo1) * modSpanMs) * 0.001f * sampleRate_);
                    bbdLpL_ += bbdLpCoeff_ * (0.5f * (tapL + tapL2) - bbdLpL_);
                    bbdLpR_ += bbdLpCoeff_ * (0.5f * (tapR + tapR2) - bbdLpR_);
                    wetL = math::fastTanh(bbdLpL_ * 1.12f) * 0.92f;
                    wetR = math::fastTanh(bbdLpR_ * 1.12f) * 0.92f;
                } else {
                    wetL = tapL;
                    wetR = tapR;
                }

                if (activeMode_ == ChorusMode::Flanger) {
                    fbL_ += flangerLpCoeff_ * (math::fastTanh(wetL) - fbL_);
                    fbR_ += flangerLpCoeff_ * (math::fastTanh(wetR) - fbR_);
                } else {
                    fbL_ = math::fastTanh(wetL);
                    fbR_ = math::fastTanh(wetR);
                }
            }

            const Sample mix = mixSmoother_.next() * modeFade_.next();
            outL[i] = dryL + mix * (wetL - dryL);
            outR[i] = dryR + mix * (wetR - dryR);

            writePos_ = (writePos_ + 1) % kBufferSize;
            phase_ += phaseInc;
            if (phase_ >= 1.0f) phase_ -= 1.0f;
            ensemblePhase_ += phaseInc * kEnsembleRateRatio;
            if (ensemblePhase_ >= 1.0f) ensemblePhase_ -= 1.0f;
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
    static Sample readHermite(const std::array<Sample, kBufferSize>& buf, std::size_t wPos, Sample delaySamples) noexcept {
        const Sample clamped = std::clamp(delaySamples, 2.0f, static_cast<Sample>(kBufferSize - 4));
        const auto dInt = static_cast<std::size_t>(clamped);
        const Sample t = clamped - static_cast<Sample>(dInt);
        const std::size_t i0 = (wPos + kBufferSize - dInt) % kBufferSize;
        const std::size_t im1 = (i0 + 1) % kBufferSize;
        const std::size_t i1 = (i0 + kBufferSize - 1) % kBufferSize;
        const std::size_t i2 = (i0 + kBufferSize - 2) % kBufferSize;

        const Sample ym1 = buf[im1], y0 = buf[i0], y1 = buf[i1], y2 = buf[i2];
        const Sample c1 = 0.5f * (y1 - ym1);
        const Sample c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
        const Sample c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
        return ((c3 * t + c2) * t + c1) * t + y0;
    }

    Sample sampleRate_{ 48000.0f }, flangerLpCoeff_{ 0.57f }, bbdLpCoeff_{ 0.67f };
    std::array<Sample, kBufferSize> bufL_{}, bufR_{};
    std::array<Sample, kPhaserStages> apStateL_{}, apStateR_{};
    std::size_t writePos_{ 0 };
    Sample phase_{ 0.0f }, ensemblePhase_{ 0.0f }, fbL_{ 0.0f }, fbR_{ 0.0f };
    Sample phaserFbL_{ 0.0f }, phaserFbR_{ 0.0f }, bbdLpL_{ 0.0f }, bbdLpR_{ 0.0f };
    ParameterSmoother mixSmoother_{}, feedbackSmoother_{}, delaySmoother_{}, spanSmoother_{}, modeFade_{};
    ChorusMode activeMode_{ ChorusMode::Classic2Voice };
    ChorusMode pendingMode_{ ChorusMode::Classic2Voice };
    bool hadWetSignal_{ false };
};

} // namespace shield::dsp
