#pragma once

#include "modulation/ModulationTypes.h"
#include "UI/items/HoverTooltipOverlay.h"
#include "UI/items/IconChoiceBar.h"
#include "UI/items/ModSourceBadge.h"
#include "UI/items/ModulationDragOverlay.h"
#include "UI/theme/ShieldThemeColors.h"
#include "UI/theme/ShieldIconFactory.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class ModulationSourcesPanel : public juce::Component {
public:
    ModulationSourcesPanel(params::ParameterStore& store, ModulationDragOverlay& dragOverlay)
        : velBadge_(dragOverlay, mod::ModSource::Velocity, "VEL"),
          modWheelBadge_(dragOverlay, mod::ModSource::ModWheel, "MOD"),
          pitchWheelBadge_(dragOverlay, mod::ModSource::PitchWheel, "PB"),
          chanAtBadge_(dragOverlay, mod::ModSource::ChannelAftertouch, "AT"),
          polyAtBadge_(dragOverlay, mod::ModSource::PolyAftertouch, "POLY AT"),
          noteBadge_(dragOverlay, mod::ModSource::Note, "NOTE"),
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
    }

    void syncFromStore() {
        voiceModeSelector_.repaint();
    }

    void refreshRouteState(const mod::ModulationRoutingTable& table) noexcept {
        velBadge_.setHasActiveRoutes(hasActiveRoutesForSource(table, mod::ModSource::Velocity));
        modWheelBadge_.setHasActiveRoutes(hasActiveRoutesForSource(table, mod::ModSource::ModWheel));
        pitchWheelBadge_.setHasActiveRoutes(hasActiveRoutesForSource(table, mod::ModSource::PitchWheel));
        chanAtBadge_.setHasActiveRoutes(hasActiveRoutesForSource(table, mod::ModSource::ChannelAftertouch));
        polyAtBadge_.setHasActiveRoutes(hasActiveRoutesForSource(table, mod::ModSource::PolyAftertouch));
        noteBadge_.setHasActiveRoutes(hasActiveRoutesForSource(table, mod::ModSource::Note));
    }

    void registerTooltips(HoverTooltipOverlay& overlay) {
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
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto b = getLocalBounds().toFloat();
        g.setColour(c.panelBg);
        g.fillRoundedRectangle(b, 3.0f);
        g.setColour(c.borderSubtle);
        g.drawRoundedRectangle(b, 3.0f, 1.0f);

        g.setColour(c.accentCyan);
        g.setFont(juce::FontOptions(juce::jlimit(9.0f, 14.0f, static_cast<float>(getHeight()) * 0.12f),
                                    juce::Font::bold));
        g.drawText("MOD SOURCES", 7, 3, juce::jmax(80, getWidth() - 14),
                   juce::jmax(12, getHeight() / 7), juce::Justification::centredLeft);
    }

    void resized() override {
        const int pad = juce::jmax(3, getHeight() / 20);
        auto area = getLocalBounds().reduced(pad);
        area.removeFromTop(juce::jmax(12, getHeight() / 7));

        const int voiceModeH = juce::jlimit(24, 32, getHeight() / 8);
        voiceModeSelector_.setBounds(area.removeFromBottom(voiceModeH));
        area.removeFromBottom(pad);

        const int cellH = area.getHeight() / 2;
        auto placeBadge = [](ModSourceBadge& badge, juce::Rectangle<int> cell) {
            cell.reduce(1, 1);
            badge.setBounds(cell.withSizeKeepingCentre(juce::jmin(88, cell.getWidth()),
                                                       juce::jmin(30, cell.getHeight())));
        };

        auto topRow = area.removeFromTop(cellH);
        const int topCellW = topRow.getWidth() / 3;
        placeBadge(velBadge_, topRow.removeFromLeft(topCellW));
        placeBadge(modWheelBadge_, topRow.removeFromLeft(topCellW));
        placeBadge(pitchWheelBadge_, topRow);

        const int rowWidth = area.getWidth();
        placeBadge(chanAtBadge_, area.removeFromLeft(rowWidth / 4));
        placeBadge(polyAtBadge_, area.removeFromLeft(rowWidth * 45 / 100));
        placeBadge(noteBadge_, area);
    }

private:
    static bool hasActiveRoutesForSource(const mod::ModulationRoutingTable& table,
                                         mod::ModSource source) noexcept {
        for (std::size_t i = 0; i < table.highWaterMark(); ++i) {
            const auto slot = table.getSlot(i);
            if (slot.enabled && slot.source == source) {
                return true;
            }
        }
        return false;
    }

    static void registerBadgeTooltip(HoverTooltipOverlay& overlay,
                                     ModSourceBadge& badge,
                                     const juce::String& title,
                                     const juce::String& value) {
        overlay.registerControl(badge, ControlHelpInfo{
            .title = title,
            .valueProvider = [value] { return value; },
            .actionsHint = "Drag onto a target | Right-click: Context menu"
        });
    }

    ModSourceBadge velBadge_;
    ModSourceBadge modWheelBadge_;
    ModSourceBadge pitchWheelBadge_;
    ModSourceBadge chanAtBadge_;
    ModSourceBadge polyAtBadge_;
    ModSourceBadge noteBadge_;
    IconChoiceBar voiceModeSelector_;
};

} // namespace shield::ui
