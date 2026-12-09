#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "common/Simd.h"
#include "dsp/oscillators/Oscillator.h"
#include <array>
#include <cmath>

using namespace shield;
using namespace shield::dsp;
using Catch::Approx;

TEST_CASE("Oscillator - Generates expected fundamental frequency and amplitude", "[dsp][oscillators]") {
    constexpr Sample sampleRate = 48000.0f;
    constexpr std::size_t totalSamples = 4800; // 100 ms -> ~44 cycles à 440 Hz
    constexpr std::size_t blockSize = 512;

    Oscillator osc;
    osc.prepare(sampleRate);

    BaseShapeParams shape{};
    shape.type = BaseShapeType::Sine;
    shape.bandLimited = true;

    OscillatorBlockInput in{};
    in.baseMidiNote = 69.0f; // A4 = 440 Hz
    in.level = 0.75f;

    alignas(simd::kAlignment) std::array<Sample, totalSamples> buffer{};

    for (std::size_t offset = 0; offset < totalSamples; offset += blockSize) {
        const std::size_t count = std::min(blockSize, totalSamples - offset);
        osc.processBlock(shape, 0.0f, in, buffer.data() + offset, count);
    }

    int positiveZeroCrossings = 0;
    Sample maxAmp = 0.0f;

    for (std::size_t i = 1; i < totalSamples; ++i) {
        maxAmp = std::max(maxAmp, std::abs(buffer[i]));
        if (buffer[i - 1] < 0.0f && buffer[i] >= 0.0f) {
            ++positiveZeroCrossings;
        }
    }

    REQUIRE(positiveZeroCrossings >= 43);
    REQUIRE(positiveZeroCrossings <= 44);
    REQUIRE(maxAmp == Approx(0.75f).margin(0.01f));
}

TEST_CASE("Oscillator - Audio-rate FM and Fold modulation remain bounded on odd block size", "[dsp][oscillators][audiorate]") {
    constexpr Sample sampleRate = 48000.0f;
    constexpr std::size_t oddBlockSize = 313;

    Oscillator osc;
    osc.prepare(sampleRate);

    BaseShapeParams shape{};
    shape.type = BaseShapeType::Saw;
    shape.bandLimited = true;

    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> fmMod{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> foldMod{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> output{};

    for (std::size_t i = 0; i < oddBlockSize; ++i) {
        const Sample t = static_cast<Sample>(i) / static_cast<Sample>(oddBlockSize);
        fmMod[i] = 24.0f * std::sin(t * 20.0f); // Modulation FM ±2 octaves
        foldMod[i] = 1.0f + 4.0f * t;           // Fold progressif
    }

    OscillatorBlockInput in{};
    in.baseMidiNote = 60.0f;
    in.level = 1.0f;
    in.pitchModSemis = fmMod.data();
    in.foldMod = foldMod.data();

    osc.processBlock(shape, 0.2f, in, output.data(), oddBlockSize);

    for (std::size_t i = 0; i < oddBlockSize; ++i) {
        REQUIRE(std::isfinite(output[i]));
        REQUIRE(output[i] >= -1.05f);
        REQUIRE(output[i] <= 1.05f);
    }
}
