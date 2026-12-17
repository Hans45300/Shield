#include "presets/MidiMapSerializer.h"
#include <fstream>
#include <juce_core/juce_core.h>
#include <nlohmann/json.hpp>

namespace shield::presets {

std::filesystem::path MidiMapSerializer::getDefaultStoragePath() {
    const auto appData = juce::File::getSpecialLocation(
        juce::File::userApplicationDataDirectory);
    const auto dir = appData.getChildFile("ShieldAudio").getChildFile("Shield");
    if (!dir.exists()) dir.createDirectory();
    return std::filesystem::path(dir.getChildFile("midi_mappings.json")
                                      .getFullPathName().toStdString());
}

std::string MidiMapSerializer::serializeToJson(const midi::MidiCcMap& ccMap,
                                               const params::ParameterStore& store) {
    nlohmann::ordered_json root;
    root["formatVersion"] = 1;
    auto bindingsJson = nlohmann::ordered_json::array();

    for (const auto& b : ccMap.exportAllBindings()) {
        const auto& meta = store.getMeta(b.paramId);
        nlohmann::ordered_json entry;
        entry["param"]   = std::string(meta.stableKey.data(), meta.stableKey.size());
        entry["channel"] = b.channel;
        entry["cc"]      = b.ccNumber;
        bindingsJson.push_back(std::move(entry));
    }
    root["bindings"] = std::move(bindingsJson);
    return root.dump(2);
}

bool MidiMapSerializer::deserializeFromJson(std::string_view jsonText,
                                            midi::MidiCcMap& ccMap,
                                            const params::ParameterStore& store) {
    const auto root = nlohmann::json::parse(jsonText, nullptr, false);
    if (root.is_discarded() || !root.is_object()) return false;
    if (!root.contains("bindings") || !root["bindings"].is_array()) return false;

    ccMap.clearAll();
    for (const auto& entry : root["bindings"]) {
        if (!entry.is_object()) continue;
        const std::string key = entry.value("param", "");
        const int ch = entry.value("channel", 0);
        const int cc = entry.value("cc", -1);
        if (const auto idOpt = store.findByStableKey(key); idOpt.has_value()) {
            ccMap.assign(ch, cc, *idOpt);
        }
    }
    return true;
}

bool MidiMapSerializer::saveToFile(const std::filesystem::path& filePath,
                                   const midi::MidiCcMap& ccMap,
                                   const params::ParameterStore& store) {
    std::error_code ec;
    std::filesystem::create_directories(filePath.parent_path(), ec);
    std::ofstream out(filePath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return false;
    const std::string data = serializeToJson(ccMap, store);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    return out.good();
}

bool MidiMapSerializer::loadFromFile(const std::filesystem::path& filePath,
                                     midi::MidiCcMap& ccMap,
                                     const params::ParameterStore& store) {
    std::ifstream in(filePath, std::ios::binary);
    if (!in.is_open()) return false;
    const std::string content((std::istreambuf_iterator<char>(in)),
                              std::istreambuf_iterator<char>());
    return deserializeFromJson(content, ccMap, store);
}

} // namespace shield::presets

