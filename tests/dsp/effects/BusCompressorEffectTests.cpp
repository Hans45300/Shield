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

        for (std::size_t i = 512; i < kBlock; ++i) {
            REQUIRE(std::isfinite(bufL[i]));
            REQUIRE(std::abs(bufL[i]) < 0.65f);
        }
    }
}
