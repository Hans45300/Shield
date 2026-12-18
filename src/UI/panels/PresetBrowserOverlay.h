#pragma once

#include "modulation/ModulationTypes.h"
#include "parameters/ParameterStore.h"
#include "presets/PresetManager.h"
#include "UI/theme/ShieldThemeColors.h"
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>
#include <vector>

namespace shield::ui {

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

        bankBox_.onChange = [this] { rebuildFilteredList(); };
        addAndMakeVisible(bankBox_);

        tagBox_.onChange = [this] { rebuildFilteredList(); };
        addAndMakeVisible(tagBox_);

        presetList_.setModel(this);
        presetList_.setRowHeight(24);
        addAndMakeVisible(presetList_);

        notesPreview_.setMultiLine(true);
        notesPreview_.setReadOnly(true);
        notesPreview_.setTextToShowWhenEmpty("Select a preset to view notes...", theme::current().textMuted);
        addAndMakeVisible(notesPreview_);

        // Boutons d'action bibliothèque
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
        initBtn(closeBtn_,      "Close",       [this] { setVisible(false); });
    }

    void openBrowser() {
        manager_.checkAndRefreshIfNeeded();
        refreshFiltersAndList();
        setVisible(true);
        toFront(true);
    }

    void refreshFiltersAndList() {
        const juce::String prevBank = bankBox_.getText();
        const juce::String prevTag  = tagBox_.getText();

        bankBox_.clear(juce::dontSendNotification);
        bankBox_.addItem("All Banks", 1);
        int idx = 2;
        for (const auto& b : manager_.availableBanks()) {
            bankBox_.addItem(b, idx++);
        }
        bankBox_.setText(prevBank.isNotEmpty() ? prevBank : "All Banks", juce::dontSendNotification);
        if (bankBox_.getSelectedId() == 0) bankBox_.setSelectedId(1, juce::dontSendNotification);

        tagBox_.clear(juce::dontSendNotification);
        tagBox_.addItem("All Tags", 1);
        idx = 2;
        for (const auto& t : manager_.availableTags()) {
            tagBox_.addItem(t, idx++);
        }
        tagBox_.setText(prevTag.isNotEmpty() ? prevTag : "All Tags", juce::dontSendNotification);
        if (tagBox_.getSelectedId() == 0) tagBox_.setSelectedId(1, juce::dontSendNotification);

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
        for (const auto& t : item.meta.tags) tagsArr.add("#" + t);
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

        box.removeFromTop(8);
        auto filterRow = box.removeFromTop(26);
        bankBox_.setBounds(filterRow.removeFromLeft(180));
        filterRow.removeFromLeft(8);
        tagBox_.setBounds(filterRow.removeFromLeft(180));
        filterRow.removeFromLeft(8);
        editTagsBtn_.setBounds(filterRow.removeFromRight(95));

        box.removeFromTop(8);
        auto bottomBar = box.removeFromBottom(26);
        const int btnW = (bottomBar.getWidth() - 18) / 4;
        importPstBtn_.setBounds(bottomBar.removeFromLeft(btnW));
        bottomBar.removeFromLeft(6);
        exportPstBtn_.setBounds(bottomBar.removeFromLeft(btnW));
        bottomBar.removeFromLeft(6);
        importBankBtn_.setBounds(bottomBar.removeFromLeft(btnW));
        notesPreview_.setBounds(box.removeFromBottom(48));
        bottomBar.removeFromLeft(6);
        exportBankBtn_.setBounds(bottomBar);

        box.removeFromBottom(8);
        presetList_.setBounds(box);
    }

