#pragma once

#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include "UI/bindings/UiBindingHelpers.h"
#include "UI/items/HoverTooltipOverlay.h"
#include "UI/items/IconChoiceBar.h"
#include "UI/items/IconToggleButton.h"
#include "UI/items/ModulationDragOverlay.h"
#include "UI/items/SilkscreenIcon.h"
#include "UI/theme/ShieldThemeColors.h"
#include <array>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

namespace shield::ui {

namespace fx_detail {
inline int headerHeight(juce::Rectangle<int> bounds) noexcept {
    return juce::jmax(16, bounds.getHeight() / 6);
}

inline void drawPanelFrame(juce::Graphics& g, juce::Rectangle<int> bounds, const juce::String& title, bool enabled) {
    const auto& c = theme::current();
    const auto b = bounds.toFloat();
    g.setColour(c.panelBg);
    g.fillRoundedRectangle(b, 7.0f);
    g.setColour(enabled ? c.borderMid : c.borderSubtle);
    g.drawRoundedRectangle(b, 7.0f, 1.0f);

    const float titleFont = juce::jlimit(9.5f, 15.0f, static_cast<float>(bounds.getHeight()) * 0.095f);
    g.setColour(enabled ? c.accentCyan : c.textMuted);
    g.setFont(juce::FontOptions(titleFont, juce::Font::bold));
    g.drawText(title, 32, 3, 89, headerHeight(bounds), juce::Justification::centredLeft);
}

inline void drawGainReductionMeter(juce::Graphics& g, juce::Rectangle<int> bounds, float gainReductionDb) {
    const auto& c = theme::current();
    const auto meter = juce::Rectangle<float>(8.0f, static_cast<float>(bounds.getHeight() - 7),
                                               static_cast<float>(juce::jmax(0, bounds.getWidth() - 16)), 3.0f);
    g.setColour(c.trackBg);
    g.fillRoundedRectangle(meter, 1.5f);
    const float grNorm = juce::jlimit(0.0f, 1.0f, gainReductionDb / 18.0f);
    if (grNorm > 0.005f) {
        g.setColour(c.modAmber);
        const float barW = meter.getWidth() * grNorm;
        g.fillRoundedRectangle(meter.getRight() - barW, meter.getY(), barW, meter.getHeight(), 1.5f);
    }
}

struct FxTitleDragCallbacks {
    std::function<void(int screenX)> onDragStart;
    std::function<void(int screenX)> onDragMove;
    std::function<void()> onDragEnd;
};

class FxTitleDragListener final : public juce::MouseListener {
public:
    FxTitleDragListener(juce::Component& owner, FxTitleDragCallbacks cb) : owner_(owner), cb_(std::move(cb)) {
        owner_.addMouseListener(this, false);
    }
    ~FxTitleDragListener() override { owner_.removeMouseListener(this); }
    void mouseMove(const juce::MouseEvent& e) override {
        owner_.setMouseCursor(isInTitleZone(e.getPosition()) ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
    }
    void mouseDown(const juce::MouseEvent& e) override {
        if (e.mods.isLeftButtonDown() && isInTitleZone(e.getPosition())) {
            dragging_ = true;
            if (cb_.onDragStart) cb_.onDragStart(e.getScreenX());
        }
    }
    void mouseDrag(const juce::MouseEvent& e) override { if (dragging_ && cb_.onDragMove) cb_.onDragMove(e.getScreenX()); }
    void mouseUp(const juce::MouseEvent&) override { if (dragging_) { dragging_ = false; if (cb_.onDragEnd) cb_.onDragEnd(); } }
private:
    bool isInTitleZone(juce::Point<int> pt) const noexcept {
        const int h = headerHeight(owner_.getLocalBounds());
        return pt.y >= 0 && pt.y <= h + 2 && pt.x >= 30 && pt.x <= juce::jmin(115, owner_.getWidth() - 62);
    }
    juce::Component& owner_;
    FxTitleDragCallbacks cb_;
    bool dragging_{ false };
};
} // namespace fx_detail

class FxPanelBase : public juce::Component {
public:
    struct KnobSpec {
        juce::Slider* slider{};
        SilkscreenIcon* icon{};
        params::ParamId paramId{};
        juce::String tooltip;
        helpers::KnobSetupOptions options{};
        juce::Slider* altSlider{ nullptr };
        SilkscreenIcon* altIcon{ nullptr };
        params::ParamId altParamId{};
        juce::String altTooltip{};
        helpers::KnobSetupOptions altOptions{};
    };

