#include "presets/PresetManager.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace shield::presets {

using json = nlohmann::ordered_json;

namespace {

std::string toLowerAscii(std::string_view s) {
    std::string out(s);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return out;
}

std::optional<std::string> readTextFile(const std::filesystem::path& p) {
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs.is_open()) return std::nullopt;
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

bool writeTextFile(const std::filesystem::path& p, std::string_view text) {
    std::error_code ec;
    std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) return false;
    ofs.write(text.data(), static_cast<std::streamsize>(text.size()));
    return ofs.good();
}

} // namespace

std::filesystem::path PresetManager::defaultRootDirectory() {
#if defined(_WIN32)
    char* userProfile = nullptr;
    std::size_t len = 0;
    if (_dupenv_s(&userProfile, &len, "USERPROFILE") == 0 && userProfile != nullptr) {
        std::filesystem::path p(userProfile);
        std::free(userProfile);
        return p / "Documents" / "Shield" / "Presets";
    }
#else
    if (const char* home = std::getenv("HOME")) {
        return std::filesystem::path(home) / "Documents" / "Shield" / "Presets";
    }
#endif
    return std::filesystem::current_path() / "Presets";
}

std::filesystem::path PresetManager::configFilePath() {
    return defaultRootDirectory().parent_path() / "library_config.json";
}

PresetManager::PresetManager(std::filesystem::path rootDirectory)
    : rootDir_(std::move(rootDirectory)) {
    if (const auto cfgText = readTextFile(configFilePath()); cfgText.has_value()) {
        const json cfg = json::parse(*cfgText, nullptr, false);
        if (cfg.is_object() && cfg.contains("root_directory") && cfg["root_directory"].is_string()) {
            const std::filesystem::path savedPath(cfg["root_directory"].get<std::string>());
            if (!savedPath.empty()) {
                rootDir_ = savedPath;
            }
        }
    }
    ensureDefaultStructure();
    refresh();
}

void PresetManager::setRootDirectory(const std::filesystem::path& newRoot, bool persistConfig) {
    if (newRoot.empty()) return;
    rootDir_ = newRoot;
    ensureDefaultStructure();
    if (persistConfig) {
        json cfg = { { "root_directory", rootDir_.string() } };
        writeTextFile(configFilePath(), cfg.dump(2));
    }
    currentIndex_ = -1;
    refresh();
}

void PresetManager::ensureDefaultStructure() {
    std::error_code ec;
    std::filesystem::create_directories(rootDir_ / "Factory", ec);
    std::filesystem::create_directories(rootDir_ / "User", ec);

    const auto initFile = rootDir_ / "Factory" / "Init.json";
    if (!std::filesystem::exists(initFile, ec)) {
        params::ParameterStore defaultStore;
        PresetDocument initDoc{};
        initDoc.meta.name = "Init";
        initDoc.meta.author = "Shield";
        initDoc.meta.category = "Init";
        initDoc.meta.tags = { "Init", "Clean" };
        writeTextFile(initFile, PresetSerializer::serializeToJson(defaultStore, initDoc));
    }
}

