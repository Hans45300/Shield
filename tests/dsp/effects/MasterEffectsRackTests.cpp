#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "dsp/effects/MasterEffectsRack.h"
#include <array>
#include <cmath>
#include <memory>

using namespace shield;
using namespace shield::dsp;

TEST_CASE("MasterEffectsRack - All 120 Lehmer permutations round-trip and alter signal chain order", "[dsp][effects][rack]") {
    for (std::uint8_t code = 0; code <= kMaxFxOrderIndex; ++code) {
        const auto decoded = decodeFxOrder(code);
        REQUIRE(encodeFxOrder(decoded) == code);
    }

    constexpr Sample kSr = 48000.0f;
    constexpr std::size_t kBlock = 512;

    auto rackA = std::make_unique<MasterEffectsRack>();
    auto rackB = std::make_unique<MasterEffectsRack>();
    rackA->prepare(kSr);
    rackB->prepare(kSr);

    MasterEffectsParams p{};
    p.limiter.enabled = false;
    p.distortion.enabled = true;
    p.distortion.mode = DistortionMode::HardClip;
    p.distortion.drive = 12.0f;
    p.distortion.mix = 1.0f;
    p.reverb.enabled = true;
    p.reverb.mode = ReverbMode::Hall;
    p.reverb.size = 0.8f;
    p.reverb.mix = 0.6f;

    p.routingOrder = encodeFxOrder({
        ReorderableFx::Distortion, ReorderableFx::Reverb,
        ReorderableFx::Chorus, ReorderableFx::Delay, ReorderableFx::Compressor
    });

    MasterEffectsParams pRev = p;
    pRev.routingOrder = encodeFxOrder({
        ReorderableFx::Reverb, ReorderableFx::Distortion,
        ReorderableFx::Chorus, ReorderableFx::Delay, ReorderableFx::Compressor
    });

    std::array<Sample, kBlock> aL{}, aR{}, bL{}, bR{};
    for (int w = 0; w < 6; ++w) {
        aL.fill(0.0f); aR.fill(0.0f); bL.fill(0.0f); bR.fill(0.0f);
        rackA->processBlock(p, aL.data(), aR.data(), kBlock);
        rackB->processBlock(pRev, bL.data(), bR.data(), kBlock);
    }

    for (std::size_t i = 0; i < kBlock; ++i) {
        const Sample s = 0.4f * std::sin(2.0f * 3.14159265f * 330.0f * static_cast<Sample>(i) / kSr);
        aL[i] = aR[i] = bL[i] = bR[i] = s;
    }
    rackA->processBlock(p, aL.data(), aR.data(), kBlock);
    rackB->processBlock(pRev, bL.data(), bR.data(), kBlock);

    double diffEnergy = 0.0;
    for (std::size_t i = 0; i < kBlock; ++i) {
        REQUIRE(std::isfinite(aL[i]));
        REQUIRE(std::isfinite(bL[i]));
        const double d = static_cast<double>(aL[i] - bL[i]);
        diffEnergy += d * d;
    }
    REQUIRE(diffEnergy > 0.01);
}
