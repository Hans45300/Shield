#pragma once

#include "common/Math.h"
#include "modulation/ModulationTypes.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include "ui/components/HoverTooltipOverlay.h"
#include "ui/components/ModSourceBadge.h"
#include "ui/components/ModulationDragOverlay.h"
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class EnvelopeView : public juce::Component {
public:
    explicit EnvelopeView(params::ParameterStore& store) noexcept : store_(store) {
        setRepaintsOnMouseActivity(true);
    }

    std::function<void()> onParameterChanged;

    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        modulatedParams_ = snap.modulation.modulatedValues;
        liveStage_ = static_cast<std::uint8_t>(snap.modulation.env1Phase);
        liveLevel_ = snap.modulation.env1Value;
        if (hasModulation_ || liveStage_ > 0 || liveLevel_ > 0.001f) {
            repaint();
        }
    }

    void setModulationActive(bool active) noexcept {
        if (hasModulation_ != active) {
            hasModulation_ = active;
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

        const float atk = store_.getBaseValue(params::ParamId::Env1Attack);
        const float hld = store_.getBaseValue(params::ParamId::Env1Hold);
        const float dec = store_.getBaseValue(params::ParamId::Env1Decay);
        const float sus = store_.getBaseValue(params::ParamId::Env1Sustain);
        const float rel = store_.getBaseValue(params::ParamId::Env1Release);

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
            const float mAtk = modulatedParams_[static_cast<std::size_t>(params::ParamId::Env1Attack)];
            const float mHld = modulatedParams_[static_cast<std::size_t>(params::ParamId::Env1Hold)];
            const float mDec = modulatedParams_[static_cast<std::size_t>(params::ParamId::Env1Decay)];
            const float mSus = modulatedParams_[static_cast<std::size_t>(params::ParamId::Env1Sustain)];
            const float mRel = modulatedParams_[static_cast<std::size_t>(params::ParamId::Env1Release)];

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

        if (liveStage_ > 0 && liveLevel_ > 0.001f) {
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
        const int h = findHandleAt(e.position);
        if (h != hoveredHandle_) {
            hoveredHandle_ = h;
            setMouseCursor(h >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
            repaint();
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        dragHandle_ = findHandleAt(e.position);
        lastMousePos_ = e.position;
        repaint();
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        if (dragHandle_ < 0) {
            return;
        }
        const auto delta = e.position - lastMousePos_;
        lastMousePos_ = e.position;

        auto adjustTime = [&](params::ParamId id, float dx) {
            const auto& meta = store_.getMeta(id);
            const float cur = std::max(0.001f, store_.getBaseValue(id));
            const float next = juce::jlimit(meta.minValue, meta.maxValue, cur * std::exp2(dx * 0.03f) + dx * 0.002f);
            store_.setBaseValue(id, next);
        };

        if (dragHandle_ == 1) {
            adjustTime(params::ParamId::Env1Attack, delta.x);
        } else if (dragHandle_ == 2) {
            adjustTime(params::ParamId::Env1Hold, delta.x);
        } else if (dragHandle_ == 3) {
            adjustTime(params::ParamId::Env1Decay, delta.x);
            const float curSus = store_.getBaseValue(params::ParamId::Env1Sustain);
            const float plotH = std::max(10.0f, static_cast<float>(getHeight()) - 24.0f);
            store_.setBaseValue(params::ParamId::Env1Sustain, juce::jlimit(0.0f, 1.0f, curSus - (delta.y / plotH)));
        } else if (dragHandle_ == 5) {
            adjustTime(params::ParamId::Env1Release, delta.x);
        }

        if (onParameterChanged) {
            onParameterChanged();
        }
        repaint();
    }

    void mouseUp(const juce::MouseEvent&) override {
        dragHandle_ = -1;
        repaint();
    }

    void mouseDoubleClick(const juce::MouseEvent& e) override {
        const int h = findHandleAt(e.position);
        auto resetParam = [this](params::ParamId id) {
            store_.setBaseValue(id, store_.getMeta(id).defaultValue);
        };

        if (h == 1)      resetParam(params::ParamId::Env1Attack);
        else if (h == 2) resetParam(params::ParamId::Env1Hold);
        else if (h == 3) { resetParam(params::ParamId::Env1Decay); resetParam(params::ParamId::Env1Sustain); }
        else if (h == 5) resetParam(params::ParamId::Env1Release);
        else {
            resetParam(params::ParamId::Env1Attack);
            resetParam(params::ParamId::Env1Hold);
            resetParam(params::ParamId::Env1Decay);
            resetParam(params::ParamId::Env1Sustain);
            resetParam(params::ParamId::Env1Release);
        }

        if (onParameterChanged) {
            onParameterChanged();
        }
        repaint();
    }

private:
    static float timeToVisualWidth(float seconds, float maxSegW) noexcept {
        const float clamped = juce::jlimit(0.0f, 10.0f, seconds);
        const float norm = std::log1p(clamped * 6.0f) / std::log1p(60.0f);
        return norm * maxSegW;
    }

    static std::array<juce::Point<float>, 6> computeGeometry(juce::Rectangle<float> plot,
                                                             float atk, float hld, float dec, float sus, float rel) noexcept {
        const float segMaxW = plot.getWidth() * 0.21f;
        const float sustainPlateauW = plot.getWidth() * 0.16f;

        const float x0 = plot.getX();
        const float yBot = plot.getBottom();
        const float yTop = plot.getY();
        const float ySus = yBot - juce::jlimit(0.0f, 1.0f, sus) * plot.getHeight();

        const float x1 = x0 + timeToVisualWidth(atk, segMaxW);
        const float x2 = x1 + timeToVisualWidth(hld, segMaxW);
        const float x3 = x2 + timeToVisualWidth(dec, segMaxW);
        const float x4 = x3 + sustainPlateauW;
        const float x5 = x4 + timeToVisualWidth(rel, segMaxW);

        return {
            juce::Point<float>(x0, yBot),
            juce::Point<float>(x1, yTop),
            juce::Point<float>(x2, yTop),
            juce::Point<float>(x3, ySus),
            juce::Point<float>(x4, ySus),
            juce::Point<float>(x5, yBot)
        };
    }

    int findHandleAt(juce::Point<float> pos) const noexcept {
        const auto plot = getLocalBounds().toFloat().reduced(12.0f);
        const auto pts = computeGeometry(
            plot,
            store_.getBaseValue(params::ParamId::Env1Attack),
            store_.getBaseValue(params::ParamId::Env1Hold),
            store_.getBaseValue(params::ParamId::Env1Decay),
            store_.getBaseValue(params::ParamId::Env1Sustain),
            store_.getBaseValue(params::ParamId::Env1Release)
        );

        constexpr int kHandles[4] = { 1, 2, 3, 5 };
        for (int idx : kHandles) {
            if (pts[static_cast<std::size_t>(idx)].getDistanceFrom(pos) <= 9.0f) {
                return idx;
            }
        }
        return -1;
    }

    params::ParameterStore& store_;
    std::array<Sample, params::kNumParameters> modulatedParams_{};
    bool hasModulation_{ false };
    std::uint8_t liveStage_{ 0 };
    Sample liveLevel_{ 0.0f };
    int hoveredHandle_{ -1 };
    int dragHandle_{ -1 };
    juce::Point<float> lastMousePos_{};
};
class EnvelopePanel : public juce::Component {
public:
    EnvelopePanel(params::ParameterStore& store, ModulationDragOverlay& dragOverlay)
        : store_(store),
          dragBadge_(dragOverlay, mod::ModSource::Env1, "ENV 1"),
          envView_(store) {
        addAndMakeVisible(dragBadge_);

        envView_.onParameterChanged = [this] { syncFromStore(); };
        addAndMakeVisible(envView_);

        setupKnob(attackSlider_,  "A", params::ParamId::Env1Attack,  0.35);
        setupKnob(holdSlider_,    "H", params::ParamId::Env1Hold,    0.35);
        setupKnob(decaySlider_,   "D", params::ParamId::Env1Decay,   0.35);
        setupKnob(sustainSlider_, "S", params::ParamId::Env1Sustain, 1.0);
        setupKnob(releaseSlider_, "R", params::ParamId::Env1Release, 0.35);

        syncFromStore();
    }

    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        envView_.updateFromSnapshot(snap);
    }

    void syncFromStore() {
        attackSlider_.setValue(store_.getBaseValue(params::ParamId::Env1Attack), juce::dontSendNotification);
        holdSlider_.setValue(store_.getBaseValue(params::ParamId::Env1Hold), juce::dontSendNotification);
        decaySlider_.setValue(store_.getBaseValue(params::ParamId::Env1Decay), juce::dontSendNotification);
        sustainSlider_.setValue(store_.getBaseValue(params::ParamId::Env1Sustain), juce::dontSendNotification);
        releaseSlider_.setValue(store_.getBaseValue(params::ParamId::Env1Release), juce::dontSendNotification);
        envView_.repaint();
    }

    void refreshBadgeState(const mod::ModulationRoutingTable& table) noexcept {
        bool active = false;
        const std::size_t limit = table.highWaterMark();
        for (std::size_t i = 0; i < limit; ++i) {
            const auto s = table.getSlot(i);
            if (s.enabled && s.source == mod::ModSource::Env1) {
                active = true;
                break;
            }
        }
        dragBadge_.setHasActiveRoutes(active);
    }

    void refreshModulationState(const mod::ModulationRoutingTable& table) noexcept {
        const std::array<params::ParamId, 5> envTargets = {
            params::ParamId::Env1Attack,
            params::ParamId::Env1Hold,
            params::ParamId::Env1Decay,
            params::ParamId::Env1Sustain,
            params::ParamId::Env1Release
        };
        envView_.setModulationActive(table.isAnyTargetModulated(envTargets));
    }

    void updateModArcs(const std::array<Sample, params::kNumParameters>& modValues) {
        auto updateKnob = [&](juce::Slider& slider, params::ParamId id) {
            const float baseVal = store_.getBaseValue(id);
            const float modVal  = modValues[static_cast<std::size_t>(id)];
            const float normOffset = static_cast<float>(
                slider.valueToProportionOfLength(modVal) - slider.valueToProportionOfLength(baseVal));

            const float prevOffset = static_cast<float>(slider.getProperties().getWithDefault("modOffset", 0.0f));
            if (std::abs(normOffset - prevOffset) > 0.001f) {
                slider.getProperties().set("modOffset", normOffset);
                slider.repaint();
            }
        };

        updateKnob(attackSlider_,  params::ParamId::Env1Attack);
        updateKnob(holdSlider_,    params::ParamId::Env1Hold);
        updateKnob(decaySlider_,   params::ParamId::Env1Decay);
        updateKnob(sustainSlider_, params::ParamId::Env1Sustain);
        updateKnob(releaseSlider_, params::ParamId::Env1Release);
    }
    void registerModulationTargets(ModulationDragOverlay& dragOverlay) {
        dragOverlay.registerTarget(attackSlider_,  params::ParamId::Env1Attack);
        dragOverlay.registerTarget(holdSlider_,    params::ParamId::Env1Hold);
        dragOverlay.registerTarget(decaySlider_,   params::ParamId::Env1Decay);
        dragOverlay.registerTarget(sustainSlider_, params::ParamId::Env1Sustain);
        dragOverlay.registerTarget(releaseSlider_, params::ParamId::Env1Release);
    }

    void registerTooltips(HoverTooltipOverlay& overlay, std::function<juce::String(params::ParamId)> fmt) {
        auto reg = [&](juce::Component& comp, params::ParamId id, const juce::String& hint) {
            const auto& meta = store_.getMeta(id);
            overlay.registerControl(comp, ControlHelpInfo{
                .title = juce::String(meta.displayName.data(), meta.displayName.size()),
                .valueProvider = [fmt, id] { return fmt(id); },
                .actionsHint = hint
            });
        };

        overlay.registerControl(dragBadge_, ControlHelpInfo{
            .title = "Envelope 1 Modulation Source",
            .valueProvider = [] { return "Drag & Drop"; },
            .actionsHint = "Drag onto any knob or selector to modulate"
        });

        overlay.registerControl(envView_, ControlHelpInfo{
            .title = "Envelope 1 (AHDSR Curve)",
            .valueProvider = [fmt] {
                return "A: " + fmt(params::ParamId::Env1Attack) + " | H: " + fmt(params::ParamId::Env1Hold) + "\n"
                     + "D: " + fmt(params::ParamId::Env1Decay)  + " | S: " + fmt(params::ParamId::Env1Sustain) + "\n"
                     + "R: " + fmt(params::ParamId::Env1Release);
            },
            .actionsHint = "Drag Nodes: Shape Envelope | Double-click: Reset"
        });

        reg(attackSlider_,  params::ParamId::Env1Attack,  "Drag: Attack Time | Double-click: Reset");
        reg(holdSlider_,    params::ParamId::Env1Hold,    "Drag: Hold Time | Double-click: Reset");
        reg(decaySlider_,   params::ParamId::Env1Decay,   "Drag: Decay Time | Double-click: Reset");
        reg(sustainSlider_, params::ParamId::Env1Sustain, "Drag: Sustain Level | Double-click: Reset");
        reg(releaseSlider_, params::ParamId::Env1Release, "Drag: Release Time | Double-click: Reset");
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto b = getLocalBounds().toFloat();
        g.setColour(c.panelBg);
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(c.borderSubtle);
        g.drawRoundedRectangle(b, 8.0f, 1.0f);

        g.setColour(c.textMuted);
        g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
        g.drawText("AMP AHDSR", getWidth() - 95, 5, 85, 16, juce::Justification::centredRight);
    }

    void resized() override {
        const int pad = juce::jmax(4, getHeight() / 36);
        auto area = getLocalBounds().reduced(pad);

        const int headerH = juce::jmax(20, getHeight() / 10);
        auto headerArea = area.removeFromTop(headerH);
        dragBadge_.setBounds(headerArea.removeFromLeft(juce::jmax(68, headerH * 3)).reduced(0, 1));
        area.removeFromTop(pad);

        const int knobsH = juce::jmax(38, static_cast<int>(area.getHeight() * 0.28f));
        auto knobsArea = area.removeFromBottom(knobsH);
        const int colW = knobsArea.getWidth() / 5;

        auto placeKnobCol = [&](juce::Slider& s, juce::Label& lbl) {
            auto cell = knobsArea.removeFromLeft(colW).reduced(2, 0);
            lbl.setBounds(cell.removeFromTop(juce::jmax(12, cell.getHeight() / 4)));
            const int sz = juce::jmin(cell.getHeight(), cell.getWidth()) - 2;
            s.setBounds(cell.withSizeKeepingCentre(sz, sz));
        };

        placeKnobCol(attackSlider_,  attackLabel_);
        placeKnobCol(holdSlider_,    holdLabel_);
        placeKnobCol(decaySlider_,   decayLabel_);
        placeKnobCol(sustainSlider_, sustainLabel_);
        placeKnobCol(releaseSlider_, releaseLabel_);

        area.removeFromBottom(pad);
        envView_.setBounds(area);
    }

private:
    void setupKnob(juce::Slider& s, const juce::String& shortName, params::ParamId id, double skew) {
        const auto& meta = store_.getMeta(id);
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        s.setRange(meta.minValue, meta.maxValue, 0.0005);
        s.setDoubleClickReturnValue(true, meta.defaultValue);
        if (skew != 1.0) {
            s.setSkewFactor(skew);
        }
        s.onValueChange = [this, &s, id] {
            store_.setBaseValue(id, static_cast<float>(s.getValue()));
            envView_.repaint();
        };
        addAndMakeVisible(s);

        auto* lbl = getLabelFor(id);
        if (lbl != nullptr) {
            lbl->setText(shortName, juce::dontSendNotification);
            lbl->setJustificationType(juce::Justification::centred);
            lbl->setFont(juce::FontOptions(10.0f, juce::Font::bold));
            lbl->setColour(juce::Label::textColourId, theme::current().textMuted);
            addAndMakeVisible(*lbl);
        }
    }

    void lookAndFeelChanged() override {
        const auto col = theme::current().textMuted;
        attackLabel_.setColour(juce::Label::textColourId, col);
        holdLabel_.setColour(juce::Label::textColourId, col);
        decayLabel_.setColour(juce::Label::textColourId, col);
        sustainLabel_.setColour(juce::Label::textColourId, col);
        releaseLabel_.setColour(juce::Label::textColourId, col);
        repaint();
    }

    juce::Label* getLabelFor(params::ParamId id) noexcept {
        switch (id) {
            case params::ParamId::Env1Attack:  return &attackLabel_;
            case params::ParamId::Env1Hold:    return &holdLabel_;
            case params::ParamId::Env1Decay:   return &decayLabel_;
            case params::ParamId::Env1Sustain: return &sustainLabel_;
            case params::ParamId::Env1Release: return &releaseLabel_;
            default:                           return nullptr;
        }
    }

    params::ParameterStore& store_;
    ModSourceBadge dragBadge_;
    EnvelopeView envView_;

    juce::Slider attackSlider_, holdSlider_, decaySlider_, sustainSlider_, releaseSlider_;
    juce::Label attackLabel_, holdLabel_, decayLabel_, sustainLabel_, releaseLabel_;
};

} // namespace shield::ui
