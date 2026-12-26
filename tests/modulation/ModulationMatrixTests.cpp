#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "common/Simd.h"
#include "modulation/ModulationMatrix.h"
#include "modulation/ModulationTypes.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include <array>
#include <cmath>

using namespace shield;
using namespace shield::mod;
using namespace shield::params;
using Catch::Approx;

TEST_CASE("ModulationMatrix - Snapshot limits distinguish overflow from exact boundaries", "[modulation][matrix][snapshots][limits]") {
    ParameterStore store;
    store.setBaseValue(ParamId::Osc1Fold, 6.5f);
    ModulationRoutingTable table;
    VoiceModSources sources{};
    sources.modWheel = 1.0f;
    ModulationMatrix matrix;
    ModulationSnapshot snapshot{};
    const auto index = static_cast<std::size_t>(ParamId::Osc1Fold);

    Sample depth = 0.0f;
    Sample expected = 6.5f;
    bool below = false;
    bool above = false;
    SECTION("Lower overflow") {
        depth = -0.75f;
        expected = 1.0f;
        below = true;
    }
    SECTION("Upper overflow") {
        depth = 0.75f;
        expected = 12.0f;
        above = true;
    }
    SECTION("Exactly at minimum") {
        depth = -0.5f;
        expected = 1.0f;
    }
    SECTION("Exactly at maximum") {
        depth = 0.5f;
        expected = 12.0f;
    }
    SECTION("Opposing routes cancel before limits are checked") {
        depth = 1.0f;
        table.setSlot(1, ModSlotState{ ModSource::ModWheel, ParamId::Osc1Fold, -1.0f, true });
    }
    table.setSlot(0, ModSlotState{ ModSource::ModWheel, ParamId::Osc1Fold, depth, true });
    matrix.computeSnapshotValues(table, store, sources, 0, snapshot.modulatedValues, &snapshot.limits);
    REQUIRE(snapshot.modulatedValues[index] == Approx(expected));
    REQUIRE(snapshot.limits[index].belowMinimum == below);
    REQUIRE(snapshot.limits[index].aboveMaximum == above);

    std::array<Sample, kNumParameters> withoutLimits{};
    matrix.computeSnapshotValues(table, store, sources, 0, withoutLimits);
    REQUIRE(snapshot.modulatedValues == withoutLimits);

    table.setSlot(0, ModSlotState{});
    table.setSlot(1, ModSlotState{});
    matrix.computeSnapshotValues(table, store, sources, 0, snapshot.modulatedValues, &snapshot.limits);
    REQUIRE_FALSE(snapshot.limits[index].belowMinimum);
    REQUIRE_FALSE(snapshot.limits[index].aboveMaximum);
}

TEST_CASE("ModulationMatrix - Snapshot limits handle logarithmic targets before clamping", "[modulation][matrix][snapshots][limits][log]") {
    ParameterStore store;
    ModulationRoutingTable table;
    ModulationMatrix matrix;
    VoiceModSources sources{};
    sources.modWheel = 1.0f;
    ModulationSnapshot snapshot{};
    const auto id = ParamId::Filter1Cutoff;
    const auto index = static_cast<std::size_t>(id);
    const auto& meta = store.getMeta(id);

    Sample base = 1000.0f;
    Sample depth = 0.0f;
    Sample expected = base;
    bool below = false;
    bool above = false;
    SECTION("Lower overflow") {
        depth = -1.0f;
        expected = meta.minValue;
        below = true;
    }
    SECTION("Upper overflow") {
        depth = 1.0f;
        expected = meta.maxValue;
        above = true;
    }
    SECTION("Exactly at minimum without overflow") {
        base = expected = meta.minValue;
    }
    SECTION("Exactly at maximum without overflow") {
        base = expected = meta.maxValue;
    }
    store.setBaseValue(id, base);
    table.setSlot(0, ModSlotState{ ModSource::ModWheel, id, depth, true });
    const ModulationRoutingTable::ReadScope read(table);
    matrix.computeSnapshotValues(table, store, sources, 0, snapshot.modulatedValues, read.token(), &snapshot.limits);
    REQUIRE(snapshot.modulatedValues[index] == Approx(expected));
    REQUIRE(snapshot.limits[index].belowMinimum == below);
    REQUIRE(snapshot.limits[index].aboveMaximum == above);
}

