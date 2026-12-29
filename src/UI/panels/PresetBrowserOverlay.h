#pragma once

#include "modulation/ModulationTypes.h"
#include "parameters/ParameterStore.h"
#include "presets/HelmBoyImporter.h"
#include "presets/PresetManager.h"
#include "UI/theme/ShieldThemeColors.h"
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace shield::ui {

class BankListModel : public juce::ListBoxModel {
public:
    std::vector<std::string> banks{};
    std::function<void()> onSelectionChanged{};

    int getNumRows() override { return static_cast<int>(banks.size()) + 1; }

    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) override {
        const auto& c = theme::current();
        if (selected) {
            g.setColour(c.accentCyan.withAlpha(0.24f));
            g.fillRoundedRectangle(2.0f, 1.0f, static_cast<float>(width - 4), static_cast<float>(height - 2), 4.0f);
        }
        g.setColour(selected ? c.accentCyan : c.textPrimary);
        g.setFont(juce::FontOptions(12.5f, row == 0 ? juce::Font::bold : juce::Font::plain));
        const juce::String label = (row == 0) ? "All Collections" : juce::String(banks[static_cast<std::size_t>(row - 1)]);
        g.drawText(label, 8, 0, width - 12, height, juce::Justification::centredLeft);
    }

    void selectedRowsChanged(int) override {
        if (onSelectionChanged) onSelectionChanged();
    }
};

