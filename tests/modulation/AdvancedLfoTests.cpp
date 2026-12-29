#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "common/Simd.h"
#include "modulation/AdvancedLfo.h"
#include "modulation/LfoTypes.h"
#include <array>
#include <cmath>

using namespace shield;
using namespace shield::mod;
using Catch::Approx;

TEST_CASE("AdvancedLfo - TempoSync divisions, dotted, and triplet beat calculations", "[modulation][lfo][tempo]") {
    // 64 temps (Bars16) et 1/128 de temps (FiveHundredTwelfth)
    REQUIRE(getCycleBeats(LfoTempoDivision::Bars16, LfoTempoModifier::Straight) == Approx(64.0));
    REQUIRE(getCycleBeats(LfoTempoDivision::FiveHundredTwelfth, LfoTempoModifier::Straight) == Approx(1.0 / 128.0));

    // Noire (1 temps) : Straight = 1.0, Dotted = 1.5, Triplet = 2/3
    REQUIRE(getCycleBeats(LfoTempoDivision::Quarter, LfoTempoModifier::Straight) == Approx(1.0));
    REQUIRE(getCycleBeats(LfoTempoDivision::Quarter, LfoTempoModifier::Dotted) == Approx(1.5));
    REQUIRE(getCycleBeats(LfoTempoDivision::Quarter, LfoTempoModifier::Triplet) == Approx(2.0 / 3.0));
}

