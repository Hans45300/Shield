#pragma once

#include "modulation/ModulationTypes.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include "UI/items/HoverTooltipOverlay.h"
#include "UI/items/IconChoiceBar.h"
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
    }

    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        routingBar_.updateModulatedIndex(static_cast<int>(
            snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::FilterRouting)]));
    }

    void syncFromStore() {
        routingBar_.repaint();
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
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto b = getLocalBounds().toFloat();
        g.setColour(juce::Colour(c.panelBg));
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(c.borderMid);
        g.drawRoundedRectangle(b, 8.0f, 1.0f);
    }

    void resized() override {
        const int pad = juce::jmax(3, getHeight() / 42);
        auto area = getLocalBounds().reduced(pad);
        const int idealH = area.getWidth() * routingBar_.getItemCount();
        routingBar_.setBounds(area.withSizeKeepingCentre(area.getWidth(), juce::jmin(area.getHeight(), idealH)));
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
};

} // namespace shield::ui