void PresetManager::refresh() {
    const std::string previousId = (currentIndex_ >= 0 && static_cast<std::size_t>(currentIndex_) < entries_.size())
        ? entries_[static_cast<std::size_t>(currentIndex_)].id
        : std::string{};

    loadFavoritesIndex();
    entries_.clear();

    std::error_code ec;
    if (!std::filesystem::exists(rootDir_, ec)) {
        lastTreeSignature_ = 0;
        currentIndex_ = -1;
        return;
    }

    for (const auto& dirEntry : std::filesystem::recursive_directory_iterator(rootDir_, ec)) {
        if (ec || !dirEntry.is_regular_file(ec)) continue;
        const auto& path = dirEntry.path();
        if (path.extension() != ".json") continue;
        if (path.filename() == "favorites.json" || path.filename() == "library_config.json") continue;

        const auto text = readTextFile(path);
        if (!text.has_value()) continue;

        auto metaOpt = PresetSerializer::readMetadataOnly(*text);
        if (!metaOpt.has_value()) continue;

        const auto relPath = std::filesystem::relative(path, rootDir_, ec);
        std::string relStr = relPath.generic_string();
        std::string bankName = relPath.has_parent_path()
            ? relPath.parent_path().begin()->generic_string()
            : std::string("Root");

        PresetEntry entry{};
        entry.id = relStr;
        entry.bank = std::move(bankName);
        entry.filePath = path;
        entry.meta = std::move(*metaOpt);
        if (favoriteIds_.contains(entry.id)) {
            entry.meta.favorite = true;
        }
        entries_.push_back(std::move(entry));
    }

    std::sort(entries_.begin(), entries_.end(), [](const PresetEntry& a, const PresetEntry& b) {
        if (a.bank != b.bank) return a.bank < b.bank;
        return toLowerAscii(a.meta.name) < toLowerAscii(b.meta.name);
    });

    currentIndex_ = -1;
    if (!previousId.empty()) {
        for (std::size_t i = 0; i < entries_.size(); ++i) {
            if (entries_[i].id == previousId) {
                currentIndex_ = static_cast<int>(i);
                break;
            }
        }
    }
    if (currentIndex_ < 0 && !entries_.empty()) {
        currentIndex_ = 0;
    }

    lastTreeSignature_ = computeTreeSignature();
}

bool PresetManager::checkAndRefreshIfNeeded() {
    const std::uint64_t sig = computeTreeSignature();
    if (sig != lastTreeSignature_) {
        refresh();
        return true;
    }
    return false;
}
std::vector<PresetEntry> PresetManager::filteredPresets(const PresetFilter& filter) const {
    const std::string needle = toLowerAscii(filter.searchText);
    std::vector<PresetEntry> result;
    result.reserve(entries_.size());

    for (const auto& e : entries_) {
        if (filter.favoritesOnly && !e.meta.favorite) continue;
        if (!filter.bank.empty() && e.bank != filter.bank) continue;
        if (!filter.tag.empty()) {
            const bool hasTag = std::any_of(e.meta.tags.begin(), e.meta.tags.end(),
                                            [&](const std::string& t) { return t == filter.tag; });
            if (!hasTag) continue;
        }
        if (!needle.empty()) {
            bool match = toLowerAscii(e.meta.name).find(needle) != std::string::npos
                      || toLowerAscii(e.meta.author).find(needle) != std::string::npos
                      || toLowerAscii(e.meta.notes).find(needle) != std::string::npos
                      || toLowerAscii(e.bank).find(needle) != std::string::npos;
            if (!match) {
                for (const auto& t : e.meta.tags) {
                    if (toLowerAscii(t).find(needle) != std::string::npos) {
                        match = true;
                        break;
                    }
                }
            }
            if (!match) continue;
        }
        result.push_back(e);
    }
    return result;
}

std::vector<std::string> PresetManager::availableBanks() const {
    std::set<std::string> banks;
    for (const auto& e : entries_) banks.insert(e.bank);
    return { banks.begin(), banks.end() };
}

std::vector<std::string> PresetManager::availableTags() const {
    std::set<std::string> tags;
    for (const auto& e : entries_) {
        for (const auto& t : e.meta.tags) {
            if (!t.empty()) tags.insert(t);
        }
    }
    return { tags.begin(), tags.end() };
}

const PresetEntry* PresetManager::currentEntry() const noexcept {
    if (currentIndex_ < 0 || static_cast<std::size_t>(currentIndex_) >= entries_.size()) {
        return nullptr;
    }
    return &entries_[static_cast<std::size_t>(currentIndex_)];
}

