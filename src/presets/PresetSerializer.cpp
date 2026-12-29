#include "presets/PresetSerializer.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cmath>

namespace shield::presets {

using json = nlohmann::ordered_json;

namespace {

struct ModSourceKeyEntry {
    mod::ModSource source;
    std::string_view key;
};

inline constexpr std::array<ModSourceKeyEntry, 26> kModSourceKeys = {{
    { mod::ModSource::Env1,              "env1" },
    { mod::ModSource::Env2,              "env2" },
    { mod::ModSource::Env3,              "env3" },
    { mod::ModSource::Env4,              "env4" },
    { mod::ModSource::Env5,              "env5" },
    { mod::ModSource::Env6,              "env6" },
    { mod::ModSource::Env7,              "env7" },
    { mod::ModSource::Env8,              "env8" },
    { mod::ModSource::Lfo1,              "lfo1" },
    { mod::ModSource::Lfo2,              "lfo2" },
    { mod::ModSource::Lfo3,              "lfo3" },
    { mod::ModSource::Lfo4,              "lfo4" },
    { mod::ModSource::Lfo5,              "lfo5" },
    { mod::ModSource::Lfo6,              "lfo6" },
    { mod::ModSource::PolyLfo1,          "plfo1" },
    { mod::ModSource::PolyLfo2,          "plfo2" },
    { mod::ModSource::Velocity,          "velocity" },
    { mod::ModSource::ModWheel,          "mod_wheel" },
    { mod::ModSource::PitchWheel,        "pitch_wheel" },
    { mod::ModSource::ChannelAftertouch, "channel_aftertouch" },
    { mod::ModSource::PolyAftertouch,    "poly_aftertouch" },
    { mod::ModSource::Note,              "note" },
    { mod::ModSource::Macro1,            "macro1" },
    { mod::ModSource::Macro2,            "macro2" },
    { mod::ModSource::Macro3,            "macro3" },
    { mod::ModSource::Macro4,            "macro4" }
}};

constexpr std::string_view modSourceToKey(mod::ModSource src) noexcept {
    for (const auto& entry : kModSourceKeys) {
        if (entry.source == src) return entry.key;
    }
    return "none";
}

constexpr mod::ModSource modSourceFromKey(std::string_view key) noexcept {
    for (const auto& entry : kModSourceKeys) {
        if (entry.key == key) return entry.source;
    }
    return mod::ModSource::None;
}

PresetMetadata parseMetaObject(const json& root) {
    PresetMetadata meta{};
    if (root.contains("header") && root["header"].is_object()) {
        const auto& h = root["header"];
        if (h.contains("version") && h["version"].is_string()) meta.version = h["version"].get<std::string>();
        if (h.contains("build") && h["build"].is_string()) meta.build = h["build"].get<std::string>();
        if (h.contains("schema_version") && h["schema_version"].is_number_unsigned()) {
            meta.schemaVersion = h["schema_version"].get<std::uint32_t>();
        }
    }
    if (root.contains("meta") && root["meta"].is_object()) {
        const auto& m = root["meta"];
        if (m.contains("name") && m["name"].is_string()) meta.name = m["name"].get<std::string>();
        if (m.contains("author") && m["author"].is_string()) meta.author = m["author"].get<std::string>();
        if (m.contains("category") && m["category"].is_string()) meta.category = m["category"].get<std::string>();
        if (m.contains("favorite") && m["favorite"].is_boolean()) meta.favorite = m["favorite"].get<bool>();
        if (m.contains("tags") && m["tags"].is_array()) {
            for (const auto& t : m["tags"]) {
                if (t.is_string()) {
                    meta.tags.push_back(t.get<std::string>());
                }
            }
        }
        if (m.contains("notes") && m["notes"].is_string()) {
            meta.notes = m["notes"].get<std::string>();
        }
    }
    return meta;
}

} // namespace

std::string PresetSerializer::serializeToJson(const params::ParameterStore& store,
                                              const PresetDocument& doc,
                                              const mod::ModulationRoutingTable* modTable) {
    json root;
    root["header"] = {
        { "version", kEngineVersion },
        { "build", kEngineBuild },
        { "schema_version", kCurrentSchemaVersion }
    };

    root["meta"] = {
        { "name", doc.meta.name },
        { "author", doc.meta.author },
        { "category", doc.meta.category },
        { "notes", doc.meta.notes },
        { "tags", doc.meta.tags },
        { "favorite", doc.meta.favorite }
    };

    json macrosArr = json::array();
    for (const auto& lbl : doc.macroLabels) {
        macrosArr.push_back(lbl);
    }
    root["macro_labels"] = std::move(macrosArr);

    json paramsObj = json::object();
    const auto parameterValues = store.snapshotValues();
    for (std::size_t i = 0; i < params::kNumParameters; ++i) {
        const auto id = static_cast<params::ParamId>(i);
        if (id == params::ParamId::UiTheme) {
            continue; // Le thème UI reste une préférence globale, pas écrasé par les presets
        }
        paramsObj[std::string(params::getStableKey(id))] = parameterValues[i];
        if (id == params::ParamId::UiTheme || id == params::ParamId::MasterBpm) {
            continue;
        }
    }
    for (const auto& unknown : doc.unknownParameters) {
        if (!paramsObj.contains(unknown.key)) {
            paramsObj[unknown.key] = unknown.value;
        }
    }
    root["parameters"] = std::move(paramsObj);

    json modsArr = json::array();
    if (modTable != nullptr) {
        const std::size_t limit = modTable->highWaterMark();
        for (std::size_t i = 0; i < limit; ++i) {
            const auto slot = modTable->getSlot(i);
            if (!slot.enabled || slot.source == mod::ModSource::None) {
                continue;
            }
            modsArr.push_back({
                { "source", modSourceToKey(slot.source) },
                { "destination", params::getStableKey(slot.destination) },
                { "depth", slot.depth },
                { "enabled", slot.enabled }
            });
        }
    } else {
        for (const auto& r : doc.modulations) {
            modsArr.push_back({
                { "source", r.source },
                { "destination", r.destinationKey },
                { "depth", r.depth },
                { "enabled", r.enabled }
            });
        }
    }
    root["modulations"] = std::move(modsArr);

    return root.dump(2);
}

std::optional<PresetDocument> PresetSerializer::deserializeFromJson(std::string_view jsonText,
                                                                   params::ParameterStore& store,
                                                                   mod::ModulationRoutingTable* modTable) {
    json root = json::parse(jsonText, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return std::nullopt;
    }

    PresetDocument doc{};
    doc.meta = parseMetaObject(root);

    if (root.contains("macro_labels") && root["macro_labels"].is_array()) {
        const auto& arr = root["macro_labels"];
        const std::size_t count = std::min<std::size_t>(arr.size(), mod::kNumMacros);
        for (std::size_t i = 0; i < count; ++i) {
            if (arr[i].is_string()) {
                doc.macroLabels[i] = arr[i].get<std::string>();
            }
        }
    }
    
    auto stagedValues = store.defaultValues();
    stagedValues[static_cast<std::size_t>(params::ParamId::UiTheme)] =
        store.getBaseValue(params::ParamId::UiTheme);
    stagedValues[static_cast<std::size_t>(params::ParamId::MasterBpm)] =
        store.getBaseValue(params::ParamId::MasterBpm);

    if (root.contains("parameters") && root["parameters"].is_object()) {
        for (const auto& [key, val] : root["parameters"].items()) {
             if (!val.is_number() || key == "ui.theme" || key == "master.bpm") {
                continue;
            }            const auto numVal = static_cast<Sample>(val.get<double>());
            if (const auto paramId = store.findByStableKey(key); paramId.has_value()) {
                const auto idx = static_cast<std::size_t>(paramId.value());
                const auto& meta = store.getMeta(paramId.value());
                stagedValues[idx] = std::isfinite(numVal)
                    ? std::clamp(numVal, meta.minValue, meta.maxValue)
                    : meta.defaultValue;
            } else {
                doc.unknownParameters.push_back(UnknownParameter{ key, numVal });
            }
        }
    }

    std::array<mod::ModSlotState, mod::kMaxModulationSlots> stagedSlots{};
    if (root.contains("modulations") && root["modulations"].is_array()) {
        for (const auto& item : root["modulations"]) {
            if (!item.is_object()) continue;
            const std::string srcStr = item.value("source", std::string("none"));
            const std::string dstStr = item.value("destination", std::string(""));
            const Sample rawDepth = static_cast<Sample>(item.value("depth", 0.0));
            const Sample depth = std::isfinite(rawDepth)
                ? std::clamp(rawDepth, static_cast<Sample>(-1.0), static_cast<Sample>(1.0))
                : static_cast<Sample>(0.0);
            const bool enabled = item.value("enabled", true);

            doc.modulations.push_back(SerializedModRoute{ srcStr, dstStr, depth, enabled });

            if (modTable != nullptr && doc.modulations.size() <= mod::kMaxModulationSlots) {
                const mod::ModSource src = modSourceFromKey(srcStr);
                const auto dstOpt = store.findByStableKey(dstStr);
                if (src != mod::ModSource::None && dstOpt.has_value()) {
                    const std::size_t slotIdx = doc.modulations.size() - 1;
                    stagedSlots[slotIdx] = mod::ModSlotState{
                        .source = src,
                        .destination = dstOpt.value(),
                        .depth = depth,
                        .enabled = enabled
                    };
                }
            }
        }
    }

    migrateIfNeeded(doc, store);
    store.commitValues(stagedValues);
    if (modTable != nullptr) {
        modTable->clearAll();
        for (std::size_t i = 0; i < stagedSlots.size(); ++i) {
            if (stagedSlots[i].enabled) {
                modTable->setSlot(i, stagedSlots[i]);
            }
        }
    }
    return doc;
}

std::optional<PresetMetadata> PresetSerializer::readMetadataOnly(std::string_view jsonText) {
    json root = json::parse(jsonText, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return std::nullopt;
    }
    return parseMetaObject(root);
}

void PresetSerializer::migrateIfNeeded(PresetDocument& doc, params::ParameterStore& /*store*/) {
    doc.meta.schemaVersion = kCurrentSchemaVersion;
}

} // namespace shield::presets
