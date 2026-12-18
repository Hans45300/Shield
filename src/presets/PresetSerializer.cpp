#include "presets/PresetSerializer.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>

namespace shield::presets {

using json = nlohmann::ordered_json;

namespace {

constexpr std::string_view modSourceToKey(mod::ModSource src) noexcept {
    switch (src) {
        case mod::ModSource::Env1:              return "env1";
        case mod::ModSource::Env2:              return "env2";
        case mod::ModSource::Env3:              return "env3";
        case mod::ModSource::Env4:              return "env4";
        case mod::ModSource::Env5:              return "env5";
        case mod::ModSource::Env6:              return "env6";
        case mod::ModSource::Lfo1:              return "lfo1";
        case mod::ModSource::Lfo2:              return "lfo2";
        case mod::ModSource::Lfo3:              return "lfo3";
        case mod::ModSource::Lfo4:              return "lfo4";
        case mod::ModSource::Lfo5:              return "lfo5";
        case mod::ModSource::Lfo6:              return "lfo6";
        case mod::ModSource::PolyLfo1:          return "plfo1";
        case mod::ModSource::PolyLfo2:          return "plfo2";
        case mod::ModSource::Velocity:          return "velocity";
        case mod::ModSource::ModWheel:          return "mod_wheel";
        case mod::ModSource::PitchWheel:        return "pitch_wheel";
        case mod::ModSource::ChannelAftertouch: return "channel_aftertouch";
        case mod::ModSource::PolyAftertouch:    return "poly_aftertouch";
        case mod::ModSource::Note:              return "note";
        default:                                return "none";
    }
}

mod::ModSource modSourceFromKey(std::string_view key) noexcept {
    if (key == "env1")               return mod::ModSource::Env1;
    if (key == "env2")               return mod::ModSource::Env2;
    if (key == "env3")               return mod::ModSource::Env3;
    if (key == "env4")               return mod::ModSource::Env4;
    if (key == "env5")               return mod::ModSource::Env5;
    if (key == "env6")               return mod::ModSource::Env6;
    if (key == "lfo1")               return mod::ModSource::Lfo1;
    if (key == "lfo2")               return mod::ModSource::Lfo2;
    if (key == "lfo3")               return mod::ModSource::Lfo3;
    if (key == "lfo4")               return mod::ModSource::Lfo4;
    if (key == "lfo5")               return mod::ModSource::Lfo5;
    if (key == "lfo6")               return mod::ModSource::Lfo6;
    if (key == "plfo1")              return mod::ModSource::PolyLfo1;
    if (key == "plfo2")              return mod::ModSource::PolyLfo2;
    if (key == "velocity")           return mod::ModSource::Velocity;
    if (key == "mod_wheel")          return mod::ModSource::ModWheel;
    if (key == "pitch_wheel")        return mod::ModSource::PitchWheel;
    if (key == "channel_aftertouch") return mod::ModSource::ChannelAftertouch;
    if (key == "poly_aftertouch")    return mod::ModSource::PolyAftertouch;
    if (key == "note")               return mod::ModSource::Note;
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