class PresetBrowserOverlay : public juce::Component,
                             private juce::ListBoxModel {
public:
    PresetBrowserOverlay(presets::PresetManager& manager,
                         params::ParameterStore& store,
                         mod::ModulationRoutingTable& modTable,
                         presets::PresetDocument& currentDoc)
        : manager_(manager), store_(store), modTable_(modTable), currentDoc_(currentDoc) {
        setVisible(false);
        setAlwaysOnTop(true);

        searchBox_.setTextToShowWhenEmpty("Search presets, authors, tags...", theme::current().textMuted);
        searchBox_.onTextChange = [this] { rebuildFilteredList(); };
        addAndMakeVisible(searchBox_);

        favOnlyBtn_.setButtonText("Favorites Only");
        favOnlyBtn_.onClick = [this] { rebuildFilteredList(); };
        addAndMakeVisible(favOnlyBtn_);

        tagViewport_.setViewedComponent(&tagContainer_, false);
        tagViewport_.setScrollBarsShown(true, false);
        tagViewport_.setScrollBarThickness(8);
        addAndMakeVisible(tagViewport_);

        bankListModel_.onSelectionChanged = [this] { onBankSelectionChanged(); };
        bankList_.setModel(&bankListModel_);
        bankList_.setMultipleSelectionEnabled(true);
        bankList_.setRowHeight(22);
        addAndMakeVisible(bankList_);

        presetList_.setModel(this);
        presetList_.setRowHeight(24);
        addAndMakeVisible(presetList_);

        notesPreview_.setMultiLine(true);
        notesPreview_.setReadOnly(true);
        notesPreview_.setTextToShowWhenEmpty("Select a preset to view notes...", theme::current().textMuted);
        addAndMakeVisible(notesPreview_);

        auto initBtn = [this](juce::TextButton& b, const juce::String& txt, std::function<void()> fn) {
            b.setButtonText(txt);
            b.onClick = std::move(fn);
            addAndMakeVisible(b);
        };

        initBtn(refreshBtn_,    "Refresh",     [this] { manager_.refresh(); refreshFiltersAndList(); });
        initBtn(rootDirBtn_,    "Root Folder", [this] { chooseRootDirectory(); });
        initBtn(importPstBtn_,  "Import Pst",  [this] { importPresetDialog(); });
        initBtn(exportPstBtn_,  "Export Pst",  [this] { exportPresetDialog(); });
        initBtn(importBankBtn_, "Import Bank", [this] { importBankDialog(); });
        initBtn(exportBankBtn_, "Export Bank", [this] { exportBankDialog(); });
        initBtn(editTagsBtn_,   "Edit Tags",   [this] { editSelectedMetadataDialog(); });
        initBtn(deleteBtn_,     "Delete",      [this] { deleteSelectedPresetDialog(); });
        initBtn(closeBtn_,      "Close",       [this] { setVisible(false); });
    }

    void openBrowser() {
        const auto& c = theme::current();
        searchBox_.setTextToShowWhenEmpty("Search presets, authors, tags...", c.textMuted);
        searchBox_.applyColourToAllText(c.textPrimary, true);
        notesPreview_.setTextToShowWhenEmpty("Select a preset to view notes...", c.textMuted);
        notesPreview_.applyColourToAllText(c.textPrimary, true);

        manager_.checkAndRefreshIfNeeded();
        refreshFiltersAndList();
        setVisible(true);
        toFront(true);
    }

    void refreshFiltersAndList() {
        const auto prevBanks = selectedBankNames();
        bankListModel_.banks = manager_.availableBanks();
        bankList_.updateContent();

        suppressBankCallback_ = true;
        bankList_.deselectAllRows();
        bool restoredAny = false;
        for (std::size_t i = 0; i < bankListModel_.banks.size(); ++i) {
            if (prevBanks.contains(bankListModel_.banks[i])) {
                bankList_.selectRow(static_cast<int>(i) + 1, true, false);
                restoredAny = true;
            }
        }
        if (!restoredAny) bankList_.selectRow(0, true, false);
        suppressBankCallback_ = false;

        rebuildTagButtons();
        rebuildFilteredList();
    }

    std::function<void()> onPresetLoaded;
    std::function<void()> onMetadataChanged;
    int getNumRows() override { return static_cast<int>(filtered_.size()); }

    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) override {
        if (row < 0 || row >= static_cast<int>(filtered_.size())) return;
        const auto& item = filtered_[static_cast<std::size_t>(row)];
        const auto& c = theme::current();

        if (selected) {
            g.setColour(c.accentCyan.withAlpha(0.22f));
            g.fillRoundedRectangle(2.0f, 1.0f, static_cast<float>(width - 4), static_cast<float>(height - 2), 4.0f);
        }

        const juce::String star = item.meta.favorite
            ? juce::CharPointer_UTF8("\xe2\x98\x85 ")
            : juce::CharPointer_UTF8("\xe2\x98\x86 ");
        g.setColour(item.meta.favorite ? c.modAmber : c.textMuted);
        g.setFont(juce::FontOptions(13.0f, juce::Font::bold));
        g.drawText(star, 6, 0, 20, height, juce::Justification::centredLeft);

        g.setColour(c.textPrimary);
        g.drawText(item.meta.name, 26, 0, width / 3, height, juce::Justification::centredLeft);

        g.setColour(c.textMuted);
        g.setFont(juce::FontOptions(12.0f));
        g.drawText("[" + item.bank + "]", 26 + width / 3, 0, width / 5, height, juce::Justification::centredLeft);

        juce::StringArray tagsArr;
        for (const auto& t : item.meta.tags) {
            const auto clean = stripLeadingHashes(t);
            if (clean.isNotEmpty()) tagsArr.add(clean);
        }
        g.drawText(tagsArr.joinIntoString(" "), 26 + (width * 8) / 15, 0, (width * 6) / 15, height, juce::Justification::centredLeft);
    }

    void listBoxItemClicked(int row, const juce::MouseEvent& e) override {
        if (row < 0 || row >= static_cast<int>(filtered_.size())) return;
        const auto& item = filtered_[static_cast<std::size_t>(row)];
        if (e.x < 26) {
            manager_.toggleFavorite(item.id);
            rebuildFilteredList();
            if (onMetadataChanged) onMetadataChanged();
            return;
        }
        if (manager_.loadPresetById(item.id, store_, &modTable_, currentDoc_)) {
            if (onPresetLoaded) onPresetLoaded();
        }
        notesPreview_.setText(item.meta.notes.empty() ? "No notes." : item.meta.notes, juce::dontSendNotification);
    }

    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override {
        if (row < 0 || row >= static_cast<int>(filtered_.size())) return;
        const auto& item = filtered_[static_cast<std::size_t>(row)];
        if (manager_.loadPresetById(item.id, store_, &modTable_, currentDoc_)) {
            if (onPresetLoaded) onPresetLoaded();
            setVisible(false);
        }
    }

    void selectedRowsChanged(int lastRowSelected) override {
        if (suppressPresetSelectCallback_) return;
        if (lastRowSelected < 0 || lastRowSelected >= static_cast<int>(filtered_.size())) return;
        const auto& item = filtered_[static_cast<std::size_t>(lastRowSelected)];
        if (manager_.loadPresetById(item.id, store_, &modTable_, currentDoc_)) {
            if (onPresetLoaded) onPresetLoaded();
        }
        notesPreview_.setText(item.meta.notes.empty() ? "No notes." : item.meta.notes, juce::dontSendNotification);
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        g.fillAll(juce::Colours::black.withAlpha(0.55f));
        const auto box = getBrowserBounds().toFloat();
        g.setColour(c.panelBg);
        g.fillRoundedRectangle(box, 10.0f);
        g.setColour(c.accentCyan);
        g.drawRoundedRectangle(box, 10.0f, 1.5f);
    }

    void resized() override {
        auto box = getBrowserBounds().reduced(12);
        const int maxTagHeight = std::max(24, box.getHeight() / 3);

        auto topBar = box.removeFromTop(28);
        closeBtn_.setBounds(topBar.removeFromRight(68));
        topBar.removeFromRight(6);
        refreshBtn_.setBounds(topBar.removeFromRight(72));
        topBar.removeFromRight(6);
        rootDirBtn_.setBounds(topBar.removeFromRight(92));
        topBar.removeFromRight(8);
        favOnlyBtn_.setBounds(topBar.removeFromRight(115));
        topBar.removeFromRight(8);
        searchBox_.setBounds(topBar);

        box.removeFromTop(6);
        layoutTagButtons(box, maxTagHeight);

        box.removeFromTop(6);
        auto bottomBar = box.removeFromBottom(26);
        const int btnW = (bottomBar.getWidth() - 30) / 6;
        importPstBtn_.setBounds(bottomBar.removeFromLeft(btnW));
        bottomBar.removeFromLeft(6);
        exportPstBtn_.setBounds(bottomBar.removeFromLeft(btnW));
        bottomBar.removeFromLeft(6);
        importBankBtn_.setBounds(bottomBar.removeFromLeft(btnW));
        bottomBar.removeFromLeft(6);
        exportBankBtn_.setBounds(bottomBar.removeFromLeft(btnW));
        bottomBar.removeFromLeft(6);
        editTagsBtn_.setBounds(bottomBar.removeFromLeft(btnW));
        bottomBar.removeFromLeft(6);
        deleteBtn_.setBounds(bottomBar);

        box.removeFromBottom(6);
        auto leftCol = box.removeFromLeft(175);
        bankList_.setBounds(leftCol);
        box.removeFromLeft(8);

        notesPreview_.setBounds(box.removeFromBottom(46));
        box.removeFromBottom(6);
        presetList_.setBounds(box);
    }

