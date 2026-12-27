#pragma once

#include "modulation/ModulationTypes.h"
#include "parameters/ParameterStore.h"
#include "presets/PresetData.h"
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace shield::presets {

struct HelmBoyImportReport {
    std::string sourceVersion{};
    std::size_t mappedParameters{ 0 };
    std::size_t mappedModulations{ 0 };
    std::vector<std::string> warnings{};
};

struct HelmBoyImportResult {
    PresetDocument document{};
    HelmBoyImportReport report{};
};

class HelmBoyImporter {
public:
    static std::optional<HelmBoyImportResult> importFromJson(
        std::string_view jsonText,
        params::ParameterStore& store,
        mod::ModulationRoutingTable* modTable = nullptr);

    static std::optional<PresetMetadata> readMetadataOnly(std::string_view jsonText);
};

} // namespace shield::presets
