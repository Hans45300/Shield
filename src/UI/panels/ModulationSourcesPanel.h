#pragma once

#include "modulation/ModulationTypes.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "UI/bindings/UiBindingHelpers.h"
#include "UI/items/HoverTooltipOverlay.h"
#include "UI/items/IconChoiceBar.h"
#include "UI/items/ModSourceBadge.h"
#include "UI/items/ModulationDragOverlay.h"
#include "UI/theme/ShieldIconFactory.h"
#include "UI/theme/ShieldThemeColors.h"
#include <array>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <string>

namespace shield::ui {

class ModulationSourcesPanel : public juce::Component {
public:
    ModulationSourcesPanel(params::ParameterStore& store, ModulationDragOverlay& dragOverlay)
        : store_(store),
          velBadge_(dragOverlay, mod::ModSource::Velocity, "VEL"),
          modWheelBadge_(dragOverlay, mod::ModSource::ModWheel, "MOD"),
          pitchWheelBadge_(dragOverlay, mod::ModSource::PitchWheel, "PB"),
          chanAtBadge_(dragOverlay, mod::ModSource::ChannelAftertouch, "AT"),
          polyAtBadge_(dragOverlay, mod::ModSource::PolyAftertouch, "POLY"),
          noteBadge_(dragOverlay, mod::ModSource::Note, "NOTE"),
          macroBadges_{{
              { dragOverlay, mod::ModSource::Macro1, "M1" },
              { dragOverlay, mod::ModSource::Macro2, "M2" },
              { dragOverlay, mod::ModSource::Macro3, "M3" },
              { dragOverlay, mod::ModSource::Macro4, "M4" }
          }},
          voiceModeSelector_(store, params::ParamId::VoiceMode, {
              { "Poly",   ShieldIconFactory::createIconPath(KnobIconType::UnisonVoices), true },
              { "Mono",   ShieldIconFactory::createIconPath(KnobIconType::OneShot),      true },
              { "Legato", ShieldIconFactory::createIconPath(KnobIconType::Slew),         true }
          }) {
        addAndMakeVisible(velBadge_);
        addAndMakeVisible(modWheelBadge_);
        addAndMakeVisible(pitchWheelBadge_);
        addAndMakeVisible(chanAtBadge_);
        addAndMakeVisible(polyAtBadge_);
        addAndMakeVisible(noteBadge_);
        addAndMakeVisible(voiceModeSelector_);

        for (std::size_t m = 0; m < kNumMacros; ++m) {
            addAndMakeVisible(macroBadges_[m]);
            helpers::setupKnob(*this, store_, macroSliders_[m], kMacroParamIds[m]);

            auto& lbl = macroNameEditors_[m];
            lbl.setText(defaultMacroName(m), juce::dontSendNotification);
            lbl.setJustificationType(juce::Justification::centred);
            lbl.setEditable(true, true, false);
            lbl.setMinimumHorizontalScale(0.6f);
            lbl.onTextChange = [this, m] {
                const auto entered = macroNameEditors_[m].getText().trim();
                const auto defName = defaultMacroName(m);
                macroLabels_[m] = (entered.isEmpty() || entered.equalsIgnoreCase(defName))
                    ? std::string{}
                    : entered.toStdString();
                if (entered.isEmpty()) {
                    macroNameEditors_[m].setText(defName, juce::dontSendNotification);
                }
                if (onMacroLabelsChanged) onMacroLabelsChanged(macroLabels_);
            };
            addAndMakeVisible(lbl);
        }

        syncFromStore();
    }

    void syncFromStore() {
        voiceModeSelector_.repaint();
        for (std::size_t m = 0; m < kNumMacros; ++m) {
            helpers::syncSliderFromStore(store_, macroSliders_[m], kMacroParamIds[m]);
        }
    }
    void refreshRouteState(const mod::ModulationRoutingTable& table) noexcept {
        velBadge_.setHasActiveRoutes(helpers::hasActiveRoutesForSource(table, mod::ModSource::Velocity));
        modWheelBadge_.setHasActiveRoutes(helpers::hasActiveRoutesForSource(table, mod::ModSource::ModWheel));
        pitchWheelBadge_.setHasActiveRoutes(helpers::hasActiveRoutesForSource(table, mod::ModSource::PitchWheel));
        chanAtBadge_.setHasActiveRoutes(helpers::hasActiveRoutesForSource(table, mod::ModSource::ChannelAftertouch));
        polyAtBadge_.setHasActiveRoutes(helpers::hasActiveRoutesForSource(table, mod::ModSource::PolyAftertouch));
        noteBadge_.setHasActiveRoutes(helpers::hasActiveRoutesForSource(table, mod::ModSource::Note));
        for (std::size_t m = 0; m < kNumMacros; ++m) {
            macroBadges_[m].setHasActiveRoutes(helpers::hasActiveRoutesForSource(table, mod::macroSourceFromIndex(m)));
        }
    }