TEST_CASE("ModulationMatrix - Returns nullptr for unmodulated targets", "[modulation][matrix]") {
    ParameterStore store;
    ModulationRoutingTable table;
    ModulationMatrix matrix;

    VoiceModSources sources{};
    matrix.evaluateVoice(table, store, sources, 64);

    REQUIRE(matrix.getBuffer(ParamId::Osc1Fold) == nullptr);
    REQUIRE(matrix.getBlockValue(ParamId::Filter1Resonance, 0.25f) == Approx(0.25f));
}

TEST_CASE("ModulationRoutingTable - Complete snapshots publish without changing active readers", "[modulation][routing][atomic]") {
    ModulationRoutingTable table;
    table.setSlot(0, ModSlotState{
        ModSource::ModWheel, ParamId::Osc1Bend, 0.25f, true });

    const ModulationRoutingTable::ReadScope oldRead(table);
    REQUIRE(table.getSlot(0, oldRead.token()).source == ModSource::ModWheel);

    ModulationRoutingTable::SlotArray replacement{};
    replacement[5] = ModSlotState{
        ModSource::Env1, ParamId::Filter1Cutoff, 0.75f, true };
    table.commitSlots(replacement);

    REQUIRE(table.getSlot(0, oldRead.token()).source == ModSource::ModWheel);
    REQUIRE(table.getSlot(5, oldRead.token()).enabled == false);

    const ModulationRoutingTable::ReadScope newRead(table);
    REQUIRE(table.getSlot(0, newRead.token()).enabled == false);
    REQUIRE(table.getSlot(5, newRead.token()).source == ModSource::Env1);
    REQUIRE(table.highWaterMark(newRead.token()) == 6);
}

