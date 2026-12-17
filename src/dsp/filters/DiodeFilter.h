#pragma once

#include "common/Math.h"
#include "common/Types.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>

namespace shield::dsp {

// Filtre ZDF Diode Ladder asymétrique (caractère TB-303 / EMS VCS3)
class DiodeFilter {
public:
    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > 0.0f) ? sampleRate : 48000.0f;
        invSampleRate_ = 1.0f / sampleRate_;
        gSlewCoeff_ = 1.0f - std::exp(-1.0f / (sampleRate_ * 0.0015f));
        reset();
    }

    void reset() noexcept {
        s_.fill(0.0f);
        smoothedG_ = -1.0f;
    }

    void processBlock(Sample baseCutoffHz, Sample resonance, Sample drive,
                      const Sample* cutoffModHz, Sample* buf, std::size_t numSamples,
                      const Sample* resonanceMod = nullptr,
                      const Sample* driveMod = nullptr) noexcept {
        const Sample maxFreq = sampleRate_ * 0.45f;
        const Sample res = math::clamp(resonance, 0.0f, 1.0f);
        const Sample k = std::pow(res, 1.75f) * 13.8f;
        const Sample safeDrive = std::max(0.1f, drive);
        const Sample stageScale = 0.30f + 0.12f * std::max(0.0f, safeDrive - 1.0f);
        const Sample invStageScale = 1.0f / stageScale;

        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample cut = math::clamp((cutoffModHz != nullptr) ? cutoffModHz[i] : baseCutoffHz, 20.0f, maxFreq);
            const Sample targetG = std::tan(3.14159265358979323846f * cut * invSampleRate_);
            if (smoothedG_ < 0.0f) smoothedG_ = targetG;
            else smoothedG_ += gSlewCoeff_ * (targetG - smoothedG_);

            const Sample sampleRes = (resonanceMod != nullptr)
                ? math::clamp(resonanceMod[i], 0.0f, 1.0f)
                : res;
            const Sample sampleK = (resonanceMod != nullptr)
                ? std::pow(sampleRes, 1.75f) * 13.8f
                : k;
            const Sample sampleDrive = (driveMod != nullptr)
                ? std::max(0.1f, driveMod[i])
                : safeDrive;
            const Sample sampleStageScale = (driveMod != nullptr)
                ? 0.30f + 0.12f * std::max(0.0f, sampleDrive - 1.0f)
                : stageScale;
            const Sample sampleInvStageScale = (driveMod != nullptr)
                ? 1.0f / sampleStageScale
                : invStageScale;

            const Sample g = smoothedG_;
            const Sample a1 = g / (1.0f + g);
            const Sample a2 = g / (1.0f + g - 0.5f * g * a1);
            const Sample a3 = g / (1.0f + g - 0.5f * g * a2);
            const Sample a4 = g / (1.0f + g - g * a3);

            const Sample G4 = 0.5f * a1 * a2 * a3 * a4;
            const Sample S = a4 * (a3 * (a2 * (0.5f * s_[0]) + s_[1]) + s_[2]) + s_[3];

            Sample x = buf[i];
            if (sampleDrive > 1.001f) {
                const Sample d = 1.0f + (sampleDrive - 1.0f) * 0.45f;
                x = math::fastTanh(x * d * 0.65f) * (1.538f / std::sqrt(d));
            }

            const Sample fbScale = 0.45f + sampleRes * 0.35f;
            const Sample fb = math::fastTanh(S * fbScale) / fbScale;
            const Sample u = (x - sampleK * fb) / (1.0f + sampleK * G4);

            const Sample y0 = u * a1 + s_[0];
            s_[0] = math::fastTanh((2.0f * y0 - s_[0]) * sampleStageScale) * sampleInvStageScale;

            const Sample y1 = (0.5f * y0 + s_[1]) * a2 + s_[1];
            s_[1] = math::fastTanh((2.0f * y1 - s_[1]) * sampleStageScale) * sampleInvStageScale;

            const Sample y2 = (0.5f * y1 + s_[2]) * a3 + s_[2];
            s_[2] = math::fastTanh((2.0f * y2 - s_[2]) * sampleStageScale) * sampleInvStageScale;

            const Sample y3 = (0.5f * y2 + s_[3]) * a4 + s_[3];
            s_[3] = math::fastTanh((2.0f * y3 - s_[3]) * sampleStageScale) * sampleInvStageScale;

            buf[i] = y3 * (1.55f + sampleRes * 0.65f);
        }
    }

    static Sample magnitudeAt(Sample cutoffHz, Sample resonance, Sample freqHz, Sample sr) noexcept {
        const Sample g = std::tan(3.14159265358979323846f * math::clamp(cutoffHz, 20.0f, sr * 0.45f) / sr);
        const Sample res = math::clamp(resonance, 0.0f, 1.0f);
        const Sample k = std::pow(res, 1.75f) * 13.8f;
        const Sample w = 2.0f * 3.14159265358979323846f * freqHz / sr;
        const std::complex<Sample> zInv = std::polar(1.0f, -w);
        const std::complex<Sample> s = (1.0f - zInv) / (1.0f + zInv);
        const std::complex<Sample> r = s / g;
        const std::complex<Sample> denom = (r + 1.0f) * ((r + 1.0f) * ((r + 1.0f) * (r + 1.0f) - 0.5f) - 0.5f) - 0.5f;
        const std::complex<Sample> H0 = 0.5f / denom;
        return std::abs(H0 / (1.0f + k * H0)) * (1.55f + res * 0.65f);
    }

private:
    Sample sampleRate_{ 48000.0f }, invSampleRate_{ 1.0f / 48000.0f };
    Sample gSlewCoeff_{ 0.014f }, smoothedG_{ -1.0f };
    std::array<Sample, 4> s_{};
};

} // namespace shield::dsp
