#pragma once

#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"
#include <array>
#include <cmath>

namespace shield::dsp {

// Conditionneur de fronts (Micro-Slew / Edge Softening).
// Transforme les discontinuités idéales (Square, Pulse, Stepped) en pentes continues
// afin que les processeurs non-linéaires (Fold, Bend, Clip) agissent pleinement sur le signal.
class EdgeConditioner {
public:
    EdgeConditioner() noexcept = default;

    void reset(Sample initialValue = static_cast<Sample>(0.0)) noexcept {
        z1_ = initialValue;
    }

    // Configure le coefficient de slew à partir d'un temps de montée en secondes (ex: 0.0f à 0.0005f)
    void setSlewTime(Sample slewTimeSeconds, Sample sampleRate) noexcept {
        if (slewTimeSeconds <= static_cast<Sample>(1e-7) || sampleRate <= static_cast<Sample>(0.0)) {
            coeff_ = static_cast<Sample>(1.0); // Bypass pur (aucun lissage)
            return;
        }
        coeff_ = static_cast<Sample>(1.0) - std::exp(static_cast<Sample>(-1.0) / (slewTimeSeconds * sampleRate));
    }

    bool isBypassed() const noexcept {
        return coeff_ >= static_cast<Sample>(0.9999);
    }

    // Traitement d'un bloc aligné en place (in-place)
    void processBlock(Sample* alignedBuffer, std::size_t numSamples) noexcept {
        if (isBypassed()) {
            if (numSamples > 0) {
                z1_ = alignedBuffer[numSamples - 1];
            }
            return;
        }

        // Récurrence IIR 1er ordre : y[n] = z1 + coeff * (x[n] - z1)
        Sample state = z1_;
        const Sample c = coeff_;
        for (std::size_t i = 0; i < numSamples; ++i) {
            state += c * (alignedBuffer[i] - state);
            alignedBuffer[i] = state;
        }
        z1_ = state;
    }

    // Évaluation circulaire sur une table de preview UI (N points sur une période [0, 1[)
    // Deux passes garantissent la continuité parfaite entre le point N-1 et le point 0.
    static void processPeriodicPreview(Sample* table, std::size_t numPoints, Sample slewAmount) noexcept {
        if (slewAmount <= static_cast<Sample>(1e-5) || numPoints == 0) {
            return;
        }
        // Coefficient normalisé indépendant de la résolution de la table UI
        const Sample normalizedTau = slewAmount * static_cast<Sample>(0.08) * static_cast<Sample>(numPoints);
        const Sample c = (normalizedTau <= static_cast<Sample>(1e-4))
            ? static_cast<Sample>(1.0)
            : static_cast<Sample>(1.0) - std::exp(static_cast<Sample>(-1.0) / normalizedTau);

        Sample state = table[numPoints - 1];
        for (int pass = 0; pass < 2; ++pass) {
            for (std::size_t i = 0; i < numPoints; ++i) {
                state += c * (table[i] - state);
                table[i] = state;
            }
        }
    }

private:
    Sample z1_{ static_cast<Sample>(0.0) };
    Sample coeff_{ static_cast<Sample>(1.0) };
};

} // namespace shield::dsp