TEST_CASE("ModulationMatrix - Choice and toggle targets snap to legal values", "[modulation][matrix][discrete]") {
    constexpr std::size_t blockSize = 16;

    ParameterStore store;
    ModulationRoutingTable table;
    table.setSlot(0, ModSlotState{
        ModSource::ModWheel, ParamId::Filter1Type, 1.0f, true });

    VoiceModSources sources{};
    sources.modWheel = 0.5f;

    ModulationMatrix matrix;
    matrix.evaluateVoice(table, store, sources, blockSize);

    const Sample* typeBuf = matrix.getBuffer(ParamId::Filter1Type);
    REQUIRE(typeBuf != nullptr);
    for (std::size_t i = 0; i < blockSize; ++i) {
        REQUIRE(typeBuf[i] == Approx(3.0f));
    }

    std::array<Sample, kNumParameters> snapshot{};
    matrix.computeSnapshotValues(table, store, sources, 0, snapshot);
    REQUIRE(snapshot[static_cast<std::size_t>(ParamId::Filter1Type)]
            == Approx(3.0f));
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
    sources.envBuffers[envIndexFromSource(ModSource::Env1)] = envBuf.data();
    sources.lfoBuffers[lfoIndexFromSource(ModSource::Lfo1)] = lfoBuf.data();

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

TEST_CASE("ModulationMatrix - Envelope to cutoff is capped at 5.5 octaves", "[modulation][matrix][envelope]") {
    constexpr std::size_t blockSize = 16;

    ParameterStore store;
    store.setBaseValue(ParamId::Filter1Cutoff, 100.0f);

    ModulationRoutingTable table;
    table.setSlot(0, ModSlotState{
        ModSource::Env1, ParamId::Filter1Cutoff, 1.0f, true });

    alignas(simd::kAlignment) std::array<Sample, blockSize> envelope{};
    envelope.fill(1.0f);
    VoiceModSources sources{};
    sources.envBuffers[envIndexFromSource(ModSource::Env1)] = envelope.data();

    ModulationMatrix matrix;
    matrix.evaluateVoice(table, store, sources, blockSize);
    const Sample* cutoff = matrix.getBuffer(ParamId::Filter1Cutoff);
    REQUIRE(cutoff != nullptr);
    REQUIRE(cutoff[0] == Approx(100.0f * std::exp2(kFilterEnvelopeOctaves))
                             .margin(1e-2f));

    std::array<Sample, kNumParameters> snapshot{};
    matrix.computeSnapshotValues(table, store, sources, 0, snapshot);
    REQUIRE(snapshot[static_cast<std::size_t>(ParamId::Filter1Cutoff)]
            == Approx(100.0f * std::exp2(kFilterEnvelopeOctaves))
                   .margin(1e-2f));
}

TEST_CASE("ModulationMatrix - Other sources keep the full log frequency range", "[modulation][matrix][log]") {
    constexpr std::size_t blockSize = 16;

    ParameterStore store;
    store.setBaseValue(ParamId::Filter1Cutoff, 100.0f);

    ModulationRoutingTable table;
    table.setSlot(0, ModSlotState{
        ModSource::Lfo1, ParamId::Filter1Cutoff, 1.0f, true });

    alignas(simd::kAlignment) std::array<Sample, blockSize> lfo{};
    lfo.fill(1.0f);
    VoiceModSources sources{};
    sources.lfoBuffers[lfoIndexFromSource(ModSource::Lfo1)] = lfo.data();

    ModulationMatrix matrix;
    matrix.evaluateVoice(table, store, sources, blockSize);
    const Sample* cutoff = matrix.getBuffer(ParamId::Filter1Cutoff);
    REQUIRE(cutoff != nullptr);
    REQUIRE(cutoff[0] == Approx(20000.0f).margin(1e-2f));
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
    sources.envBuffers[envIndexFromSource(ModSource::Env1)] = dummyEnv.data();
    sources.lfoBuffers[lfoIndexFromSource(ModSource::Lfo1)] = dummyLfo.data();
    sources.modWheel = 1.0f;

    ModulationMatrix matrix;
    std::array<Sample, kNumParameters> modValues{};
    matrix.computeSnapshotValues(table, store, sources, 0, modValues);

    const float expectedBend = 0.0f + 1.0f * 0.25f * 1.96f;
    REQUIRE(modValues[static_cast<std::size_t>(ParamId::Osc1Bend)] == Approx(expectedBend).margin(1e-5f));
}
TEST_CASE("ModulationMatrix - Macro1 through Macro4 modulate targets accurately", "[modulation][macro]") {
    params::ParameterStore store;
    store.setBaseValueFromUi(params::ParamId::Macro1, 0.75f);
    store.setBaseValueFromUi(params::ParamId::Macro2, 0.50f);
    store.setBaseValueFromUi(params::ParamId::Filter1Resonance, 0.20f);
    store.setBaseValueFromUi(params::ParamId::Filter1Cutoff, 500.0f);

    ModulationRoutingTable table;
    table.setSlot(0, { ModSource::Macro1, params::ParamId::Filter1Resonance, 0.40f, true });
    table.setSlot(1, { ModSource::Macro2, params::ParamId::Filter1Cutoff,    0.50f, true });

    VoiceModSources sources{};
    sources.macros = { 0.75f, 0.50f, 0.0f, 0.0f };

    ModulationMatrix matrix;
    matrix.evaluateVoice(table, store, sources, 64);

    // 0.20 + 0.75 * 0.40 * (1.0 - 0.0) = 0.50
    REQUIRE(matrix.getBlockValue(params::ParamId::Filter1Resonance, 0.20f) == Approx(0.50f).margin(1e-4f));
    // 500 Hz * 2^(0.50 * 0.50 * log2(20000/20))
    const Sample expectedCut = 500.0f * std::exp2(0.25f * std::log2(20000.0f / 20.0f));
    REQUIRE(matrix.getBlockValue(params::ParamId::Filter1Cutoff, 500.0f) == Approx(expectedCut).epsilon(1e-3f));
}
