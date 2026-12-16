#pragma once

#include "common/Types.h"
#include <array>
#include <cstddef>

namespace shield::dsp {

// Décimateur demi-bande 2x IIR polyphase (2 branches allpass d'ordre 3, réjection > 85 dB)
class HalfBand2xDecimator {
public:
    void reset() noexcept {
        stateA_.fill(static_cast<Sample>(0.0));
        stateB_.fill(static_cast<Sample>(0.0));
    }

    Sample processSample(Sample evenSample, Sample oddSample) noexcept {
        // Branche A (échantillons pairs x[2n])
        Sample a = evenSample;
        for (std::size_t k = 0; k < 3; ++k) {
            const Sample next = kCoeffsA[k] * (a - stateA_[k * 2 + 1]) + stateA_[k * 2];
            stateA_[k * 2] = a;
            stateA_[k * 2 + 1] = next;
            a = next;
        }

        // Branche B (échantillons impairs x[2n + 1])
        Sample b = oddSample;
        for (std::size_t k = 0; k < 3; ++k) {
            const Sample next = kCoeffsB[k] * (b - stateB_[k * 2 + 1]) + stateB_[k * 2];
            stateB_[k * 2] = b;
            stateB_[k * 2 + 1] = next;
            b = next;
        }

        return static_cast<Sample>(0.5) * (a + b);
    }

    void processBlock(const Sample* in2x, Sample* out1x, std::size_t numSamples1x) noexcept {
        for (std::size_t i = 0; i < numSamples1x; ++i) {
            out1x[i] = processSample(in2x[i * 2], in2x[i * 2 + 1]);
        }
    }

private:
    static constexpr std::array<Sample, 3> kCoeffsA = {
        static_cast<Sample>(0.07711507983241622),
        static_cast<Sample>(0.4820706250610472),
        static_cast<Sample>(0.8965786493545516)
    };
    static constexpr std::array<Sample, 3> kCoeffsB = {
        static_cast<Sample>(0.2659685265210946),
        static_cast<Sample>(0.6951327521587625),
        static_cast<Sample>(0.9779095257255175)
    };

    std::array<Sample, 6> stateA_{};
    std::array<Sample, 6> stateB_{};
};

} // namespace shield::dsp
