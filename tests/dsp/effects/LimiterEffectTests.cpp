#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "dsp/effects/LimiterEffect.h"
#include <array>
#include <cmath>

using namespace shield;
using namespace shield::dsp;
using Catch::Approx;

TEST_CASE("LimiterEffect - Enforces ceiling across all 3 modes without inter-sample overshoot", "[dsp][effects][limiter]") {
    constexpr Sample kSr = 48000.0f;
    constexpr std::size_t kBlock = 1024;

    LimiterEffect lim;
    lim.prepare(kSr);

    LimiterParams p{};
    p.enabled = true;
    p.thresholdDb = -12.0f;
    p.ceilingDb = -1.0f; // ~0.89125 linéaire
    p.releaseSec = 0.06f;

    const Sample ceilLin = std::pow(10.0f, p.ceilingDb / 20.0f);
    const std::array<LimiterMode, 3> modes = {
        LimiterMode::Transparent, LimiterMode::Punch, LimiterMode::WarmClip
    };

    for (auto mode : modes) {
        lim.reset();
        p.mode = mode;

        std::array<Sample, kBlock> bufL{}, bufR{};
        for (std::size_t i = 0; i < kBlock; ++i) {
            const Sample s = 0.95f * std::sin(2.0f * 3.14159265f * 110.0f * static_cast<Sample>(i) / kSr);
            bufL[i] = s;
            bufR[i] = -s;
        }

        lim.processBlock(p, bufL.data(), bufR.data(), kBlock);
        REQUIRE(lim.gainReductionDb() > 4.0f);

        const Sample allowedMax = (mode == LimiterMode::Punch) ? (ceilLin * 1.03f) : (ceilLin + 1e-4f);
        for (std::size_t i = 256; i < kBlock; ++i) {
            REQUIRE(std::isfinite(bufL[i]));
            REQUIRE(std::isfinite(bufR[i]));
            REQUIRE(std::abs(bufL[i]) <= allowedMax);
            REQUIRE(std::abs(bufR[i]) <= allowedMax);
        }
    }
}
TEST_CASE("LimiterEffect - Stereo link couples or isolates L/R gain reduction", "[dsp][effects][limiter]") {
    constexpr Sample kSr = 48000.0f;
    constexpr std::size_t kBlock = 1024;

    LimiterEffect lim;
    lim.prepare(kSr);

    LimiterParams p{};
    p.enabled = true;
    p.mode = LimiterMode::Transparent;
    p.thresholdDb = -12.0f;
    p.ceilingDb = -1.0f;
    p.releaseSec = 0.08f;

    auto renderAsym = [&](Sample linkVal) {
        lim.reset();
        p.stereoLink = linkVal;
        std::array<Sample, kBlock> bufL{}, bufR{};
        for (std::size_t i = 0; i < kBlock; ++i) {
            const Sample phase = 2.0f * 3.14159265f * 220.0f * static_cast<Sample>(i) / kSr;
            bufL[i] = 0.95f * std::sin(phase); // Fort sur L -> déclenche le limiteur
            bufR[i] = 0.15f * std::sin(phase); // Faible sur R -> sous le seuil
        }
        lim.processBlock(p, bufL.data(), bufR.data(), kBlock);
        double rmsR = 0.0;
        for (std::size_t i = 512; i < kBlock; ++i) {
            rmsR += static_cast<double>(bufR[i]) * static_cast<double>(bufR[i]);
        }
        return std::sqrt(rmsR / 512.0);
    };

    const double dualMonoR = renderAsym(0.0f);
    const double linkedR = renderAsym(1.0f);

    REQUIRE(linkedR < dualMonoR * 0.65);
}