private:
    juce::Rectangle<int> getBrowserBounds() const {
        return getLocalBounds().reduced(getWidth() / 8, getHeight() / 8);
    }

    void rebuildTagButtons() {
        const auto available = manager_.availableTags();
        for (auto it = activeTags_.begin(); it != activeTags_.end();) {
            if (std::find(available.begin(), available.end(), *it) == available.end()) it = activeTags_.erase(it);
            else ++it;
        }

        const auto& c = theme::current();
        tagButtons_.clear();
        for (const auto& tag : available) {
            const auto displayTag = stripLeadingHashes(tag);
            if (displayTag.isEmpty()) continue;

            auto btn = std::make_unique<juce::TextButton>(displayTag);
            btn->setClickingTogglesState(true);
            btn->setToggleState(activeTags_.contains(tag), juce::dontSendNotification);
            btn->setColour(juce::TextButton::buttonColourId, c.panelBg.brighter(0.12f));
            btn->setColour(juce::TextButton::buttonOnColourId, c.accentCyan);
            btn->setColour(juce::TextButton::textColourOffId, c.textSecondary);
            btn->setColour(juce::TextButton::textColourOnId, c.panelBg.darker(0.6f));
            btn->onClick = [this, tag, b = btn.get()] {
                if (b->getToggleState()) activeTags_.insert(tag);
                else                     activeTags_.erase(tag);
                rebuildFilteredList();
            };
            tagContainer_.addAndMakeVisible(*btn);
            tagButtons_.push_back(std::move(btn));
        }
        if (getWidth() > 0 && getHeight() > 0) resized();
    }

    void layoutTagButtons(juce::Rectangle<int>& area, int maxHeight) {
        if (tagButtons_.empty()) {
            tagViewport_.setVisible(false);
            return;
        }
        tagViewport_.setVisible(true);

        const int rowH = 20;
        const int gap = 4;
        const int scrollBarReserve = 10;
        const int innerWidth = std::max(40, area.getWidth() - scrollBarReserve);

        auto computeTotalHeight = [&](int availW) {
            int x = 0;
            int rows = 1;
            for (const auto& btn : tagButtons_) {
                const int w = std::clamp(btn->getButtonText().length() * 8 + 16, 44, 140);
                if (x + w > availW && x > 0) {
                    x = 0;
                    ++rows;
                }
                x += w + gap;
            }
            return rows * rowH + (rows - 1) * gap;
        };

        int totalH = computeTotalHeight(area.getWidth());
        const bool needsScroll = totalH > maxHeight;
        const int layoutW = needsScroll ? innerWidth : area.getWidth();
        if (needsScroll) totalH = computeTotalHeight(layoutW);

        int x = 0;
        int y = 0;
        for (auto& btn : tagButtons_) {
            const int w = std::clamp(btn->getButtonText().length() * 8 + 16, 44, 140);
            if (x + w > layoutW && x > 0) {
                x = 0;
                y += rowH + gap;
            }
            btn->setBounds(x, y, w, rowH);
            x += w + gap;
        }

        tagContainer_.setSize(layoutW, totalH);
        const int viewportH = std::min(totalH, maxHeight);
        tagViewport_.setBounds(area.removeFromTop(viewportH));
    }

    std::set<std::string> selectedBankNames() const {
        std::set<std::string> selected;
        const auto rows = bankList_.getSelectedRows();
        for (int i = 0; i < rows.size(); ++i) {
            const int r = rows[i];
            if (r > 0 && static_cast<std::size_t>(r - 1) < bankListModel_.banks.size()) {
                selected.insert(bankListModel_.banks[static_cast<std::size_t>(r - 1)]);
            }
        }
        return selected;
    }

    void onBankSelectionChanged() {
        if (suppressBankCallback_) return;
        const auto rows = bankList_.getSelectedRows();
        if (rows.contains(0) && rows.size() > 1) {
            suppressBankCallback_ = true;
            if (bankList_.getLastRowSelected() == 0) {
                bankList_.deselectAllRows();
                bankList_.selectRow(0, true, false);
            } else {
                bankList_.deselectRow(0);
            }
            suppressBankCallback_ = false;
        } else if (rows.isEmpty()) {
            suppressBankCallback_ = true;
            bankList_.selectRow(0, true, false);
            suppressBankCallback_ = false;
        }
        rebuildFilteredList();
    }

    void rebuildFilteredList() {
        presets::PresetFilter f{};
        f.searchText = searchBox_.getText().toStdString();
        f.favoritesOnly = favOnlyBtn_.getToggleState();
        f.banks = selectedBankNames();
        f.tags = activeTags_;
        manager_.setActiveFilter(f);
        filtered_ = manager_.filteredPresets(f);
        suppressPresetSelectCallback_ = true;
        presetList_.updateContent();
        suppressPresetSelectCallback_ = false;
        presetList_.repaint();
    }

    void chooseRootDirectory() {
        chooser_ = std::make_unique<juce::FileChooser>("Select Presets Root Folder",
            juce::File(manager_.rootDirectory().string()));
        chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
            [this](const juce::FileChooser& fc) {
                const auto dir = fc.getResult();
                if (dir.isDirectory()) {
                    manager_.setRootDirectory(dir.getFullPathName().toStdString());
                    refreshFiltersAndList();
                    if (onMetadataChanged) onMetadataChanged();
                }
            });
    }

    void importPresetDialog() {
        chooser_ = std::make_unique<juce::FileChooser>(
            "Import Presets (.json, .helmBoy, .helm)", juce::File{}, "*.json;*.helmBoy;*.helmboy;*.helm");
        chooser_->launchAsync(juce::FileBrowserComponent::openMode
                                 | juce::FileBrowserComponent::canSelectFiles
                                 | juce::FileBrowserComponent::canSelectMultipleItems,
            [this](const juce::FileChooser& fc) {
                const auto files = fc.getResults();
                if (files.isEmpty()) return;

                const auto banks = selectedBankNames();
                const bool singleBankSelected = (banks.size() == 1);
                const std::string chosenBank = singleBankSelected ? *banks.begin() : std::string{};
                bool importedAny = false;
                juce::StringArray failedFiles;
                for (const auto& file : files) {
                    if (!file.existsAsFile()) { failedFiles.add(file.getFullPathName()); continue; }
                    const auto ext = file.getFileExtension().toLowerCase();
                    const bool isHelmBoy = (ext == ".helmboy" || ext == ".helm");
                    const std::string targetBank = singleBankSelected ? chosenBank : (isHelmBoy ? "HelmBoy" : "User");
                    const auto path = std::filesystem::path(file.getFullPathName().toStdString());
                    const bool ok = isHelmBoy
                        ? manager_.importHelmBoyFile(path, targetBank)
                        : manager_.importPresetFile(path, targetBank);
                    if (ok) importedAny = true;
                    else    failedFiles.add(file.getFullPathName());
                }
                if (importedAny) refreshFiltersAndList();
                if (!failedFiles.isEmpty()) {
                    juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                        "Preset Import", "Could not import:\n" + failedFiles.joinIntoString("\n"), "OK", this);
                }
            });
    }

    void exportPresetDialog() {
        const auto* entry = manager_.currentEntry();
        if (entry == nullptr) return;
        chooser_ = std::make_unique<juce::FileChooser>("Export Preset (.json)",
            juce::File(entry->filePath.filename().string()), "*.json");
        chooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
            [this, id = entry->id](const juce::FileChooser& fc) {
                const auto file = fc.getResult();
                if (file != juce::File{}) manager_.exportPresetFile(id, file.getFullPathName().toStdString());
            });
    }

    void importBankDialog() {
        chooser_ = std::make_unique<juce::FileChooser>("Import Bank Bundles (.shieldbank.json)", juce::File{}, "*.json");
        chooser_->launchAsync(juce::FileBrowserComponent::openMode
                                 | juce::FileBrowserComponent::canSelectFiles
                                 | juce::FileBrowserComponent::canSelectMultipleItems,
            [this](const juce::FileChooser& fc) {
                bool importedAny = false;
                for (const auto& file : fc.getResults()) {
                    if (file.existsAsFile() && manager_.importBankBundle(file.getFullPathName().toStdString()) > 0) {
                        importedAny = true;
                    }
                }
                if (importedAny) refreshFiltersAndList();
            });
    }

    void exportBankDialog() {
        const auto banks = selectedBankNames();
        const std::string bankName = !banks.empty()
            ? *banks.begin()
            : (manager_.currentEntry() ? manager_.currentEntry()->bank : "User");
        chooser_ = std::make_unique<juce::FileChooser>("Export Bank Bundle",
            juce::File(bankName + ".shieldbank.json"), "*.shieldbank.json");
        chooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
            [this, bankName](const juce::FileChooser& fc) {
                const auto file = fc.getResult();
                if (file != juce::File{}) manager_.exportBankBundle(bankName, file.getFullPathName().toStdString());
            });
    }

    void editSelectedMetadataDialog() {
        const int row = presetList_.getSelectedRow();
        if (row < 0 || row >= static_cast<int>(filtered_.size())) return;
        const auto item = filtered_[static_cast<std::size_t>(row)];

        juce::StringArray currentTags;
        for (const auto& t : item.meta.tags) currentTags.add(t);

        auto* aw = new juce::AlertWindow("Edit Preset Metadata", item.meta.name, juce::MessageBoxIconType::NoIcon);
        aw->addTextEditor("name", item.meta.name, "Name:");
        aw->addTextEditor("author", item.meta.author, "Author:");
        aw->addTextEditor("tags", currentTags.joinIntoString(", "), "Tags (comma-separated):");
        aw->addTextEditor("notes", item.meta.notes, "Notes / Description:");
        aw->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
        aw->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

        aw->enterModalState(true, juce::ModalCallbackFunction::create([this, aw, item](int res) {
            std::unique_ptr<juce::AlertWindow> cleanup(aw);
            if (res == 1) {
                presets::PresetMetadata updated = item.meta;
                updated.name = aw->getTextEditorContents("name").toStdString();
                updated.author = aw->getTextEditorContents("author").toStdString();
                updated.notes = aw->getTextEditorContents("notes").toStdString();
                updated.tags.clear();
                juce::StringArray splitTags;
                splitTags.addTokens(aw->getTextEditorContents("tags"), ",", "\"");
                for (auto& t : splitTags) {
                    const auto trimmed = t.trim().toStdString();
                    if (!trimmed.empty()) updated.tags.push_back(trimmed);
                }
                if (manager_.updatePresetMetadata(item.id, updated)) {
                    refreshFiltersAndList();
                    if (onMetadataChanged) onMetadataChanged();
                }
            }
        }));
    }

    void deleteSelectedPresetDialog() {
        const int row = presetList_.getSelectedRow();
        if (row < 0 || row >= static_cast<int>(filtered_.size())) return;
        const auto item = filtered_[static_cast<std::size_t>(row)];

        auto options = juce::MessageBoxOptions()
            .withIconType(juce::MessageBoxIconType::WarningIcon)
            .withTitle("Delete Preset")
            .withMessage("Are you sure you want to permanently delete \"" + item.meta.name + "\"?")
            .withButton(juce::MessageBoxButtonOptions("Delete", 1))
            .withButton(juce::MessageBoxButtonOptions("Cancel", 0));

        juce::AlertWindow::showAsync(options, [this, item](int res) {
            if (res == 1 && manager_.deletePreset(item.id)) {
                refreshFiltersAndList();
                if (onMetadataChanged) onMetadataChanged();
            }
        });
    }

    static juce::String stripLeadingHashes(const std::string& rawTag) {
        juce::String s(rawTag);
        while (s.startsWithChar('#')) s = s.substring(1);
        return s.trim();
    }

    juce::Viewport tagViewport_;
    juce::Component tagContainer_;

    presets::PresetManager& manager_;
    params::ParameterStore& store_;
    mod::ModulationRoutingTable& modTable_;
    presets::PresetDocument& currentDoc_;

    BankListModel bankListModel_{};
    juce::ListBox bankList_;
    bool suppressBankCallback_{ false };

    std::set<std::string> activeTags_{};
    std::vector<std::unique_ptr<juce::TextButton>> tagButtons_{};

    std::vector<presets::PresetEntry> filtered_{};
    bool suppressPresetSelectCallback_{ false };
    juce::TextEditor searchBox_, notesPreview_;
    juce::ToggleButton favOnlyBtn_;
    juce::ListBox presetList_;
    juce::TextButton refreshBtn_, rootDirBtn_, importPstBtn_, exportPstBtn_, importBankBtn_, exportBankBtn_, editTagsBtn_, deleteBtn_, closeBtn_;
    std::unique_ptr<juce::FileChooser> chooser_;
};

} // namespace shield::ui