    struct HeaderToggleSpec {
        IconToggleButton* button{ nullptr };
        params::ParamId paramId{};
        juce::String tooltip{};
    };

    struct Config {
        juce::String title;
        KnobIconType powerIcon{};
        params::ParamId enabledId{};
        params::ParamId modeId{};
        juce::String powerTooltip;
        juce::String modeTitle;
        juce::String modeTooltip;
        std::vector<IconChoiceItem> modes;
        int bottomReservedHeight{ 0 };
        bool hasGainReductionMeter{ false };
        HeaderToggleSpec headerToggle{};
    };

    FxPanelBase(params::ParameterStore& store, Config cfg)
        : store_(store), cfg_(std::move(cfg)), powerBtn_(cfg_.powerIcon), modeBar_(store, cfg_.modeId, std::move(cfg_.modes)) {
        powerBtn_.onToggleChanged = [this](bool on) { store_.commitBaseValueFromUi(cfg_.enabledId, on ? 1.0f : 0.0f); repaint(); };
        addAndMakeVisible(powerBtn_);
        addAndMakeVisible(modeBar_);
    }

    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        modeBar_.updateModulatedIndex(static_cast<int>(snap.modulation.modulatedValues[static_cast<std::size_t>(cfg_.modeId)]));
        if (cfg_.hasGainReductionMeter) {
            const float val = (cfg_.modeId == params::ParamId::FxCompMode) ? snap.waveform.compGainReductionDb : snap.waveform.limiterGainReductionDb;
            if (std::abs(val - grDb_) > 0.05f) { grDb_ = val; repaint(); }
        }
    }

    void syncFromStore() {
        powerBtn_.setToggleState(store_.getBaseValue(cfg_.enabledId) >= 0.5f, juce::dontSendNotification);
        if (cfg_.headerToggle.button != nullptr) {
            cfg_.headerToggle.button->setToggleState(store_.getBaseValue(cfg_.headerToggle.paramId) >= 0.5f, juce::dontSendNotification);
        }
        modeBar_.repaint();
        for (const auto& k : knobs_) {
            helpers::syncSliderFromStore(store_, *k.slider, k.paramId);
            if (k.altSlider != nullptr) helpers::syncSliderFromStore(store_, *k.altSlider, k.altParamId);
        }
        updateAltKnobVisibility();
        repaint();
    }

    void updateModArcs(const std::array<Sample, params::kNumParameters>& m) {
        for (const auto& k : knobs_) {
            helpers::updateSliderModArc(store_, *k.slider, k.paramId, m);
            if (k.altSlider != nullptr) helpers::updateSliderModArc(store_, *k.altSlider, k.altParamId, m);
        }
    }

    void registerModulationTargets(ModulationDragOverlay& o) {
        o.registerTarget(powerBtn_, cfg_.enabledId);
        o.registerTarget(modeBar_, cfg_.modeId);
        if (cfg_.headerToggle.button != nullptr) o.registerTarget(*cfg_.headerToggle.button, cfg_.headerToggle.paramId);
        for (const auto& k : knobs_) {
            o.registerTarget(*k.slider, k.paramId);
            if (k.altSlider != nullptr) o.registerTarget(*k.altSlider, k.altParamId);
        }
    }

