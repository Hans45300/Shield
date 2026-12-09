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

// Filtre ZDF State Variable Filter (topologie Cytomic / Simper) avec saturation analogique.
// Supporte la modulation audio-rate du Cutoff sans instabilité ni bruit de fermeture.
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
    }

    // Traitement d'un bloc mono en place (in-place)
    // cutoffModHz : buffer optionnel de fréquences de coupure modulées en AUDIO-RATE (Hz)
    void processBlock(FilterType type,
                      Sample baseCutoffHz,
                      Sample resonance,
                      Sample drive,
                      const Sample* cutoffModHz,
                      Sample* alignedBuffer,
                      std::size_t numSamples) noexcept {
        if (numSamples == 0) {
            return;
        }

        const Sample clampedRes = math::clamp(resonance, static_cast<Sample>(0.0), static_cast<Sample>(0.99));
        const Sample clampedDrive = math::clamp(drive, static_cast<Sample>(1.0), static_cast<Sample>(10.0));
        const Sample invDrive = static_cast<Sample>(1.0) / clampedDrive;
        const Sample k = static_cast<Sample>(2.0) * (static_cast<Sample>(1.0) - clampedRes);
        const bool hasDrive = (clampedDrive > static_cast<Sample>(1.001));

        if (cutoffModHz == nullptr) {
            // Chemin optimisé : coefficients calculés une seule fois pour tout le bloc
            const auto coeffs = computeCoefficients(baseCutoffHz, k);
            for (std::size_t i = 0; i < numSamples; ++i) {
                alignedBuffer[i] = tickSample(type, alignedBuffer[i], coeffs.a1, coeffs.a2, coeffs.a3, k, clampedDrive, invDrive, hasDrive);
            }
        } else {
            // Chemin Audio-Rate : recalcul des coefficients à chaque échantillon
            for (std::size_t i = 0; i < numSamples; ++i) {
                const auto coeffs = computeCoefficients(cutoffModHz[i], k);
                alignedBuffer[i] = tickSample(type, alignedBuffer[i], coeffs.a1, coeffs.a2, coeffs.a3, k, clampedDrive, invDrive, hasDrive);
            }
        }
    }

    // Évaluation statique de la courbe de réponse en fréquence (20 Hz -> 20 kHz) pour le FilterSnapshot UI
    static void evaluateMagnitudeResponse(FilterType type,
                                          Sample cutoffHz,
                                          Sample resonance,
                                          Sample sampleRate,
                                          std::span<Sample> destBins) noexcept {
        const std::size_t numBins = destBins.size();
        if (numBins == 0 || sampleRate <= static_cast<Sample>(0.0)) {
            return;
        }

        const Sample clampedCutoff = clampCutoff(cutoffHz, sampleRate);
        const Sample clampedRes = math::clamp(resonance, static_cast<Sample>(0.0), static_cast<Sample>(0.99));
        const Sample Q = static_cast<Sample>(1.0) / (static_cast<Sample>(2.0) * (static_cast<Sample>(1.0) - clampedRes));

        // Échelle logarithmique de 20 Hz à 20 000 Hz
        const Sample minLog = std::log10(static_cast<Sample>(20.0));
        const Sample maxLog = std::log10(static_cast<Sample>(20000.0));
        const Sample stepLog = (numBins > 1) ? (maxLog - minLog) / static_cast<Sample>(numBins - 1) : static_cast<Sample>(0.0);

        for (std::size_t i = 0; i < numBins; ++i) {
            const Sample freq = std::pow(static_cast<Sample>(10.0), minLog + static_cast<Sample>(i) * stepLog);
            const Sample ratio = freq / clampedCutoff;
            const Sample r2 = ratio * ratio;
            const Sample denom = std::sqrt((static_cast<Sample>(1.0) - r2) * (static_cast<Sample>(1.0) - r2) + (ratio / Q) * (ratio / Q));

            Sample mag = static_cast<Sample>(1.0);
            switch (type) {
                case FilterType::Lowpass:
                    mag = static_cast<Sample>(1.0) / denom;
                    break;
                case FilterType::Highpass:
                    mag = r2 / denom;
                    break;
                case FilterType::Bandpass:
                    mag = (ratio / Q) / denom;
                    break;
                case FilterType::Notch:
                    mag = std::abs(static_cast<Sample>(1.0) - r2) / denom;
                    break;
                default:
                    break;
            }
            destBins[i] = mag;
        }
    }

private:
    struct Coeffs {
        Sample a1{};
        Sample a2{};
        Sample a3{};
    };

    static Sample clampCutoff(Sample cutoffHz, Sample sampleRate) noexcept {
        const Sample maxNyquistSafe = sampleRate * static_cast<Sample>(0.45);
        return math::clamp(cutoffHz, static_cast<Sample>(10.0), maxNyquistSafe);
    }

    Coeffs computeCoefficients(Sample cutoffHz, Sample k) const noexcept {
        const Sample fc = clampCutoff(cutoffHz, sampleRate_);
        const Sample g = std::tan(math::kPi * fc * invSampleRate_);
        const Sample a1 = static_cast<Sample>(1.0) / (static_cast<Sample>(1.0) + g * (g + k));
        const Sample a2 = g * a1;
        const Sample a3 = g * a2;
        return { a1, a2, a3 };
    }

    Sample tickSample(FilterType type,
                      Sample v0,
                      Sample a1,
                      Sample a2,
                      Sample a3,
                      Sample k,
                      Sample drive,
                      Sample invDrive,
                      bool hasDrive) noexcept {
        const Sample input = hasDrive ? (math::fastTanh(v0 * drive) * invDrive) : v0;

        const Sample v3 = input - ic2eq_;
        const Sample v1 = a1 * ic1eq_ + a2 * v3;
        const Sample v2 = ic2eq_ + a2 * ic1eq_ + a3 * v3;

        ic1eq_ = static_cast<Sample>(2.0) * v1 - ic1eq_;
        ic2eq_ = static_cast<Sample>(2.0) * v2 - ic2eq_;

        switch (type) {
            case FilterType::Lowpass:  return v2;
            case FilterType::Bandpass: return v1;
            case FilterType::Highpass: return input - k * v1 - v2;
            case FilterType::Notch:    return input - k * v1;
            default:                   return v2;
        }
    }

    Sample sampleRate_{ static_cast<Sample>(48000.0) };
    Sample invSampleRate_{ static_cast<Sample>(1.0 / 48000.0) };

    // États internes des intégrateurs trapézoïdaux
    Sample ic1eq_{ static_cast<Sample>(0.0) };
    Sample ic2eq_{ static_cast<Sample>(0.0) };
};

} // namespace shield::dsp
