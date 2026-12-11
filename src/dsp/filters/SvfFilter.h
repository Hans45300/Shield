#pragma once

#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <span>

namespace shield::dsp {

enum class FilterType : std::uint8_t {
    Lowpass = 0,
    Highpass,
    Bandpass,
    Notch,
    Count
};

enum class FilterSlope : std::uint8_t {
    Slope12dB = 0, // 2 pôles (12 dB/oct)
    Slope18dB,     // 3 pôles (18 dB/oct : 2 pôles + 1 pôle ZDF)
    Slope24dB,     // 4 pôles (24 dB/oct : 2 pôles + 2 pôles Butterworth ZDF)
    Count
};

// Filtre ZDF State Variable Filter (topologie Cytomic / Simper) avec saturation analogique
// et pentes commutables 12 / 18 / 24 dB/oct.
class SvfFilter {
public:
    SvfFilter() noexcept = default;

    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > static_cast<Sample>(0.0)) ? sampleRate : static_cast<Sample>(48000.0);
        invSampleRate_ = static_cast<Sample>(1.0) / sampleRate_;
        reset();
    }

    void reset() noexcept {
        ic1eq_ = static_cast<Sample>(0.0);
        ic2eq_ = static_cast<Sample>(0.0);
        ic1eqStage2_ = static_cast<Sample>(0.0);
        ic2eqStage2_ = static_cast<Sample>(0.0);
        onePoleState_ = static_cast<Sample>(0.0);
    }

    void processBlock(FilterType type,
                      Sample baseCutoffHz,
                      Sample resonance,
                      Sample drive,
                      const Sample* cutoffModHz,
                      Sample* alignedBuffer,
                      std::size_t numSamples,
                      FilterSlope slope = FilterSlope::Slope12dB) noexcept {
        if (numSamples == 0) {
            return;
        }

        const Sample maxFreq = sampleRate_ * static_cast<Sample>(0.45);
        const Sample clampedRes = math::clamp(resonance, static_cast<Sample>(0.0), static_cast<Sample>(1.0));
        const Sample k = static_cast<Sample>(2.0) - static_cast<Sample>(1.96) * clampedRes;
        const Sample safeDrive = std::max(static_cast<Sample>(0.1), drive);

        // Pré-calcul des coefficients si le Cutoff est statique sur le bloc
        Sample staticCut = math::clamp(baseCutoffHz, static_cast<Sample>(20.0), maxFreq);
        Sample staticG = std::tan(static_cast<Sample>(3.14159265358979323846) * staticCut * invSampleRate_);

        constexpr Sample kButterworthK = static_cast<Sample>(1.41421356237309504880);

        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample cut = (cutoffModHz != nullptr)
                ? math::clamp(cutoffModHz[i], static_cast<Sample>(20.0), maxFreq)
                : staticCut;

            const Sample g = (cutoffModHz != nullptr)
                ? std::tan(static_cast<Sample>(3.14159265358979323846) * cut * invSampleRate_)
                : staticG;

            // --- ÉTAGE 1 : 2 pôles ZDF avec résonance et saturation ---
            const Sample a1 = static_cast<Sample>(1.0) / (static_cast<Sample>(1.0) + g * (g + k));
            const Sample a2 = g * a1;
            const Sample a3 = g * a2;

            Sample v0 = alignedBuffer[i];
            if (safeDrive > static_cast<Sample>(1.001)) {
                v0 = math::fastTanh(v0 * safeDrive);
            }

            const Sample v3 = v0 - ic2eq_;
            const Sample v1 = a1 * ic1eq_ + a2 * v3;
            const Sample v2 = ic2eq_ + a2 * ic1eq_ + a3 * v3;

            ic1eq_ = static_cast<Sample>(2.0) * v1 - ic1eq_;
            ic2eq_ = static_cast<Sample>(2.0) * v2 - ic2eq_;

            Sample out = selectOutput(type, v0, v1, v2, k);

            // --- ÉTAGE 2 OPTIONNEL (18 dB ou 24 dB) ---
            if (slope == FilterSlope::Slope18dB) {
                // 1 pôle ZDF supplémentaire (+6 dB/oct -> 18 dB/oct)
                const Sample g1 = g / (static_cast<Sample>(1.0) + g);
                const Sample v1p = (out - onePoleState_) * g1;
                const Sample lp1p = v1p + onePoleState_;
                onePoleState_ = lp1p + v1p;

                out = (type == FilterType::Highpass) ? (out - lp1p) : lp1p;
            } else if (slope == FilterSlope::Slope24dB) {
                // 2e étage 2 pôles ZDF amorti Butterworth (+12 dB/oct -> 24 dB/oct)
                const Sample b1 = static_cast<Sample>(1.0) / (static_cast<Sample>(1.0) + g * (g + kButterworthK));
                const Sample b2 = g * b1;
                const Sample b3 = g * b2;

                const Sample s3 = out - ic2eqStage2_;
                const Sample s1 = b1 * ic1eqStage2_ + b2 * s3;
                const Sample s2 = ic2eqStage2_ + b2 * ic1eqStage2_ + b3 * s3;

                ic1eqStage2_ = static_cast<Sample>(2.0) * s1 - ic1eqStage2_;
                ic2eqStage2_ = static_cast<Sample>(2.0) * s2 - ic2eqStage2_;

                out = selectOutput(type, out, s1, s2, kButterworthK);
            }

            alignedBuffer[i] = out;
        }
    }

    // Évalue la réponse fréquentielle (magnitude linéaire) sur un tableau de fréquences (Hz)
    static void evaluateMagnitudeResponse(FilterType type,
                                          Sample cutoffHz,
                                          Sample resonance,
                                          Sample sampleRate,
                                          std::span<Sample> outMagnitudes) noexcept {
        const std::size_t count = outMagnitudes.size();
        if (count == 0) {
            return;
        }

        const Sample sr = (sampleRate > static_cast<Sample>(0.0)) ? sampleRate : static_cast<Sample>(48000.0);
        const Sample clampedCut = math::clamp(cutoffHz, static_cast<Sample>(20.0), sr * static_cast<Sample>(0.45));
        const Sample g = std::tan(static_cast<Sample>(3.14159265358979323846) * clampedCut / sr);
        const Sample clampedRes = math::clamp(resonance, static_cast<Sample>(0.0), static_cast<Sample>(1.0));
        const Sample k = static_cast<Sample>(2.0) - static_cast<Sample>(1.96) * clampedRes;

        constexpr Sample kMinFreq = static_cast<Sample>(20.0);
        constexpr Sample kMaxFreq = static_cast<Sample>(20000.0);
        const Sample logRatio = std::log2(kMaxFreq / kMinFreq);

        for (std::size_t i = 0; i < count; ++i) {
            const Sample norm = (count > 1)
                ? static_cast<Sample>(i) / static_cast<Sample>(count - 1)
                : static_cast<Sample>(0.0);
            const Sample freq = kMinFreq * std::exp2(norm * logRatio);

            const Sample w = static_cast<Sample>(2.0) * static_cast<Sample>(3.14159265358979323846) * freq / sr;
            const std::complex<Sample> zInv = std::polar(static_cast<Sample>(1.0), -w);
            const std::complex<Sample> s = (static_cast<Sample>(1.0) - zInv) / (static_cast<Sample>(1.0) + zInv);

            const std::complex<Sample> denom = (s * s) + (k * g) * s + (g * g);
            std::complex<Sample> num{};

            switch (type) {
                case FilterType::Highpass: num = s * s; break;
                case FilterType::Bandpass: num = g * s; break;
                case FilterType::Notch:    num = (s * s) + (g * g); break;
                case FilterType::Lowpass:
                default:                   num = std::complex<Sample>(g * g, static_cast<Sample>(0.0)); break;
            }

            outMagnitudes[i] = std::abs(num / denom);
        }
    }

private:
    static Sample selectOutput(FilterType type, Sample v0, Sample v1, Sample v2, Sample k) noexcept {
        switch (type) {
            case FilterType::Highpass: return v0 - k * v1 - v2;
            case FilterType::Bandpass: return v1;
            case FilterType::Notch:    return v0 - k * v1;
            case FilterType::Lowpass:
            default:                   return v2;
        }
    }

    Sample sampleRate_{ static_cast<Sample>(48000.0) };
    Sample invSampleRate_{ static_cast<Sample>(1.0 / 48000.0) };

    // État étage 1 (12 dB)
    Sample ic1eq_{ static_cast<Sample>(0.0) };
    Sample ic2eq_{ static_cast<Sample>(0.0) };

    // État étage 2 (24 dB)
    Sample ic1eqStage2_{ static_cast<Sample>(0.0) };
    Sample ic2eqStage2_{ static_cast<Sample>(0.0) };

    // État 1 pôle (18 dB)
    Sample onePoleState_{ static_cast<Sample>(0.0) };
};

} // namespace shield::dsp
