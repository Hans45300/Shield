#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "common/Math.h"
#include "common/Simd.h"
#include "dsp/filters/SvfFilter.h"
#include <array>
#include <cmath>
#include <numeric>

using namespace shield;
using namespace shield::dsp;
using Catch::Approx;

namespace {
Sample computeRms(const Sample* data, std::size_t count) noexcept {
    Sample sumSq = 0.0f;
    for (std::size_t i = 0; i < count; ++i) {
        sumSq += data[i] * data[i];
    }
    return std::sqrt(sumSq / static_cast<Sample>(count));
}
} // namespace

TEST_CASE("SvfFilter - Lowpass attenuates high frequencies while passing low frequencies", "[dsp][filters]") {
    constexpr Sample sampleRate = 48000.0f;
    constexpr std::size_t numSamples = 2048;

    SvfFilter filter;
    filter.prepare(sampleRate);

    alignas(simd::kAlignment) std::array<Sample, numSamples> lowSine{};
    alignas(simd::kAlignment) std::array<Sample, numSamples> highSine{};

    for (std::size_t i = 0; i < numSamples; ++i) {
        const Sample t = static_cast<Sample>(i) / sampleRate;
        lowSine[i] = std::sin(math::kTwoPi * 100.0f * t);   // 100 Hz (dans la bande passante)
        highSine[i] = std::sin(math::kTwoPi * 8000.0f * t); // 8 kHz (très au-dessus de 500 Hz)
    }

    const Sample inputRms = computeRms(lowSine.data(), numSamples);

    filter.processBlock(FilterType::SvfMorph, 500.0f, 0.0f, 1.0f, nullptr, lowSine.data(), numSamples);
    const Sample lowOutRms = computeRms(lowSine.data() + 256, numSamples - 256);

    filter.reset();
    filter.processBlock(FilterType::SvfMorph, 500.0f, 0.0f, 1.0f, nullptr, highSine.data(), numSamples);
    const Sample highOutRms = computeRms(highSine.data() + 256, numSamples - 256);

    // Le 100 Hz passe quasi intact, le 8 kHz est fortement atténué (> 30 dB)
    REQUIRE(lowOutRms > inputRms * 0.9f);
    REQUIRE(highOutRms < inputRms * 0.03f);
}

TEST_CASE("SvfFilter - Audio-rate Cutoff sweep at high resonance stays unconditionally stable", "[dsp][filters][audiorate]") {
    constexpr Sample sampleRate = 48000.0f;
    constexpr std::size_t numSamples = 1024;

    SvfFilter filter;
    filter.prepare(sampleRate);

    alignas(simd::kAlignment) std::array<Sample, numSamples> signal{};
    alignas(simd::kAlignment) std::array<Sample, numSamples> cutoffSweep{};

    for (std::size_t i = 0; i < numSamples; ++i) {
        const Sample norm = static_cast<Sample>(i) / static_cast<Sample>(numSamples);
        signal[i] = (i % 32 == 0) ? 0.8f : 0.0f; // Train d'impulsions
        // Balayage audio-rate sinusoïdal rapide entre 40 Hz et 16 kHz
        cutoffSweep[i] = 8000.0f + 7960.0f * std::sin(norm * 50.0f);
    }

    // Résonance élevée (0.95) + Drive analogique (3.0)
    filter.processBlock(FilterType::SvfMorph, 1000.0f, 0.95f, 3.0f,
                        cutoffSweep.data(), signal.data(), numSamples,
                        FilterSlope::Slope12dB, 0.5f);

    for (std::size_t i = 0; i < numSamples; ++i) {
        REQUIRE(std::isfinite(signal[i]));
        REQUIRE(std::abs(signal[i]) < 5.0f); // Aucune divergence numérique
    }
}

TEST_CASE("SvfFilter - Audio-rate resonance and drive modulation remain finite", "[dsp][filters][audiorate]") {
    constexpr Sample sampleRate = 48000.0f;
    constexpr std::size_t numSamples = 512;

    SvfFilter filter;
    filter.prepare(sampleRate);

    alignas(simd::kAlignment) std::array<Sample, numSamples> signal{};
    alignas(simd::kAlignment) std::array<Sample, numSamples> resonance{};
    alignas(simd::kAlignment) std::array<Sample, numSamples> drive{};

    for (std::size_t i = 0; i < numSamples; ++i) {
        const Sample norm = static_cast<Sample>(i) / static_cast<Sample>(numSamples - 1);
        signal[i] = std::sin(math::kTwoPi * 220.0f * static_cast<Sample>(i) / sampleRate);
        resonance[i] = norm;
        drive[i] = 1.0f + 5.0f * norm;
    }

    filter.processBlock(FilterType::SvfMorph, 1200.0f, 0.0f, 1.0f, nullptr,
                        signal.data(), numSamples, FilterSlope::Slope24dB,
                        0.0f, nullptr, resonance.data(), drive.data());

    for (Sample value : signal) {
        REQUIRE(std::isfinite(value));
    }
}

TEST_CASE("SvfFilter - Magnitude response curve matches filter characteristics", "[dsp][filters][snapshots]") {
    std::array<Sample, 128> bins{};
    SvfFilter::evaluateMagnitudeResponse(
        FilterType::SvfMorph, 1000.0f, 0.75f, 48000.0f, bins,
        FilterSlope::Slope12dB, 0.0f);

    // À basse fréquence (bin 0 = 20 Hz), le gain est proche de 1.0
    REQUIRE(bins.front() == Approx(1.0f).margin(0.05f));
    // Avec résonance 0.75, il doit y avoir un pic de résonance > 1.2 autour de 1 kHz
    Sample maxPeak = 0.0f;
    for (Sample b : bins) {
        maxPeak = std::max(maxPeak, b);
        REQUIRE(std::isfinite(b));
    }
    REQUIRE(maxPeak > 1.2f);
    // À 20 kHz (bin 127), forte atténuation
    REQUIRE(bins.back() < 0.02f);
}
