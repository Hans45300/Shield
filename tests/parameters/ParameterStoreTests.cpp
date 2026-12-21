#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include <cmath>
#include <unordered_set>

using namespace shield;
using namespace shield::params;
using Catch::Approx;

TEST_CASE("Parameters - Unique stable keys and default initialization", "[parameters]") {
    ParameterStore store;
    std::unordered_set<std::string_view> seenKeys;

    for (std::size_t i = 0; i < kNumParameters; ++i) {
        const auto id = static_cast<ParamId>(i);
        const auto& meta = store.getMeta(id);

        // Chaque clé stable doit être non vide, unique et résoluble
        REQUIRE_FALSE(meta.stableKey.empty());
        REQUIRE(meta.stableKey != "unknown");
        REQUIRE(seenKeys.insert(meta.stableKey).second);

        const auto found = store.findByStableKey(meta.stableKey);
        REQUIRE(found.has_value());
        REQUIRE(found.value() == id);

        // La valeur initiale doit correspondre exactement à la valeur par défaut
        REQUIRE(store.getBaseValue(id) == Approx(meta.defaultValue));
    }
}

TEST_CASE("Parameters - Clamping and normalized [0, 1] conversion", "[parameters]") {
    ParameterStore store;

    // Clamping automatique aux bornes définies
    store.setBaseValue(ParamId::Osc1Fold, 999.0f);
    REQUIRE(store.getBaseValue(ParamId::Osc1Fold) == Approx(12.0f));

    store.setBaseValue(ParamId::Osc1Fold, -50.0f);
    REQUIRE(store.getBaseValue(ParamId::Osc1Fold) == Approx(1.0f));

    // Conversion normalisée aller-retour
    store.setNormalizedValue(ParamId::Osc1Pan, 0.5f);
    REQUIRE(store.getBaseValue(ParamId::Osc1Pan) == Approx(0.0f).margin(1e-5f));
    REQUIRE(store.getNormalizedValue(ParamId::Osc1Pan) == Approx(0.5f).margin(1e-5f));

    store.setNormalizedValue(ParamId::Osc1Pan, 0.0f);
    REQUIRE(store.getBaseValue(ParamId::Osc1Pan) == Approx(-1.0f));

    store.setNormalizedValue(ParamId::Osc1Pan, 1.0f);
    REQUIRE(store.getBaseValue(ParamId::Osc1Pan) == Approx(1.0f));
}

TEST_CASE("Parameters - Pitch bend ranges default to two semitones and clamp independently", "[parameters][pitchbend]") {
    ParameterStore store;
    for (const auto id : { ParamId::Osc1PitchBendRange, ParamId::Osc2PitchBendRange }) {
        REQUIRE(store.getBaseValue(id) == Approx(2.0f));
        REQUIRE(store.getMeta(id).minValue == Approx(-24.0f));
        REQUIRE(store.getMeta(id).maxValue == Approx(24.0f));
        store.setBaseValue(id, -30.0f);
        REQUIRE(store.getBaseValue(id) == Approx(-24.0f));
        store.setBaseValue(id, 30.0f);
        REQUIRE(store.getBaseValue(id) == Approx(24.0f));
    }
    store.setBaseValue(ParamId::Osc1PitchBendRange, -12.0f);
    REQUIRE(store.getBaseValue(ParamId::Osc2PitchBendRange) == Approx(24.0f));
}

TEST_CASE("Parameters - Oscillator feedback controls have signed ranges and zero defaults", "[parameters][feedback]") {
    ParameterStore store;
    constexpr std::array amountIds = {
        ParamId::Osc1FeedbackAmount, ParamId::Osc2FeedbackAmount, ParamId::SubFeedbackAmount
    };
    constexpr std::array transposeIds = {
        ParamId::Osc1FeedbackTranspose, ParamId::Osc2FeedbackTranspose, ParamId::SubFeedbackTranspose
    };
    constexpr std::array tuneIds = {
        ParamId::Osc1FeedbackTune, ParamId::Osc2FeedbackTune, ParamId::SubFeedbackTune
    };

    for (const auto id : amountIds) {
        REQUIRE(store.getBaseValue(id) == Approx(0.0f));
        REQUIRE(store.getMeta(id).minValue == Approx(-1.0f));
        REQUIRE(store.getMeta(id).maxValue == Approx(1.0f));
        store.setBaseValue(id, 1.5f);
        REQUIRE(store.getBaseValue(id) == Approx(1.0f));
    }
    for (const auto id : transposeIds) {
        REQUIRE(store.getBaseValue(id) == Approx(0.0f));
        REQUIRE(store.getMeta(id).minValue == Approx(-24.0f));
        REQUIRE(store.getMeta(id).maxValue == Approx(24.0f));
    }
    for (const auto id : tuneIds) {
        REQUIRE(store.getBaseValue(id) == Approx(0.0f));
        REQUIRE(store.getMeta(id).minValue == Approx(-100.0f));
        REQUIRE(store.getMeta(id).maxValue == Approx(100.0f));
    }
}

