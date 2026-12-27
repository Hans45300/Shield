#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "common/Simd.h"
#include "dsp/filters/LadderFilter.h"
#include "dsp/filters/SvfFilter.h"
#include <array>
#include <cmath>
#include <cstddef>

using namespace shield;
using namespace shield::dsp;
using Catch::Approx;

TEST_CASE("Filters - LadderFilter and SvfFilter stay smooth and subnormal-free under audio-rate cutoff mod", "[dsp][filters]") {
    constexpr Sample sampleRate = 48000.0f;
    constexpr std::size_t blockSize = 256;

    alignas(simd::kAlignment) std::array<Sample, blockSize> cutoffMod{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> ladderBuf{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> svfBuf{};

    for (std::size_t i = 0; i < blockSize; ++i) {
        const Sample t = static_cast<Sample>(i) / static_cast<Sample>(blockSize);
        cutoffMod[i] = 400.0f + 3200.0f * (0.5f + 0.5f * std::sin(t * 18.0f));
        const Sample sig = (i < 64) ? std::sin(static_cast<Sample>(i) * 0.25f) : 0.0f;
        ladderBuf[i] = sig;
        svfBuf[i] = sig;
    }

    LadderFilter ladder;
    ladder.prepare(sampleRate);
    ladder.processBlock(400.0f, 0.65f, 2.1f, cutoffMod.data(), ladderBuf.data(), blockSize, FilterSlope::Slope24dB);

    SvfFilter svf;
    svf.prepare(sampleRate);
    svf.processBlock(FilterType::SvfMorph, 400.0f, 0.5f, 1.2f, cutoffMod.data(), svfBuf.data(), blockSize, FilterSlope::Slope12dB, 0.38f);

    for (std::size_t i = 0; i < blockSize; ++i) {
        REQUIRE(std::isfinite(ladderBuf[i]));
        REQUIRE(std::isfinite(svfBuf[i]));
        REQUIRE(std::abs(ladderBuf[i]) < 2.5f);
        REQUIRE(std::abs(svfBuf[i]) < 2.5f);
    }

    for (int tail = 0; tail < 64; ++tail) {
        ladderBuf.fill(0.0f);
        svfBuf.fill(0.0f);
        ladder.processBlock(400.0f, 0.65f, 1.0f, nullptr, ladderBuf.data(), blockSize, FilterSlope::Slope24dB);
        svf.processBlock(FilterType::SvfMorph, 400.0f, 0.5f, 1.0f, nullptr, svfBuf.data(), blockSize, FilterSlope::Slope12dB, 0.38f);
    }

    REQUIRE(std::abs(ladderBuf.back()) == Approx(0.0f).margin(1e-12f));
    REQUIRE(std::abs(svfBuf.back()) == Approx(0.0f).margin(1e-12f));
}