bool PresetManager::loadPresetAt(std::size_t index,
                                 params::ParameterStore& store,
                                 mod::ModulationRoutingTable* modTable,
                                 PresetDocument& outDoc) {
    if (index >= entries_.size()) return false;
    const auto text = readTextFile(entries_[index].filePath);
    if (!text.has_value()) return false;

    auto docOpt = PresetSerializer::deserializeFromJson(*text, store, modTable);
    if (!docOpt.has_value()) return false;

    docOpt->meta.favorite = entries_[index].meta.favorite;
    outDoc = std::move(*docOpt);
    currentIndex_ = static_cast<int>(index);
    return true;
}

bool PresetManager::loadPresetById(std::string_view id,
                                   params::ParameterStore& store,
                                   mod::ModulationRoutingTable* modTable,
                                   PresetDocument& outDoc) {
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].id == id) {
            return loadPresetAt(i, store, modTable, outDoc);
        }
    }
    return false;
}

bool PresetManager::stepPreset(int delta,
                               params::ParameterStore& store,
                               mod::ModulationRoutingTable* modTable,
                               PresetDocument& outDoc) {
    if (entries_.empty()) return false;
    const int n = static_cast<int>(entries_.size());
    const int base = (currentIndex_ >= 0) ? currentIndex_ : 0;
    const int next = ((base + delta) % n + n) % n;
    return loadPresetAt(static_cast<std::size_t>(next), store, modTable, outDoc);
}

bool PresetManager::savePreset(const std::string& bankName,
                               const PresetDocument& doc,
                               const params::ParameterStore& store,
                               const mod::ModulationRoutingTable* modTable) {
    const std::string safeBank = sanitizeFileName(bankName.empty() ? "User" : bankName);
    const std::string safeName = sanitizeFileName(doc.meta.name.empty() ? "Untitled" : doc.meta.name);
    const auto targetPath = rootDir_ / safeBank / (safeName + ".json");

    const std::string jsonStr = PresetSerializer::serializeToJson(store, doc, modTable);
    if (!writeTextFile(targetPath, jsonStr)) return false;

    const std::string relId = safeBank + "/" + safeName + ".json";
    setFavorite(relId, doc.meta.favorite);
    refresh();
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].id == relId) {
            currentIndex_ = static_cast<int>(i);
            break;
        }
    }
    return true;
}

bool PresetManager::toggleFavorite(std::string_view id) {
    for (auto& e : entries_) {
        if (e.id == id) {
            return setFavorite(id, !e.meta.favorite);
        }
    }
    return false;
}

bool PresetManager::setFavorite(std::string_view id, bool isFav) {
    const std::string key(id);
    if (isFav) favoriteIds_.insert(key);
    else       favoriteIds_.erase(key);

    for (auto& e : entries_) {
        if (e.id == id) e.meta.favorite = isFav;
    }
    saveFavoritesIndex();
    return true;
}

bool PresetManager::updatePresetMetadata(std::string_view id, const PresetMetadata& newMeta) {
    for (auto& e : entries_) {
        if (e.id != id) continue;
        const auto text = readTextFile(e.filePath);
        if (!text.has_value()) return false;

        params::ParameterStore tmpStore;
        mod::ModulationRoutingTable tmpTable;
        auto docOpt = PresetSerializer::deserializeFromJson(*text, tmpStore, &tmpTable);
        if (!docOpt.has_value()) return false;

        docOpt->meta = newMeta;
        if (!writeTextFile(e.filePath, PresetSerializer::serializeToJson(tmpStore, *docOpt, &tmpTable))) {
            return false;
        }
        setFavorite(id, newMeta.favorite);
        refresh();
        return true;
    }
    return false;
}

bool PresetManager::importPresetFile(const std::filesystem::path& sourceJsonFile, const std::string& targetBank) {
    const auto text = readTextFile(sourceJsonFile);
    if (!text.has_value()) return false;
    const auto metaOpt = PresetSerializer::readMetadataOnly(*text);
    if (!metaOpt.has_value()) return false;

    const std::string safeBank = sanitizeFileName(targetBank.empty() ? "User" : targetBank);
    const std::string fileName = sanitizeFileName(metaOpt->name) + ".json";
    if (!writeTextFile(rootDir_ / safeBank / fileName, *text)) return false;

    refresh();
    return true;
}

