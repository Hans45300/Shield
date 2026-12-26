#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "common/Simd.h"
#include "dsp/voices/SpatialProcessor.h"
#include "dsp/voices/StereoVoice.h"
#include <array>
#include <cmath>
#include <memory>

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

    SECTION("Pan changes slew instead of jumping on an active voice") {
        alignas(simd::kAlignment) std::array<Sample, oddBlockSize> bufL{};
        alignas(simd::kAlignment) std::array<Sample, oddBlockSize> bufR{};
        bufL.fill(1.0f);
        bufR.fill(1.0f);

        spatialA.prepare(48000.0f);
        spatialA.processBlock(bufL.data(), bufR.data(), oddBlockSize, 0.0f, 1.0f, 0.0f);

        bufL.fill(1.0f);
        bufR.fill(1.0f);
        spatialA.processBlock(bufL.data(), bufR.data(), oddBlockSize, 1.0f, 1.0f, 0.0f);

        REQUIRE(bufL[0] > 0.65f);
        REQUIRE(bufL[oddBlockSize - 1] < bufL[0]);
        REQUIRE(bufR[oddBlockSize - 1] > bufR[0]);
    }
}

TEST_CASE("StereoVoice - Full stereo signal chain and bus accumulation", "[dsp][voices]") {
    constexpr Sample sampleRate = 48000.0f;
    constexpr std::size_t blockSize = 128;

    auto voice = std::make_unique<StereoVoice>();
    voice->prepare(sampleRate, 0);
    REQUIRE_FALSE(voice->isActive());

    voice->noteOn(69.0f, 0.8f);
    REQUIRE(voice->isActive());

    alignas(simd::kAlignment) std::array<Sample, blockSize> mixL{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> mixR{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> envBuf{};
    mixL.fill(0.1f);
    mixR.fill(-0.1f);
    envBuf.fill(1.0f);

    VoiceBlockParams params{};
    params.oscShape.type = BaseShapeType::Saw;
    params.oscInput.stereoPhaseOffset = 0.15f;
    params.oscInput.level = 0.5f;
    params.filter1.type = FilterType::SvfMorph;
    params.filter1.cutoffHz = 4000.0f;
    params.filter1.resonance = 0.2f;
    params.pan = -0.3f;
    params.width = 1.2f;
    params.ampEnvelopeBuffer = envBuf.data();

    voice->renderAndAccumulate(params, mixL.data(), mixR.data(), blockSize);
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

    voice->kill();
    REQUIRE_FALSE(voice->isActive());
}

TEST_CASE("StereoVoice - Audio-rate cents buffer replaces the base cents value", "[dsp][voices][audiorate]") {
    constexpr Sample sampleRate = 48000.0f;
    constexpr std::size_t blockSize = 256;

    auto baseVoice = std::make_unique<StereoVoice>();
    auto modulatedVoice = std::make_unique<StereoVoice>();
    baseVoice->prepare(sampleRate, 4);
    modulatedVoice->prepare(sampleRate, 4);
    baseVoice->noteOn(60.0f, 1.0f);
    modulatedVoice->noteOn(60.0f, 1.0f);

    alignas(simd::kAlignment) std::array<Sample, blockSize> baseL{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> baseR{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> modL{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> modR{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> env{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> cents{};
    env.fill(1.0f);
    cents.fill(100.0f);

    VoiceBlockParams baseParams{};
    baseParams.oscShape.type = BaseShapeType::Sine;
    baseParams.oscInput.level = 1.0f;
    baseParams.oscInput.pitchCents = 100.0f;
    baseParams.osc2Input.level = 0.0f;
    baseParams.subInput.level = 0.0f;
    baseParams.filter1.cutoffHz = 20000.0f;
    baseParams.ampEnvelopeBuffer = env.data();

    VoiceBlockParams modulatedParams = baseParams;
    modulatedParams.oscInput.pitchCents = 0.0f;
    modulatedParams.oscPitchCentsMod = cents.data();

    baseVoice->renderAndAccumulate(baseParams, baseL.data(), baseR.data(), blockSize);
    modulatedVoice->renderAndAccumulate(modulatedParams, modL.data(), modR.data(), blockSize);

    for (std::size_t i = 0; i < blockSize; ++i) {
        REQUIRE(modL[i] == Approx(baseL[i]).margin(1e-5f));
        REQUIRE(modR[i] == Approx(baseR[i]).margin(1e-5f));
    }
}

TEST_CASE("StereoVoice - Filter cutoff spread creates L/R stereo divergence", "[dsp][voice][filter]") {
    constexpr Sample kSr = 48000.0f;
    constexpr std::size_t kBlock = 512;

    auto voicePtr = std::make_unique<dsp::StereoVoice>();
    auto& voice = *voicePtr;
    voice.prepare(kSr, 0);
    voice.noteOn(60.0f, 1.0f, true);

    dsp::VoiceBlockParams p{};
    p.oscShape.type = dsp::BaseShapeType::Saw;
    p.oscInput.level = 0.8f;
    p.filter1.type = dsp::FilterType::SvfMorph;
    p.filter1.cutoffHz = 900.0f;
    p.filter1.resonance = 0.45f;
    p.filter1.cutoffSpreadSemis = 12.0f; // +6 st sur R, -6 st sur L

    alignas(simd::kAlignment) std::array<Sample, kBlock> outL{}, outR{};
    voice.renderAndAccumulate(p, outL.data(), outR.data(), kBlock);

    double diffSq = 0.0;
    for (std::size_t i = 0; i < kBlock; ++i) {
        REQUIRE(std::isfinite(outL[i]));
        REQUIRE(std::isfinite(outR[i]));
        const double d = static_cast<double>(outR[i] - outL[i]);
        diffSq += d * d;
    }
    REQUIRE(diffSq > 0.5);
}
TEST_CASE("StereoVoice - Per-oscillator analog drift creates organic pitch variation", "[dsp][voice][osc]") {
    constexpr Sample kSr = 48000.0f;
    constexpr std::size_t kBlock = 512;

    auto renderRun = [&](Sample driftAmt) {
        auto voicePtr = std::make_unique<dsp::StereoVoice>();
        auto& voice = *voicePtr;
        voice.prepare(kSr, 1);
        voice.noteOn(60.0f, 1.0f, true);

        dsp::VoiceBlockParams p{};
        p.oscShape.type = dsp::BaseShapeType::Saw;
        p.oscInput.level = 0.8f;
        p.osc1Drift = driftAmt;

        alignas(simd::kAlignment) std::array<Sample, kBlock> outL{}, outR{};
        for (int b = 0; b < 8; ++b) {
            outL.fill(0.0f); outR.fill(0.0f);
            voice.renderAndAccumulate(p, outL.data(), outR.data(), kBlock);
        }
        return outL;
    };

    const auto stable = renderRun(0.0f);
    const auto drifted = renderRun(1.0f);

    double diffSq = 0.0;
    for (std::size_t i = 0; i < kBlock; ++i) {
        REQUIRE(std::isfinite(drifted[i]));
        REQUIRE(std::abs(drifted[i]) <= 1.5f);
        const double d = static_cast<double>(drifted[i] - stable[i]);
        diffSq += d * d;
    }
    REQUIRE(diffSq > 0.1);
}

TEST_CASE("StereoVoice - Dual filter routing modes Serial, Parallel, and Split", "[dsp][voice][filter][routing]") {
    constexpr Sample kSr = 48000.0f;
    constexpr std::size_t kBlock = 512;

    auto computeRms = [](const std::array<Sample, kBlock>& buf) {
        double sum = 0.0;
        for (Sample s : buf) sum += static_cast<double>(s) * static_cast<double>(s);
        return std::sqrt(sum / static_cast<double>(kBlock));
    };

    auto renderRouting = [&](FilterRouting routing, Sample f1Cut, Sample f1Morph, Sample f2Cut, Sample f2Morph) {
        auto voicePtr = std::make_unique<StereoVoice>();
        auto& voice = *voicePtr;
        voice.prepare(kSr, 2);
        voice.noteOn(60.0f, 1.0f, true); // C4 (~261.6 Hz)

        VoiceBlockParams p{};
        p.oscShape.type = BaseShapeType::Sine;
        p.oscInput.level = 0.8f;
        p.osc2Shape.type = BaseShapeType::Sine;
        p.osc2Input.pitchSemis = 24.0f; // C6 (~1046.5 Hz)
        p.osc2Input.level = 0.8f;

        p.filterRouting = routing;
        p.filter1.enabled = true;
        p.filter1.type = FilterType::SvfMorph;
        p.filter1.slope = FilterSlope::Slope12dB;
        p.filter1.cutoffHz = f1Cut;
        p.filter1.morph = f1Morph; // 0.0 = LP, 1.0 = HP

        p.filter2.enabled = true;
        p.filter2.type = FilterType::SvfMorph;
        p.filter2.slope = FilterSlope::Slope12dB;
        p.filter2.cutoffHz = f2Cut;
        p.filter2.morph = f2Morph;

        alignas(simd::kAlignment) std::array<Sample, kBlock> outL{}, outR{};
        for (int b = 0; b < 12; ++b) {
            outL.fill(0.0f); outR.fill(0.0f);
            voice.renderAndAccumulate(p, outL.data(), outR.data(), kBlock);
        }
        return outL;
    };

    SECTION("Serial cascades F1 (LP 150 Hz) into F2 (HP 3000 Hz) leaving near silence, whereas Parallel passes both") {
        const auto serialOut   = renderRouting(FilterRouting::Serial,   150.0f, 0.0f, 3000.0f, 1.0f);
        const auto parallelOut = renderRouting(FilterRouting::Parallel, 150.0f, 0.0f, 3000.0f, 1.0f);

        const double serialRms   = computeRms(serialOut);
        const double parallelRms = computeRms(parallelOut);

        REQUIRE(serialRms < 0.01);
        REQUIRE(parallelRms > 0.04);
        REQUIRE(parallelRms > serialRms * 5.0);
    }

    SECTION("Split routes Osc1 (261 Hz) to F1 and Osc2 (1046 Hz) to F2 independently") {
        const auto splitMatched = renderRouting(FilterRouting::Split, 400.0f, 0.0f, 800.0f, 1.0f);
        const auto splitBlocked = renderRouting(FilterRouting::Split, 2500.0f, 1.0f, 120.0f, 0.0f);

        const double matchedRms = computeRms(splitMatched);
        const double blockedRms = computeRms(splitBlocked);

        REQUIRE(matchedRms > 0.20);
        REQUIRE(blockedRms < matchedRms * 0.35);
    }
}
