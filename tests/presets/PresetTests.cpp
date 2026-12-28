#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "presets/PresetData.h"
#include "presets/PresetSerializer.h"

using namespace shield;
using namespace shield::params;
using namespace shield::presets;
using Catch::Approx;

TEST_CASE("Presets - Round-trip serialization preserves metadata and parameters", "[presets]") {
    ParameterStore sourceStore;
    sourceStore.setBaseValue(ParamId::Osc1Fold, 4.75f);
    sourceStore.setBaseValue(ParamId::Filter1Cutoff, 1250.0f);
    sourceStore.setBaseValue(ParamId::SpatialWidth, 1.4f);
    sourceStore.setBaseValue(ParamId::Osc1PitchBendRange, 12.0f);
    sourceStore.setBaseValue(ParamId::Osc2PitchBendRange, -24.0f);
    sourceStore.setBaseValue(ParamId::Osc1FeedbackAmount, 0.45f);
    sourceStore.setBaseValue(ParamId::Osc1FeedbackTranspose, 7.0f);
    sourceStore.setBaseValue(ParamId::Osc1FeedbackTune, -12.5f);
    sourceStore.setBaseValue(ParamId::Osc2FeedbackAmount, -0.3f);
    sourceStore.setBaseValue(ParamId::Osc2FeedbackTranspose, -5.0f);
    sourceStore.setBaseValue(ParamId::Osc2FeedbackTune, 23.0f);
    sourceStore.setBaseValue(ParamId::SubFeedbackAmount, 0.8f);
    sourceStore.setBaseValue(ParamId::SubFeedbackTranspose, 12.0f);
    sourceStore.setBaseValue(ParamId::SubFeedbackTune, 4.0f);

    PresetDocument sourceDoc{};
    sourceDoc.meta.name = "Metallic Bass";
    sourceDoc.meta.author = "ShieldTeam";
    sourceDoc.meta.category = "Bass";

    const std::string jsonStr = PresetSerializer::serializeToJson(sourceStore, sourceDoc);
    REQUIRE_FALSE(jsonStr.empty());

    // Désérialisation dans un nouveau store vierge
    ParameterStore targetStore;
    const auto loadedOpt = PresetSerializer::deserializeFromJson(jsonStr, targetStore);

    REQUIRE(loadedOpt.has_value());
    const auto& loadedDoc = loadedOpt.value();

    REQUIRE(loadedDoc.meta.name == "Metallic Bass");
    REQUIRE(loadedDoc.meta.author == "ShieldTeam");
    REQUIRE(loadedDoc.meta.category == "Bass");
    REQUIRE(loadedDoc.meta.schemaVersion == kCurrentSchemaVersion);

    REQUIRE(targetStore.getBaseValue(ParamId::Osc1Fold) == Approx(4.75f));
    REQUIRE(targetStore.getBaseValue(ParamId::Filter1Cutoff) == Approx(1250.0f));
    REQUIRE(targetStore.getBaseValue(ParamId::SpatialWidth) == Approx(1.4f));
    REQUIRE(targetStore.getBaseValue(ParamId::Osc1PitchBendRange) == Approx(12.0f));
    REQUIRE(targetStore.getBaseValue(ParamId::Osc2PitchBendRange) == Approx(-24.0f));
    REQUIRE(targetStore.getBaseValue(ParamId::Osc1FeedbackAmount) == Approx(0.45f));
    REQUIRE(targetStore.getBaseValue(ParamId::Osc1FeedbackTranspose) == Approx(7.0f));
    REQUIRE(targetStore.getBaseValue(ParamId::Osc1FeedbackTune) == Approx(-12.5f));
    REQUIRE(targetStore.getBaseValue(ParamId::Osc2FeedbackAmount) == Approx(-0.3f));
    REQUIRE(targetStore.getBaseValue(ParamId::Osc2FeedbackTranspose) == Approx(-5.0f));
    REQUIRE(targetStore.getBaseValue(ParamId::Osc2FeedbackTune) == Approx(23.0f));
    REQUIRE(targetStore.getBaseValue(ParamId::SubFeedbackAmount) == Approx(0.8f));
    REQUIRE(targetStore.getBaseValue(ParamId::SubFeedbackTranspose) == Approx(12.0f));
    REQUIRE(targetStore.getBaseValue(ParamId::SubFeedbackTune) == Approx(4.0f));
}

