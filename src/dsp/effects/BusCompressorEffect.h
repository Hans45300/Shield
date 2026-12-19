#pragma once

#include "common/Math.h"
#include "common/Types.h"
#include "dsp/core/ParameterSmoother.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace shield::dsp {

enum class CompressorMode : std::uint8_t {
    VcaGlue = 0,
    OptoSmooth = 1,
    ConsoleColor = 2
};

struct CompressorParams {
    bool enabled{ false };
    CompressorMode mode{ CompressorMode::VcaGlue };
    Sample thresholdDb{ -12.0f };
    Sample ratio{ 3.0f };
    Sample makeupDb{ 0.0f };
    Sample mix{ 1.0f };
};

class BusCompressorEffect {
public:
    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > 0.0f) ? sampleRate : 48000.0f;
        mixSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        threshSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        ratioSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        makeupSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        rmsCoeff_ = 1.0f - std::exp(-1.0f / std::max(4.0f, 0.008f * sampleRate_));
        reset();
    }

    void reset() noexcept {
        rmsSq_ = 0.0f;
        envDb_ = 0.0f;
        slowOptoDb_ = 0.0f;
        gainReductionDb_ = 0.0f;
        mixSmoother_.reset(0.0f);
        threshSmoother_.reset(-12.0f);
        ratioSmoother_.reset(3.0f);
        makeupSmoother_.reset(1.0f);
    }

    Sample gainReductionDb() const noexcept { return gainReductionDb_; }
    void processBlock(const CompressorParams& p, Sample* outL, Sample* outR, std::size_t numSamples) noexcept {
        if (numSamples == 0) return;

        mixSmoother_.setTarget(p.enabled ? math::clamp(p.mix, 0.0f, 1.0f) : 0.0f);
        if (!p.enabled && !mixSmoother_.isSmoothing() && mixSmoother_.getCurrent() <= 1e-5f) {
            gainReductionDb_ = 0.0f;
            return;
        }

        threshSmoother_.setTarget(std::clamp(p.thresholdDb, -30.0f, 0.0f));
        ratioSmoother_.setTarget(std::clamp(p.ratio, 1.5f, 10.0f));
        makeupSmoother_.setTarget(std::pow(10.0f, std::clamp(p.makeupDb, 0.0f, 12.0f) / 20.0f));

        const bool isOpto = (p.mode == CompressorMode::OptoSmooth);
        const bool isConsole = (p.mode == CompressorMode::ConsoleColor);
        const Sample attMs = isOpto ? 0.022f : (isConsole ? 0.006f : 0.010f);
        const Sample relMs = isOpto ? 0.160f : (isConsole ? 0.065f : 0.085f);
        const Sample attCoeff = 1.0f - std::exp(-1.0f / std::max(2.0f, attMs * sampleRate_));
        const Sample relCoeff = 1.0f - std::exp(-1.0f / std::max(8.0f, relMs * sampleRate_));
        const Sample optoSlowRel = 1.0f - std::exp(-1.0f / std::max(16.0f, 0.450f * sampleRate_));
        constexpr Sample kKneeWidthDb = 4.0f;

        Sample maxGrDb = 0.0f;

        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample threshDb = threshSmoother_.next();
            const Sample ratio = ratioSmoother_.next();
            const Sample makeupLin = makeupSmoother_.next();
            const Sample mix = mixSmoother_.next();

            const Sample dryL = outL[i];
            const Sample dryR = outR[i];

            // Détecteur stéréo lié (hybride RMS + Crête selon le mode)
            const Sample sq = 0.5f * (dryL * dryL + dryR * dryR);
            rmsSq_ += rmsCoeff_ * (sq - rmsSq_);
            const Sample rmsLevel = std::sqrt(std::max(1e-12f, rmsSq_));
            const Sample peakLevel = std::max({ std::abs(dryL), std::abs(dryR), 1e-6f });
            const Sample detLevel = isOpto ? rmsLevel : (0.65f * rmsLevel + 0.35f * peakLevel);
            const Sample levelDb = 20.0f * std::log10(detLevel);

            // Courbe de compression à coude progressif (Soft Knee)
            const Sample overDb = levelDb - threshDb;
            Sample targetGrDb = 0.0f;
            if (overDb > -0.5f * kKneeWidthDb) {
                const Sample slope = 1.0f - (1.0f / ratio);
                if (overDb < 0.5f * kKneeWidthDb) {
                    const Sample x = overDb + 0.5f * kKneeWidthDb;
                    targetGrDb = slope * (x * x) / (2.0f * kKneeWidthDb);
                } else {
                    targetGrDb = slope * overDb;
                }
            }

            // Enveloppe de réduction de gain
            if (targetGrDb > envDb_) {
                envDb_ += attCoeff * (targetGrDb - envDb_);
                if (isOpto) slowOptoDb_ += (attCoeff * 0.4f) * (targetGrDb - slowOptoDb_);
            } else {
                if (isOpto) {
                    slowOptoDb_ += optoSlowRel * (targetGrDb - slowOptoDb_);
                    const Sample targetRel = std::max(targetGrDb, slowOptoDb_ * 0.55f);
                    envDb_ += relCoeff * (targetRel - envDb_);
                } else {
                    envDb_ += relCoeff * (targetGrDb - envDb_);
                }
            }

            if (envDb_ > maxGrDb) maxGrDb = envDb_;

            const Sample gainLin = std::pow(10.0f, -envDb_ / 20.0f) * makeupLin;
            Sample wetL = dryL * gainLin;
            Sample wetR = dryR * gainLin;

            if (isConsole) {
                // Saturation harmonique de console/transformateur pilotée par la compression
                const Sample satDrive = 1.15f + std::min<Sample>(1.2f, envDb_ * 0.08f);
                wetL = math::fastTanh(wetL * satDrive) / math::fastTanh(satDrive);
                wetR = math::fastTanh(wetR * satDrive) / math::fastTanh(satDrive);
            }

            outL[i] = dryL + mix * (wetL - dryL);
            outR[i] = dryR + mix * (wetR - dryR);
        }

        gainReductionDb_ = p.enabled ? maxGrDb : static_cast<Sample>(0.0);
    }

private:
    Sample sampleRate_{ 48000.0f };
    Sample rmsCoeff_{ 0.002f };
    Sample rmsSq_{ 0.0f };
    Sample envDb_{ 0.0f };
    Sample slowOptoDb_{ 0.0f };
    Sample gainReductionDb_{ 0.0f };
    ParameterSmoother mixSmoother_{}, threshSmoother_{}, ratioSmoother_{}, makeupSmoother_{};
};

} // namespace shield::dsp
