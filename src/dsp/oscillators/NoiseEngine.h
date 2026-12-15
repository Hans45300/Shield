#pragma once

#include "common/Math.h"
#include "common/Types.h"
#include "dsp/filters/SvfFilter.h"
#include <cstddef>
#include <cstdint>

namespace shield::dsp {

enum class NoiseColorType : std::uint8_t {
    White = 0,
    Pink,
    Brown,
    Count
};

struct NoiseBlockParams {
    NoiseColorType color{ NoiseColorType::White };
    Sample rateHz{ static_cast<Sample>(24000.0) };
    Sample density{ static_cast<Sample>(1.0) };
    Sample resonance{ static_cast<Sample>(0.0) };
    Sample drive{ static_cast<Sample>(1.0) };
    Sample level{ static_cast<Sample>(0.0) };
    Sample pan{ static_cast<Sample>(0.0) };
};

class NoiseEngine {
public:
    void prepare(Sample sampleRate, std::uint64_t seed) noexcept {
        sampleRate_ = (sampleRate > static_cast<Sample>(0.0)) ? sampleRate : static_cast<Sample>(48000.0);
        invSampleRate_ = static_cast<Sample>(1.0) / sampleRate_;
        filter_.prepare(sampleRate_);
        state_ = (seed != 0ULL) ? seed : 0x9E3779B97F4A7C15ULL;
        reset();
    }

    void reset() noexcept {
        b0_ = b1_ = b2_ = b3_ = b4_ = b5_ = b6_ = static_cast<Sample>(0.0);
        brown_ = static_cast<Sample>(0.0);
        holdPhase_ = static_cast<Sample>(1.0);
        heldSample_ = static_cast<Sample>(0.0);
        filter_.reset();
    }

    void processBlock(const NoiseBlockParams& p, Sample* alignedOut, std::size_t numSamples) noexcept {
        const Sample nyquist = sampleRate_ * static_cast<Sample>(0.48);
        const Sample effectiveRate = math::clamp(p.rateHz, static_cast<Sample>(10.0), nyquist);
        const Sample phaseInc = effectiveRate * invSampleRate_;
        const bool isSampleAndHold = (effectiveRate < nyquist * static_cast<Sample>(0.95));
        const Sample density = math::clamp(p.density, static_cast<Sample>(0.0), static_cast<Sample>(1.0));

        for (std::size_t i = 0; i < numSamples; ++i) {
            if (isSampleAndHold) {
                holdPhase_ += phaseInc;
                if (holdPhase_ >= static_cast<Sample>(1.0)) {
                    holdPhase_ -= static_cast<Sample>(1.0);
                    heldSample_ = generateColoredSample(p.color, density);
                }
                alignedOut[i] = heldSample_;
            } else {
                alignedOut[i] = generateColoredSample(p.color, density);
            }
        }

        // Filtrage résonant + Drive mutualisé via SvfFilter (mode BandPass/LowPass selon résonance)
        if (p.resonance > static_cast<Sample>(1e-4) || p.drive > static_cast<Sample>(1.001)) {
            const Sample cutoff = math::clamp(effectiveRate, static_cast<Sample>(20.0), static_cast<Sample>(20000.0));
            const Sample morph = math::clamp(p.resonance * static_cast<Sample>(0.5), static_cast<Sample>(0.0), static_cast<Sample>(0.5));
            filter_.processBlock(FilterType::Morph, cutoff, p.resonance, p.drive,
                                 nullptr, alignedOut, numSamples, FilterSlope::Slope12dB, morph, nullptr);
        }
    }

private:
    Sample generateColoredSample(NoiseColorType color, Sample density) noexcept {
        // Masque de densité granulaire (1.0 = flux continu, < 1.0 = impulsions clairsemées)
        if (density < static_cast<Sample>(0.999)) {
            const Sample gateRand = nextUniform01();
            if (gateRand > density * density) {
                return static_cast<Sample>(0.0);
            }
        }

        const Sample white = nextWhite();
        switch (color) {
            case NoiseColorType::White:
                return white;

            case NoiseColorType::Pink: {
                b0_ = static_cast<Sample>(0.99886) * b0_ + white * static_cast<Sample>(0.0555179);
                b1_ = static_cast<Sample>(0.99332) * b1_ + white * static_cast<Sample>(0.0750759);
                b2_ = static_cast<Sample>(0.96900) * b2_ + white * static_cast<Sample>(0.1538520);
                b3_ = static_cast<Sample>(0.86650) * b3_ + white * static_cast<Sample>(0.3104856);
                b4_ = static_cast<Sample>(0.55000) * b4_ + white * static_cast<Sample>(0.5329522);
                b5_ = static_cast<Sample>(-0.7616) * b5_ - white * static_cast<Sample>(0.0168980);
                const Sample pink = b0_ + b1_ + b2_ + b3_ + b4_ + b5_ + b6_ + white * static_cast<Sample>(0.5362);
                b6_ = white * static_cast<Sample>(0.115926);
                return math::clamp(pink * static_cast<Sample>(0.18), static_cast<Sample>(-1.0), static_cast<Sample>(1.0));
            }

            case NoiseColorType::Brown: {
                brown_ = (brown_ + static_cast<Sample>(0.04) * white) / static_cast<Sample>(1.04);
                return math::clamp(brown_ * static_cast<Sample>(3.5), static_cast<Sample>(-1.0), static_cast<Sample>(1.0));
            }

            default:
                return white;
        }
    }

    std::uint32_t nextBits24() noexcept {
        std::uint64_t x = state_;
        x ^= x >> 12;
        x ^= x << 25;
        x ^= x >> 27;
        state_ = x;
        return static_cast<std::uint32_t>((x * 0x2545F4914F6CDD1DULL) >> 40);
    }

    Sample nextUniform01() noexcept {
        return static_cast<Sample>(nextBits24()) * static_cast<Sample>(1.0 / 16777216.0);
    }

    Sample nextWhite() noexcept {
        return static_cast<Sample>(nextBits24()) * static_cast<Sample>(1.0 / 8388608.0) - static_cast<Sample>(1.0);
    }

    Sample sampleRate_{ static_cast<Sample>(48000.0) };
    Sample invSampleRate_{ static_cast<Sample>(1.0 / 48000.0) };
    std::uint64_t state_{ 0x9E3779B97F4A7C15ULL };

    Sample b0_{ 0.0 }, b1_{ 0.0 }, b2_{ 0.0 }, b3_{ 0.0 }, b4_{ 0.0 }, b5_{ 0.0 }, b6_{ 0.0 };
    Sample brown_{ 0.0 };
    Sample holdPhase_{ 1.0 };
    Sample heldSample_{ 0.0 };
    SvfFilter filter_{};
};

} // namespace shield::dsp