    void registerTooltips(HoverTooltipOverlay& o, std::function<juce::String(params::ParamId)> fmt) {
        helpers::registerSliderTooltip(store_, o, powerBtn_, cfg_.enabledId, fmt, cfg_.powerTooltip);
        o.registerControl(modeBar_, { cfg_.modeTitle, [this] { return modeBar_.getHoveredOrSelectedName(); }, cfg_.modeTooltip });
        if (cfg_.headerToggle.button != nullptr) {
            helpers::registerSliderTooltip(store_, o, *cfg_.headerToggle.button, cfg_.headerToggle.paramId, fmt, cfg_.headerToggle.tooltip);
        }
        for (const auto& k : knobs_) {
            helpers::registerSliderTooltip(store_, o, *k.slider, k.paramId, fmt, k.tooltip);
            if (k.altSlider != nullptr) helpers::registerSliderTooltip(store_, o, *k.altSlider, k.altParamId, fmt, k.altTooltip);
        }
    }

    void paint(juce::Graphics& g) override {
        fx_detail::drawPanelFrame(g, getLocalBounds(), cfg_.title, powerBtn_.getToggleState());
        if (cfg_.hasGainReductionMeter) fx_detail::drawGainReductionMeter(g, getLocalBounds(), grDb_);
    }

    void resized() override {
        const auto bounds = getLocalBounds();
        const int pad = juce::jmax(3, bounds.getHeight() / 28);
        auto area = bounds.reduced(pad);
        const int h = fx_detail::headerHeight(bounds);
        auto header = area.removeFromTop(h);
        powerBtn_.setBounds(header.removeFromLeft(h).reduced(1));
        const int targetW = modeBar_.getItemCount() * h;
        modeBar_.setBounds(header.removeFromRight(juce::jmin(juce::jmax(h, header.getWidth() - 45), targetW)));
        if (cfg_.headerToggle.button != nullptr) {
            cfg_.headerToggle.button->setBounds(modeBar_.getX() - h - 3, modeBar_.getY(), h, h);
        }
        area.removeFromTop(pad);
        if (cfg_.bottomReservedHeight > 0) area.removeFromBottom(cfg_.bottomReservedHeight);

        const int n = static_cast<int>(knobs_.size());
        if (n == 0) return;
        const int colW = area.getWidth() / n;
        for (const auto& k : knobs_) {
            auto col = area.removeFromLeft(colW).reduced(1, 0);
            k.icon->setBounds(col.removeFromTop(juce::jmax(10, col.getHeight() / 4)));
            const int sz = helpers::knobDiameter(*k.slider, true);
            k.slider->setBounds(col.withSizeKeepingCentre(sz, sz));
            if (k.altSlider != nullptr && k.altIcon != nullptr) {
                k.altIcon->setBounds(k.icon->getBounds());
                k.altSlider->setBounds(k.slider->getBounds());
            }
        }
    }

protected:
 void initKnobs(std::vector<KnobSpec> specs) {
     if (cfg_.headerToggle.button != nullptr) {
         cfg_.headerToggle.button->onToggleChanged = [this](bool on) {
             store_.commitBaseValueFromUi(cfg_.headerToggle.paramId, on ? 1.0f : 0.0f);
             updateAltKnobVisibility();
         };
         addAndMakeVisible(*cfg_.headerToggle.button);
     }
     knobs_ = std::move(specs);
     for (auto& k : knobs_) {
         helpers::setupKnob(*this, store_, *k.slider, *k.icon, k.paramId, k.options);
         if (k.altSlider != nullptr && k.altIcon != nullptr) {
             helpers::setupKnob(*this, store_, *k.altSlider, *k.altIcon, k.altParamId, k.altOptions);
         }
     }
     syncFromStore();
 }

    void updateAltKnobVisibility() {
        const bool primaryActive = (cfg_.headerToggle.button == nullptr) || cfg_.headerToggle.button->getToggleState();
        for (const auto& k : knobs_) {
            if (k.altSlider != nullptr && k.altIcon != nullptr) {
                k.slider->setVisible(primaryActive);  k.icon->setVisible(primaryActive);
                k.altSlider->setVisible(!primaryActive); k.altIcon->setVisible(!primaryActive);
            }
        }
    }

    params::ParameterStore& store_;
    Config cfg_;
    IconToggleButton powerBtn_;
    IconChoiceBar modeBar_;
    std::vector<KnobSpec> knobs_;
    float grDb_{ 0.0f };
};
} // namespace shield::ui