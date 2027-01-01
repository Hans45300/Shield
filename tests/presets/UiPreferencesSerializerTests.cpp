// Fichier : tests/presets/UiPreferencesSerializerTests.cpp (remplacement complet, 53 lignes)
#include "presets/UiPreferencesSerializer.h"
#include <catch2/catch_test_macros.hpp>
#include <filesystem>

using namespace shield::presets;

TEST_CASE("UiPreferencesSerializer round-trips JSON and disk persistence", "[presets][ui_prefs]") {
    const UiPreferencesData original{
        .themeIndex = 1,
        .useTextLabels = true,
        .showMidiKeyboard = false,
        .windowWidth = 2160,
        .windowHeight = 1170
    };
    const std::string json = UiPreferencesSerializer::serializeToJson(original);

    UiPreferencesData restored{};
    REQUIRE(UiPreferencesSerializer::deserializeFromJson(json, restored));
    CHECK(restored.themeIndex == 1);
    CHECK(restored.useTextLabels == true);
    CHECK(restored.showMidiKeyboard == false);
    CHECK(restored.windowWidth == 2160);
    CHECK(restored.windowHeight == 1170);

    const auto tmpPath = std::filesystem::temp_directory_path() / "shield_ui_prefs_test.json";
    std::error_code ec;
    std::filesystem::remove(tmpPath, ec);

    REQUIRE(UiPreferencesSerializer::saveToFile(tmpPath, original));
    UiPreferencesData fromFile{};
    REQUIRE(UiPreferencesSerializer::loadFromFile(tmpPath, fromFile));
    CHECK(fromFile.themeIndex == 1);
    CHECK(fromFile.useTextLabels == true);
    CHECK(fromFile.showMidiKeyboard == false);
    CHECK(fromFile.windowWidth == 2160);
    CHECK(fromFile.windowHeight == 1170);

    std::filesystem::remove(tmpPath, ec);
}

TEST_CASE("UiPreferencesSerializer rejects invalid JSON and clamps window bounds", "[presets][ui_prefs]") {
    UiPreferencesData out{
        .themeIndex = 1,
        .useTextLabels = true,
        .showMidiKeyboard = false,
        .windowWidth = 2000,
        .windowHeight = 1000
    };
    CHECK_FALSE(UiPreferencesSerializer::deserializeFromJson("{ invalid json", out));

    REQUIRE(UiPreferencesSerializer::deserializeFromJson(R"({"windowWidth": 400, "windowHeight": 9000})", out));
    CHECK(out.themeIndex == 0);
    CHECK(out.useTextLabels == false);
    CHECK(out.showMidiKeyboard == true);
    CHECK(out.windowWidth == 1440);
    CHECK(out.windowHeight == 1440);
}