TEST_CASE("AdvancedLfo - SyncToPlayhead locks deterministically to DAW PPQ position", "[modulation][lfo][sync]") {
    constexpr Sample sampleRate = 48000.0f;
    constexpr std::size_t blockSize = 128;

    AdvancedLfo lfoA;
    AdvancedLfo lfoB;
    lfoA.prepare(sampleRate);
    lfoB.prepare(sampleRate);

    AdvancedLfoParams params{};
    params.category = LfoShapeCategory::DeterministicWave;
    params.shapeChain.base.type = dsp::BaseShapeType::Triangle;
    params.triggerMode = LfoTriggerMode::SyncToPlayhead;
    params.rateMode = LfoRateMode::TempoSync;
    params.division = LfoTempoDivision::Quarter; // 1 cycle par temps
    params.modifier = LfoTempoModifier::Straight;

    // Fait avancer lfoA sur une position quelconque au préalable
    TransportInfo preTransport{ 120.0, 1.37, true };
    alignas(simd::kAlignment) std::array<Sample, blockSize> bufA{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> bufB{};
    lfoA.fillBuffer(params, preTransport, bufA.data(), blockSize);

    // Saut de la tête de lecture DAW à ppqPosition = 4.25 (exactement 25% du 5ème temps)
    TransportInfo jumpTransport{ 120.0, 4.25, true };
    lfoA.fillBuffer(params, jumpTransport, bufA.data(), blockSize);
    lfoB.fillBuffer(params, jumpTransport, bufB.data(), blockSize);

    for (std::size_t i = 0; i < blockSize; ++i) {
        REQUIRE(bufA[i] == Approx(bufB[i]).margin(1e-5f));
    }
}

TEST_CASE("AdvancedLfo - Stochastic shapes are deterministic and respect waveform properties", "[modulation][lfo][stochastic]") {
    constexpr Sample sampleRate = 1000.0f;
    constexpr std::size_t totalSamples = 500; // 5 cycles à 10 Hz

    AdvancedLfo lfo1;
    AdvancedLfo lfo2;
    lfo1.prepare(sampleRate, 98765ULL);
    lfo2.prepare(sampleRate, 98765ULL);

    AdvancedLfoParams params{};
    params.rateMode = LfoRateMode::FrequencyHz;
    params.rateHz = 10.0f; // 100 échantillons par cycle
    params.triggerMode = LfoTriggerMode::Retrigger;
    params.bipolar = true;

    TransportInfo transport{};
    alignas(simd::kAlignment) std::array<Sample, totalSamples> out1{};
    alignas(simd::kAlignment) std::array<Sample, totalSamples> out2{};

    SECTION("SampleAndHold holds constant value within each cycle and matches identical seed") {
        params.category = LfoShapeCategory::SampleAndHold;
        lfo1.noteOn(params);
        lfo2.noteOn(params);

        lfo1.fillBuffer(params, transport, out1.data(), totalSamples);
        lfo2.fillBuffer(params, transport, out2.data(), totalSamples);

        for (std::size_t i = 0; i < totalSamples; ++i) {
            REQUIRE(out1[i] == Approx(out2[i]));
            REQUIRE(out1[i] >= -1.0f);
            REQUIRE(out1[i] <= 1.0f);
        }

        // Vérifie la constance stricte à l'intérieur du 2ème cycle (indices 105..195)
        const Sample heldVal = out1[105];
        for (std::size_t i = 105; i < 195; ++i) {
            REQUIRE(out1[i] == Approx(heldVal));
        }
    }

    SECTION("SmoothRandom produces continuous transitions without jumps") {
        params.category = LfoShapeCategory::SmoothRandom;
        lfo1.noteOn(params);
        lfo1.fillBuffer(params, transport, out1.data(), totalSamples);

        for (std::size_t i = 1; i < totalSamples; ++i) {
            REQUIRE(out1[i] >= -1.0001f);
            REQUIRE(out1[i] <= 1.0001f);
            // Aucune discontinuité brutale d'un échantillon à l'autre
            REQUIRE(std::abs(out1[i] - out1[i - 1]) < 0.08f);
        }
    }

    SECTION("RandomWalk stays bounded in [-1, 1]") {
        params.category = LfoShapeCategory::RandomWalk;
        lfo1.noteOn(params);
        lfo1.fillBuffer(params, transport, out1.data(), totalSamples);

        for (std::size_t i = 0; i < totalSamples; ++i) {
            REQUIRE(out1[i] >= -1.0001f);
            REQUIRE(out1[i] <= 1.0001f);
        }
    }
    SECTION("Chaos attractor is deterministic by seed, continuous, and bounded in [-1, 1]") {
        params.category = LfoShapeCategory::Chaos;
        params.rateHz = 10.0f;
        lfo1.noteOn(params);
        lfo2.noteOn(params);

        lfo1.fillBuffer(params, transport, out1.data(), totalSamples);
        lfo2.fillBuffer(params, transport, out2.data(), totalSamples);

        Sample minVal = 1.0f, maxVal = -1.0f;
        for (std::size_t i = 0; i < totalSamples; ++i) {
            REQUIRE(out1[i] == Approx(out2[i]));
            REQUIRE(out1[i] >= -1.0001f);
            REQUIRE(out1[i] <= 1.0001f);
            minVal = std::min(minVal, out1[i]);
            maxVal = std::max(maxVal, out1[i]);
            if (i > 0) {
                REQUIRE(std::abs(out1[i] - out1[i - 1]) < 0.15f);
            }
        }
        REQUIRE((maxVal - minVal) > 0.2f);
    }
}

TEST_CASE("AdvancedLfo - FadeIn and OutputSlew condition output smoothly on odd blocks", "[modulation][lfo]") {
    constexpr Sample sampleRate = 1000.0f;
    constexpr std::size_t oddBlockSize = 137;

    AdvancedLfo lfo;
    lfo.prepare(sampleRate);

    AdvancedLfoParams params{};
    params.category = LfoShapeCategory::DeterministicWave;
    params.shapeChain.base.type = dsp::BaseShapeType::Square;
    params.triggerMode = LfoTriggerMode::Retrigger;
    params.rateMode = LfoRateMode::Seconds;
    params.periodSeconds = 0.05f; // 20 Hz
    params.fadeInSeconds = 0.1f;  // 100 échantillons de montée
    params.outputSlewMs = 15.0f;  // Adoucit les fronts du carré

    TransportInfo transport{};
    alignas(simd::kAlignment) std::array<Sample, 256> out{};

    lfo.noteOn(params);
    lfo.fillBuffer(params, transport, out.data(), oddBlockSize);

    // Au tout début du FadeIn, l'amplitude est proche de 0
    REQUIRE(std::abs(out[0]) < 0.05f);
    // Après la fin du FadeIn (> 100 échantillons), l'amplitude a atteint son régime établi
    Sample maxLater = 0.0f;
    for (std::size_t i = 105; i < oddBlockSize; ++i) {
        maxLater = std::max(maxLater, std::abs(out[i]));
    }
    REQUIRE(maxLater > 0.5f);
}
TEST_CASE("StochasticShapes BernoulliGate is deterministic, bounded, and responds to shapeParam", "[modulation][lfo]") {
    shield::mod::StochasticShapes lowDensity;
    shield::mod::StochasticShapes lowDensityClone;
    shield::mod::StochasticShapes highDensity;

    lowDensity.initSeed(0x12345678ULL);
    lowDensityClone.initSeed(0x12345678ULL);
    highDensity.initSeed(0x12345678ULL);

    int lowHighSamples = 0;
    int highHighSamples = 0;
    constexpr int kCycles = 64;
    constexpr int kStepsPerCycle = 32;

    for (int c = 0; c < kCycles; ++c) {
        for (int s = 0; s < kStepsPerCycle; ++s) {
            const shield::Sample phase = static_cast<shield::Sample>(s) / static_cast<shield::Sample>(kStepsPerCycle);
            const shield::Sample vLow  = lowDensity.tick(shield::mod::LfoShapeCategory::BernoulliGate, phase, 0.05f);
            const shield::Sample vCopy = lowDensityClone.tick(shield::mod::LfoShapeCategory::BernoulliGate, phase, 0.05f);
            const shield::Sample vHigh = highDensity.tick(shield::mod::LfoShapeCategory::BernoulliGate, phase, 0.95f);

            REQUIRE(vLow == vCopy);
            REQUIRE((vLow == 1.0f || vLow == -1.0f));
            REQUIRE((vHigh == 1.0f || vHigh == -1.0f));

            if (vLow > 0.0f)  ++lowHighSamples;
            if (vHigh > 0.0f) ++highHighSamples;
        }
    }

    REQUIRE(highHighSamples > lowHighSamples);
}

TEST_CASE("StochasticShapes Chaos follows the LFO rate at 48 kHz", "[modulation][lfo]") {
    const auto travel = [](Sample rateHz) {
        StochasticShapes shapes;
        shapes.initSeed(98765ULL);
        Sample phase = 0.0f, previous = 0.0f, total = 0.0f;
        for (int i = 0; i < 48000; ++i) {
            const Sample value = shapes.tick(LfoShapeCategory::Chaos, phase);
            if (i > 0) total += std::abs(value - previous);
            previous = value;
            phase += rateHz / 48000.0f;
            if (phase >= 1.0f) phase -= 1.0f;
        }
        return total;
    };
    REQUIRE(travel(10.0f) > travel(1.0f) * 3.0f);
}