TEST_CASE("Parameters - Normalized mappings preserve logarithmic curves", "[parameters][mapping]") {
    ParameterStore store;

    store.setBaseValue(ParamId::Lfo1Shape, 12.0f);
    REQUIRE(store.getBaseValue(ParamId::Lfo1Shape) == Approx(12.0f));

    store.setNormalizedValue(ParamId::Filter1Cutoff, 0.5f);
    REQUIRE(store.getBaseValue(ParamId::Filter1Cutoff)
            == Approx(std::sqrt(20.0f * 20000.0f)).margin(1e-3f));
    REQUIRE(store.getNormalizedValue(ParamId::Filter1Cutoff)
            == Approx(0.5f).margin(1e-6f));

    store.setNormalizedValue(ParamId::Env1Attack, 0.5f);
    REQUIRE(store.getBaseValue(ParamId::Env1Attack)
            == Approx(std::sqrt(0.001f * 10.0f)).margin(1e-6f));

    store.setNormalizedValue(ParamId::Env1Sustain, 0.5f);
    REQUIRE(store.getBaseValue(ParamId::Env1Sustain)
            == Approx(0.5f).margin(1e-6f));

    REQUIRE(store.getMeta(ParamId::Env1Attack).displayMode
            == DisplayMode::TimeSec);
    REQUIRE(store.getMeta(ParamId::FxDelayTimeMs).displayMode
            == DisplayMode::TimeMs);
    REQUIRE(store.getMeta(ParamId::Lfo1OutputSlew).displayMode
            == DisplayMode::TimeMs);
}

TEST_CASE("Parameters - Committing a snapshot publishes all values together", "[parameters][snapshots]") {
    ParameterStore store;
    auto snapshot = store.defaultValues();
    snapshot[static_cast<std::size_t>(ParamId::Osc1Fold)] = 7.25f;
    snapshot[static_cast<std::size_t>(ParamId::Filter1Cutoff)] = 1234.0f;

    store.commitValues(snapshot);
    const auto restored = store.snapshotValues();

    REQUIRE(restored[static_cast<std::size_t>(ParamId::Osc1Fold)] == Approx(7.25f));
    REQUIRE(restored[static_cast<std::size_t>(ParamId::Filter1Cutoff)] == Approx(1234.0f));
}

TEST_CASE("Parameters - Explicit audio-rate identification", "[parameters][audiorate]") {
    ParameterStore store;

    // Vérifie que les 6 paramètres critiques de l'architecture sont marqués audio-rate
    REQUIRE(store.isAudioRate(ParamId::Osc1PitchSemis));
    REQUIRE(store.isAudioRate(ParamId::Osc1PitchCents));
    REQUIRE(store.isAudioRate(ParamId::Osc1PhaseOffset));
    REQUIRE(store.isAudioRate(ParamId::Osc1PhaseStretch));
    REQUIRE(store.isAudioRate(ParamId::Osc1Bend));
    REQUIRE(store.isAudioRate(ParamId::Osc1Fold));
    REQUIRE(store.isAudioRate(ParamId::Filter1Cutoff));

    // Vérifie qu'un paramètre control-rate n'est pas marqué audio-rate
    REQUIRE_FALSE(store.isAudioRate(ParamId::Osc1Level));
    REQUIRE_FALSE(store.isAudioRate(ParamId::Env1Attack));
}

TEST_CASE("Parameters - SnapshotChannel lock-free publication", "[parameters][snapshots]") {
    SnapshotChannel channel;
    REQUIRE_FALSE(channel.hasNewData());

    auto& write = channel.writeBuffer();
    write.voices.active[0] = true;
    write.voices.midiNote[0] = 60.0f;
    write.voices.activeVoiceCount = 1;
    write.filter.modulatedCutoffHz = 1250.0f;
    write.modulation.modulatedValues[static_cast<std::size_t>(ParamId::Osc1Fold)] = 3.5f;

    channel.publish();

    REQUIRE(channel.consume());
    const auto& read = channel.readBuffer();
    REQUIRE(read.voices.activeVoiceCount == 1);
    REQUIRE(read.voices.active[0]);
    REQUIRE(read.voices.midiNote[0] == Approx(60.0f));
    REQUIRE(read.filter.modulatedCutoffHz == Approx(1250.0f));
    REQUIRE(read.modulation.modulatedValues[static_cast<std::size_t>(ParamId::Osc1Fold)] == Approx(3.5f));
}
