#pragma once

#include "common/Types.h"
#include <cstdint>
#include <string>
#include <vector>

namespace shield::presets {

inline constexpr std::uint32_t kCurrentSchemaVersion = 1;
inline constexpr const char* kEngineVersion = "0.1.0";
inline constexpr const char* kEngineBuild = "dev";

struct UnknownParameter {
    std::string key{};
    Sample value{ static_cast<Sample>(0.0) };
};

struct PresetMetadata {
    std::string name{ "Init" };
    std::string author{ "Shield" };
    std::string category{ "Default" };
    std::string version{ kEngineVersion };
    std::string build{ kEngineBuild };
    std::uint32_t schemaVersion{ kCurrentSchemaVersion };
};

// Représentation mémoire complète d'un preset chargé (incluant les clés inconnues préservées)
struct PresetDocument {
    PresetMetadata meta{};
    std::vector<UnknownParameter> unknownParameters{};
};

} // namespace shield::presets
