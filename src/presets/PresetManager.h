#pragma once

#include "modulation/ModulationTypes.h"
#include "parameters/ParameterStore.h"
#include "presets/PresetData.h"
#include "presets/PresetSerializer.h"
#include "presets/HelmBoyImporter.h"
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace shield::presets {

struct PresetFilter {
    std::string bank{};                 // Compatibilité filtre simple
    std::string tag{};                  // Compatibilité filtre simple
    std::set<std::string> banks{};      // Multi-sélection de collections (OU logique)
    std::set<std::string> tags{};       // Multi-sélection de tags (ET logique)
    std::string searchText{};           // Recherche insensible à la casse
    bool favoritesOnly{ false };
};

class PresetManager {
public:
    explicit PresetManager(std::filesystem::path rootDirectory = defaultRootDirectory());

    static std::filesystem::path defaultRootDirectory();
    static std::filesystem::path configFilePath();

    // --- Dossier racine & Rafraîchissement ---
    const std::filesystem::path& rootDirectory() const noexcept { return rootDir_; }
    void setRootDirectory(const std::filesystem::path& newRoot, bool persistConfig = true);

    void refresh();
    bool checkAndRefreshIfNeeded(); // Retourne true si l'arborescence a changé sur disque

    // --- Navigation & Filtrage ---
    const std::vector<PresetEntry>& allPresets() const noexcept { return entries_; }
    std::vector<PresetEntry> filteredPresets(const PresetFilter& filter) const;
    std::vector<std::string> availableBanks() const;
    std::vector<std::string> availableTags() const;

    int currentIndex() const noexcept { return currentIndex_; }
    const PresetEntry* currentEntry() const noexcept;

    // --- Chargement & Sauvegarde ---
    bool loadPresetAt(std::size_t index,
                      params::ParameterStore& store,
                      mod::ModulationRoutingTable* modTable,
                      PresetDocument& outDoc);

    bool loadPresetById(std::string_view id,
                        params::ParameterStore& store,
                        mod::ModulationRoutingTable* modTable,
                        PresetDocument& outDoc);

    bool stepPreset(int delta,
                    params::ParameterStore& store,
                    mod::ModulationRoutingTable* modTable,
                    PresetDocument& outDoc);

    bool savePreset(const std::string& bankName,
                    const PresetDocument& doc,
                    const params::ParameterStore& store,
                    const mod::ModulationRoutingTable* modTable);

    // --- Favoris & Tags ---
    bool toggleFavorite(std::string_view id);
    bool setFavorite(std::string_view id, bool isFav);
    bool updatePresetMetadata(std::string_view id, const PresetMetadata& newMeta);
    bool deletePreset(std::string_view id);

    void setActiveFilter(PresetFilter filter) { activeFilter_ = std::move(filter); }
    const PresetFilter& activeFilter() const noexcept { return activeFilter_; }

    // --- Import / Export (Preset individuel & Banque complète) ---
    bool importPresetFile(const std::filesystem::path& sourceJsonFile, const std::string& targetBank = "User");
    bool importHelmBoyFile(const std::filesystem::path& sourceHelmBoyFile,
                           const std::string& targetBank = "User",
                           HelmBoyImportReport* outReport = nullptr);
    bool exportPresetFile(std::string_view id, const std::filesystem::path& destJsonFile) const;

    bool exportBankBundle(const std::string& bankName, const std::filesystem::path& destBundleFile) const;
    int importBankBundle(const std::filesystem::path& bundleFile, const std::string& overrideBankName = {});

private:
    void ensureDefaultStructure();
    void loadFavoritesIndex();
    void saveFavoritesIndex() const;
    std::uint64_t computeTreeSignature() const;
    static std::string sanitizeFileName(std::string_view name);
    PresetFilter activeFilter_{};

    std::filesystem::path rootDir_{};
    std::vector<PresetEntry> entries_{};
    std::set<std::string> favoriteIds_{};
    int currentIndex_{ -1 };
    std::uint64_t lastTreeSignature_{ 0 };
};

} // namespace shield::presets
