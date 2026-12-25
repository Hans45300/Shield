#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "dsp/effects/BusCompressorEffect.h"
#include <array>
#include <cmath>

using namespace shield;
using namespace shield::dsp;
using Catch::Approx;

TEST_CASE("BusCompressorEffect - Reduces dynamic range across all 3 modes with parallel mix", "[dsp][effects][compressor]") {
    constexpr Sample kSr = 48000.0f;
    constexpr std::size_t kBlock = 1024;

    BusCompressorEffect comp;
    comp.prepare(kSr);

    CompressorParams p{};
    p.enabled = true;
    p.thresholdDb = -18.0f;
    p.ratio = 4.0f;
    p.makeupDb = 0.0f;
    p.mix = 1.0f;

    const std::array<CompressorMode, 4> modes = {
        CompressorMode::VcaGlue, CompressorMode::OptoSmooth,
        CompressorMode::ConsoleColor, CompressorMode::PunchFet
    };

    for (auto mode : modes) {
        comp.reset();
        p.mode = mode;

        std::array<Sample, kBlock> bufL{}, bufR{};
        for (std::size_t i = 0; i < kBlock; ++i) {
            const Sample s = 0.8f * std::sin(2.0f * 3.14159265f * 220.0f * static_cast<Sample>(i) / kSr);
            bufL[i] = s;
            bufR[i] = s;
        }

        comp.processBlock(p, bufL.data(), bufR.data(), kBlock);
        REQUIRE(comp.gainReductionDb() > 3.0f);

        for (std::size_t i = 768; i < kBlock; ++i) {
            REQUIRE(std::isfinite(bufL[i]));
            REQUIRE(std::abs(bufL[i]) < 0.65f);
        }
    }
}
TEST_CASE("BusCompressorEffect - Attack time controls transient clamping speed", "[dsp][effects][compressor]") {
    constexpr Sample kSr = 48000.0f;
    constexpr std::size_t kBlock = 512;

    BusCompressorEffect comp;
    comp.prepare(kSr);

    CompressorParams p{};
    p.enabled = true;
    p.mode = CompressorMode::VcaGlue;
    p.thresholdDb = -20.0f;
    p.ratio = 6.0f;
    p.makeupDb = 0.0f;
    p.mix = 1.0f;

    auto renderBurst = [&](Sample attackMs) {
        comp.reset();
        p.attackMs = attackMs;
        std::array<Sample, kBlock> bufL{}, bufR{};
        // Chauffe silencieuse pour stabiliser mixSmoother_
        comp.processBlock(p, bufL.data(), bufR.data(), kBlock);

        for (std::size_t i = 0; i < kBlock; ++i) {
            const Sample s = 0.9f * std::sin(2.0f * 3.14159265f * 440.0f * static_cast<Sample>(i) / kSr);
            bufL[i] = s;
            bufR[i] = s;
        }
        comp.processBlock(p, bufL.data(), bufR.data(), kBlock);
        return bufL;
    };

    const auto fastOut = renderBurst(0.5f);
    const auto slowOut = renderBurst(70.0f);

    double fastEnergy = 0.0, slowEnergy = 0.0;
    for (std::size_t i = 0; i < kBlock; ++i) {
        fastEnergy += static_cast<double>(fastOut[i]) * static_cast<double>(fastOut[i]);
        slowEnergy += static_cast<double>(slowOut[i]) * static_cast<double>(slowOut[i]);
    }
    REQUIRE(fastEnergy < slowEnergy * 0.75);
}
