#pragma once

#include "common/Math.h"
#include "common/Types.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>

namespace shield::dsp {

// Filtre ZDF Steiner-Parker 2 pôles (Sallen-Key à saturation de diodes, morphing LP -> BP -> HP)
class SteinerParkerFilter {
public:
    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > 0.0f) ? sampleRate : 48000.0f;
        invSampleRate_ = 1.0f / sampleRate_;
        reset();
    }

    void reset() noexcept {
        ic1eq_ = 0.0f;
        ic2eq_ = 0.0f;
    }

    void processBlock(Sample baseCutoffHz, Sample resonance, Sample drive,
                      const Sample* cutoffModHz, Sample* buf, std::size_t numSamples,
                      Sample baseMorph = 0.0f, const Sample* morphMod = nullptr,
                      const Sample* resonanceMod = nullptr,
                      const Sample* driveMod = nullptr) noexcept {
        const Sample maxFreq = sampleRate_ * 0.45f;
        const Sample res = math::clamp(resonance, 0.0f, 1.0f);
        const Sample r = 2.0f - 1.88f * std::pow(res, 1.25f);
        const Sample safeDrive = std::max(0.1f, drive);
        const Sample diodeDrive = 0.35f + res * 0.45f + std::max(0.0f, safeDrive - 1.0f) * 0.15f;
        const Sample invDiodeDrive = 1.0f / diodeDrive;

        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample cut = math::clamp((cutoffModHz != nullptr) ? cutoffModHz[i] : baseCutoffHz, 20.0f, maxFreq);
            const Sample g = std::tan(3.14159265358979323846f * cut * invSampleRate_);
            const Sample sampleRes = (resonanceMod != nullptr)
                ? math::clamp(resonanceMod[i], 0.0f, 1.0f)
                : res;
            const Sample sampleR = (resonanceMod != nullptr)
                ? 2.0f - 1.88f * std::pow(sampleRes, 1.25f)
                : r;
            const Sample sampleDrive = (driveMod != nullptr)
                ? std::max(0.1f, driveMod[i])
                : safeDrive;
            const Sample sampleDiodeDrive = (resonanceMod != nullptr || driveMod != nullptr)
                ? 0.35f + sampleRes * 0.45f + std::max(0.0f, sampleDrive - 1.0f) * 0.15f
                : diodeDrive;
            const Sample sampleInvDiodeDrive = (resonanceMod != nullptr || driveMod != nullptr)
                ? 1.0f / sampleDiodeDrive
                : invDiodeDrive;

            const Sample m = math::clamp((morphMod != nullptr) ? morphMod[i] : baseMorph, 0.0f, 1.0f);
            Sample wLp = 0.0f, wBp = 0.0f, wHp = 0.0f;
            if (m <= 0.5f) {
                wBp = m * 2.0f;
                wLp = 1.0f - wBp;
            } else {
                wHp = (m - 0.5f) * 2.0f;
                wBp = 1.0f - wHp;
            }

            Sample x = buf[i];
            if (sampleDrive > 1.001f) {
                const Sample d = 1.0f + (sampleDrive - 1.0f) * 0.45f;
                x = math::fastTanh(x * d * 0.65f) * (1.538f / std::sqrt(d));
            }

            const Sample a1 = 1.0f / (1.0f + g * (g + sampleR));
            const Sample a2 = g * a1;
            const Sample a3 = g * a2;

            const Sample v3 = x - ic2eq_;
            const Sample v1 = a1 * ic1eq_ + a2 * v3;
            const Sample v2 = ic2eq_ + a2 * ic1eq_ + a3 * v3;

            const Sample v1Scaled = v1 * sampleDiodeDrive;
            const Sample satV1 = math::fastTanh(v1Scaled + 0.06f * v1Scaled * v1Scaled) * sampleInvDiodeDrive;
            const Sample v2Scale = 0.35f + sampleRes * 0.25f;
            const Sample satV2 = math::fastTanh(v2 * v2Scale) / v2Scale;

            ic1eq_ = 2.0f * satV1 - ic1eq_;
            ic2eq_ = 2.0f * satV2 - ic2eq_;

            const Sample hp = x - sampleR * satV1 - satV2;
            const Sample bassBoost = 1.0f + sampleRes * 0.28f;
            buf[i] = (wLp * satV2 * bassBoost) + (wBp * satV1 * 1.10f) + (wHp * hp);
        }
    }

    static Sample magnitudeAt(Sample cutoffHz, Sample resonance, Sample morph, Sample freqHz, Sample sr) noexcept {
        const Sample g = std::tan(3.14159265358979323846f * math::clamp(cutoffHz, 20.0f, sr * 0.45f) / sr);
        const Sample r = 2.0f - 1.88f * std::pow(math::clamp(resonance, 0.0f, 1.0f), 1.25f);
        const Sample w = 2.0f * 3.14159265358979323846f * freqHz / sr;
        const std::complex<Sample> zInv = std::polar(1.0f, -w);
        const std::complex<Sample> s = (1.0f - zInv) / (1.0f + zInv);

        const Sample m = math::clamp(morph, 0.0f, 1.0f);
        const Sample wLp = (m <= 0.5f) ? (1.0f - m * 2.0f) : 0.0f;
        const Sample wBp = (m <= 0.5f) ? (m * 2.0f) : (1.0f - (m - 0.5f) * 2.0f);
        const Sample wHp = (m > 0.5f) ? ((m - 0.5f) * 2.0f) : 0.0f;

        const std::complex<Sample> denom = (s * s) + (r * g) * s + (g * g);
        const std::complex<Sample> num   = wLp * (g * g) + wBp * (g * s) + wHp * (s * s);
        return std::abs(num / denom);
    }

private:
    Sample sampleRate_{ 48000.0f }, invSampleRate_{ 1.0f / 48000.0f };
    Sample ic1eq_{ 0.0f }, ic2eq_{ 0.0f };
};

} // namespace shield::dsp
