#pragma once

#include "common/Math.h"
#include "common/Types.h"
#include "dsp/filters/FilterTypes.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>

namespace shield::dsp {

// Filtre ZDF Transistor Ladder jusqu'à 6 pôles (12 / 18 / 24 / 36 dB/oct)
class LadderFilter {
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
                      FilterSlope slope = FilterSlope::Slope24dB,
                      const Sample* resonanceMod = nullptr,
                      const Sample* driveMod = nullptr) noexcept {
        const Sample maxFreq = sampleRate_ * 0.45f;
        const Sample res = math::clamp(resonance, 0.0f, 1.0f);
        const Sample k = std::pow(res, 1.65f) * 3.88f;
        const Sample safeDrive = std::max(0.1f, drive);
        const Sample satScale = 0.28f + 0.14f * std::max(0.0f, safeDrive - 1.0f);
        const Sample invSatScale = 1.0f / satScale;
        const std::size_t numStages = (slope == FilterSlope::Slope36dB) ? 6 : 4;
        const std::size_t outputStage = (slope == FilterSlope::Slope12dB) ? 1
                                      : (slope == FilterSlope::Slope18dB) ? 2
                                                                         : numStages - 1;

        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample cut = math::clamp((cutoffModHz != nullptr) ? cutoffModHz[i] : baseCutoffHz, 20.0f, maxFreq);
            const Sample targetG = std::tan(3.14159265358979323846f * cut * invSampleRate_);
            if (smoothedG_ < 0.0f) smoothedG_ = targetG;
            else smoothedG_ += gSlewCoeff_ * (targetG - smoothedG_);

            const Sample sampleRes = (resonanceMod != nullptr)
                ? math::clamp(resonanceMod[i], 0.0f, 1.0f)
                : res;
            const Sample sampleK = (resonanceMod != nullptr)
                ? std::pow(sampleRes, 1.65f) * 3.88f
                : k;
            const Sample sampleDrive = (driveMod != nullptr)
                ? std::max(0.1f, driveMod[i])
                : safeDrive;
            const Sample sampleSatScale = (driveMod != nullptr)
                ? 0.28f + 0.14f * std::max(0.0f, sampleDrive - 1.0f)
                : satScale;
            const Sample sampleInvSatScale = (driveMod != nullptr)
                ? 1.0f / sampleSatScale
                : invSatScale;

            const Sample g = smoothedG_;
            const Sample G = g / (1.0f + g);
            const Sample G2 = G * G, G3 = G2 * G, G4 = G2 * G2;

            Sample x = buf[i];
            if (sampleDrive > 1.001f) {
                const Sample d = 1.0f + (sampleDrive - 1.0f) * 0.45f;
                x = math::fastTanh(x * d * 0.65f) * (1.538f / std::sqrt(d));
            }

            // TPT : chaque étage produit G * entrée + (1 - G) * état.
            // La boucle ZDF se referme au quatrième étage, quelle que soit la pente.
            const Sample S = (1.0f - G) * (G3 * s_[0] + G2 * s_[1] + G * s_[2] + s_[3]);
            const Sample u = (x - sampleK * S) / (1.0f + sampleK * G4);

            Sample v = u;
            Sample rawOut = 0.0f;
            for (std::size_t p = 0; p < numStages; ++p) {
                const Sample delta = (v - s_[p]) * G;
                const Sample lp = s_[p] + delta;
                const Sample nextState = lp + delta;
                s_[p] = math::fastTanh(nextState * sampleSatScale) * sampleInvSatScale;
                v = lp;
                if (p == outputStage) {
                    rawOut = lp;
                }
            }

            buf[i] = rawOut * (1.0f + sampleRes * 0.30f);
        }
    }

    static Sample magnitudeAt(Sample cutoffHz, Sample resonance, FilterSlope slope, Sample freqHz, Sample sr) noexcept {
        const Sample g = std::tan(3.14159265358979323846f * math::clamp(cutoffHz, 20.0f, sr * 0.45f) / sr);
        const Sample k = std::pow(math::clamp(resonance, 0.0f, 1.0f), 1.65f) * 3.88f;
        const Sample w = 2.0f * 3.14159265358979323846f * freqHz / sr;
        const std::complex<Sample> zInv = std::polar(1.0f, -w);
        const std::complex<Sample> s = (1.0f - zInv) / (1.0f + zInv);
        const std::complex<Sample> p = g / (s + g);
        const std::complex<Sample> p2 = p * p;
        const std::complex<Sample> p4 = p2 * p2;

        std::complex<Sample> num = p4;
        if (slope == FilterSlope::Slope12dB)      num = p2;
        else if (slope == FilterSlope::Slope18dB) num = p2 * p;
        else if (slope == FilterSlope::Slope36dB) num = p4 * p2;

        return std::abs(num / (1.0f + k * p4));
    }

private:
    Sample sampleRate_{ 48000.0f }, invSampleRate_{ 1.0f / 48000.0f };
    Sample gSlewCoeff_{ 0.014f }, smoothedG_{ -1.0f };
    std::array<Sample, 6> s_{};
};

} // namespace shield::dsp
