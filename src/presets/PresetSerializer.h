#pragma once

#include "modulation/ModulationTypes.h"
#include "parameters/ParameterStore.h"
#include "presets/PresetData.h"
#include <optional>
#include <string>
#include <string_view>

namespace shield::presets {

class PresetSerializer {
public:
    static std::string serializeToJson(const params::ParameterStore& store,
                                       const PresetDocument& doc = {},
                                       const mod::ModulationRoutingTable* modTable = nullptr);

    static std::optional<PresetDocument> deserializeFromJson(std::string_view jsonText,
                                                             params::ParameterStore& store,
                                                             mod::ModulationRoutingTable* modTable = nullptr);

    // Lecture rapide uniquement des métadonnées (nom, auteur, catégorie, tags, favori) pour le scan de bibliothèque
    static std::optional<PresetMetadata> readMetadataOnly(std::string_view jsonText);

private:
    static void migrateIfNeeded(PresetDocument& doc, params::ParameterStore& store);
};

} // namespace shield::presets
