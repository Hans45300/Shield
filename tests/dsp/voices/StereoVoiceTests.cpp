#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "common/Simd.h"
#include "dsp/voices/SpatialProcessor.h"
#include "dsp/voices/StereoVoice.h"
#include <array>
#include <cmath>

using namespace shield;
using namespace shield::dsp;
using Catch::Approx;

TEST_CASE("Oscillator - Stereo phase offset produces distinct L/R channels", "[dsp][oscillators][stereo]") {
    constexpr Sample sampleRate = 48000.0f;
    constexpr std::size_t numSamples = 256;

    Oscillator osc;
    osc.prepare(sampleRate);

    BaseShapeParams shape{};
    shape.type = BaseShapeType::Sine;
    shape.bandLimited = false;

    OscillatorBlockInput in{};
    in.baseMidiNote = 60.0f;
    in.level = 1.0f;

    alignas(simd::kAlignment) std::array<Sample, numSamples> outL{};
    alignas(simd::kAlignment) std::array<Sample, numSamples> outR{};

    SECTION("Zero offset produces identical L and R") {
        in.stereoPhaseOffset = 0.0f;
        osc.processBlockStereo(shape, 0.0f, in, outL.data(), outR.data(), numSamples);

        for (std::size_t i = 0; i < numSamples; ++i) {
            REQUIRE(outL[i] == Approx(outR[i]).margin(1e-6f));
        }
    }

    SECTION("Quarter-cycle offset (0.25) puts Sine and Cosine in quadrature") {
        osc.reset();
        in.stereoPhaseOffset = 0.25f;
        osc.processBlockStereo(shape, 0.0f, in, outL.data(), outR.data(), numSamples);

        // sin^2(x) + cos^2(x) == 1.0 à chaque échantillon
        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample energy = outL[i] * outL[i] + outR[i] * outR[i];
            REQUIRE(energy == Approx(1.0f).margin(1e-4f));
        }
    }
}

TEST_CASE("SpatialProcessor - Equal-power pan, Mid/Side width, and deterministic spread", "[dsp][voices][spatial]") {
    constexpr std::size_t oddBlockSize = 131;

    SpatialProcessor spatialA;
    SpatialProcessor spatialB;
    spatialA.initVoiceSeed(12345ULL);
    spatialB.initVoiceSeed(12345ULL);

    SECTION("Deterministic Voice Random Position across identical seeds") {
        for (int note = 0; note < 10; ++note) {
            spatialA.triggerNote();
            spatialB.triggerNote();
            REQUIRE(spatialA.computeEffectivePan(0.0f, 1.0f) ==
                    Approx(spatialB.computeEffectivePan(0.0f, 1.0f)));
        }
    }

    SECTION("Width = 0.0 collapses stereo signal to identical Mid on L and R") {
        alignas(simd::kAlignment) std::array<Sample, oddBlockSize> bufL{};
        alignas(simd::kAlignment) std::array<Sample, oddBlockSize> bufR{};

        for (std::size_t i = 0; i < oddBlockSize; ++i) {
            bufL[i] = 0.8f;
            bufR[i] = -0.2f;
        }

        // Pan centré (0.0), Width = 0.0 (mono), Spread = 0.0
        spatialA.processBlock(bufL.data(), bufR.data(), oddBlockSize, 0.0f, 0.0f, 0.0f);

        for (std::size_t i = 0; i < oddBlockSize; ++i) {
            REQUIRE(bufL[i] == Approx(bufR[i]).margin(1e-6f));
        }
    }

    SECTION("Equal-power panning preserves total L^2 + R^2 power") {
        alignas(simd::kAlignment) std::array<Sample, oddBlockSize> bufL{};
        alignas(simd::kAlignment) std::array<Sample, oddBlockSize> bufR{};
        bufL.fill(1.0f);
        bufR.fill(1.0f);

        // Pan à +0.6, Width = 1.0
        spatialA.processBlock(bufL.data(), bufR.data(), oddBlockSize, 0.6f, 1.0f, 0.0f);

        for (std::size_t i = 0; i < oddBlockSize; ++i) {
            const Sample power = bufL[i] * bufL[i] + bufR[i] * bufR[i];
            REQUIRE(power == Approx(1.0f).margin(1e-5f));
            REQUIRE(bufR[i] > bufL[i]);
        }
    }
}

TEST_CASE("StereoVoice - Full stereo signal chain and bus accumulation", "[dsp][voices]") {
    constexpr Sample sampleRate = 48000.0f;
    constexpr std::size_t blockSize = 128;

    StereoVoice voice;
    voice.prepare(sampleRate, 0);
    REQUIRE_FALSE(voice.isActive());

    voice.noteOn(69.0f, 0.8f);
    REQUIRE(voice.isActive());

    alignas(simd::kAlignment) std::array<Sample, blockSize> mixL{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> mixR{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> envBuf{};
    mixL.fill(0.1f); // Bruit/signal préexistant sur le bus pour vérifier l'accumulation
    mixR.fill(-0.1f);
    envBuf.fill(1.0f);

    VoiceBlockParams params{};
    params.oscShape.type = BaseShapeType::Saw;
    params.oscInput.stereoPhaseOffset = 0.15f;
    params.oscInput.level = 0.5f;
    params.filterType = FilterType::Lowpass;
    params.filterCutoffHz = 4000.0f;
    params.filterResonance = 0.2f;
    params.pan = -0.3f;
    params.width = 1.2f;
    params.ampEnvelopeBuffer = envBuf.data();

    voice.renderAndAccumulate(params, mixL.data(), mixR.data(), blockSize);

    bool hasSignalL = false;
    bool hasSignalR = false;
    for (std::size_t i = 0; i < blockSize; ++i) {
        REQUIRE(std::isfinite(mixL[i]));
        REQUIRE(std::isfinite(mixR[i]));
        if (std::abs(mixL[i] - 0.1f) > 1e-3f) hasSignalL = true;
        if (std::abs(mixR[i] + 0.1f) > 1e-3f) hasSignalR = true;
    }
    REQUIRE(hasSignalL);
    REQUIRE(hasSignalR);

    voice.kill();
    REQUIRE_FALSE(voice.isActive());
}
