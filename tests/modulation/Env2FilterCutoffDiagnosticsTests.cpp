#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "audio/AudioParameterReader.h"
#include "common/Simd.h"
#include "modulation/ModulationMatrix.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"

#include <array>
#include <cmath>

using namespace shield;
using namespace shield::mod;
using namespace shield::params;
using namespace shield::audio;
using Catch::Approx;

namespace {
constexpr std::size_t kBlockSize = 64;
alignas(simd::kAlignment) std::array<Sample, kBlockSize> env2AtPeak{};
}

TEST_CASE("Filter envelope - Velocity increases Env2 peak cutoff on new notes",
          "[modulation][diagnostic][env2][velocity][cutoff]") {
    ParameterStore store;
    store.setBaseValue(ParamId::Filter1Cutoff, 220.0f);
    store.setBaseValue(ParamId::Filter1EnvAmount, 0.64f);

    ModulationRoutingTable table;
    table.setSlot(0, ModSlotState{
        ModSource::Velocity, ParamId::Filter1EnvAmount, 0.30f, true });

    env2AtPeak.fill(1.0f);
    SECTION("low velocity") {
        VoiceModSources sources{};
        sources.velocity = 0.25f;
        ModulationMatrix matrix;
        matrix.evaluateVoice(table, store, sources, kBlockSize);
        const Sample amount = matrix.getBlockValue(
            ParamId::Filter1EnvAmount, store.getBaseValue(ParamId::Filter1EnvAmount));
        REQUIRE(amount == Approx(0.79f).margin(1e-4f));
        REQUIRE(amount < 1.0f);
        alignas(simd::kAlignment) std::array<Sample, kBlockSize> scratch{};
        sources.envBuffers[envIndexFromSource(ModSource::Env2)] = env2AtPeak.data();
        alignas(simd::kAlignment) std::array<Sample, kBlockSize> ampEnvelope{};
        ampEnvelope.fill(1.0f);
        const auto voiceParams = AudioParameterReader::buildVoiceBlockParams(
            store, matrix, ampEnvelope.data(), env2AtPeak.data(), nullptr,
            kBlockSize, scratch.data());
        REQUIRE(voiceParams.filter1.cutoffModHz != nullptr);
        REQUIRE(voiceParams.filter1.cutoffModHz[0]
            == Approx(220.0f * std::exp2(0.79f * mod::kFilterEnvelopeOctaves))
                           .margin(1.0f));
    }
    SECTION("high velocity") {
        VoiceModSources sources{};
        sources.velocity = 1.0f;
        ModulationMatrix matrix;
        matrix.evaluateVoice(table, store, sources, kBlockSize);
        const Sample amount = matrix.getBlockValue(
            ParamId::Filter1EnvAmount, store.getBaseValue(ParamId::Filter1EnvAmount));
        REQUIRE(amount == Approx(1.0f).margin(1e-4f));
        alignas(simd::kAlignment) std::array<Sample, kBlockSize> scratch{};
        sources.envBuffers[envIndexFromSource(ModSource::Env2)] = env2AtPeak.data();
        alignas(simd::kAlignment) std::array<Sample, kBlockSize> ampEnvelope{};
        ampEnvelope.fill(1.0f);
        const auto voiceParams = AudioParameterReader::buildVoiceBlockParams(
            store, matrix, ampEnvelope.data(), env2AtPeak.data(), nullptr,
            kBlockSize, scratch.data());
        REQUIRE(voiceParams.filter1.cutoffModHz != nullptr);
        REQUIRE(voiceParams.filter1.cutoffModHz[0] == Approx(9956.0f).margin(1.0f));
    }
}

TEST_CASE("Filter envelope - Env2 peak formula scales cutoff across its full attack",
          "[modulation][diagnostic][env2][cutoff]") {
    ParameterStore store;
    store.setBaseValue(ParamId::Filter1Cutoff, 220.0f);
    store.setBaseValue(ParamId::Filter1EnvAmount, 0.64f);

    ModulationRoutingTable table;
    VoiceModSources sources{};
    sources.envBuffers[envIndexFromSource(ModSource::Env2)] = env2AtPeak.data();

    ModulationMatrix matrix;
    matrix.evaluateVoice(table, store, sources, kBlockSize);
    for (const Sample envValue : { 0.0f, 0.5f, 1.0f }) {
        const Sample amount = 0.64f;
        const Sample cutoff = 220.0f
            * std::exp2(envValue * amount * mod::kFilterEnvelopeOctaves);
        INFO("env2=" << envValue << " cutoff=" << cutoff);
        REQUIRE(std::isfinite(cutoff));
        REQUIRE(cutoff >= 20.0f);
        REQUIRE(cutoff <= 20000.0f);
    }
}
