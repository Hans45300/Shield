#pragma once

#include "parameters/ParameterStore.h"
#include "presets/PresetData.h"
#include <optional>
#include <string>
#include <string_view>

namespace shield::presets {

// Sérialiseur JSON humain et déterministe pour les presets Shield.
// Jamais appelé dans le thread audio.
class PresetSerializer {
public:
    // Sérialise l'état courant du ParameterStore + métadonnées en chaîne JSON formatée (indentée)
    static std::string serializeToJson(const params::ParameterStore& store,
                                       const PresetDocument& doc = {});

    // Désérialise un JSON vers le ParameterStore.
    // Applique les migrations de schéma et conserve tout paramètre inconnu dans le PresetDocument retourné.
    static std::optional<PresetDocument> deserializeFromJson(std::string_view jsonText,
                                                             params::ParameterStore& store);

private:
    static void migrateIfNeeded(PresetDocument& doc, params::ParameterStore& store);
};

} // namespace shield::presets
