#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "common/Simd.h"
#include "dsp/oscillators/Oscillator.h"
#include "dsp/voices/OscillatorModBank.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>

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

TEST_CASE("OscillatorModBank - Source pan changes are slewed per sample", "[dsp][oscillators][mix]") {
    constexpr Sample sampleRate = 48000.0f;
    constexpr std::size_t blockSize = 64;

    auto bank = std::make_unique<OscillatorModBank>();
    bank->prepare(sampleRate);

    BaseShapeParams triangle{};
    triangle.type = BaseShapeType::Triangle;
    triangle.bandLimited = false;

    OscillatorBlockInput osc1{};
    osc1.level = 1.0f;
    OscillatorBlockInput osc2{};
    osc2.level = 0.0f;
    OscillatorBlockInput sub{};
    sub.level = 0.0f;
    OscModParams modulation{};
    const std::array<OscillatorFeedbackParams, 3> feedback{};

    alignas(simd::kAlignment) std::array<Sample, blockSize> outL{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> outR{};

    bank->render(0.0f,
                 triangle, 0.0f, osc1, 0.0f,
                 triangle, 0.0f, osc2, 0.0f,
                 triangle, 0.0f, sub, 0.0f,
                 modulation, feedback, outL.data(), outR.data(), blockSize);
    REQUIRE(outL[0] == Approx(outR[0]).margin(1e-5f));

    bank->render(0.0f,
                 triangle, 0.0f, osc1, 1.0f,
                 triangle, 0.0f, osc2, 0.0f,
                 triangle, 0.0f, sub, 0.0f,
                 modulation, feedback, outL.data(), outR.data(), blockSize);

    REQUIRE(std::abs(outL[0]) > 0.9f);
    REQUIRE(std::abs(outR[0]) > 0.9f);
    REQUIRE(std::abs(outL.back()) < std::abs(outL.front()));
    REQUIRE(std::abs(outR.back()) > std::abs(outR.front()));

    bank->reset();
    osc2.level = 1.0f;
    bank->render(0.0f,
                 triangle, 0.0f, osc1, 0.0f,
                 triangle, 0.0f, osc2, 0.0f,
                 triangle, 0.0f, sub, 0.0f,
                 modulation, feedback, outL.data(), outR.data(), blockSize);

    osc2.level = 0.0f;
    bank->render(0.0f,
                 triangle, 0.0f, osc1, 0.0f,
                 triangle, 0.0f, osc2, 0.0f,
                 triangle, 0.0f, sub, 0.0f,
                 modulation, feedback, outL.data(), outR.data(), blockSize);

    REQUIRE(std::abs(outL.front()) > 1.8f);
    REQUIRE(std::abs(outL.back()) < std::abs(outL.front()));
}

TEST_CASE("OscillatorModBank - Feedback paths are independent and note-tuned", "[dsp][oscillators][feedback]") {
    constexpr std::size_t blockSize = 256;
    constexpr std::size_t totalSamples = blockSize * 16;

    const auto renderSource = [](std::size_t activeSource,
                                 std::size_t feedbackSource,
                                 OscillatorFeedbackParams feedbackParams) {
        auto bank = std::make_unique<OscillatorModBank>();
        bank->prepare(48000.0f);

        BaseShapeParams shape{};
        shape.type = BaseShapeType::Sine;
        shape.bandLimited = false;

        OscillatorBlockInput osc1{};
        osc1.level = activeSource == 0 ? 1.0f : 0.0f;
        OscillatorBlockInput osc2{};
        osc2.level = activeSource == 1 ? 1.0f : 0.0f;
        OscillatorBlockInput sub{};
        sub.level = activeSource == 2 ? 1.0f : 0.0f;
        OscModParams modulation{};
        std::array<OscillatorFeedbackParams, 3> feedback{};
        feedback[feedbackSource] = feedbackParams;

        alignas(simd::kAlignment) std::array<Sample, blockSize> outL{};
        alignas(simd::kAlignment) std::array<Sample, blockSize> outR{};
        std::array<Sample, totalSamples> captured{};
        for (std::size_t block = 0; block < totalSamples / blockSize; ++block) {
            bank->render(60.0f,
                         shape, 0.0f, osc1, 0.0f,
                         shape, 0.0f, osc2, 0.0f,
                         shape, 0.0f, sub, 0.0f,
                         modulation, feedback, outL.data(), outR.data(), blockSize);
            std::copy(outL.begin(), outL.end(), captured.begin() + static_cast<std::ptrdiff_t>(block * blockSize));
        }
        return captured;
    };

    const auto rms = [](const auto& samples) {
        Sample sum = 0.0f;
        for (std::size_t i = samples.size() / 2; i < samples.size(); ++i)
            sum += samples[i] * samples[i];
        return std::sqrt(sum / static_cast<Sample>(samples.size() / 2));
    };
    const auto difference = [](const auto& lhs, const auto& rhs) {
        Sample sum = 0.0f;
        for (std::size_t i = lhs.size() / 2; i < lhs.size(); ++i) {
            const Sample delta = lhs[i] - rhs[i];
            sum += delta * delta;
        }
        return std::sqrt(sum / static_cast<Sample>(lhs.size() / 2));
    };

    const OscillatorFeedbackParams off{};
    const OscillatorFeedbackParams amount{ 0.55f, 0.0f, 0.0f };
    for (std::size_t source = 0; source < 3; ++source) {
        const auto dry = renderSource(source, source, off);
        const auto wet = renderSource(source, source, amount);
        const auto unrelatedFeedback = renderSource(source, (source + 1) % 3, amount);
        REQUIRE(rms(wet) > rms(dry) * 1.05f);
        REQUIRE(difference(dry, unrelatedFeedback) == Approx(0.0f).margin(1e-6f));
    }

    const auto baseDelay = renderSource(0, 0, amount);
    const auto transposedDelay = renderSource(0, 0, { 0.55f, 7.0f, 0.0f });
    const auto tunedDelay = renderSource(0, 0, { 0.55f, 0.0f, 35.0f });
    REQUIRE(difference(baseDelay, transposedDelay) > 0.01f);
    REQUIRE(difference(baseDelay, tunedDelay) > 0.001f);
}
TEST_CASE("Oscillator - Block synced rendering matches sample-by-sample unison SoftSync and HardSync", "[dsp][oscillators][sync]") {
    constexpr Sample sampleRate = 96000.0f;
    constexpr std::size_t blockSize = 128;

    BaseShapeParams shape{};
    shape.type = BaseShapeType::Saw;
    shape.bandLimited = true;

    OscillatorBlockInput in{};
    in.baseMidiNote = 57.0f;
    in.level = 0.85f;
    in.unisonVoices = 3;
    in.unisonDetune = 0.35f;
    in.unisonHarmonize = 0.25f;
    in.unisonSpread = 0.9f;
    in.stereoPhaseOffset = 0.17f;
    in.bend = 0.2f;
    in.fold = 1.4f;

    std::array<bool, blockSize> triggers{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> extraPm{};
    for (std::size_t i = 0; i < blockSize; ++i) {
        triggers[i] = (i % 19 == 7);
        extraPm[i] = 0.15f * std::sin(static_cast<Sample>(i) * 0.11f);
    }

    for (bool isHardSync : { false, true }) {
        Oscillator oscBlock;
        Oscillator oscSample;
        oscBlock.prepare(sampleRate);
        oscSample.prepare(sampleRate);

        alignas(simd::kAlignment) std::array<Sample, blockSize> blockL{};
        alignas(simd::kAlignment) std::array<Sample, blockSize> blockR{};
        std::array<Sample, blockSize> sampleL{};
        std::array<Sample, blockSize> sampleR{};

        oscBlock.processBlockStereoSynced(shape, 0.2f, in, extraPm.data(), triggers.data(),
                                          isHardSync, !isHardSync, blockL.data(), blockR.data(), blockSize);

        const auto plan = oscSample.prepareSampleStereoPlan(shape, 0.2f, in);
        for (std::size_t i = 0; i < blockSize; ++i) {
            bool wrapped = false;
            oscSample.processSampleStereo(plan, i, extraPm[i],
                                          isHardSync && triggers[i],
                                          (!isHardSync) && triggers[i],
                                          sampleL[i], sampleR[i], wrapped);
            REQUIRE(blockL[i] == Approx(sampleL[i]).margin(1e-5f));
            REQUIRE(blockR[i] == Approx(sampleR[i]).margin(1e-5f));
        }
    }
}
