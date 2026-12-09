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