private:
    juce::Rectangle<int> getBrowserBounds() const {
        return getLocalBounds().reduced(getWidth() / 8, getHeight() / 8);
    }

    void rebuildFilteredList() {
        presets::PresetFilter f{};
        f.searchText = searchBox_.getText().toStdString();
        f.favoritesOnly = favOnlyBtn_.getToggleState();
        if (bankBox_.getSelectedId() > 1) f.bank = bankBox_.getText().toStdString();
        if (tagBox_.getSelectedId() > 1)  f.tag  = tagBox_.getText().toStdString();
        filtered_ = manager_.filteredPresets(f);
        presetList_.updateContent();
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
        chooser_ = std::make_unique<juce::FileChooser>("Import Presets (.json)", juce::File{}, "*.json");
        chooser_->launchAsync(juce::FileBrowserComponent::openMode
                                 | juce::FileBrowserComponent::canSelectFiles
                                 | juce::FileBrowserComponent::canSelectMultipleItems,
            [this](const juce::FileChooser& fc) {
                const auto files = fc.getResults();
                if (files.isEmpty()) return;

                const std::string targetBank = (bankBox_.getSelectedId() > 1) ? bankBox_.getText().toStdString() : "User";
                bool importedAny = false;
                juce::StringArray failedFiles;
                for (const auto& file : files) {
                    if (file.existsAsFile() && manager_.importPresetFile(file.getFullPathName().toStdString(), targetBank)) {
                        importedAny = true;
                    } else {
                        failedFiles.add(file.getFullPathName());
                    }
                }
                if (importedAny) refreshFiltersAndList();
                if (!failedFiles.isEmpty()) {
                    juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                        "Preset Import",
                        "The following presets could not be imported:\n" + failedFiles.joinIntoString("\n"),
                        "OK", this);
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
                if (file != juce::File{}) {
                    manager_.exportPresetFile(id, file.getFullPathName().toStdString());
                }
            });
    }

    void importBankDialog() {
        chooser_ = std::make_unique<juce::FileChooser>("Import Bank Bundles (.shieldbank.json)", juce::File{}, "*.json");
        chooser_->launchAsync(juce::FileBrowserComponent::openMode
                                 | juce::FileBrowserComponent::canSelectFiles
                                 | juce::FileBrowserComponent::canSelectMultipleItems,
            [this](const juce::FileChooser& fc) {
                const auto files = fc.getResults();
                if (files.isEmpty()) return;

                bool importedAny = false;
                juce::StringArray failedFiles;
                for (const auto& file : files) {
                    if (file.existsAsFile() && manager_.importBankBundle(file.getFullPathName().toStdString()) > 0) {
                        importedAny = true;
                    } else {
                        failedFiles.add(file.getFullPathName());
                    }
                }
                if (importedAny) refreshFiltersAndList();
                if (!failedFiles.isEmpty()) {
                    juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                        "Bank Import",
                        "No presets could be imported from the following bank bundles:\n" + failedFiles.joinIntoString("\n"),
                        "OK", this);
                }
            });
    }

    void exportBankDialog() {
        const std::string bankName = (bankBox_.getSelectedId() > 1)
            ? bankBox_.getText().toStdString()
            : (manager_.currentEntry() ? manager_.currentEntry()->bank : "User");
        chooser_ = std::make_unique<juce::FileChooser>("Export Bank Bundle",
            juce::File(bankName + ".shieldbank.json"), "*.shieldbank.json");
        chooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
            [this, bankName](const juce::FileChooser& fc) {
                const auto file = fc.getResult();
                if (file != juce::File{}) {
                    manager_.exportBankBundle(bankName, file.getFullPathName().toStdString());
                }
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
        aw->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
        aw->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        aw->addTextEditor("notes", item.meta.notes, "Notes / Description:");

        aw->enterModalState(true, juce::ModalCallbackFunction::create([this, aw, item](int res) {
            std::unique_ptr<juce::AlertWindow> cleanup(aw);
            if (res == 1) {
                presets::PresetMetadata updated = item.meta;
                updated.name = aw->getTextEditorContents("name").toStdString();
                updated.author = aw->getTextEditorContents("author").toStdString();
                updated.tags.clear();
                updated.notes = aw->getTextEditorContents("notes").toStdString();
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

    presets::PresetManager& manager_;
    params::ParameterStore& store_;
    mod::ModulationRoutingTable& modTable_;
    presets::PresetDocument& currentDoc_;

    std::vector<presets::PresetEntry> filtered_{};
    juce::TextEditor searchBox_, notesPreview_;
    juce::ToggleButton favOnlyBtn_;
    juce::ComboBox bankBox_, tagBox_;
    juce::ListBox presetList_;
    juce::TextButton refreshBtn_, rootDirBtn_, importPstBtn_, exportPstBtn_, importBankBtn_, exportBankBtn_, editTagsBtn_, closeBtn_;
    std::unique_ptr<juce::FileChooser> chooser_;
};

} // namespace shield::ui
