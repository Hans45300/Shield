#include "presets/PresetSerializer.h"
#include <nlohmann/json.hpp>
#include <algorithm>

namespace shield::presets {

using json = nlohmann::ordered_json; // ordered_json garantit un diff Git propre et déterministe

std::string PresetSerializer::serializeToJson(const params::ParameterStore& store,
                                              const PresetDocument& doc) {
    json root;

    // 1. En-tête de compatibilité (Version, Build, Schema Version)
    root["header"] = {
        { "version", kEngineVersion },
        { "build", kEngineBuild },
        { "schema_version", kCurrentSchemaVersion }
    };

    root["meta"] = {
        { "name", doc.meta.name },
        { "author", doc.meta.author },
        { "category", doc.meta.category }
    };

    // 2. Paramètres connus (triés selon l'ordre canonique de ParamId)
    json paramsObj = json::object();
    for (std::size_t i = 0; i < params::kNumParameters; ++i) {
        const auto id = static_cast<params::ParamId>(i);
        const std::string key(params::getStableKey(id));
        paramsObj[key] = store.getBaseValue(id);
    }

    // 3. Restitution des paramètres inconnus conservés d'une version antérieure/ultérieure
    for (const auto& unknown : doc.unknownParameters) {
        if (!paramsObj.contains(unknown.key)) {
            paramsObj[unknown.key] = unknown.value;
        }
    }

    root["parameters"] = std::move(paramsObj);

    return root.dump(2); // Indentation de 2 espaces pour lisibilité humaine et Git
}

std::optional<PresetDocument> PresetSerializer::deserializeFromJson(std::string_view jsonText,
                                                                   params::ParameterStore& store) {
    json root = json::parse(jsonText, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return std::nullopt;
    }

    PresetDocument doc{};

    if (root.contains("header") && root["header"].is_object()) {
        const auto& h = root["header"];
        if (h.contains("version") && h["version"].is_string()) {
            doc.meta.version = h["version"].get<std::string>();
        }
        if (h.contains("build") && h["build"].is_string()) {
            doc.meta.build = h["build"].get<std::string>();
        }
        if (h.contains("schema_version") && h["schema_version"].is_number_unsigned()) {
            doc.meta.schemaVersion = h["schema_version"].get<std::uint32_t>();
        }
    }

    if (root.contains("meta") && root["meta"].is_object()) {
        const auto& m = root["meta"];
        if (m.contains("name") && m["name"].is_string()) {
            doc.meta.name = m["name"].get<std::string>();
        }
        if (m.contains("author") && m["author"].is_string()) {
            doc.meta.author = m["author"].get<std::string>();
        }
        if (m.contains("category") && m["category"].is_string()) {
            doc.meta.category = m["category"].get<std::string>();
        }
    }

    // Réinitialise aux valeurs par défaut avant d'appliquer les valeurs du preset
    store.resetToDefaults();

    if (root.contains("parameters") && root["parameters"].is_object()) {
        for (const auto& [key, val] : root["parameters"].items()) {
            if (!val.is_number()) {
                continue;
            }
            const auto numVal = static_cast<Sample>(val.get<double>());
            if (const auto paramId = store.findByStableKey(key); paramId.has_value()) {
                store.setBaseValue(paramId.value(), numVal);
            } else {
                // Conservation intégrale de tout paramètre inconnu
                doc.unknownParameters.push_back(UnknownParameter{ key, numVal });
            }
        }
    }

    migrateIfNeeded(doc, store);
    return doc;
}

void PresetSerializer::migrateIfNeeded(PresetDocument& doc, params::ParameterStore& /*store*/) {
    // Exemple de structure évolutive pour les futures versions de schéma :
    // if (doc.meta.schemaVersion < 2) { ... }
    doc.meta.schemaVersion = kCurrentSchemaVersion;
}

} // namespace shield::presets
