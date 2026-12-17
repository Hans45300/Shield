#pragma once

#include "common/Math.h"
#include "common/Types.h"
#include "dsp/core/ParameterSmoother.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace shield::dsp {

struct ReverbParams {
    bool enabled{ false };
    Sample size{ 0.62f };
    Sample preDelaySec{ 0.015f };
    Sample damping{ 0.45f };
    Sample width{ 0.90f };
    Sample mix{ 0.32f };
};

class ReverbEffect {
public:
    static constexpr std::size_t kNumChannels = 8;
    static constexpr std::size_t kMaxPreDelay = 32768; // 150 ms jusqu'à 192 kHz
    static constexpr std::size_t kMaxTankLen  = 16384; // longueurs de base jusqu'à 192 kHz

    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > 0.0f) ? sampleRate : 48000.0f;
        const Sample scale = sampleRate_ / 48000.0f;
        constexpr std::array<std::size_t, kNumChannels> kBaseLens = { 1481, 1777, 2087, 2411, 2749, 3109, 3491, 3889 };
        for (std::size_t c = 0; c < kNumChannels; ++c) {
            tankLens_[c] = std::clamp<std::size_t>(static_cast<std::size_t>(kBaseLens[c] * scale), 64, kMaxTankLen - 1);
        }
        mixSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        sizeSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        preDelaySmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        dampingSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        widthSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        reset();
    }

    void reset() noexcept {
        preLineL_.fill(0.0f);
        preLineR_.fill(0.0f);
        for (auto& t : tanks_) t.fill(0.0f);
        lpState_.fill(0.0f);
        tankPos_.fill(0);
        prePos_ = 0;
        mixSmoother_.reset(0.0f);
        sizeSmoother_.reset(0.62f);
        preDelaySmoother_.reset(0.015f);
        dampingSmoother_.reset(0.45f);
        widthSmoother_.reset(0.90f);
        hadWetSignal_ = false;
    }

    void processBlock(const ReverbParams& p, Sample* outL, Sample* outR, std::size_t numSamples) noexcept {
        if (numSamples == 0) {
            return;
        }

        mixSmoother_.setTarget(p.enabled
            ? math::clamp(p.mix, 0.0f, 1.0f)
            : 0.0f);
        sizeSmoother_.setTarget(math::clamp(p.size, 0.05f, 1.0f));
        preDelaySmoother_.setTarget(math::clamp(p.preDelaySec, 0.0f, 0.15f));
        dampingSmoother_.setTarget(math::clamp(p.damping, 0.0f, 1.0f));
        widthSmoother_.setTarget(math::clamp(p.width, 0.0f, 1.0f));
        if (!p.enabled
            && !mixSmoother_.isSmoothing()
            && mixSmoother_.getCurrent() <= 1e-5f) {
            return;
        }
        hadWetSignal_ = true;

        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample mix = mixSmoother_.next();
            const Sample fbGain = 0.72f + sizeSmoother_.next() * 0.255f;
            const Sample dampG = 0.15f
                + (1.0f - dampingSmoother_.next()) * 0.75f;
            const Sample width = widthSmoother_.next();
            const auto preSamples = std::clamp<std::size_t>(
                static_cast<std::size_t>(preDelaySmoother_.next() * sampleRate_),
                1,
                kMaxPreDelay - 2);
            const Sample dryL = outL[i], dryR = outR[i];
            preLineL_[prePos_] = dryL;
            preLineR_[prePos_] = dryR;

            const std::size_t readPre = (prePos_ + kMaxPreDelay - preSamples) % kMaxPreDelay;
            const Sample inL = preLineL_[readPre];
            const Sample inR = preLineR_[readPre];
            prePos_ = (prePos_ + 1) % kMaxPreDelay;

            std::array<Sample, kNumChannels> d{};
            Sample sum = 0.0f;
            for (std::size_t c = 0; c < kNumChannels; ++c) {
                const Sample raw = tanks_[c][tankPos_[c]];
                lpState_[c] += dampG * (raw - lpState_[c]);
                d[c] = lpState_[c];
                sum += d[c];
            }

            // Matrice de diffusion orthogonale de Householder (FDN 8 canaux)
            const Sample householder = sum * (2.0f / static_cast<Sample>(kNumChannels));
            for (std::size_t c = 0; c < kNumChannels; ++c) {
                const Sample inj = ((c & 1) == 0 ? inL : inR) * 0.35f;
                tanks_[c][tankPos_[c]] = inj + (d[c] - householder) * fbGain;
                tankPos_[c] = (tankPos_[c] + 1) % tankLens_[c];
            }

            const Sample wetL = 0.35f * (d[0] + d[2] - d[4] + d[6]);
            const Sample wetR = 0.35f * (d[1] - d[3] + d[5] + d[7]);
            const Sample mid  = 0.5f * (wetL + wetR);
            const Sample side = 0.5f * (wetL - wetR) * width;

            outL[i] = dryL + mix * ((mid + side) - dryL);
            outR[i] = dryR + mix * ((mid - side) - dryR);
        }

        if (!p.enabled && mixSmoother_.getCurrent() <= 1e-4f && hadWetSignal_) {
            preLineL_.fill(0.0f);
            preLineR_.fill(0.0f);
            for (auto& tank : tanks_) {
                tank.fill(0.0f);
            }
            lpState_.fill(0.0f);
            tankPos_.fill(0);
            prePos_ = 0;
            hadWetSignal_ = false;
        }
    }

private:
    Sample sampleRate_{ 48000.0f };
    std::array<Sample, kMaxPreDelay> preLineL_{}, preLineR_{};
    std::array<std::array<Sample, kMaxTankLen>, kNumChannels> tanks_{};
    std::array<std::size_t, kNumChannels> tankLens_{}, tankPos_{};
    std::array<Sample, kNumChannels> lpState_{};
    std::size_t prePos_{ 0 };
    ParameterSmoother mixSmoother_{};
    ParameterSmoother sizeSmoother_{};
    ParameterSmoother preDelaySmoother_{};
    ParameterSmoother dampingSmoother_{};
    ParameterSmoother widthSmoother_{};
    bool hadWetSignal_{ false };
};

} // namespace shield::dsp
