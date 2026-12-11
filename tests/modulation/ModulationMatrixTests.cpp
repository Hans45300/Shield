#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "common/Simd.h"
#include "modulation/ModulationMatrix.h"
#include "modulation/ModulationTypes.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include <array>

using namespace shield;
using namespace shield::mod;
using namespace shield::params;
using Catch::Approx;

TEST_CASE("ModulationMatrix - Returns nullptr for unmodulated targets", "[modulation][matrix]") {
    ParameterStore store;
    ModulationRoutingTable table;
    ModulationMatrix matrix;

    VoiceModSources sources{};
    matrix.evaluateVoice(table, store, sources, 64);

    REQUIRE(matrix.getBuffer(ParamId::Osc1Fold) == nullptr);
    REQUIRE(matrix.getBlockValue(ParamId::Filter1Resonance, 0.25f) == Approx(0.25f));
}

TEST_CASE("ModulationMatrix - Resolves multi-source audio-rate modulation with clamping on odd blocks", "[modulation][matrix][audiorate]") {
    constexpr std::size_t oddBlockSize = 139;

    ParameterStore store;
    store.setBaseValue(ParamId::Osc1Fold, 2.0f); // Plage [1.0, 12.0] -> range = 11.0

    ModulationRoutingTable table;
    // Slot 0 : Env1 -> Osc1Fold (+50% de la plage = +5.5)
    table.setSlot(0, ModSlotState{ ModSource::Env1, ParamId::Osc1Fold, 0.5f, true });
    // Slot 1 : Lfo1 -> Osc1Fold (+50% de la plage = +5.5)
    table.setSlot(1, ModSlotState{ ModSource::Lfo1, ParamId::Osc1Fold, 0.5f, true });

    alignas(simd::kAlignment) std::array<Sample, 256> envBuf{};
    alignas(simd::kAlignment) std::array<Sample, 256> lfoBuf{};

    for (std::size_t i = 0; i < oddBlockSize; ++i) {
        const Sample t = static_cast<Sample>(i) / static_cast<Sample>(oddBlockSize - 1);
        envBuf[i] = t; // 0.0 -> 1.0
        lfoBuf[i] = t; // 0.0 -> 1.0
    }

    VoiceModSources sources{};
    sources.env1Buffer = envBuf.data();
    sources.lfo1Buffer = lfoBuf.data();

    ModulationMatrix matrix;
    matrix.evaluateVoice(table, store, sources, oddBlockSize);

    const Sample* foldBuf = matrix.getBuffer(ParamId::Osc1Fold);
    REQUIRE(foldBuf != nullptr);

    // À i = 0 : env=0, lfo=0 -> reste à la valeur de base (2.0)
    REQUIRE(foldBuf[0] == Approx(2.0f).margin(1e-5f));

    // À i = oddBlockSize - 1 : 2.0 + 5.5 + 5.5 = 13.0 -> doit être clampé à 12.0
    REQUIRE(foldBuf[oddBlockSize - 1] == Approx(12.0f).margin(1e-5f));
}

TEST_CASE("ModulationMatrix - Evaluates logarithmic octave scaling for FrequencyHz targets", "[modulation][matrix][log]") {
    constexpr std::size_t blockSize = 16;

    ParameterStore store;
    store.setBaseValue(ParamId::Filter1Cutoff, 1000.0f); // Plage [20 Hz, 20 000 Hz]

    ModulationRoutingTable table;
    // +0.5 sur la plage logarithmique = +50% du nombre total d'octaves
    table.setSlot(0, ModSlotState{ ModSource::ModWheel, ParamId::Filter1Cutoff, 0.5f, true });

    VoiceModSources sources{};
    sources.modWheel = 1.0f;

    ModulationMatrix matrix;
    matrix.evaluateVoice(table, store, sources, blockSize);

    const Sample* cutoffBuf = matrix.getBuffer(ParamId::Filter1Cutoff);
    REQUIRE(cutoffBuf != nullptr);

    // 1000 Hz * sqrt(20000 / 20) = 1000 * sqrt(1000) ~ 31622.7 -> clampé à 20000 Hz
    REQUIRE(cutoffBuf[0] == Approx(20000.0f).margin(1e-2f));
}

TEST_CASE("ModulationMatrix - Supports high slot indices up to 256 without allocation", "[modulation][matrix][pool]") {
    ParameterStore store;
    store.setBaseValue(ParamId::Osc1Bend, 0.0f);

    ModulationRoutingTable table;
    // Place un routage actif tout au bout de la table (slot 200)
    table.setSlot(200, ModSlotState{ ModSource::Velocity, ParamId::Osc1Bend, 0.5f, true });
    REQUIRE(table.highWaterMark() == 201);

    VoiceModSources sources{};
    sources.velocity = 1.0f;

    ModulationMatrix matrix;
    matrix.evaluateVoice(table, store, sources, 32);

    const Sample* bendBuf = matrix.getBuffer(ParamId::Osc1Bend);
    REQUIRE(bendBuf != nullptr);
    REQUIRE(bendBuf[0] == Approx(0.98f).margin(1e-5f));
}

TEST_CASE("ModulationMatrix - Computes snapshot values accurately across parameters", "[modulation][matrix][snapshots]") {
    ParameterStore store;
    store.setBaseValue(ParamId::Osc1Bend, 0.0f); // Plage [-0.98, 0.98] -> range = 1.96

    ModulationRoutingTable table;
    table.setSlot(0, ModSlotState{ ModSource::ModWheel, ParamId::Osc1Bend, 0.25f, true });

    alignas(simd::kAlignment) std::array<Sample, 16> dummyEnv{};
    alignas(simd::kAlignment) std::array<Sample, 16> dummyLfo{};

    VoiceModSources sources{};
    sources.env1Buffer = dummyEnv.data();
    sources.lfo1Buffer = dummyLfo.data();
    sources.modWheel = 1.0f;

    ModulationMatrix matrix;
    std::array<Sample, kNumParameters> modValues{};
    matrix.computeSnapshotValues(table, store, sources, 0, modValues);

    const float expectedBend = 0.0f + 1.0f * 0.25f * 1.96f;
    REQUIRE(modValues[static_cast<std::size_t>(ParamId::Osc1Bend)] == Approx(expectedBend).margin(1e-5f));
}
