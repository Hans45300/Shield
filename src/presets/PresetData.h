#pragma once

#include "common/Types.h"
#include "modulation/ModulationTypes.h"
#include <cstdint>
#include <filesystem>
#include <array>
#include <string>
#include <vector>

namespace shield::presets {

inline constexpr std::uint32_t kCurrentSchemaVersion = 2;
inline constexpr const char* kEngineVersion = "0.1.0";
inline constexpr const char* kEngineBuild = "dev";

struct UnknownParameter {
    std::string key{};
    Sample value{ static_cast<Sample>(0.0) };
};

struct SerializedModRoute {
    std::string source{};
    std::string destinationKey{};
    Sample depth{ static_cast<Sample>(0.0) };
    bool enabled{ true };
};

struct PresetMetadata {
    std::string name{ "Init" };
    std::string author{ "Shield" };
    std::string category{ "Default" };
    std::string notes{};
    std::vector<std::string> tags{};
    bool favorite{ false };
    std::string version{ kEngineVersion };
    std::string build{ kEngineBuild };
    std::uint32_t schemaVersion{ kCurrentSchemaVersion };
};

// Dans src/presets/PresetData.h — remplacer struct PresetDocument :
struct PresetDocument {
    PresetMetadata meta{};
    std::array<std::string, mod::kNumMacros> macroLabels{};
    std::vector<SerializedModRoute> modulations{};
    std::vector<UnknownParameter> unknownParameters{};
};

struct PresetEntry {
    std::string id{};                 // Chemin relatif normalisé depuis la racine (ex. "Bass/DeepSub.json")
    std::string bank{ "Factory" };    // Nom du sous-dossier parent ("Root" si à la racine)
    std::filesystem::path filePath{};
    PresetMetadata meta{};
};

} // namespace shield::presets
