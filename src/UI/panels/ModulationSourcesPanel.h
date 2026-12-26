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
            setupMacroKnob(macroSliders_[m], kMacroParamIds[m]);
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
        velBadge_.setHasActiveRoutes(hasActiveRoutesForSource(table, mod::ModSource::Velocity));
        modWheelBadge_.setHasActiveRoutes(hasActiveRoutesForSource(table, mod::ModSource::ModWheel));
        pitchWheelBadge_.setHasActiveRoutes(hasActiveRoutesForSource(table, mod::ModSource::PitchWheel));
        chanAtBadge_.setHasActiveRoutes(hasActiveRoutesForSource(table, mod::ModSource::ChannelAftertouch));
        polyAtBadge_.setHasActiveRoutes(hasActiveRoutesForSource(table, mod::ModSource::PolyAftertouch));
        noteBadge_.setHasActiveRoutes(hasActiveRoutesForSource(table, mod::ModSource::Note));
        for (std::size_t m = 0; m < kNumMacros; ++m) {
            macroBadges_[m].setHasActiveRoutes(hasActiveRoutesForSource(table, mod::macroSourceFromIndex(m)));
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
            const juce::String name = "Macro " + juce::String(static_cast<int>(m + 1));
            registerBadgeTooltip(overlay, macroBadges_[m], name + " Source", "Drag onto any knob to assign");
            helpers::registerSliderTooltip(store_, overlay, macroSliders_[m], kMacroParamIds[m], fmt,
                                           "Drag: " + name + " | Right-click: MIDI Learn | Double-click: Reset");
        }
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto b = getLocalBounds().toFloat();
        g.setColour(c.panelBg);
        g.fillRoundedRectangle(b, 7.0f);
        g.setColour(c.borderSubtle);
        g.drawRoundedRectangle(b, 7.0f, 1.0f);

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

        // 64% gauche : 4 Macro Knobs + badges M1..M4
        auto macrosArea = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.64f));
        dividerX_ = macrosArea.getRight() + pad;
        area.removeFromLeft(pad * 2);

        const int macroColW = macrosArea.getWidth() / 4;
        const int badgeH = juce::jmax(14, macrosArea.getHeight() / 4);
        for (std::size_t m = 0; m < kNumMacros; ++m) {
            auto col = macrosArea.removeFromLeft(macroColW).reduced(1, 0);
            auto badgeCell = col.removeFromTop(badgeH);
            macroBadges_[m].setBounds(badgeCell.withSizeKeepingCentre(juce::jmin(30, badgeCell.getWidth()), badgeH));
            const int sz = helpers::knobDiameter(macroSliders_[m], true);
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

private:
    static constexpr std::size_t kNumMacros = mod::kNumMacros;
    static constexpr std::array<params::ParamId, kNumMacros> kMacroParamIds = {
        params::ParamId::Macro1, params::ParamId::Macro2, params::ParamId::Macro3, params::ParamId::Macro4
    };

    void setupMacroKnob(juce::Slider& s, params::ParamId id) {
        const auto& meta = store_.getMeta(id);
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        s.setRange(meta.minValue, meta.maxValue, 0.001);
        s.setDoubleClickReturnValue(true, meta.defaultValue);
        s.onDragStart = [this, id] { store_.beginParameterGesture(id); };
        s.onDragEnd   = [this, id] { store_.endParameterGesture(id); };
        s.onValueChange = [this, &s, id] { store_.setBaseValueFromUi(id, static_cast<float>(s.getValue())); };
        addAndMakeVisible(s);
    }

    static bool hasActiveRoutesForSource(const mod::ModulationRoutingTable& table, mod::ModSource source) noexcept {
        for (std::size_t i = 0; i < table.highWaterMark(); ++i) {
            const auto slot = table.getSlot(i);
            if (slot.enabled && slot.source == source) return true;
        }
        return false;
    }

    static void registerBadgeTooltip(HoverTooltipOverlay& overlay, ModSourceBadge& badge, const juce::String& title, const juce::String& value) {
        overlay.registerControl(badge, { title, [value] { return value; }, "Drag onto a target | Right-click: Context menu" });
    }

    params::ParameterStore& store_;
    ModSourceBadge velBadge_, modWheelBadge_, pitchWheelBadge_, chanAtBadge_, polyAtBadge_, noteBadge_;
    std::array<ModSourceBadge, kNumMacros> macroBadges_;
    std::array<juce::Slider, kNumMacros> macroSliders_;
    IconChoiceBar voiceModeSelector_;
    int dividerX_{ 0 };
};

} // namespace shield::ui
