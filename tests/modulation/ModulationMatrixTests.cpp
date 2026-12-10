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

TEST_CASE("ModulationMatrix - Short-circuits when target has no active slots", "[modulation][matrix]") {
    ParameterStore store;
    ModulationRoutingTable table;
    ModulationMatrix matrix;

    VoiceModSources sources{};
    alignas(simd::kAlignment) std::array<Sample, 64> dest{};

    const bool active = matrix.resolveAudioRateTarget(table, store, sources, ParamId::Osc1Fold, dest.data(), dest.size());
    REQUIRE_FALSE(active);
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
    alignas(simd::kAlignment) std::array<Sample, 256> dest{};

    for (std::size_t i = 0; i < oddBlockSize; ++i) {
        const Sample t = static_cast<Sample>(i) / static_cast<Sample>(oddBlockSize - 1);
        envBuf[i] = t; // 0.0 -> 1.0
        lfoBuf[i] = t; // 0.0 -> 1.0
    }

    VoiceModSources sources{};
    sources.env1Buffer = envBuf.data();
    sources.lfo1Buffer = lfoBuf.data();

    ModulationMatrix matrix;
    const bool active = matrix.resolveAudioRateTarget(table, store, sources, ParamId::Osc1Fold, dest.data(), oddBlockSize);
    REQUIRE(active);

    // À i = 0 : env=0, lfo=0 -> reste à la valeur de base (2.0)
    REQUIRE(dest[0] == Approx(2.0f).margin(1e-5f));

    // À i = oddBlockSize - 1 : 2.0 + 5.5 + 5.5 = 13.0 -> doit être clampé à 12.0
    REQUIRE(dest[oddBlockSize - 1] == Approx(12.0f).margin(1e-5f));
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
