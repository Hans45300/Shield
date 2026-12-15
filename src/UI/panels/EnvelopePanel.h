#pragma once

#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include "UI/items/HoverTooltipOverlay.h"
#include "UI/items/ModSourceBadge.h"
#include "UI/items/ModulationDragOverlay.h"
#include "UI/bindings/ModuleBindings.h"
#include "UI/items/SilkscreenIcon.h"
#include "UI/bindings/UiBindingHelpers.h"
#include "UI/theme/ShieldThemeColors.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class EnvelopeView : public juce::Component {
public:
    EnvelopeView(params::ParameterStore& store, EnvelopeBinding binding = EnvelopeBinding::forEnv1())
        : store_(store), binding_(binding) {
        setRepaintsOnMouseActivity(true);
    }

    std::function<void()> onParameterChanged;

    void setModulationActive(bool active) noexcept {
        if (hasModulation_ != active) {
            hasModulation_ = active;
            repaint();
        }
    }

    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        modulatedParams_ = snap.modulation.modulatedValues;
        const auto newStage = static_cast<std::uint8_t>(snap.modulation.env1Phase);
        const float newLevel = snap.modulation.env1Value;

        const bool isNowActive = (newStage > 0);
        const bool wasActive   = (liveStage_ > 0);

        liveStage_ = newStage;
        liveLevel_ = newLevel;

        if (hasModulation_ || isNowActive || wasActive) {
            repaint();
        }
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto bounds = getLocalBounds().toFloat().reduced(2.0f);

        g.setColour(c.plotBg);
        g.fillRoundedRectangle(bounds, 6.0f);
        g.setColour(c.borderSubtle);
        g.drawRoundedRectangle(bounds, 6.0f, 1.2f);

        const auto plot = bounds.reduced(10.0f, 10.0f);
        if (plot.getWidth() <= 8.0f || plot.getHeight() <= 8.0f) {
            return;
        }

        const float atk = store_.getBaseValue(binding_.attack);
        const float hld = store_.getBaseValue(binding_.hold);
        const float dec = store_.getBaseValue(binding_.decay);
        const float sus = store_.getBaseValue(binding_.sustain);
        const float rel = store_.getBaseValue(binding_.release);

        const auto pts = computeGeometry(plot, atk, hld, dec, sus, rel);

        g.setColour(c.plotGrid);
        g.drawVerticalLine(static_cast<int>(pts[1].x), plot.getY(), plot.getBottom());
        g.drawVerticalLine(static_cast<int>(pts[2].x), plot.getY(), plot.getBottom());
        g.drawVerticalLine(static_cast<int>(pts[3].x), plot.getY(), plot.getBottom());
        g.drawVerticalLine(static_cast<int>(pts[4].x), plot.getY(), plot.getBottom());

        juce::Path fillPath;
        fillPath.startNewSubPath(pts[0]);
        for (std::size_t i = 1; i < pts.size(); ++i) {
            fillPath.lineTo(pts[i]);
        }
        fillPath.lineTo(pts.back().x, plot.getBottom());
        fillPath.lineTo(pts[0].x, plot.getBottom());
        fillPath.closeSubPath();

        g.setColour(c.accentCyanFill);
        g.fillPath(fillPath);

        juce::Path strokePath;
        strokePath.startNewSubPath(pts[0]);
        for (std::size_t i = 1; i < pts.size(); ++i) {
            strokePath.lineTo(pts[i]);
        }
        g.setColour(c.accentCyan);
        g.strokePath(strokePath, juce::PathStrokeType(1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (hasModulation_) {
            const float mAtk = modulatedParams_[static_cast<std::size_t>(binding_.attack)];
            const float mHld = modulatedParams_[static_cast<std::size_t>(binding_.hold)];
            const float mDec = modulatedParams_[static_cast<std::size_t>(binding_.decay)];
            const float mSus = modulatedParams_[static_cast<std::size_t>(binding_.sustain)];
            const float mRel = modulatedParams_[static_cast<std::size_t>(binding_.release)];

            const auto modPts = computeGeometry(plot, mAtk, mHld, mDec, mSus, mRel);
            juce::Path modPath;
            modPath.startNewSubPath(modPts[0]);
            for (std::size_t i = 1; i < modPts.size(); ++i) {
                modPath.lineTo(modPts[i]);
            }
            g.setColour(c.modAmber);
            g.strokePath(modPath, juce::PathStrokeType(1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        constexpr int kInteractiveHandles[4] = { 1, 2, 3, 5 };
        for (int idx : kInteractiveHandles) {
            const bool active = (dragHandle_ == idx || hoveredHandle_ == idx);
            const float r = active ? 4.0f : 2.8f;
            const auto p = pts[static_cast<std::size_t>(idx)];

            g.setColour(c.panelBg);
            g.fillEllipse(p.x - r, p.y - r, r * 2.0f, r * 2.0f);
            g.setColour(active ? c.textPrimary : c.accentCyan);
            g.drawEllipse(p.x - r, p.y - r, r * 2.0f, r * 2.0f, active ? 1.5f : 1.1f);
        }

        if (liveStage_ > 0) {
            const float liveY = plot.getBottom() - juce::jlimit(0.0f, 1.0f, liveLevel_) * plot.getHeight();
            float liveX = pts[0].x;
            if (liveStage_ == 1 || liveStage_ == 2) {
                liveX = pts[0].x + liveLevel_ * (pts[1].x - pts[0].x);
            } else if (liveStage_ == 3) {
                liveX = (pts[1].x + pts[2].x) * 0.5f;
            } else if (liveStage_ == 4) {
                const float denom = std::max(0.001f, 1.0f - sus);
                const float frac = juce::jlimit(0.0f, 1.0f, (1.0f - liveLevel_) / denom);
                liveX = pts[2].x + frac * (pts[3].x - pts[2].x);
            } else if (liveStage_ == 5) {
                liveX = (pts[3].x + pts[4].x) * 0.5f;
            } else if (liveStage_ == 6) {
                const float frac = (sus > 0.001f) ? juce::jlimit(0.0f, 1.0f, 1.0f - (liveLevel_ / sus)) : 1.0f;
                liveX = pts[4].x + frac * (pts[5].x - pts[4].x);
            }

            g.setColour(c.accentCyan.withAlpha(0.35f));
            g.fillEllipse(liveX - 6.0f, liveY - 6.0f, 12.0f, 12.0f);
            g.setColour(c.textPrimary);
            g.fillEllipse(liveX - 3.0f, liveY - 3.0f, 6.0f, 6.0f);
        }
    }

    void mouseMove(const juce::MouseEvent& e) override {
        const auto plot = getLocalBounds().toFloat().reduced(12.0f, 12.0f);
        const auto pts = computeGeometry(plot,
            store_.getBaseValue(binding_.attack), store_.getBaseValue(binding_.hold),
            store_.getBaseValue(binding_.decay),  store_.getBaseValue(binding_.sustain),
            store_.getBaseValue(binding_.release));

        int found = -1;
        constexpr int kInteractiveHandles[4] = { 1, 2, 3, 5 };
        for (int idx : kInteractiveHandles) {
            if (e.position.getDistanceFrom(pts[static_cast<std::size_t>(idx)]) <= 9.0f) {
                found = idx;
                break;
            }
        }
        if (found != hoveredHandle_) {
            hoveredHandle_ = found;
            setMouseCursor(found >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            repaint();
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        mouseMove(e);
        if (hoveredHandle_ >= 0) {
            dragHandle_ = hoveredHandle_;
            dragStartPos_ = e.position;
            dragStartAtk_ = store_.getBaseValue(binding_.attack);
            dragStartHld_ = store_.getBaseValue(binding_.hold);
            dragStartDec_ = store_.getBaseValue(binding_.decay);
            dragStartSus_ = store_.getBaseValue(binding_.sustain);
            dragStartRel_ = store_.getBaseValue(binding_.release);
        }
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        if (dragHandle_ < 0) return;
        const auto plot = getLocalBounds().toFloat().reduced(12.0f, 12.0f);
        const float dxNorm = (e.position.x - dragStartPos_.x) / std::max(20.0f, plot.getWidth() * 0.22f);
        const float dyNorm = -(e.position.y - dragStartPos_.y) / std::max(20.0f, plot.getHeight());

        auto setClamped = [this](params::ParamId id, float val) {
            const auto& meta = store_.getMeta(id);
            store_.setBaseValue(id, juce::jlimit(meta.minValue, meta.maxValue, val));
        };

        if (dragHandle_ == 1) {
            setClamped(binding_.attack, timeFromNorm(normFromTime(dragStartAtk_, 10.0f) + dxNorm, 10.0f));
        } else if (dragHandle_ == 2) {
            setClamped(binding_.hold, timeFromNorm(normFromTime(dragStartHld_, 5.0f) + dxNorm, 5.0f));
        } else if (dragHandle_ == 3) {
            setClamped(binding_.decay, timeFromNorm(normFromTime(dragStartDec_, 10.0f) + dxNorm, 10.0f));
            setClamped(binding_.sustain, dragStartSus_ + dyNorm);
        } else if (dragHandle_ == 5) {
            setClamped(binding_.release, timeFromNorm(normFromTime(dragStartRel_, 15.0f) + dxNorm, 15.0f));
        }

        if (onParameterChanged) onParameterChanged();
        repaint();
    }

    void mouseUp(const juce::MouseEvent&) override {
        dragHandle_ = -1;
        repaint();
    }
private:
    static float normFromTime(float t, float maxT) noexcept {
        return std::pow(juce::jlimit(0.0f, 1.0f, t / maxT), 0.35f);
    }
    static float timeFromNorm(float n, float maxT) noexcept {
        return std::pow(juce::jlimit(0.0f, 1.0f, n), 1.0f / 0.35f) * maxT;
    }

    static std::array<juce::Point<float>, 6> computeGeometry(juce::Rectangle<float> plot,
                                                             float atk, float hld, float dec, float sus, float rel) noexcept {
        const float segW = plot.getWidth() * 0.21f;
        const float x0 = plot.getX();
        const float x1 = x0 + normFromTime(atk, 10.0f) * segW;
        const float x2 = x1 + normFromTime(hld, 5.0f)  * (segW * 0.85f);
        const float x3 = x2 + normFromTime(dec, 10.0f) * segW;
        const float x4 = std::max(x3 + segW * 0.35f, plot.getRight() - segW);
        const float x5 = x4 + normFromTime(rel, 15.0f) * (plot.getRight() - x4);

        const float yBot = plot.getBottom();
        const float yTop = plot.getY();
        const float ySus = yBot - juce::jlimit(0.0f, 1.0f, sus) * plot.getHeight();

        return {{
            { x0, yBot },
            { x1, yTop },
            { x2, yTop },
            { x3, ySus },
            { x4, ySus },
            { x5, yBot }
        }};
    }

    params::ParameterStore& store_;
    EnvelopeBinding binding_;
    std::array<Sample, params::kNumParameters> modulatedParams_{};
    bool hasModulation_{ false };
    std::uint8_t liveStage_{ 0 };
    float liveLevel_{ 0.0f };

    int hoveredHandle_{ -1 };
    int dragHandle_{ -1 };
    juce::Point<float> dragStartPos_{};
    float dragStartAtk_{ 0.0f }, dragStartHld_{ 0.0f }, dragStartDec_{ 0.0f }, dragStartSus_{ 0.8f }, dragStartRel_{ 0.0f };
};

class EnvelopePanel : public juce::Component {
public:
    EnvelopePanel(params::ParameterStore& store,
                  ModulationDragOverlay& dragOverlay,
                  EnvelopeBinding binding = EnvelopeBinding::forEnv1())
        : store_(store),
          binding_(binding),
          dragBadge_(dragOverlay, binding_.source, binding_.badgeLabel),
          envView_(store, binding_) {
        addAndMakeVisible(dragBadge_);

        envView_.onParameterChanged = [this] { syncFromStore(); };
        addAndMakeVisible(envView_);

        helpers::setupKnob(*this, store_, attackSlider_,  attackIcon_,  binding_.attack,  { .isLog = true });
        helpers::setupKnob(*this, store_, holdSlider_,    holdIcon_,    binding_.hold);
        helpers::setupKnob(*this, store_, decaySlider_,   decayIcon_,   binding_.decay,   { .isLog = true });
        helpers::setupKnob(*this, store_, sustainSlider_, sustainIcon_, binding_.sustain);
        helpers::setupKnob(*this, store_, releaseSlider_, releaseIcon_, binding_.release, { .isLog = true });

        syncFromStore();
    }

    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        envView_.updateFromSnapshot(snap);
    }

    void syncFromStore() {
        envView_.repaint();
        helpers::syncSliderFromStore(store_, attackSlider_,  binding_.attack);
        helpers::syncSliderFromStore(store_, holdSlider_,    binding_.hold);
        helpers::syncSliderFromStore(store_, decaySlider_,   binding_.decay);
        helpers::syncSliderFromStore(store_, sustainSlider_, binding_.sustain);
        helpers::syncSliderFromStore(store_, releaseSlider_, binding_.release);
    }
    void refreshBadgeState(const mod::ModulationRoutingTable& table) noexcept {
        dragBadge_.setHasActiveRoutes(helpers::hasActiveRoutesForSource(table, binding_.source));
    }

    void refreshModulationState(const mod::ModulationRoutingTable& table) noexcept {
        const std::array<params::ParamId, 5> envTargets = {
            binding_.attack, binding_.hold, binding_.decay, binding_.sustain, binding_.release
        };
        envView_.setModulationActive(table.isAnyTargetModulated(envTargets));
    }

    void updateModArcs(const std::array<Sample, params::kNumParameters>& modValues) {
        helpers::updateSliderModArc(store_, attackSlider_,  binding_.attack,  modValues);
        helpers::updateSliderModArc(store_, holdSlider_,    binding_.hold,    modValues);
        helpers::updateSliderModArc(store_, decaySlider_,   binding_.decay,   modValues);
        helpers::updateSliderModArc(store_, sustainSlider_, binding_.sustain, modValues);
        helpers::updateSliderModArc(store_, releaseSlider_, binding_.release, modValues);
    }

    void registerModulationTargets(ModulationDragOverlay& dragOverlay) {
        dragOverlay.registerTarget(attackSlider_,  binding_.attack);
        dragOverlay.registerTarget(holdSlider_,    binding_.hold);
        dragOverlay.registerTarget(decaySlider_,   binding_.decay);
        dragOverlay.registerTarget(sustainSlider_, binding_.sustain);
        dragOverlay.registerTarget(releaseSlider_, binding_.release);
    }

    void registerTooltips(HoverTooltipOverlay& overlay, std::function<juce::String(params::ParamId)> fmt) {
        const juce::String badgeTitle(binding_.badgeLabel);
        overlay.registerControl(dragBadge_, ControlHelpInfo{
            .title = badgeTitle + " Modulation Source",
            .valueProvider = [] { return "Drag & Drop"; },
            .actionsHint = "Drag onto any knob or selector to modulate"
        });

        overlay.registerControl(envView_, ControlHelpInfo{
            .title = juce::String(binding_.title) + " Curve",
            .valueProvider = [this, fmt] {
                return "A: " + fmt(binding_.attack) + " | H: " + fmt(binding_.hold) +
                       "\nD: " + fmt(binding_.decay) + " | S: " + fmt(binding_.sustain) +
                       " | R: " + fmt(binding_.release);
            },
            .actionsHint = "Drag handles to shape envelope directly"
        });

        helpers::registerSliderTooltip(store_, overlay, attackSlider_,  binding_.attack,  fmt, "Drag: Attack Time | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, holdSlider_,    binding_.hold,    fmt, "Drag: Hold Time | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, decaySlider_,   binding_.decay,   fmt, "Drag: Decay Time | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, sustainSlider_, binding_.sustain, fmt, "Drag: Sustain Level | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, releaseSlider_, binding_.release, fmt, "Drag: Release Time | Double-click: Reset");
    }

    void lookAndFeelChanged() override {
        repaint();
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto b = getLocalBounds().toFloat();
        g.setColour(c.panelBg);
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(c.borderSubtle);
        g.drawRoundedRectangle(b, 8.0f, 1.0f);

        const float titleFont = juce::jlimit(9.5f, 18.0f, static_cast<float>(getHeight()) * 0.044f);
        g.setColour(c.textMuted);
        g.setFont(juce::FontOptions(titleFont, juce::Font::bold));
        g.drawText(binding_.title, getWidth() - 120, 5, 110, juce::jmax(16, getHeight() / 12), juce::Justification::centredRight);
    }

    void resized() override {
        const int pad = juce::jmax(4, getHeight() / 36);
        auto area = getLocalBounds().reduced(pad);

        const int headerH = juce::jmax(18, getHeight() / 11);
        auto headerArea = area.removeFromTop(headerH);
        dragBadge_.setBounds(headerArea.removeFromLeft(juce::roundToInt(static_cast<float>(headerH) * 2.8f)).reduced(0, 1));
        area.removeFromTop(pad);

        const int knobsH = juce::jmax(36, static_cast<int>(area.getHeight() * 0.24f));
        auto knobsArea = area.removeFromBottom(knobsH);
        const int colW = knobsArea.getWidth() / 5;

        auto placeKnobCol = [&](juce::Slider& s, SilkscreenIcon& icon) {
            auto cell = knobsArea.removeFromLeft(colW).reduced(2, 0);
            icon.setBounds(cell.removeFromTop(juce::jmax(12, cell.getHeight() / 4)));
            const int sz = juce::jmin(cell.getHeight(), cell.getWidth()) - 2;
            s.setBounds(cell.withSizeKeepingCentre(sz, sz));
        };

        placeKnobCol(attackSlider_,  attackIcon_);
        placeKnobCol(holdSlider_,    holdIcon_);
        placeKnobCol(decaySlider_,   decayIcon_);
        placeKnobCol(sustainSlider_, sustainIcon_);
        placeKnobCol(releaseSlider_, releaseIcon_);

        area.removeFromBottom(pad);
        envView_.setBounds(area);
    }

private:

    params::ParameterStore& store_;
    EnvelopeBinding binding_;
    ModSourceBadge dragBadge_;
    EnvelopeView envView_;

    juce::Slider attackSlider_, holdSlider_, decaySlider_, sustainSlider_, releaseSlider_;
    SilkscreenIcon attackIcon_{ KnobIconType::EnvAttack };
    SilkscreenIcon holdIcon_{ KnobIconType::EnvHold };
    SilkscreenIcon decayIcon_{ KnobIconType::EnvDecay };
    SilkscreenIcon sustainIcon_{ KnobIconType::EnvSustain };
    SilkscreenIcon releaseIcon_{ KnobIconType::EnvRelease };
};

} // namespace shield::ui