TEST_CASE("Presets - Preserves unknown parameters across load and re-save", "[presets]") {
    const std::string futurePresetJson = R"({
        "header": {
            "version": "0.2.0",
            "build": "future",
            "schema_version": 1
        },
        "meta": {
            "name": "Future Patch",
            "author": "Tester",
            "category": "Lead"
        },
        "parameters": {
            "osc1.bend": -0.45,
            "future_module.secret_param": 0.77
        }
    })";

    ParameterStore store;
    const auto loadedOpt = PresetSerializer::deserializeFromJson(futurePresetJson, store);

    REQUIRE(loadedOpt.has_value());
    REQUIRE(store.getBaseValue(ParamId::Osc1Bend) == Approx(-0.45f));
    REQUIRE(store.getBaseValue(ParamId::Osc1PitchBendRange) == Approx(2.0f));
    REQUIRE(store.getBaseValue(ParamId::Osc2PitchBendRange) == Approx(2.0f));
    REQUIRE(loadedOpt->unknownParameters.size() == 1);
    REQUIRE(loadedOpt->unknownParameters[0].key == "future_module.secret_param");
    REQUIRE(loadedOpt->unknownParameters[0].value == Approx(0.77f));

    // Re-sauvegarde et vérification que le paramètre inconnu n'a pas été perdu
    const std::string reserialized = PresetSerializer::serializeToJson(store, loadedOpt.value());
    ParameterStore checkStore;
    const auto reloadedOpt = PresetSerializer::deserializeFromJson(reserialized, checkStore);
    REQUIRE(reloadedOpt.has_value());
    REQUIRE(reloadedOpt->unknownParameters.size() == 1);
    REQUIRE(reloadedOpt->unknownParameters[0].key == "future_module.secret_param");
    REQUIRE(reloadedOpt->unknownParameters[0].value == Approx(0.77f));
}

TEST_CASE("Presets - Rejects malformed JSON gracefully", "[presets]") {
    ParameterStore store;
    const auto invalid = PresetSerializer::deserializeFromJson("{ invalid json :::", store);
    REQUIRE_FALSE(invalid.has_value());
}

TEST_CASE("Presets - Round-trip serialization preserves Formant parameters and modulations", "[presets][formant]") {
    ParameterStore sourceStore;
    sourceStore.setBaseValue(ParamId::FormantEnabled, 1.0f);
    sourceStore.setBaseValue(ParamId::FormantX, 0.25f);
    sourceStore.setBaseValue(ParamId::FormantY, 0.80f);
    sourceStore.setBaseValue(ParamId::FormantShift, -5.5f);
    sourceStore.setBaseValue(ParamId::FormantResonance, 0.72f);
    sourceStore.setBaseValue(ParamId::FormantMix, 0.85f);
    sourceStore.setBaseValue(ParamId::FormantSpread, 0.60f);

    mod::ModulationRoutingTable sourceMod;
    sourceMod.setSlot(0, { mod::ModSource::Lfo1, ParamId::FormantX, 0.45f, true });

    const std::string jsonStr = PresetSerializer::serializeToJson(sourceStore, {}, &sourceMod);

    ParameterStore targetStore;
    mod::ModulationRoutingTable targetMod;
    const auto loadedOpt = PresetSerializer::deserializeFromJson(jsonStr, targetStore, &targetMod);

    REQUIRE(loadedOpt.has_value());
    REQUIRE(targetStore.getBaseValue(ParamId::FormantEnabled) == Approx(1.0f));
    REQUIRE(targetStore.getBaseValue(ParamId::FormantX) == Approx(0.25f));
    REQUIRE(targetStore.getBaseValue(ParamId::FormantY) == Approx(0.80f));
    REQUIRE(targetStore.getBaseValue(ParamId::FormantShift) == Approx(-5.5f));
    REQUIRE(targetStore.getBaseValue(ParamId::FormantResonance) == Approx(0.72f));
    REQUIRE(targetStore.getBaseValue(ParamId::FormantMix) == Approx(0.85f));
    REQUIRE(targetStore.getBaseValue(ParamId::FormantSpread) == Approx(0.60f));
    REQUIRE(targetMod.getSlot(0).destination == ParamId::FormantX);
    REQUIRE(targetMod.getSlot(0).depth == Approx(0.45f));
}
TEST_CASE("Presets - Round-trip serialization preserves MaxPolyphony and defaults to 16", "[presets][polyphony]") {
    ParameterStore sourceStore;
    sourceStore.setBaseValue(ParamId::MaxPolyphony, 6.0f);

    const std::string jsonStr = PresetSerializer::serializeToJson(sourceStore);
    REQUIRE(jsonStr.find("\"engine.max_polyphony\"") != std::string::npos);

    ParameterStore targetStore;
    const auto loadedOpt = PresetSerializer::deserializeFromJson(jsonStr, targetStore);
    REQUIRE(loadedOpt.has_value());
    REQUIRE(targetStore.getBaseValue(ParamId::MaxPolyphony) == Approx(6.0f));

    // Rétrocompatibilité sur un preset antérieur sans la clé engine.max_polyphony
    const std::string legacyJson = R"({
        "header": { "version": "0.1.0", "build": "dev", "schema_version": 2 },
        "meta": { "name": "Legacy", "author": "Tester", "category": "Init" },
        "parameters": { "osc1.level": 0.5 }
    })";
    const auto legacyOpt = PresetSerializer::deserializeFromJson(legacyJson, targetStore);
    REQUIRE(legacyOpt.has_value());
    REQUIRE(targetStore.getBaseValue(ParamId::MaxPolyphony) == Approx(static_cast<float>(kMaxPolyphony)));
}
