#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "dsp/effects/DistortionEffect.h"
#include <array>
#include <cmath>

using namespace shield;
using namespace shield::dsp;
using Catch::Approx;

TEST_CASE("DistortionEffect - All 8 modes produce finite bounded output and harmonic enrichment", "[dsp][effects][distortion]") {
    constexpr Sample kSr = 48000.0f;
    constexpr std::size_t kBlock = 512;

    DistortionEffect dist;
    dist.prepare(kSr);

    DistortionParams p{};
    p.enabled = true;
    p.drive = 6.0f;
    p.toneHz = 12000.0f;
    p.mix = 1.0f;

    const std::array<DistortionMode, 8> modes = {
        DistortionMode::Tube, DistortionMode::Tape, DistortionMode::Diode,
        DistortionMode::HardClip, DistortionMode::Wavefold, DistortionMode::Bitcrush,
        DistortionMode::Fuzz, DistortionMode::Rectify
    };

    for (auto mode : modes) {
        dist.reset();
        p.mode = mode;

        std::array<Sample, kBlock> bufL{}, bufR{};
        for (std::size_t i = 0; i < kBlock; ++i) {
            const Sample s = 0.5f * std::sin(2.0f * 3.14159265f * 440.0f * static_cast<Sample>(i) / kSr);
            bufL[i] = s;
            bufR[i] = -s;
        }

        dist.processBlock(p, bufL.data(), bufR.data(), kBlock);

        double energy = 0.0;
        for (std::size_t i = 0; i < kBlock; ++i) {
            REQUIRE(std::isfinite(bufL[i]));
            REQUIRE(std::isfinite(bufR[i]));
            REQUIRE(std::abs(bufL[i]) <= 1.5f);
            energy += static_cast<double>(bufL[i]) * static_cast<double>(bufL[i]);
        }
        REQUIRE(energy > 1.0);
    }

    // Vérification de l'asymétrie harmonique du mode Diode (composante DC non nulle sur sinusoïde symétrique)
    dist.reset();
    p.mode = DistortionMode::Diode;
    p.drive = 10.0f;
    std::array<Sample, 1024> asymL{}, asymR{};
    for (std::size_t i = 0; i < asymL.size(); ++i) {
        asymL[i] = 0.6f * std::sin(2.0f * 3.14159265f * 220.0f * static_cast<Sample>(i) / kSr);
        asymR[i] = asymL[i];
    }
    dist.processBlock(p, asymL.data(), asymR.data(), asymL.size());
    double mean = 0.0;
    for (std::size_t i = 256; i < asymL.size(); ++i) mean += asymL[i];
    mean /= static_cast<double>(asymL.size() - 256);
    REQUIRE(std::abs(mean) > 0.01);
}

TEST_CASE("DistortionEffect - Bias introduces even-harmonic asymmetry without DC offset", "[dsp][effects][distortion]") {
    constexpr Sample kSr = 48000.0f;
    constexpr std::size_t kBlock = 1024;

    DistortionEffect dist;
    dist.prepare(kSr);

    DistortionParams p{};
    p.enabled = true;
    p.mode = DistortionMode::Tube;
    p.drive = 4.0f;
    p.toneHz = 16000.0f;
    p.mix = 1.0f;

    auto render = [&](Sample biasVal) {
        dist.reset();
        p.bias = biasVal;
        std::array<Sample, kBlock> outL{}, outR{};
        for (int b = 0; b < 4; ++b) {
            for (std::size_t i = 0; i < kBlock; ++i) {
                const Sample s = 0.5f * std::sin(2.0f * 3.14159265f * 220.0f * static_cast<Sample>(b * kBlock + i) / kSr);
                outL[i] = s;
                outR[i] = s;
            }
            dist.processBlock(p, outL.data(), outR.data(), kBlock);
        }
        return outL;
    };

    const auto noBias = render(0.0f);
    const auto withBias = render(0.85f);

    double diffSq = 0.0;
    double dcSum = 0.0;
    for (std::size_t i = 0; i < kBlock; ++i) {
        REQUIRE(std::isfinite(withBias[i]));
        const double d = static_cast<double>(withBias[i] - noBias[i]);
        diffSq += d * d;
        dcSum += withBias[i];
    }
    REQUIRE(diffSq > 1.0);
    REQUIRE(std::abs(dcSum / static_cast<double>(kBlock)) < 0.05);
}
