#pragma once

#include "midi/MidiCcMap.h"
#include "parameters/ParameterStore.h"
#include <filesystem>
#include <string>
#include <string_view>

namespace shield::presets {

class MidiMapSerializer {
public:
    static std::filesystem::path getDefaultStoragePath();

    static std::string serializeToJson(const midi::MidiCcMap& ccMap,
                                       const params::ParameterStore& store);

    static bool deserializeFromJson(std::string_view jsonText,
                                    midi::MidiCcMap& ccMap,
                                    const params::ParameterStore& store);

    static bool saveToFile(const std::filesystem::path& filePath,
                           const midi::MidiCcMap& ccMap,
                           const params::ParameterStore& store);

    static bool loadFromFile(const std::filesystem::path& filePath,
                             midi::MidiCcMap& ccMap,
                             const params::ParameterStore& store);
};

} // namespace shield::presets