bool PresetManager::exportPresetFile(std::string_view id, const std::filesystem::path& destJsonFile) const {
    for (const auto& e : entries_) {
        if (e.id == id) {
            const auto text = readTextFile(e.filePath);
            return text.has_value() && writeTextFile(destJsonFile, *text);
        }
    }
    return false;
}

bool PresetManager::exportBankBundle(const std::string& bankName, const std::filesystem::path& destBundleFile) const {
    json bundle;
    bundle["format"] = "shield_bank_bundle";
    bundle["version"] = kCurrentSchemaVersion;
    bundle["bank"] = bankName;

    json presetsArr = json::array();
    for (const auto& e : entries_) {
        if (e.bank != bankName) continue;
        const auto text = readTextFile(e.filePath);
        if (!text.has_value()) continue;
        json parsed = json::parse(*text, nullptr, false);
        if (parsed.is_object()) {
            presetsArr.push_back(std::move(parsed));
        }
    }
    if (presetsArr.empty()) return false;

    bundle["presets"] = std::move(presetsArr);
    return writeTextFile(destBundleFile, bundle.dump(2));
}

int PresetManager::importBankBundle(const std::filesystem::path& bundleFile, const std::string& overrideBankName) {
    const auto text = readTextFile(bundleFile);
    if (!text.has_value()) return 0;

    const json bundle = json::parse(*text, nullptr, false);
    if (!bundle.is_object() || !bundle.contains("presets") || !bundle["presets"].is_array()) {
        return 0;
    }

    const std::string rawBank = !overrideBankName.empty()
        ? overrideBankName
        : bundle.value("bank", std::string("Imported"));
    const std::string safeBank = sanitizeFileName(rawBank);

    int count = 0;
    for (const auto& item : bundle["presets"]) {
        if (!item.is_object()) continue;
        const std::string dumpStr = item.dump(2);
        const auto metaOpt = PresetSerializer::readMetadataOnly(dumpStr);
        if (!metaOpt.has_value()) continue;

        const std::string fileName = sanitizeFileName(metaOpt->name) + ".json";
        if (writeTextFile(rootDir_ / safeBank / fileName, dumpStr)) {
            ++count;
        }
    }
    if (count > 0) refresh();
    return count;
}

void PresetManager::loadFavoritesIndex() {
    favoriteIds_.clear();
    const auto text = readTextFile(rootDir_ / "favorites.json");
    if (!text.has_value()) return;
    const json arr = json::parse(*text, nullptr, false);
    if (!arr.is_array()) return;
    for (const auto& item : arr) {
        if (item.is_string()) favoriteIds_.insert(item.get<std::string>());
    }
}

void PresetManager::saveFavoritesIndex() const {
    json arr = json::array();
    for (const auto& id : favoriteIds_) arr.push_back(id);
    writeTextFile(rootDir_ / "favorites.json", arr.dump(2));
}

std::uint64_t PresetManager::computeTreeSignature() const {
    std::error_code ec;
    if (!std::filesystem::exists(rootDir_, ec)) return 0;

    std::uint64_t hash = 14695981039346656037ULL;
    auto mix = [&hash](std::uint64_t v) {
        hash ^= v;
        hash *= 1099511628211ULL;
    };

    for (const auto& entry : std::filesystem::recursive_directory_iterator(rootDir_, ec)) {
        if (ec) break;
        const auto p = entry.path().filename();
        if (p == "favorites.json") continue;
        const auto ftime = entry.last_write_time(ec);
        mix(static_cast<std::uint64_t>(ftime.time_since_epoch().count()));
        mix(std::hash<std::string>{}(entry.path().generic_string()));
    }
    return hash;
}

std::string PresetManager::sanitizeFileName(std::string_view name) {
    std::string out;
    out.reserve(name.size());
    for (unsigned char c : name) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == ' ') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('_');
        }
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out.empty() ? std::string("Untitled") : out;
}

} // namespace shield::presets
