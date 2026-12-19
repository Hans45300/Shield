#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "dsp/effects/ChorusEffect.h"
#include <array>
#include <cmath>

using namespace shield;
using namespace shield::dsp;
using Catch::Approx;

TEST_CASE("ChorusEffect - All 6 modes remain bounded and Dimension preserves mono compatibility", "[dsp][effects][chorus]") {
    constexpr Sample kSr = 48000.0f;
    constexpr std::size_t kBlock = 512;

    ChorusEffect chorus;
    chorus.prepare(kSr);

    ChorusParams p{};
    p.enabled = true;
    p.rateHz = 1.8f;
    p.depth = 0.7f;
    p.feedback = 0.35f;
    p.mix = 1.0f;

    const std::array<ChorusMode, 6> modes = {
        ChorusMode::Classic2Voice, ChorusMode::Ensemble4Voice, ChorusMode::Flanger,
        ChorusMode::Phaser6Stage, ChorusMode::Dimension, ChorusMode::Vibrato
    };

    for (auto mode : modes) {
        chorus.reset();
        p.mode = mode;

        std::array<Sample, kBlock> bufL{}, bufR{};
        for (std::size_t i = 0; i < kBlock; ++i) {
            const Sample s = 0.5f * std::sin(2.0f * 3.14159265f * 330.0f * static_cast<Sample>(i) / kSr);
            bufL[i] = s;
            bufR[i] = s;
        }

        chorus.processBlock(p, bufL.data(), bufR.data(), kBlock);
        for (std::size_t i = 0; i < kBlock; ++i) {
            REQUIRE(std::isfinite(bufL[i]));
            REQUIRE(std::isfinite(bufR[i]));
            REQUIRE(std::abs(bufL[i]) <= 2.0f);
        }
    }

    // Mode Dimension sur signal mono : L + R doit rester égal à 2 * dry (annulation parfaite en mono)
    chorus.reset();
    p.mode = ChorusMode::Dimension;
    constexpr std::size_t kDimBlock = 4096;
    std::array<Sample, kDimBlock> monoL{}, monoR{}, orig{};
    for (std::size_t i = 0; i < kDimBlock; ++i) {
        orig[i] = 0.4f * std::sin(2.0f * 3.14159265f * 440.0f * static_cast<Sample>(i) / kSr);
        monoL[i] = orig[i];
        monoR[i] = orig[i];
    }
    chorus.processBlock(p, monoL.data(), monoR.data(), kDimBlock);
    monoL = orig;
    monoR = orig;
    chorus.processBlock(p, monoL.data(), monoR.data(), kDimBlock);
    for (std::size_t i = 0; i < kDimBlock; ++i) {
        REQUIRE((monoL[i] + monoR[i]) == Approx(2.0f * orig[i]).margin(1e-4f));
    }
}
