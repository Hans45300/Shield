#pragma once

#include "common/Math.h"
#include "common/Types.h"
#include "dsp/filters/SvfFilter.h"
#include <cstddef>
#include <cstdint>

namespace shield::dsp {

struct NoiseBlockParams {
    Sample color{ static_cast<Sample>(0.0) }; // -1.0 (Brown) -> -0.5 (Pink) -> 0.0 (White) -> +0.5 (Blue) -> +1.0 (Violet)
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
        brown_ = prevWhite_ = prevBlue_ = static_cast<Sample>(0.0);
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
        const Sample color = math::clamp(p.color, static_cast<Sample>(-1.0), static_cast<Sample>(1.0));

        for (std::size_t i = 0; i < numSamples; ++i) {
            if (isSampleAndHold) {
                holdPhase_ += phaseInc;
                if (holdPhase_ >= static_cast<Sample>(1.0)) {
                    holdPhase_ -= static_cast<Sample>(1.0);
                    heldSample_ = generateColoredSample(color, density);
                }
                alignedOut[i] = heldSample_;
            } else {
                alignedOut[i] = generateColoredSample(color, density);
            }
        }

        if (p.resonance > static_cast<Sample>(1e-4) || p.drive > static_cast<Sample>(1.001)) {
            const Sample cutoff = math::clamp(effectiveRate, static_cast<Sample>(20.0), static_cast<Sample>(20000.0));
            const Sample morph = math::clamp(p.resonance * static_cast<Sample>(0.5), static_cast<Sample>(0.0), static_cast<Sample>(0.5));
            filter_.processBlock(FilterType::SvfMorph, cutoff, p.resonance, p.drive,
                                 nullptr, alignedOut, numSamples, FilterSlope::Slope12dB, morph, nullptr);
        }
    }

private:
    Sample generateColoredSample(Sample color, Sample density) noexcept {
        if (density < static_cast<Sample>(0.999)) {
            if (nextUniform01() > density * density) return static_cast<Sample>(0.0);
        }

        const Sample white = nextWhite();

        // Mise à jour continue des états pour éviter tout clic lors d'une modulation de couleur
        b0_ = 0.99886f * b0_ + white * 0.0555179f;
        b1_ = 0.99332f * b1_ + white * 0.0750759f;
        b2_ = 0.96900f * b2_ + white * 0.1538520f;
        b3_ = 0.86650f * b3_ + white * 0.3104856f;
        b4_ = 0.55000f * b4_ + white * 0.5329522f;
        b5_ = -0.7616f * b5_ - white * 0.0168980f;
        const Sample pink = math::clamp((b0_ + b1_ + b2_ + b3_ + b4_ + b5_ + b6_ + white * 0.5362f) * 0.18f, -1.0f, 1.0f);
        b6_ = white * 0.115926f;

        brown_ = (brown_ + 0.04f * white) / 1.04f;
        const Sample brown = math::clamp(brown_ * 3.5f, -1.0f, 1.0f);

        const Sample blue = math::clamp((white - prevWhite_) * 0.55f, -1.0f, 1.0f);
        prevWhite_ = white;

        const Sample violet = math::clamp((blue - prevBlue_) * 0.55f, -1.0f, 1.0f);
        prevBlue_ = blue;

        // Interpolation continue : -1.0 Brown -> -0.5 Pink -> 0.0 White -> +0.5 Blue -> +1.0 Violet
        if (color <= -0.5f) {
            const Sample t = (color + 1.0f) * 2.0f; // 0 (Brown) .. 1 (Pink)
            return brown + t * (pink - brown);
        }
        if (color <= 0.0f) {
            const Sample t = (color + 0.5f) * 2.0f; // 0 (Pink) .. 1 (White)
            return pink + t * (white - pink);
        }
        if (color <= 0.5f) {
            const Sample t = color * 2.0f;          // 0 (White) .. 1 (Blue)
            return white + t * (blue - white);
        }
        const Sample t = (color - 0.5f) * 2.0f;     // 0 (Blue) .. 1 (Violet)
        return blue + t * (violet - blue);
    }

    std::uint32_t nextBits24() noexcept {
        std::uint64_t x = state_;
        x ^= x >> 12; x ^= x << 25; x ^= x >> 27;
        state_ = x;
        return static_cast<std::uint32_t>((x * 0x2545F4914F6CDD1DULL) >> 40);
    }

    Sample nextUniform01() noexcept { return static_cast<Sample>(nextBits24()) * (1.0f / 16777216.0f); }
    Sample nextWhite() noexcept     { return static_cast<Sample>(nextBits24()) * (1.0f / 8388608.0f) - 1.0f; }

    Sample sampleRate_{ 48000.0f }, invSampleRate_{ 1.0f / 48000.0f };
    std::uint64_t state_{ 0x9E3779B97F4A7C15ULL };
    Sample b0_{ 0.0f }, b1_{ 0.0f }, b2_{ 0.0f }, b3_{ 0.0f }, b4_{ 0.0f }, b5_{ 0.0f }, b6_{ 0.0f };
    Sample brown_{ 0.0f }, prevWhite_{ 0.0f }, prevBlue_{ 0.0f };
    Sample holdPhase_{ 1.0f }, heldSample_{ 0.0f };
    SvfFilter filter_{};
};

} // namespace shield::dsp
