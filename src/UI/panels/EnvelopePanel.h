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
        const std::size_t idx = binding_.envIndex;
        const auto newStage  = static_cast<std::uint8_t>(snap.modulation.envPhase[idx]);
        const float newProg  = snap.modulation.envStageProgress[idx];
        const float newLevel = snap.modulation.envValue[idx];

        const bool isNowActive = (newStage > 0);
        const bool wasActive   = (liveStage_ > 0);

        liveStage_    = newStage;
        liveProgress_ = newProg;
        liveLevel_    = newLevel;

        if (hasModulation_ || isNowActive || wasActive) {
            repaint();
        }
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto bounds = getLocalBounds().toFloat().reduced(1.5f);

        g.setColour(c.plotBg);
        g.fillRect(bounds);
        g.setColour(c.borderSubtle);
        g.drawRect(bounds, 1.0f);

        const auto plot = bounds.reduced(8.0f, 7.0f);
        if (plot.getWidth() <= 8.0f || plot.getHeight() <= 8.0f) {
            return;
        }

        const bool hasDly = binding_.delay.has_value();
        const float dly = hasDly ? store_.getBaseValue(*binding_.delay) : 0.0f;
        const float atk = store_.getBaseValue(binding_.attack);
        const float hld = store_.getBaseValue(binding_.hold);
        const float dec = store_.getBaseValue(binding_.decay);
        const float sus = store_.getBaseValue(binding_.sustain);
        const float rel = store_.getBaseValue(binding_.release);

        const auto pts = computeGeometry(plot, hasDly, dly, atk, hld, dec, sus, rel);

        g.setColour(c.plotGrid);
        for (std::size_t k = hasDly ? 1 : 2; k <= 5; ++k) {
            g.drawVerticalLine(static_cast<int>(pts[k].x), plot.getY(), plot.getBottom());
        }

        juce::Path fillPath;
        fillPath.startNewSubPath(pts[0]);
        for (std::size_t i = 1; i < pts.size(); ++i) {
            fillPath.lineTo(pts[i]);
        }
        fillPath.lineTo(pts.back().x, plot.getBottom());
        fillPath.lineTo(pts[0].x, plot.getBottom());
        fillPath.closeSubPath();

        const auto baseFillGrad = theme::makeGradient(c.accentCyanFillTop, { plot.getCentreX(), plot.getY() },
                                                      c.accentCyanFill, { plot.getCentreX(), plot.getBottom() });
        g.setGradientFill(baseFillGrad);
        g.fillPath(fillPath);

        juce::Path strokePath;
        strokePath.startNewSubPath(pts[0]);
        for (std::size_t i = 1; i < pts.size(); ++i) {
            strokePath.lineTo(pts[i]);
        }
        g.setColour(c.accentCyan);
        g.strokePath(strokePath, juce::PathStrokeType(1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (hasModulation_) {
            const float mDly = hasDly ? modulatedParams_[static_cast<std::size_t>(*binding_.delay)] : 0.0f;
            const float mAtk = modulatedParams_[static_cast<std::size_t>(binding_.attack)];
            const float mHld = modulatedParams_[static_cast<std::size_t>(binding_.hold)];
            const float mDec = modulatedParams_[static_cast<std::size_t>(binding_.decay)];
            const float mSus = modulatedParams_[static_cast<std::size_t>(binding_.sustain)];
            const float mRel = modulatedParams_[static_cast<std::size_t>(binding_.release)];

            const auto modPts = computeGeometry(plot, hasDly, mDly, mAtk, mHld, mDec, mSus, mRel);

            juce::Path modFill;
            modFill.startNewSubPath(modPts[0]);
            for (std::size_t i = 1; i < modPts.size(); ++i) modFill.lineTo(modPts[i]);
            modFill.lineTo(modPts.back().x, plot.getBottom());
            modFill.lineTo(modPts[0].x, plot.getBottom());
            modFill.closeSubPath();

            const auto modFillGrad = theme::makeGradient(c.modAmberFill, { plot.getCentreX(), plot.getY() },
                                                         c.modAmber.withAlpha(0.03f), { plot.getCentreX(), plot.getBottom() });
            g.setGradientFill(modFillGrad);
            g.fillPath(modFill);

            juce::Path modPath;
            modPath.startNewSubPath(modPts[0]);
            for (std::size_t i = 1; i < modPts.size(); ++i) modPath.lineTo(modPts[i]);
            g.setColour(c.modAmber);
            g.strokePath(modPath, juce::PathStrokeType(1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // Points : 0=Start, 1=EndDelay, 2=EndAttack, 3=EndHold, 4=EndDecay(Sus), 5=EndSustain, 6=EndRelease
        for (int idx = 1; idx <= 6; ++idx) {
            if (idx == 5 || (idx == 1 && !hasDly)) continue;
            const bool active = (dragHandle_ == idx || hoveredHandle_ == idx);
            const float r = active ? 3.6f : 2.5f;
            const auto p = pts[static_cast<std::size_t>(idx)];

            g.setColour(c.panelBg);
            g.fillEllipse(p.x - r, p.y - r, r * 2.0f, r * 2.0f);
            g.setColour(active ? c.textPrimary : c.accentCyan);
            g.drawEllipse(p.x - r, p.y - r, r * 2.0f, r * 2.0f, active ? 1.4f : 1.0f);
        }

        if (liveStage_ > 0) {
            const float liveY = plot.getBottom() - juce::jlimit(0.0f, 1.0f, liveLevel_) * plot.getHeight();
            const float prog = juce::jlimit(0.0f, 1.0f, liveProgress_);
            float liveX = pts[0].x;

            switch (liveStage_) {
                case 1: liveX = pts[0].x + prog * (pts[1].x - pts[0].x); break; // Delay
                case 2: liveX = pts[1].x + prog * (pts[2].x - pts[1].x); break; // Attack
                case 3: liveX = pts[2].x + prog * (pts[3].x - pts[2].x); break; // Hold
                case 4: liveX = pts[3].x + prog * (pts[4].x - pts[3].x); break; // Decay
                case 5: liveX = (pts[4].x + pts[5].x) * 0.5f;            break; // Sustain (maintien infini)
                case 6: liveX = pts[5].x + prog * (pts[6].x - pts[5].x); break; // Release
                default: break;
            }

            g.setColour(c.accentCyan.withAlpha(0.35f));
            g.fillEllipse(liveX - 5.0f, liveY - 5.0f, 10.0f, 10.0f);
            g.setColour(c.textPrimary);
            g.fillEllipse(liveX - 2.5f, liveY - 2.5f, 5.0f, 5.0f);
        }
    }

    void mouseMove(const juce::MouseEvent& e) override {
        const auto plot = getLocalBounds().toFloat().reduced(9.5f, 8.5f);
        const bool hasDly = binding_.delay.has_value();
        const auto pts = computeGeometry(plot, hasDly,
            hasDly ? store_.getBaseValue(*binding_.delay) : 0.0f,
            store_.getBaseValue(binding_.attack), store_.getBaseValue(binding_.hold),
            store_.getBaseValue(binding_.decay),  store_.getBaseValue(binding_.sustain),
            store_.getBaseValue(binding_.release));

        int found = -1;
        for (int idx = 1; idx <= 6; ++idx) {
            if (idx == 5 || (idx == 1 && !hasDly)) continue;
            if (e.position.getDistanceFrom(pts[static_cast<std::size_t>(idx)]) <= 8.0f) {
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
            dragStartDly_ = binding_.delay ? store_.getBaseValue(*binding_.delay) : 0.0f;
            dragStartAtk_ = store_.getBaseValue(binding_.attack);
            dragStartHld_ = store_.getBaseValue(binding_.hold);
            dragStartDec_ = store_.getBaseValue(binding_.decay);
            dragStartSus_ = store_.getBaseValue(binding_.sustain);
            dragStartRel_ = store_.getBaseValue(binding_.release);

            gestureA_ = binding_.attack;
            gestureB_ = binding_.decay;
            if (dragHandle_ == 1 && binding_.delay) gestureA_ = *binding_.delay;
            else if (dragHandle_ == 3) gestureA_ = binding_.hold;
            else if (dragHandle_ == 4) gestureA_ = binding_.decay;
            else if (dragHandle_ == 6) gestureA_ = binding_.release;

            store_.beginParameterGesture(gestureA_);
            gestureBActive_ = (dragHandle_ == 4);
            if (gestureBActive_) {
                gestureB_ = binding_.sustain;
                store_.beginParameterGesture(gestureB_);
            }
            gestureActive_ = true;
        }
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        if (dragHandle_ < 0) return;
        const auto plot = getLocalBounds().toFloat().reduced(9.5f, 8.5f);
        const float dxNorm = (e.position.x - dragStartPos_.x) / std::max(18.0f, plot.getWidth() * 0.20f);
        const float dyNorm = -(e.position.y - dragStartPos_.y) / std::max(18.0f, plot.getHeight());

        auto setClamped = [this](params::ParamId id, float val) {
            const auto& meta = store_.getMeta(id);
            store_.setBaseValueFromUi(id, juce::jlimit(meta.minValue, meta.maxValue, val));
        };

        if (dragHandle_ == 1 && binding_.delay) setClamped(*binding_.delay, timeFromNorm(normFromTime(dragStartDly_, 10.0f) + dxNorm, 10.0f));
        else if (dragHandle_ == 2) setClamped(binding_.attack, timeFromNorm(normFromTime(dragStartAtk_, 10.0f) + dxNorm, 10.0f));
        else if (dragHandle_ == 3) setClamped(binding_.hold,   timeFromNorm(normFromTime(dragStartHld_, 5.0f)  + dxNorm, 5.0f));
        else if (dragHandle_ == 4) {
            setClamped(binding_.decay,   timeFromNorm(normFromTime(dragStartDec_, 10.0f) + dxNorm, 10.0f));
            setClamped(binding_.sustain, dragStartSus_ + dyNorm);
        } else if (dragHandle_ == 6) setClamped(binding_.release, timeFromNorm(normFromTime(dragStartRel_, 15.0f) + dxNorm, 15.0f));

        if (onParameterChanged) onParameterChanged();
        repaint();
    }

    void mouseUp(const juce::MouseEvent&) override {
        if (gestureActive_) {
            if (gestureBActive_) {
                store_.endParameterGesture(gestureB_);
            }
            store_.endParameterGesture(gestureA_);
            gestureActive_ = false;
            gestureBActive_ = false;
        }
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

    static std::array<juce::Point<float>, 7> computeGeometry(juce::Rectangle<float> plot,
                                                             bool hasDly, float dly, float atk, float hld, float dec, float sus, float rel) noexcept {
        const float segW = plot.getWidth() * (hasDly ? 0.175f : 0.21f);
        const float x0 = plot.getX();
        const float x1 = hasDly ? (x0 + normFromTime(dly, 10.0f) * (segW * 0.85f)) : x0;
        const float x2 = x1 + normFromTime(atk, 10.0f) * segW;
        const float x3 = x2 + normFromTime(hld, 5.0f)  * (segW * 0.85f);
        const float x4 = x3 + normFromTime(dec, 10.0f) * segW;
        const float x5 = std::max(x4 + segW * 0.30f, plot.getRight() - segW);
        const float x6 = x5 + normFromTime(rel, 15.0f) * (plot.getRight() - x5);

        const float yBot = plot.getBottom();
        const float yTop = plot.getY();
        const float ySus = yBot - juce::jlimit(0.0f, 1.0f, sus) * plot.getHeight();

        return {{ { x0, yBot }, { x1, yBot }, { x2, yTop }, { x3, yTop }, { x4, ySus }, { x5, ySus }, { x6, yBot } }};
    }

    params::ParameterStore& store_;
    EnvelopeBinding binding_;
    std::array<Sample, params::kNumParameters> modulatedParams_{};
    bool hasModulation_{ false };
    std::uint8_t liveStage_{ 0 };
    float liveLevel_{ 0.0f };
    float liveProgress_{0.0f};

    int hoveredHandle_{ -1 };
    int dragHandle_{ -1 };
    juce::Point<float> dragStartPos_{};
    float dragStartDly_{ 0.0f }, dragStartAtk_{ 0.0f }, dragStartHld_{ 0.0f }, dragStartDec_{ 0.0f }, dragStartSus_{ 0.8f }, dragStartRel_{ 0.0f };
    params::ParamId gestureA_{ params::ParamId::Env1Attack };
    params::ParamId gestureB_{ params::ParamId::Env1Decay };
    bool gestureActive_{ false };
    bool gestureBActive_{ false };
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

        if (binding_.delay.has_value()) {
            helpers::setupKnob(*this, store_, delaySlider_, delayIcon_, *binding_.delay, { .isLog = true });
        }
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
        if (binding_.delay.has_value()) {
            helpers::syncSliderFromStore(store_, delaySlider_, *binding_.delay);
        }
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
        const std::array<params::ParamId, 6> envTargets = {
            binding_.delay.value_or(binding_.attack),
            binding_.attack, binding_.hold, binding_.decay, binding_.sustain, binding_.release
        };
        envView_.setModulationActive(table.isAnyTargetModulated(envTargets));
    }

    void updateModArcs(const std::array<Sample, params::kNumParameters>& modValues) {
        if (binding_.delay.has_value()) {
            helpers::updateSliderModArc(store_, delaySlider_, *binding_.delay, modValues);
        }
        helpers::updateSliderModArc(store_, attackSlider_,  binding_.attack,  modValues);
        helpers::updateSliderModArc(store_, holdSlider_,    binding_.hold,    modValues);
        helpers::updateSliderModArc(store_, decaySlider_,   binding_.decay,   modValues);
        helpers::updateSliderModArc(store_, sustainSlider_, binding_.sustain, modValues);
        helpers::updateSliderModArc(store_, releaseSlider_, binding_.release, modValues);
    }

    void registerModulationTargets(ModulationDragOverlay& dragOverlay) {
        if (binding_.delay.has_value()) {
            dragOverlay.registerTarget(delaySlider_, *binding_.delay);
        }
        dragOverlay.registerTarget(attackSlider_,  binding_.attack);
        dragOverlay.registerTarget(holdSlider_,    binding_.hold);
        dragOverlay.registerTarget(decaySlider_,   binding_.decay);
        dragOverlay.registerTarget(sustainSlider_, binding_.sustain);
        dragOverlay.registerTarget(releaseSlider_, binding_.release);
    }

    void registerTooltips(HoverTooltipOverlay& overlay, std::function<juce::String(params::ParamId)> fmt) {
        const juce::String badgeTitle(binding_.badgeLabel);
        overlay.registerControl(dragBadge_, ControlHelpInfo{
            .title = badgeTitle + " (" + juce::String(binding_.title) + ") Source",
            .valueProvider = [] { return "Drag & Drop"; },
            .actionsHint = "Drag onto any knob or selector to modulate"
        });

        overlay.registerControl(envView_, ControlHelpInfo{
            .title = juce::String(binding_.title) + " Envelope",
            .valueProvider = [this, fmt] {
                juce::String dlyStr = binding_.delay.has_value() ? ("Dly: " + fmt(*binding_.delay) + " | ") : "";
                return dlyStr + "A: " + fmt(binding_.attack) + " | H: " + fmt(binding_.hold) +
                       "\nD: " + fmt(binding_.decay) + " | S: " + fmt(binding_.sustain) + " | R: " + fmt(binding_.release);
            },
            .actionsHint = "Drag handles to shape envelope directly"
        });

        if (binding_.delay.has_value()) {
            helpers::registerSliderTooltip(store_, overlay, delaySlider_, *binding_.delay, fmt, "Drag: Delay Time | Double-click: Reset");
        }
        helpers::registerSliderTooltip(store_, overlay, attackSlider_,  binding_.attack,  fmt, "Drag: Attack Time | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, holdSlider_,    binding_.hold,    fmt, "Drag: Hold Time | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, decaySlider_,   binding_.decay,   fmt, "Drag: Decay Time | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, sustainSlider_, binding_.sustain, fmt, "Drag: Sustain Level | Double-click: Reset");
        helpers::registerSliderTooltip(store_, overlay, releaseSlider_, binding_.release, fmt, "Drag: Release Time | Double-click: Reset");
    }

    void lookAndFeelChanged() override { repaint(); }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto b = getLocalBounds().toFloat();
        g.setColour(c.panelBg);
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(c.borderSubtle);
        g.drawRoundedRectangle(b, 8.0f, 1.0f);

        const float titleFont = juce::jlimit(9.0f, 16.0f, static_cast<float>(getHeight()) * 0.052f);
        g.setColour(c.textMuted);
        g.setFont(juce::FontOptions(titleFont, juce::Font::bold));
        g.drawText(binding_.title, getWidth() - 96, 4, 88, juce::jmax(14, getHeight() / 11), juce::Justification::centredRight);
    }

    void resized() override {
        const int pad = juce::jmax(3, getHeight() / 42);
        auto area = getLocalBounds().reduced(pad);

        const int headerH = juce::jmax(16, getHeight() / 10);
        auto headerArea = area.removeFromTop(headerH);
        auto badgeArea = headerArea.removeFromLeft(juce::jmin(88, juce::roundToInt(static_cast<float>(headerH) * 2.8f))).reduced(0, 1);
        dragBadge_.setBounds(badgeArea.withSizeKeepingCentre(badgeArea.getWidth(), juce::jmin(24, badgeArea.getHeight())));
        area.removeFromTop(pad);

        const int numKnobs = binding_.delay.has_value() ? 6 : 5;
        const int knobsH = juce::jmax(30, static_cast<int>(area.getHeight() * 0.27f));
        auto knobsArea = area.removeFromBottom(knobsH);
        const int colW = knobsArea.getWidth() / numKnobs;

        auto placeKnobCol = [&](juce::Slider& s, SilkscreenIcon& icon) {
            auto cell = knobsArea.removeFromLeft(colW).reduced(1, 0);
            icon.setBounds(cell.removeFromTop(juce::jmax(10, cell.getHeight() / 4)));
            const int sz = helpers::knobDiameter(s);
            s.setBounds(cell.withSizeKeepingCentre(sz, sz));
        };

        if (binding_.delay.has_value()) {
            placeKnobCol(delaySlider_, delayIcon_);
        }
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
    std::uint8_t liveStage_{ 0 };
    float liveProgress_{ 0.0f };
    float liveLevel_{ 0.0f };
    EnvelopeView envView_;
    juce::Slider delaySlider_, attackSlider_, holdSlider_, decaySlider_, sustainSlider_, releaseSlider_;
    SilkscreenIcon delayIcon_{ KnobIconType::EnvDelay };
    SilkscreenIcon attackIcon_{ KnobIconType::EnvAttack };
    SilkscreenIcon holdIcon_{ KnobIconType::EnvHold };
    SilkscreenIcon decayIcon_{ KnobIconType::EnvDecay };
    SilkscreenIcon sustainIcon_{ KnobIconType::EnvSustain };
    SilkscreenIcon releaseIcon_{ KnobIconType::EnvRelease };
};
} // namespace shield::ui