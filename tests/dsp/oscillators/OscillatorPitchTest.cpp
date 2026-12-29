#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "dsp/oscillators/Oscillator.h"
#include "dsp/voices/StereoVoice.h"
#include <array>
#include <cmath>
#include <vector>
#include <algorithm>

namespace {

double measureFrequencyZeroCrossings(const std::vector<float>& buffer, double sampleRate) {
    std::vector<double> crossings;
    for (std::size_t i = 1; i < buffer.size(); ++i) {
        if (buffer[i - 1] < 0.0f && buffer[i] >= 0.0f) {
            const double frac = static_cast<double>(-buffer[i - 1])
                              / static_cast<double>(buffer[i] - buffer[i - 1]);
            crossings.push_back(static_cast<double>(i - 1) + frac);
        }
    }
    if (crossings.size() < 2) return 0.0;
    const double avgPeriod = (crossings.back() - crossings.front())
                           / static_cast<double>(crossings.size() - 1);
    return sampleRate / avgPeriod;
}

} // namespace

TEST_CASE("Oscillator pitch offset +10 semitones produces exact frequency without octave shift", "[dsp][oscillator][pitch]") {
    constexpr double kSampleRate = 48000.0;
    constexpr std::size_t kTotalSamples = 48000;
    constexpr std::size_t kBlockSize = 256;

    shield::dsp::Oscillator osc;
    osc.prepare(static_cast<shield::Sample>(kSampleRate));

    shield::dsp::BaseShapeParams shape{};
    shape.type = shield::dsp::BaseShapeType::Sine;

    shield::dsp::OscillatorBlockInput input{};
    input.baseMidiNote = 60.0f;   // C4 = 261.625565 Hz
    input.pitchSemis = 10.0f;     // +10 demi-tons = A#4 = 466.16376 Hz (et non +12 st = 523.25 Hz)
    input.level = 1.0f;

    std::vector<float> outL(kTotalSamples, 0.0f);
    std::vector<float> outR(kTotalSamples, 0.0f);

    for (std::size_t offset = 0; offset < kTotalSamples; offset += kBlockSize) {
        const std::size_t blockSamples = std::min(kBlockSize, kTotalSamples - offset);
        osc.processBlockStereo(shape, 0.0f, input, outL.data() + offset, outR.data() + offset, blockSamples);
    }

    const double measuredHz = measureFrequencyZeroCrossings(outL, kSampleRate);
    const double expectedHz = 440.0 * std::exp2((70.0 - 69.0) / 12.0);
    REQUIRE_THAT(measuredHz, Catch::Matchers::WithinRel(expectedHz, 1e-3));
}

TEST_CASE("Audio-rate pitch modulation across octave boundaries has no phase discontinuity", "[dsp][oscillator][pitch]") {
    constexpr double kSampleRate = 48000.0;
    constexpr std::size_t kBlockSize = 512;

    shield::dsp::Oscillator osc;
    osc.prepare(static_cast<shield::Sample>(kSampleRate));

    shield::dsp::BaseShapeParams shape{};
    shape.type = shield::dsp::BaseShapeType::Sine;

    alignas(shield::simd::kAlignment) std::array<shield::Sample, kBlockSize> modSemis{};
    for (std::size_t i = 0; i < kBlockSize; ++i) {
        // Balayage continu de 0 à +24 demi-tons (franchit 2 frontières d'octaves)
        modSemis[i] = 24.0f * (static_cast<float>(i) / static_cast<float>(kBlockSize));
    }

    shield::dsp::OscillatorBlockInput input{};
    input.baseMidiNote = 60.0f;
    input.pitchSemis = 0.0f;
    input.pitchModSemis = modSemis.data();
    input.level = 1.0f;

    alignas(shield::simd::kAlignment) std::array<shield::Sample, kBlockSize> outL{};
    alignas(shield::simd::kAlignment) std::array<shield::Sample, kBlockSize> outR{};
    osc.processBlockStereo(shape, 0.0f, input, outL.data(), outR.data(), kBlockSize);

    // Vérifie l'absence de saut brutal (hard-sync) : différence inter-échantillons bornée
    for (std::size_t i = 1; i < kBlockSize; ++i) {
        const float delta = std::abs(outL[i] - outL[i - 1]);
        REQUIRE(delta < 0.25f);
    }
}