    void registerModulationTargets(ModulationDragOverlay& dragOverlay) {
        for (std::size_t m = 0; m < kNumMacros; ++m) {
            dragOverlay.registerTarget(macroSliders_[m], kMacroParamIds[m]);
        }
    }

    void registerTooltips(HoverTooltipOverlay& overlay, std::function<juce::String(params::ParamId)> fmt) {
        registerBadgeTooltip(overlay, velBadge_, "MIDI Note Velocity", "Unipolar [0% .. 100%]");
        registerBadgeTooltip(overlay, modWheelBadge_, "MIDI Mod Wheel (CC1)", "Unipolar [0% .. 100%]");
        registerBadgeTooltip(overlay, pitchWheelBadge_, "MIDI Pitch Bend Wheel", "Bipolar [-100% .. +100%]");
        registerBadgeTooltip(overlay, chanAtBadge_, "MIDI Channel Aftertouch", "Unipolar [0% .. 100%]");
        registerBadgeTooltip(overlay, polyAtBadge_, "MIDI Polyphonic Aftertouch", "Per-Note [0% .. 100%]");
        registerBadgeTooltip(overlay, noteBadge_, "MIDI Key / Note Tracking", "Bipolar (Center = C4)");
        overlay.registerControl(voiceModeSelector_, ControlHelpInfo{
            .title = "Voice Mode",
            .valueProvider = [this] { return voiceModeSelector_.getHoveredOrSelectedName(); },
            .actionsHint = "Click: Select Poly / Mono / Legato | Mouse Wheel: Cycle"
        });
        for (std::size_t m = 0; m < kNumMacros; ++m) {
            overlay.registerControl(macroBadges_[m], ControlHelpInfo{
                .valueProvider = [] { return "Drag onto any knob to assign"; },
                .actionsHint = "Drag onto a target | Right-click: Context menu",
                .titleProvider = [this, m] { return getMacroDisplayName(m) + " Source"; }
            });
            overlay.registerControl(macroSliders_[m], ControlHelpInfo{
                .valueProvider = [fmt, id = kMacroParamIds[m]] { return fmt(id); },
                .actionsHint = "Drag: Adjust | Right-click: MIDI Learn | Double-click: Reset",
                .titleProvider = [this, m] { return getMacroDisplayName(m); }
            });
            overlay.registerControl(macroNameEditors_[m], ControlHelpInfo{
                .valueProvider = [this, m] { return getMacroDisplayName(m); },
                .actionsHint = "Click: Rename Macro (saved with preset)",
                .titleProvider = [m] { return defaultMacroName(m) + " Label"; }
            });
        }
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        for (auto& lbl : macroNameEditors_) {
            lbl.setColour(juce::Label::textColourId, c.textSecondary);
            lbl.setColour(juce::Label::textWhenEditingColourId, c.textPrimary);
            lbl.setColour(juce::Label::backgroundWhenEditingColourId, c.panelBg.brighter(0.12f));
            lbl.setColour(juce::Label::outlineWhenEditingColourId, c.accentCyan);
        }
        const auto b = getLocalBounds().toFloat();
        g.setColour(c.panelBg);
        g.fillRoundedRectangle(b, 1.0f);
        g.setColour(c.borderSubtle);
        g.drawRoundedRectangle(b, 1.0f, 1.0f);

        const int pad = juce::jmax(3, getHeight() / 28);
        const int h = juce::jmax(16, getHeight() / 6);
        const float titleFont = juce::jlimit(9.5f, 15.0f, static_cast<float>(getHeight()) * 0.095f);
        g.setColour(c.accentCyan);
        g.setFont(juce::FontOptions(titleFont, juce::Font::bold));
        g.drawText("MACROS & MOD", pad + 4, pad, 130, h, juce::Justification::centredLeft);

        if (dividerX_ > 0) {
            g.setColour(c.borderSubtle);
            g.drawVerticalLine(dividerX_, static_cast<float>(pad + h + 2), static_cast<float>(getHeight() - pad));
        }
    }
    void resized() override {
        const int pad = juce::jmax(3, getHeight() / 28);
        auto area = getLocalBounds().reduced(pad);
        const int h = juce::jmax(16, getHeight() / 6);
        auto header = area.removeFromTop(h);
        voiceModeSelector_.setBounds(header.removeFromRight(3 * h));
        area.removeFromTop(pad);

        // 64% gauche : 4 Macro Knobs + badges M1..M4 + labels éditables
        auto macrosArea = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.64f));
        dividerX_ = macrosArea.getRight() + pad;
        area.removeFromLeft(pad * 2);

