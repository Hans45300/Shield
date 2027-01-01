// Fichier : src/UI/panels/FilterRoutingPanel.h (remplacement complet, 82 lignes)
#pragma once

#include "modulation/ModulationTypes.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include "UI/items/HoverTooltipOverlay.h"
#include "UI/items/IconChoiceBar.h"
#include "UI/items/IconToggleButton.h"
#include "UI/items/ModulationDragOverlay.h"
#include "UI/theme/ShieldIconFactory.h"
#include "UI/theme/ShieldThemeColors.h"
#include <array>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

namespace shield::ui {

class FilterRoutingPanel : public juce::Component {
public:
    explicit FilterRoutingPanel(params::ParameterStore& store)
        : routingBar_(store, params::ParamId::FilterRouting, buildRoutingItems(),
                      IconChoiceBar::Orientation::Vertical) {
        addAndMakeVisible(routingBar_);
        keyboardButton_.setToggleState(true, juce::dontSendNotification);
        keyboardButton_.onToggleChanged = [this](bool visible) {
            if (onKeyboardToggleChanged) onKeyboardToggleChanged(visible);
        };
        addAndMakeVisible(keyboardButton_);
    }

    std::function<void(bool)> onKeyboardToggleChanged;

    void setKeyboardVisible(bool visible, juce::NotificationType notification = juce::dontSendNotification) {
        keyboardButton_.setToggleState(visible, notification);
    }

    bool isKeyboardVisible() const noexcept {
        return keyboardButton_.getToggleState();
    }

    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        routingBar_.updateModulatedIndex(static_cast<int>(
            snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::FilterRouting)]));
    }

    void syncFromStore() {
        routingBar_.repaint();
        keyboardButton_.repaint();
        repaint();
    }

    void refreshModulationState(const mod::ModulationRoutingTable&) noexcept {}

    void updateModArcs(const std::array<Sample, params::kNumParameters>&) noexcept {}

    void registerModulationTargets(ModulationDragOverlay& dragOverlay) {
        dragOverlay.registerTarget(routingBar_, params::ParamId::FilterRouting);
    }

    void registerTooltips(HoverTooltipOverlay& overlay, std::function<juce::String(params::ParamId)>) {
        overlay.registerControl(routingBar_, {
            "Filter Routing",
            [this] { return routingBar_.getHoveredOrSelectedName(); },
            "Click: Serial (F1->F2) / Parallel (F1+F2) / Split (Osc1->F1, Osc2+Sub->F2)"
        });
        overlay.registerControl(keyboardButton_, {
            "Virtual MIDI Keyboard",
            [this] { return keyboardButton_.getToggleState() ? "Shown" : "Hidden"; },
            "Click: Toggle Virtual MIDI Keyboard"
        });
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto b = getLocalBounds().toFloat();
        g.setColour(juce::Colour(c.panelBg));
        g.fillRoundedRectangle(b, 1.0f);
        g.setColour(c.borderMid);
        g.drawRoundedRectangle(b, 1.0f, 1.0f);
    }

    void resized() override {
        const int pad = juce::jmax(3, getHeight() / 42);
        auto area = getLocalBounds().reduced(pad);
        const int btnH = area.getWidth();
        const int gap = juce::jmax(2, pad);
        const int routingIdealH = area.getWidth() * routingBar_.getItemCount();
        const int totalH = routingIdealH + gap + btnH;

        auto group = area.withSizeKeepingCentre(area.getWidth(), juce::jmin(area.getHeight(), totalH));
        keyboardButton_.setBounds(group.removeFromBottom(juce::jmin(btnH, group.getHeight())));
        group.removeFromBottom(juce::jmin(gap, group.getHeight()));
        routingBar_.setBounds(group);
    }

private:
    static std::vector<IconChoiceItem> buildRoutingItems() {
        return {
            { "Serial (F1 -> F2)",             ShieldIconFactory::createIconPath(KnobIconType::FilterRoutingSerial),   true },
            { "Parallel (F1 + F2)",           ShieldIconFactory::createIconPath(KnobIconType::FilterRoutingParallel), true },
            { "Split (Osc1->F1, Osc2+Sub->F2)", ShieldIconFactory::createIconPath(KnobIconType::FilterRoutingSplit),    true }
        };
    }

    IconChoiceBar routingBar_;
    IconToggleButton keyboardButton_{ KnobIconType::MidiKeyboard };
};

} // namespace shield::ui
