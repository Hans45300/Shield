#pragma once

#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"
#include <cmath>

namespace shield::dsp {

// Lisseur exponentiel sans allocation pour éviter les clics sur les changements de paramètres.
class ParameterSmoother {
public:
    ParameterSmoother() noexcept = default;

    // Configure le temps de lissage en millisecondes (ex: 5.0f à 20.0f ms)
    void prepare(Sample sampleRate, Sample smoothingTimeMs = static_cast<Sample>(10.0)) noexcept {
        if (sampleRate <= static_cast<Sample>(0.0) || smoothingTimeMs <= static_cast<Sample>(0.0)) {
            coeff_ = static_cast<Sample>(1.0);
            return;
        }
        const Sample timeInSeconds = smoothingTimeMs * static_cast<Sample>(0.001);
        coeff_ = static_cast<Sample>(1.0) - std::exp(static_cast<Sample>(-1.0) / (timeInSeconds * sampleRate));
    }

    // Force la valeur immédiatement sans rampe (utile au déclenchement d'une note / chargement de preset)
    void reset(Sample value) noexcept {
        current_ = value;
        target_ = value;
    }

    void setTarget(Sample target) noexcept {
        target_ = target;
    }

    Sample getTarget() const noexcept {
        return target_;
    }

    Sample getCurrent() const noexcept {
        return current_;
    }

    // Retourne true si le lissage est toujours actif
    bool isSmoothing() const noexcept {
        return math::abs(target_ - current_) > kEpsilon;
    }

    // Avance d'un échantillon
    Sample next() noexcept {
        if (!isSmoothing()) {
            current_ = target_;
            return current_;
        }
        current_ += coeff_ * (target_ - current_);
        return current_;
    }

    // Remplit un buffer aligné sur numSamples (idéal pour alimenter ensuite une boucle SIMD)
    void fillBuffer(Sample* alignedDest, std::size_t numSamples) noexcept {
        if (!isSmoothing()) {
            current_ = target_;
            const auto valBatch = simd::Batch<Sample>(current_);
            std::size_t i = 0;
            const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
            for (; i < vecEnd; i += simd::kWidth) {
                simd::store(&alignedDest[i], valBatch);
            }
            for (; i < numSamples; ++i) {
                alignedDest[i] = current_;
            }
            return;
        }

        for (std::size_t i = 0; i < numSamples; ++i) {
            alignedDest[i] = next();
        }
    }

private:
    static constexpr Sample kEpsilon = static_cast<Sample>(1e-6);

    Sample current_{ static_cast<Sample>(0.0) };
    Sample target_{ static_cast<Sample>(0.0) };
    Sample coeff_{ static_cast<Sample>(1.0) };
};

} // namespace shield::dsp