        const int macroColW = macrosArea.getWidth() / 4;
        const int badgeH = juce::jmax(13, macrosArea.getHeight() / 5);
        const int labelH = juce::jmax(13, macrosArea.getHeight() / 5);
        const float lblFont = juce::jlimit(8.5f, 12.0f, static_cast<float>(labelH) * 0.78f);
        for (std::size_t m = 0; m < kNumMacros; ++m) {
            auto col = macrosArea.removeFromLeft(macroColW).reduced(1, 0);
            auto badgeCell = col.removeFromTop(badgeH);
            macroBadges_[m].setBounds(badgeCell.withSizeKeepingCentre(juce::jmin(36, badgeCell.getWidth()), badgeH));
            auto labelCell = col.removeFromBottom(labelH);
            macroNameEditors_[m].setFont(juce::FontOptions(lblFont));
            macroNameEditors_[m].setBounds(labelCell);
            const int sz = juce::jmin(helpers::knobDiameter(macroSliders_[m], true), col.getWidth(), col.getHeight());
            macroSliders_[m].setBounds(col.withSizeKeepingCentre(sz, sz));
        }

        // 36% droite : grille 3×2 compacte des 6 sources MIDI
        const int rowH = area.getHeight() / 2;
        auto placeBadge = [](ModSourceBadge& badge, juce::Rectangle<int> cell) {
            cell.reduce(1, 1);
            badge.setBounds(cell.withSizeKeepingCentre(juce::jmin(38, cell.getWidth()), juce::jmin(22, cell.getHeight())));
        };

        auto topRow = area.removeFromTop(rowH);
        const int cW = topRow.getWidth() / 3;
        placeBadge(velBadge_, topRow.removeFromLeft(cW));
        placeBadge(modWheelBadge_, topRow.removeFromLeft(cW));
        placeBadge(pitchWheelBadge_, topRow);

        const int bW = area.getWidth() / 3;
        placeBadge(chanAtBadge_, area.removeFromLeft(bW));
        placeBadge(polyAtBadge_, area.removeFromLeft(bW));
        placeBadge(noteBadge_, area);
    }

    std::function<void(const std::array<std::string, mod::kNumMacros>&)> onMacroLabelsChanged;

    void setMacroLabels(const std::array<std::string, mod::kNumMacros>& labels) {
        macroLabels_ = labels;
        for (std::size_t m = 0; m < kNumMacros; ++m) {
            const auto text = juce::String(macroLabels_[m]).trim();
            macroNameEditors_[m].setText(text.isNotEmpty() ? text : defaultMacroName(m), juce::dontSendNotification);
        }
    }

    juce::String getMacroDisplayName(std::size_t index) const {
        if (index >= kNumMacros) return {};
        const auto text = juce::String(macroLabels_[index]).trim();
        return text.isNotEmpty() ? text : defaultMacroName(index);
    }

private:
    static constexpr std::size_t kNumMacros = mod::kNumMacros;
    static constexpr std::array<params::ParamId, kNumMacros> kMacroParamIds = {
        params::ParamId::Macro1, params::ParamId::Macro2, params::ParamId::Macro3, params::ParamId::Macro4
    };

    static juce::String defaultMacroName(std::size_t m) {
        return "Macro " + juce::String(static_cast<int>(m + 1));
    }

    static void registerBadgeTooltip(HoverTooltipOverlay& overlay, ModSourceBadge& badge, const juce::String& title, const juce::String& value) {
        overlay.registerControl(badge, { title, [value] { return value; }, "Drag onto a target | Right-click: Context menu" });
    }

    params::ParameterStore& store_;
    ModSourceBadge velBadge_, modWheelBadge_, pitchWheelBadge_, chanAtBadge_, polyAtBadge_, noteBadge_;
    std::array<ModSourceBadge, kNumMacros> macroBadges_;
    std::array<juce::Slider, kNumMacros> macroSliders_;
    std::array<std::string, kNumMacros> macroLabels_{};
    std::array<juce::Label, kNumMacros> macroNameEditors_{};
    IconChoiceBar voiceModeSelector_;
    int dividerX_{ 0 };
};

} // namespace shield::ui
