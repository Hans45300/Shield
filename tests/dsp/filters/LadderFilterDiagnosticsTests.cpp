#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "LadderDiagnostics.h"
#include "common/Simd.h"
#include "dsp/filters/LadderFilter.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <sstream>
#include <vector>

using namespace shield;
using namespace shield::dsp;

TEST_CASE("LadderFilter - Small-signal impulse response matches the four-pole feedback model",
          "[dsp][filters][ladder][response]") {
    constexpr Sample rate = 48000.0f;
    constexpr Sample cutoff = 6000.0f;
    constexpr Sample amplitude = 0.001f;
    for (const auto slope : { FilterSlope::Slope12dB, FilterSlope::Slope18dB,
                              FilterSlope::Slope24dB, FilterSlope::Slope36dB }) {
        for (const Sample resonance : { 0.0f, 0.34f, 0.68f, 1.0f }) {
            LadderFilter filter;
            filter.prepare(rate);
            std::array<Sample, 4096> impulse{};
            impulse.front() = amplitude;
            filter.processBlock(cutoff, resonance, 1.0f, nullptr,
                                impulse.data(), impulse.size(), slope);

            for (const Sample hz : { 0.0f, cutoff, 2.0f * cutoff }) {
                CAPTURE(slope, resonance, hz);
                const double phaseStep = -2.0 * std::numbers::pi * hz / rate;
                std::complex<double> response{};
                for (std::size_t i = 0; i < impulse.size(); ++i) {
                    response += std::polar(1.0, phaseStep * static_cast<double>(i))
                              * static_cast<double>(impulse[i]);
                }
                // magnitudeAt models the ladder before its resonance-dependent output gain.
                const double expected = LadderFilter::magnitudeAt(cutoff, resonance, slope, hz, rate)
                                      * (1.0 + 0.30 * resonance);
                REQUIRE(std::abs(response) / amplitude == Catch::Approx(expected).epsilon(0.002));
            }
        }
    }
}

TEST_CASE("LadderFilter - Impulse decay and silence after reset",
          "[dsp][filters][diagnostic][ladder][impulse]") {
    using namespace shield::tests::ladder;
    for (const Sample cutoff : { 220.0f, 1650.0f, 10000.0f }) {
        for (const Sample resonance : { 0.0f, 0.34f, 0.68f, 0.74f, 0.76f, 1.0f }) {
            CAPTURE(cutoff, resonance);
            LadderFilter filter;
            filter.prepare(static_cast<Sample>(kRate));
            std::vector<Sample> impulse(1 + 3 * kRate, 0.0f);
            impulse.front() = 0.8f;
            filter.processBlock(cutoff, resonance, 1.35f, nullptr,
                                impulse.data(), impulse.size(), FilterSlope::Slope24dB);
            std::ostringstream label;
            label << "impulse cutoff_hz=" << cutoff << " resonance=" << resonance;
            report(label.str(), impulse, 1);

            filter.reset();
            std::array<Sample, 256> silence{};
            filter.processBlock(cutoff, resonance, 1.35f, nullptr,
                                silence.data(), silence.size(), FilterSlope::Slope24dB);
            REQUIRE(std::all_of(silence.begin(), silence.end(), [](Sample x) { return x == 0.0f; }));
        }
    }
}

TEST_CASE("LadderFilter - Full-keyboard cutoff sweep stays bounded",
          "[dsp][filters][diagnostic][ladder][keyboard]") {
    constexpr Sample sampleRate = 48000.0f;
    constexpr std::size_t numSamples = 4096;

    LadderFilter filter;
    filter.prepare(sampleRate);
    alignas(simd::kAlignment) std::array<Sample, numSamples> signal{};
    alignas(simd::kAlignment) std::array<Sample, numSamples> cutoff{};

    for (std::size_t i = 0; i < numSamples; ++i) {
        const Sample midiNote = 24.0f
            + 84.0f * static_cast<Sample>(i)
            / static_cast<Sample>(numSamples - 1);
        const Sample keyTrack = std::pow(2.0f, (midiNote - 60.0f) / 12.0f);
        cutoff[i] = std::clamp(220.0f * keyTrack, 20.0f, 20000.0f);
        signal[i] = (i % 64 == 0) ? 0.5f : 0.0f;
    }

    filter.processBlock(220.0f, 0.68f, 1.35f,
                        cutoff.data(), signal.data(), numSamples,
                        FilterSlope::Slope24dB);

    for (const Sample value : signal) {
        REQUIRE(std::isfinite(value));
        REQUIRE(std::abs(value) < 100.0f);
    }
}
