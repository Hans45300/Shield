#include "presets/UiPreferencesSerializer.h"
#include <algorithm>
#include <fstream>
#include <juce_core/juce_core.h>
#include <nlohmann/json.hpp>

namespace shield::presets {

std::filesystem::path UiPreferencesSerializer::getDefaultStoragePath() {
    const auto userDocs = juce::File::getSpecialLocation(
        juce::File::userDocumentsDirectory);
    const auto dir = userDocs.getChildFile("Shield");
    if (!dir.exists()) dir.createDirectory();
    return std::filesystem::path(dir.getChildFile("ui_preferences.json")
                                      .getFullPathName().toStdString());
}

// Fichier : src/presets/UiPreferencesSerializer.cpp (lignes 16 à 55)
std::string UiPreferencesSerializer::serializeToJson(const UiPreferencesData& prefs) {
    nlohmann::ordered_json root;
    root["formatVersion"] = 1;
    root["theme"] = (prefs.themeIndex == 1) ? "light" : "dark";
    root["controlLabels"] = prefs.useTextLabels ? "labels" : "icons";
    root["showMidiKeyboard"] = prefs.showMidiKeyboard;
    root["windowWidth"] = prefs.windowWidth;
    root["windowHeight"] = prefs.windowHeight;
    return root.dump(2);
}

bool UiPreferencesSerializer::deserializeFromJson(std::string_view jsonText,
                                                  UiPreferencesData& outPrefs) {
    const auto root = nlohmann::json::parse(jsonText, nullptr, false);
    if (root.is_discarded() || !root.is_object()) return false;

    UiPreferencesData parsed{};
    if (root.contains("theme") && root["theme"].is_string()) {
        const std::string t = root["theme"].get<std::string>();
        parsed.themeIndex = (t == "light") ? 1 : 0;
    } else if (root.contains("themeIndex") && root["themeIndex"].is_number_integer()) {
        parsed.themeIndex = std::clamp(root["themeIndex"].get<int>(), 0, 1);
    }

    if (root.contains("controlLabels") && root["controlLabels"].is_string()) {
        const std::string m = root["controlLabels"].get<std::string>();
        parsed.useTextLabels = (m == "labels");
    } else if (root.contains("useTextLabels") && root["useTextLabels"].is_boolean()) {
        parsed.useTextLabels = root["useTextLabels"].get<bool>();
    }

    if (root.contains("showMidiKeyboard") && root["showMidiKeyboard"].is_boolean()) {
        parsed.showMidiKeyboard = root["showMidiKeyboard"].get<bool>();
    }

    if (root.contains("windowWidth") && root["windowWidth"].is_number_integer()) {
        parsed.windowWidth = std::clamp(root["windowWidth"].get<int>(), 1440, 2720);
    }
    if (root.contains("windowHeight") && root["windowHeight"].is_number_integer()) {
        parsed.windowHeight = std::clamp(root["windowHeight"].get<int>(), 780, 1440);
    }

    outPrefs = parsed;
    return true;
}

bool UiPreferencesSerializer::saveToFile(const std::filesystem::path& filePath,
                                         const UiPreferencesData& prefs) {
    std::error_code ec;
    std::filesystem::create_directories(filePath.parent_path(), ec);
    std::ofstream out(filePath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return false;
    const std::string data = serializeToJson(prefs);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    return out.good();
}

bool UiPreferencesSerializer::loadFromFile(const std::filesystem::path& filePath,
                                         UiPreferencesData& outPrefs) {
    std::ifstream in(filePath, std::ios::binary);
    if (!in.is_open()) return false;
    const std::string content((std::istreambuf_iterator<char>(in)),
                              std::istreambuf_iterator<char>());
    return deserializeFromJson(content, outPrefs);
}

} // namespace shield::presets
