#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace shield::presets {

struct UiPreferencesData {
    int themeIndex{ 0 };            // 0 = Dark, 1 = Light
    bool useTextLabels{ false };    // false = Icons, true = Labels
    bool showMidiKeyboard{ true };  // true = Shown, false = Hidden
    int windowWidth{ 1800 };
    int windowHeight{ 975 };
};

class UiPreferencesSerializer {
public:
    static std::filesystem::path getDefaultStoragePath();

    static std::string serializeToJson(const UiPreferencesData& prefs);

    static bool deserializeFromJson(std::string_view jsonText,
                                    UiPreferencesData& outPrefs);

    static bool saveToFile(const std::filesystem::path& filePath,
                           const UiPreferencesData& prefs);

    static bool loadFromFile(const std::filesystem::path& filePath,
                             UiPreferencesData& outPrefs);
};

} // namespace shield::presets
