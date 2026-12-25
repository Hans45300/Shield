#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "dsp/effects/ReverbEffect.h"
#include <array>
#include <cmath>

using namespace shield;
using namespace shield::dsp;
using Catch::Approx;

namespace {
Sample computeRms(const Sample* buf, std::size_t n) noexcept {
    double sum = 0.0;
    for (std::size_t i = 0; i < n; ++i) sum += static_cast<double>(buf[i]) * static_cast<double>(buf[i]);
    return static_cast<Sample>(std::sqrt(sum / static_cast<double>(n)));
}
} // namespace

TEST_CASE("ReverbEffect - Hall, Plate, Shimmer and Freeze stability and behavior", "[dsp][effects][reverb]") {
    constexpr Sample kSr = 48000.0f;
    constexpr std::size_t kBlock = 512;

    ReverbEffect rev;
    rev.prepare(kSr);

    ReverbParams p{};
    p.enabled = true;
    p.size = 0.7f;
    p.preDelaySec = 0.01f;
    p.damping = 0.35f;
    p.width = 1.0f;
    p.mix = 1.0f;

    // Excitation par impulsion puis silence
    std::array<Sample, kBlock> bufL{}, bufR{};
    bufL[0] = 0.8f;
    bufR[0] = -0.8f;

    p.mode = ReverbMode::Hall;
    rev.processBlock(p, bufL.data(), bufR.data(), kBlock);
    for (std::size_t i = 0; i < kBlock; ++i) {
        REQUIRE(std::isfinite(bufL[i]));
        REQUIRE(std::isfinite(bufR[i]));
    }

    // Passage en mode Shimmer : génère une queue harmonique soutenue
    p.mode = ReverbMode::Shimmer;
    for (int b = 0; b < 12; ++b) {
        bufL.fill(0.0f); bufR.fill(0.0f);
        rev.processBlock(p, bufL.data(), bufR.data(), kBlock);
    }
    const Sample shimmerRms = computeRms(bufL.data(), kBlock);
    REQUIRE(shimmerRms > 0.001f);

    // Passage en mode Freeze : la queue est maintenue sans atténuation rapide
    p.mode = ReverbMode::Freeze;
    for (int b = 0; b < 30; ++b) {
        bufL.fill(0.0f); bufR.fill(0.0f);
        rev.processBlock(p, bufL.data(), bufR.data(), kBlock);
    }
    const Sample freezeRms = computeRms(bufL.data(), kBlock);
    REQUIRE(freezeRms > shimmerRms * 0.4f);
    REQUIRE(freezeRms < 1.5f);

    // Vérification à 96 kHz et balayage de Pre-Delay (absence de craquement / saut d'index)
    rev.prepare(96000.0f);
    p.mode = ReverbMode::Shimmer;
    p.mix = 0.7f;
    for (int b = 0; b < 16; ++b) {
        p.preDelaySec = 0.005f + 0.01f * static_cast<Sample>(b % 4);
        for (std::size_t i = 0; i < kBlock; ++i) {
            const Sample s = (b == 0 && i < 64) ? 0.5f * std::sin(0.1f * static_cast<Sample>(i)) : 0.0f;
            bufL[i] = s;
            bufR[i] = s;
        }
        rev.processBlock(p, bufL.data(), bufR.data(), kBlock);
        for (std::size_t i = 1; i < kBlock; ++i) {
            REQUIRE(std::isfinite(bufL[i]));
            REQUIRE(std::abs(bufL[i] - bufL[i - 1]) < 0.25f);
        }
    }
}

TEST_CASE("ReverbEffect - Cathedral and Bloom modes produce distinct long and diffusive tails", "[dsp][effects][reverb]") {
    constexpr Sample kSr = 48000.0f;
    constexpr std::size_t kBlock = 512;

    ReverbEffect rev;
    rev.prepare(kSr);

    ReverbParams p{};
    p.enabled = true;
    p.size = 0.8f;
    p.preDelaySec = 0.005f;
    p.damping = 0.3f;
    p.width = 1.0f;
    p.mix = 1.0f;

    for (auto mode : { ReverbMode::Cathedral, ReverbMode::Bloom }) {
        rev.reset();
        p.mode = mode;

        std::array<Sample, kBlock> bufL{}, bufR{};
        bufL[0] = 0.8f;
        bufR[0] = -0.8f;

        for (int b = 0; b < 16; ++b) {
            if (b > 0) { bufL.fill(0.0f); bufR.fill(0.0f); }
            rev.processBlock(p, bufL.data(), bufR.data(), kBlock);
            for (std::size_t i = 0; i < kBlock; ++i) {
                REQUIRE(std::isfinite(bufL[i]));
                REQUIRE(std::isfinite(bufR[i]));
                REQUIRE(std::abs(bufL[i]) < 1.5f);
            }
        }
        REQUIRE(computeRms(bufL.data(), kBlock) > 0.0005f);
    }
}

TEST_CASE("ReverbEffect - Low-cut high-pass attenuates low-frequency energy in reverb tail", "[dsp][effects][reverb]") {
    constexpr Sample kSr = 48000.0f;
    constexpr std::size_t kBlock = 512;

    ReverbEffect rev;
    rev.prepare(kSr);

    ReverbParams p{};
    p.enabled = true;
    p.mode = ReverbMode::Hall;
    p.size = 0.85f;
    p.preDelaySec = 0.005f;
    p.damping = 0.2f;
    p.width = 1.0f;
    p.mix = 1.0f;

    auto renderLowFreqTail = [&](Sample lowCutHz) {
        rev.reset();
        p.lowCutHz = lowCutHz;
        std::array<Sample, kBlock> bufL{}, bufR{};
        for (int b = 0; b < 12; ++b) {
            for (std::size_t i = 0; i < kBlock; ++i) {
                const Sample s = (b < 4)
                    ? 0.7f * std::sin(2.0f * 3.14159265f * 65.0f * static_cast<Sample>(b * kBlock + i) / kSr)
                    : 0.0f;
                bufL[i] = s;
                bufR[i] = s;
            }
            rev.processBlock(p, bufL.data(), bufR.data(), kBlock);
        }
        return computeRms(bufL.data(), kBlock);
    };

    const Sample rmsFullBass = renderLowFreqTail(20.0f);
    const Sample rmsHighCut = renderLowFreqTail(550.0f);

    REQUIRE(rmsFullBass > 0.01f);
    REQUIRE(rmsHighCut < rmsFullBass * 0.45f);
}
