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
    g.drawText(title, 32, 3, 89, juce::jmax(15, bounds.getHeight() / 6), juce::Justification::centredLeft);
}

inline void drawGainReductionMeter(juce::Graphics& g, juce::Rectangle<int> bounds, float gainReductionDb) {
    const auto& c = theme::current();
    const auto meter = juce::Rectangle<float>(8.0f,
                                               static_cast<float>(bounds.getHeight() - 7),
                                               static_cast<float>(juce::jmax(0, bounds.getWidth() - 16)),
                                               3.0f);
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
    FxTitleDragListener(juce::Component& owner, FxTitleDragCallbacks cb)
        : owner_(owner), cb_(std::move(cb)) {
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
    void mouseDrag(const juce::MouseEvent& e) override {
        if (dragging_ && cb_.onDragMove) cb_.onDragMove(e.getScreenX());
    }
    void mouseUp(const juce::MouseEvent&) override {
        if (dragging_) {
            dragging_ = false;
            if (cb_.onDragEnd) cb_.onDragEnd();
        }
    }

private:
    bool isInTitleZone(juce::Point<int> pt) const noexcept {
        const int headerH = juce::jmax(16, owner_.getHeight() / 6);
        return pt.y >= 0 && pt.y <= headerH + 2 && pt.x >= 30 && pt.x <= juce::jmin(115, owner_.getWidth() - 62);
    }
    juce::Component& owner_;
    FxTitleDragCallbacks cb_;
    bool dragging_{ false };
};

inline void layoutHeaderAndKnobs(juce::Rectangle<int> localBounds, IconToggleButton& powerBtn,
                                 juce::Component* modeComp, int modeWidth,
                                 std::initializer_list<std::pair<juce::Slider*, SilkscreenIcon*>> knobs,
                                 int bottomReservedHeight = 0) {
    const int pad = juce::jmax(3, localBounds.getHeight() / 28);
    auto area = localBounds.reduced(pad);
    const int headerH = juce::jmax(16, localBounds.getHeight() / 6);
    auto header = area.removeFromTop(headerH);
    powerBtn.setBounds(header.removeFromLeft(headerH).reduced(1));
    if (modeComp != nullptr) {
        modeComp->setBounds(header.removeFromRight(juce::jmin(header.getWidth() - 45, modeWidth)));
    }
    area.removeFromTop(pad);
    if (bottomReservedHeight > 0) area.removeFromBottom(bottomReservedHeight);

    const int n = static_cast<int>(knobs.size());
    if (n == 0) return;
    const int colW = area.getWidth() / n;
    for (auto [slider, icon] : knobs) {
        auto col = area.removeFromLeft(colW).reduced(1, 0);
        icon->setBounds(col.removeFromTop(juce::jmax(10, col.getHeight() / 4)));
        const int sz = helpers::knobDiameter(*slider, true);
        slider->setBounds(col.withSizeKeepingCentre(sz, sz));
    }

    struct FxTitleDragCallbacks {
        std::function<void(int screenX)> onDragStart;
        std::function<void(int screenX)> onDragMove;
        std::function<void()> onDragEnd;
    };

    class FxTitleDragListener final : public juce::MouseListener {
    public:
        FxTitleDragListener(juce::Component& owner, FxTitleDragCallbacks cb)
            : owner_(owner), cb_(std::move(cb)) {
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
        void mouseDrag(const juce::MouseEvent& e) override {
            if (dragging_ && cb_.onDragMove) cb_.onDragMove(e.getScreenX());
        }
        void mouseUp(const juce::MouseEvent&) override {
            if (dragging_) {
                dragging_ = false;
                if (cb_.onDragEnd) cb_.onDragEnd();
            }
        }

    private:
        bool isInTitleZone(juce::Point<int> pt) const noexcept {
            const int headerH = juce::jmax(16, owner_.getHeight() / 6);
            return pt.y >= 0 && pt.y <= headerH + 2 && pt.x >= 24 && pt.x <= juce::jmin(115, owner_.getWidth() - 62);
        }
        juce::Component& owner_;
        FxTitleDragCallbacks cb_;
        bool dragging_{ false };
    };
}
} // namespace fx_detail
class DistortionPanel : public juce::Component {
public:
    explicit DistortionPanel(params::ParameterStore& store)
        : store_(store), modeBar_(store, params::ParamId::FxDistMode, buildModes()) {
        powerBtn_.onToggleChanged = [this](bool on) { store_.commitBaseValueFromUi(params::ParamId::FxDistEnabled, on ? 1.0f : 0.0f); repaint(); };
        addAndMakeVisible(powerBtn_);
        addAndMakeVisible(modeBar_);
        helpers::setupKnob(*this, store_, driveSlider_, driveIcon_, params::ParamId::FxDistDrive);
        helpers::setupKnob(*this, store_, toneSlider_,  toneIcon_,  params::ParamId::FxDistTone, { .isLog = true });
        helpers::setupKnob(*this, store_, mixSlider_,   mixIcon_,   params::ParamId::FxDistMix);
        syncFromStore();
    }

    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        modeBar_.updateModulatedIndex(static_cast<int>(snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::FxDistMode)]));
    }
    void syncFromStore() {
        powerBtn_.setToggleState(store_.getBaseValue(params::ParamId::FxDistEnabled) >= 0.5f, juce::dontSendNotification);
        modeBar_.repaint();
        helpers::syncSliderFromStore(store_, driveSlider_, params::ParamId::FxDistDrive);
        helpers::syncSliderFromStore(store_, toneSlider_,  params::ParamId::FxDistTone);
        helpers::syncSliderFromStore(store_, mixSlider_,   params::ParamId::FxDistMix);
        repaint();
    }
    void updateModArcs(const std::array<Sample, params::kNumParameters>& m) {
        helpers::updateSliderModArc(store_, driveSlider_, params::ParamId::FxDistDrive, m);
        helpers::updateSliderModArc(store_, toneSlider_,  params::ParamId::FxDistTone,  m);
        helpers::updateSliderModArc(store_, mixSlider_,   params::ParamId::FxDistMix,   m);
    }
    void registerModulationTargets(ModulationDragOverlay& o) {
        o.registerTarget(powerBtn_, params::ParamId::FxDistEnabled); o.registerTarget(modeBar_, params::ParamId::FxDistMode);
        o.registerTarget(driveSlider_, params::ParamId::FxDistDrive); o.registerTarget(toneSlider_, params::ParamId::FxDistTone);
        o.registerTarget(mixSlider_, params::ParamId::FxDistMix);
    }
    void registerTooltips(HoverTooltipOverlay& o, std::function<juce::String(params::ParamId)> fmt) {
        helpers::registerSliderTooltip(store_, o, powerBtn_, params::ParamId::FxDistEnabled, fmt, "Click: Toggle Distortion");
        o.registerControl(modeBar_, { "Distortion Mode", [this] { return modeBar_.getHoveredOrSelectedName(); }, "Click: Tube / Tape / Diode / Hard Clip / Wavefold / Bitcrush / Fuzz / Rectify" });
        helpers::registerSliderTooltip(store_, o, driveSlider_, params::ParamId::FxDistDrive, fmt, "Drag: Drive Amount");
        helpers::registerSliderTooltip(store_, o, toneSlider_,  params::ParamId::FxDistTone,  fmt, "Drag: Post Low-Pass Tone");
        helpers::registerSliderTooltip(store_, o, mixSlider_,   params::ParamId::FxDistMix,   fmt, "Drag: Dry/Wet Mix");
    }
    void paint(juce::Graphics& g) override { fx_detail::drawPanelFrame(g, getLocalBounds(), "DISTORT", powerBtn_.getToggleState()); }
    void resized() override {
        fx_detail::layoutHeaderAndKnobs(getLocalBounds(), powerBtn_, &modeBar_, 118,
            { { &driveSlider_, &driveIcon_ }, { &toneSlider_, &toneIcon_ }, { &mixSlider_, &mixIcon_ } });
    }
private:
    static std::vector<IconChoiceItem> buildModes() {
        juce::Path tube;  tube.startNewSubPath(0.1f, 0.8f);  tube.quadraticTo(0.45f, 0.2f, 0.9f, 0.2f);
        juce::Path tape;  tape.startNewSubPath(0.1f, 0.82f); tape.cubicTo(0.35f, 0.72f, 0.55f, 0.25f, 0.9f, 0.22f);
        juce::Path diode; diode.startNewSubPath(0.1f, 0.85f); diode.lineTo(0.45f, 0.55f); diode.quadraticTo(0.6f, 0.25f, 0.9f, 0.25f);
        juce::Path hard;  hard.startNewSubPath(0.1f, 0.8f);  hard.lineTo(0.35f, 0.2f);  hard.lineTo(0.9f, 0.2f);
        juce::Path crush; crush.startNewSubPath(0.1f, 0.8f); crush.lineTo(0.35f, 0.2f); crush.lineTo(0.35f, 0.6f); crush.lineTo(0.75f, 0.6f); crush.lineTo(0.75f, 0.2f);
        return { { "Tube Saturation",  std::move(tube),  false },
                { "Tape Saturation",  std::move(tape),  false },
                { "Diode Asymmetric", std::move(diode), false },
                { "Hard Clip",        std::move(hard),  false },
                { "Wavefold",         ShieldIconFactory::createIconPath(KnobIconType::Fold),    false },
                { "Bitcrush",         std::move(crush), false },
                { "Fuzz",             ShieldIconFactory::createIconPath(KnobIconType::Fuzz),    false },
                { "Rectify",          ShieldIconFactory::createIconPath(KnobIconType::Rectify), false } };
    }

    params::ParameterStore& store_;
    IconToggleButton powerBtn_{ KnobIconType::Drive };
    IconChoiceBar modeBar_;
    juce::Slider driveSlider_, toneSlider_, mixSlider_;
    SilkscreenIcon driveIcon_{ KnobIconType::Drive }, toneIcon_{ KnobIconType::Cutoff }, mixIcon_{ KnobIconType::Level };
};
class ChorusPanel : public juce::Component {
public:
    explicit ChorusPanel(params::ParameterStore& store)
        : store_(store), modeBar_(store, params::ParamId::FxChorusMode, buildModes()) {
        powerBtn_.onToggleChanged = [this](bool on) { store_.commitBaseValueFromUi(params::ParamId::FxChorusEnabled, on ? 1.0f : 0.0f); repaint(); };
        addAndMakeVisible(powerBtn_);
        addAndMakeVisible(modeBar_);
        helpers::setupKnob(*this, store_, rateSlider_,  rateIcon_,  params::ParamId::FxChorusRate,     { .isLog = true });
        helpers::setupKnob(*this, store_, depthSlider_, depthIcon_, params::ParamId::FxChorusDepth);
        helpers::setupKnob(*this, store_, fbSlider_,    fbIcon_,    params::ParamId::FxChorusFeedback, { .bipolar = true });
        helpers::setupKnob(*this, store_, mixSlider_,   mixIcon_,   params::ParamId::FxChorusMix);
        syncFromStore();
    }
    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        modeBar_.updateModulatedIndex(static_cast<int>(snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::FxChorusMode)]));
    }
    void syncFromStore() {
        powerBtn_.setToggleState(store_.getBaseValue(params::ParamId::FxChorusEnabled) >= 0.5f, juce::dontSendNotification);
        modeBar_.repaint();
        helpers::syncSliderFromStore(store_, rateSlider_,  params::ParamId::FxChorusRate);
        helpers::syncSliderFromStore(store_, depthSlider_, params::ParamId::FxChorusDepth);
        helpers::syncSliderFromStore(store_, fbSlider_,    params::ParamId::FxChorusFeedback);
        helpers::syncSliderFromStore(store_, mixSlider_,   params::ParamId::FxChorusMix);
        repaint();
    }
    void updateModArcs(const std::array<Sample, params::kNumParameters>& m) {
        helpers::updateSliderModArc(store_, rateSlider_,  params::ParamId::FxChorusRate,     m);
        helpers::updateSliderModArc(store_, depthSlider_, params::ParamId::FxChorusDepth,    m);
        helpers::updateSliderModArc(store_, fbSlider_,    params::ParamId::FxChorusFeedback, m);
        helpers::updateSliderModArc(store_, mixSlider_,   params::ParamId::FxChorusMix,      m);
    }
    void registerModulationTargets(ModulationDragOverlay& o) {
        o.registerTarget(powerBtn_, params::ParamId::FxChorusEnabled); o.registerTarget(modeBar_, params::ParamId::FxChorusMode);
        o.registerTarget(rateSlider_, params::ParamId::FxChorusRate); o.registerTarget(depthSlider_, params::ParamId::FxChorusDepth);
        o.registerTarget(fbSlider_, params::ParamId::FxChorusFeedback); o.registerTarget(mixSlider_, params::ParamId::FxChorusMix);
    }
    void registerTooltips(HoverTooltipOverlay& o, std::function<juce::String(params::ParamId)> fmt) {
        helpers::registerSliderTooltip(store_, o, powerBtn_, params::ParamId::FxChorusEnabled, fmt, "Click: Toggle Chorus");
        o.registerControl(modeBar_, { "Chorus Mode", [this] { return modeBar_.getHoveredOrSelectedName(); }, "Click: 2-Voice / Ensemble / Flanger / Phaser / Dimension / Vibrato / BBD Vintage" });
        helpers::registerSliderTooltip(store_, o, rateSlider_,  params::ParamId::FxChorusRate,     fmt, "Drag: LFO Rate");
        helpers::registerSliderTooltip(store_, o, depthSlider_, params::ParamId::FxChorusDepth,    fmt, "Drag: Modulation Depth");
        helpers::registerSliderTooltip(store_, o, fbSlider_,    params::ParamId::FxChorusFeedback, fmt, "Drag: Feedback (+/-)");
        helpers::registerSliderTooltip(store_, o, mixSlider_,   params::ParamId::FxChorusMix,      fmt, "Drag: Dry/Wet Mix");
    }
    void paint(juce::Graphics& g) override { fx_detail::drawPanelFrame(g, getLocalBounds(), "CHORUS", powerBtn_.getToggleState()); }
    void resized() override {
        fx_detail::layoutHeaderAndKnobs(getLocalBounds(), powerBtn_, &modeBar_, 108,
            { { &rateSlider_, &rateIcon_ }, { &depthSlider_, &depthIcon_ }, { &fbSlider_, &fbIcon_ }, { &mixSlider_, &mixIcon_ } });
    }
private:
    static std::vector<IconChoiceItem> buildModes() {
    return { { "Classic 2-Voice",  ShieldIconFactory::createIconPath(KnobIconType::UnisonDetune), true },
             { "Ensemble 4-Voice", ShieldIconFactory::createIconPath(KnobIconType::UnisonVoices), true },
             { "Flanger",          ShieldIconFactory::createIconPath(KnobIconType::Phase),        true },
             { "Phaser 6-Stage",   ShieldIconFactory::createIconPath(KnobIconType::Resonance),    true },
             { "Dimension Widener",ShieldIconFactory::createIconPath(KnobIconType::Width),        true },
             { "Vibrato",          ShieldIconFactory::createIconPath(KnobIconType::Bend),         true },
             { "BBD Vintage",      ShieldIconFactory::createIconPath(KnobIconType::BbdVintage),   true } };
    }
    params::ParameterStore& store_;
    IconToggleButton powerBtn_{ KnobIconType::UnisonDetune };
    IconChoiceBar modeBar_;
    juce::Slider rateSlider_, depthSlider_, fbSlider_, mixSlider_;
    SilkscreenIcon rateIcon_{ KnobIconType::Stretch }, depthIcon_{ KnobIconType::Fold },
                   fbIcon_{ KnobIconType::Resonance }, mixIcon_{ KnobIconType::Level };
};
class DelayPanel : public juce::Component {
public:
    explicit DelayPanel(params::ParameterStore& store)
        : store_(store), modeBar_(store, params::ParamId::FxDelayMode, buildModes()) {
        powerBtn_.onToggleChanged = [this](bool on) { store_.commitBaseValueFromUi(params::ParamId::FxDelayEnabled, on ? 1.0f : 0.0f); repaint(); };
        syncBtn_.onToggleChanged  = [this](bool on) { store_.commitBaseValueFromUi(params::ParamId::FxDelaySync, on ? 1.0f : 0.0f); updateTimeVisibility(); };
        addAndMakeVisible(powerBtn_);
        addAndMakeVisible(syncBtn_);
        addAndMakeVisible(modeBar_);
        helpers::setupKnob(*this, store_, timeSlider_, timeIcon_, params::ParamId::FxDelayTimeMs,   { .isLog = true });
        helpers::setupKnob(*this, store_, divSlider_,  divIcon_,  params::ParamId::FxDelayDivision, { .interval = 1.0 });
        helpers::setupKnob(*this, store_, fbSlider_,   fbIcon_,   params::ParamId::FxDelayFeedback);
        helpers::setupKnob(*this, store_, toneSlider_, toneIcon_, params::ParamId::FxDelayTone,     { .isLog = true });
        helpers::setupKnob(*this, store_, mixSlider_,  mixIcon_,  params::ParamId::FxDelayMix);
        syncFromStore();
    }
    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        modeBar_.updateModulatedIndex(static_cast<int>(snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::FxDelayMode)]));
    }
    void syncFromStore() {
        powerBtn_.setToggleState(store_.getBaseValue(params::ParamId::FxDelayEnabled) >= 0.5f, juce::dontSendNotification);
        syncBtn_.setToggleState(store_.getBaseValue(params::ParamId::FxDelaySync) >= 0.5f, juce::dontSendNotification);
        modeBar_.repaint();
        helpers::syncSliderFromStore(store_, timeSlider_, params::ParamId::FxDelayTimeMs);
        helpers::syncSliderFromStore(store_, divSlider_,  params::ParamId::FxDelayDivision);
        helpers::syncSliderFromStore(store_, fbSlider_,   params::ParamId::FxDelayFeedback);
        helpers::syncSliderFromStore(store_, toneSlider_, params::ParamId::FxDelayTone);
        helpers::syncSliderFromStore(store_, mixSlider_,  params::ParamId::FxDelayMix);
        updateTimeVisibility();
        repaint();
    }
    void updateModArcs(const std::array<Sample, params::kNumParameters>& m) {
        helpers::updateSliderModArc(store_, timeSlider_, params::ParamId::FxDelayTimeMs,   m);
        helpers::updateSliderModArc(store_, divSlider_,  params::ParamId::FxDelayDivision, m);
        helpers::updateSliderModArc(store_, fbSlider_,   params::ParamId::FxDelayFeedback, m);
        helpers::updateSliderModArc(store_, toneSlider_, params::ParamId::FxDelayTone,     m);
        helpers::updateSliderModArc(store_, mixSlider_,  params::ParamId::FxDelayMix,      m);
    }
    void registerModulationTargets(ModulationDragOverlay& o) {
        o.registerTarget(powerBtn_, params::ParamId::FxDelayEnabled); o.registerTarget(syncBtn_, params::ParamId::FxDelaySync);
        o.registerTarget(modeBar_, params::ParamId::FxDelayMode);     o.registerTarget(timeSlider_, params::ParamId::FxDelayTimeMs);
        o.registerTarget(divSlider_, params::ParamId::FxDelayDivision); o.registerTarget(fbSlider_, params::ParamId::FxDelayFeedback);
        o.registerTarget(toneSlider_, params::ParamId::FxDelayTone);  o.registerTarget(mixSlider_, params::ParamId::FxDelayMix);
    }
    void registerTooltips(HoverTooltipOverlay& o, std::function<juce::String(params::ParamId)> fmt) {
        helpers::registerSliderTooltip(store_, o, powerBtn_, params::ParamId::FxDelayEnabled, fmt, "Click: Toggle Delay");
        helpers::registerSliderTooltip(store_, o, syncBtn_,  params::ParamId::FxDelaySync,    fmt, "Click: Toggle Free ms / DAW Tempo Sync");
        o.registerControl(modeBar_, { "Delay Mode", [this] { return modeBar_.getHoveredOrSelectedName(); }, "Click: Stereo / Ping-Pong / Tape / Dual 3:4 / Golden Ratio / Diffusion" });
        helpers::registerSliderTooltip(store_, o, timeSlider_, params::ParamId::FxDelayTimeMs,   fmt, "Drag: Delay Time (ms)");
        helpers::registerSliderTooltip(store_, o, divSlider_,  params::ParamId::FxDelayDivision, fmt, "Drag: Beat Division (1/1 .. 1/32)");
        helpers::registerSliderTooltip(store_, o, fbSlider_,   params::ParamId::FxDelayFeedback, fmt, "Drag: Feedback");
        helpers::registerSliderTooltip(store_, o, toneSlider_, params::ParamId::FxDelayTone,     fmt, "Drag: Feedback Low-Pass Damping");
        helpers::registerSliderTooltip(store_, o, mixSlider_,  params::ParamId::FxDelayMix,      fmt, "Drag: Dry/Wet Mix");
    }
    void paint(juce::Graphics& g) override { fx_detail::drawPanelFrame(g, getLocalBounds(), "DELAY", powerBtn_.getToggleState()); }
    void resized() override {
        fx_detail::layoutHeaderAndKnobs(getLocalBounds(), powerBtn_, &modeBar_, 100,
            { { &divSlider_, &divIcon_ }, { &fbSlider_, &fbIcon_ }, { &toneSlider_, &toneIcon_ }, { &mixSlider_, &mixIcon_ } });
        timeSlider_.setBounds(divSlider_.getBounds());
        timeIcon_.setBounds(divIcon_.getBounds());
        const int h = juce::jmax(16, getHeight() / 6);
        syncBtn_.setBounds(modeBar_.getX() - h - 3, modeBar_.getY(), h, h);
    }
private:
    void updateTimeVisibility() {
        const bool sync = syncBtn_.getToggleState();
        divSlider_.setVisible(sync);  divIcon_.setVisible(sync);
        timeSlider_.setVisible(!sync); timeIcon_.setVisible(!sync);
    }
    static std::vector<IconChoiceItem> buildModes() {
        return { { "Stereo Delay",       ShieldIconFactory::createIconPath(KnobIconType::Width),     true },
                { "Ping-Pong Delay",    ShieldIconFactory::createIconPath(KnobIconType::Pan),       true },
                { "Tape (Wow/Flutter)", ShieldIconFactory::createIconPath(KnobIconType::Slew),      true },
                { "Dual 3:4 Polyrhythm",ShieldIconFactory::createIconPath(KnobIconType::Skew),      true },
                { "Golden Ratio Ambient",ShieldIconFactory::createIconPath(KnobIconType::Stretch),  true },
                { "Diffusion Cloud",    ShieldIconFactory::createIconPath(KnobIconType::Diffusion), true } };
    }
    params::ParameterStore& store_;
    IconToggleButton powerBtn_{ KnobIconType::EnvDelay }, syncBtn_{ KnobIconType::Stretch };
    IconChoiceBar modeBar_;
    juce::Slider timeSlider_, divSlider_, fbSlider_, toneSlider_, mixSlider_;
    SilkscreenIcon timeIcon_{ KnobIconType::EnvDelay }, divIcon_{ KnobIconType::Stretch },
                   fbIcon_{ KnobIconType::Resonance }, toneIcon_{ KnobIconType::Cutoff }, mixIcon_{ KnobIconType::Level };
};
class ReverbPanel : public juce::Component {
public:
    explicit ReverbPanel(params::ParameterStore& store)
        : store_(store), modeBar_(store, params::ParamId::FxReverbMode, buildModes()) {
        powerBtn_.onToggleChanged = [this](bool on) { store_.commitBaseValueFromUi(params::ParamId::FxReverbEnabled, on ? 1.0f : 0.0f); repaint(); };
        addAndMakeVisible(powerBtn_);
        addAndMakeVisible(modeBar_);
        helpers::setupKnob(*this, store_, sizeSlider_,  sizeIcon_,  params::ParamId::FxReverbSize);
        helpers::setupKnob(*this, store_, preSlider_,   preIcon_,   params::ParamId::FxReverbPreDelay);
        helpers::setupKnob(*this, store_, dampSlider_,  dampIcon_,  params::ParamId::FxReverbDamping);
        helpers::setupKnob(*this, store_, widthSlider_, widthIcon_, params::ParamId::FxReverbWidth);
        helpers::setupKnob(*this, store_, mixSlider_,   mixIcon_,   params::ParamId::FxReverbMix);
        syncFromStore();
    }
    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        modeBar_.updateModulatedIndex(static_cast<int>(snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::FxReverbMode)]));
    }
    void syncFromStore() {
        powerBtn_.setToggleState(store_.getBaseValue(params::ParamId::FxReverbEnabled) >= 0.5f, juce::dontSendNotification);
        modeBar_.repaint();
        helpers::syncSliderFromStore(store_, sizeSlider_,  params::ParamId::FxReverbSize);
        helpers::syncSliderFromStore(store_, preSlider_,   params::ParamId::FxReverbPreDelay);
        helpers::syncSliderFromStore(store_, dampSlider_,  params::ParamId::FxReverbDamping);
        helpers::syncSliderFromStore(store_, widthSlider_, params::ParamId::FxReverbWidth);
        helpers::syncSliderFromStore(store_, mixSlider_,   params::ParamId::FxReverbMix);
        repaint();
    }
    void updateModArcs(const std::array<Sample, params::kNumParameters>& m) {
        helpers::updateSliderModArc(store_, sizeSlider_,  params::ParamId::FxReverbSize,     m);
        helpers::updateSliderModArc(store_, preSlider_,   params::ParamId::FxReverbPreDelay, m);
        helpers::updateSliderModArc(store_, dampSlider_,  params::ParamId::FxReverbDamping,  m);
        helpers::updateSliderModArc(store_, widthSlider_, params::ParamId::FxReverbWidth,    m);
        helpers::updateSliderModArc(store_, mixSlider_,   params::ParamId::FxReverbMix,      m);
    }
    void registerModulationTargets(ModulationDragOverlay& o) {
        o.registerTarget(powerBtn_, params::ParamId::FxReverbEnabled); o.registerTarget(modeBar_, params::ParamId::FxReverbMode);
        o.registerTarget(sizeSlider_, params::ParamId::FxReverbSize);  o.registerTarget(preSlider_, params::ParamId::FxReverbPreDelay);
        o.registerTarget(dampSlider_, params::ParamId::FxReverbDamping); o.registerTarget(widthSlider_, params::ParamId::FxReverbWidth);
        o.registerTarget(mixSlider_, params::ParamId::FxReverbMix);
    }
    void registerTooltips(HoverTooltipOverlay& o, std::function<juce::String(params::ParamId)> fmt) {
        helpers::registerSliderTooltip(store_, o, powerBtn_, params::ParamId::FxReverbEnabled, fmt, "Click: Toggle FDN Reverb");
        o.registerControl(modeBar_, { "Reverb Mode", [this] { return modeBar_.getHoveredOrSelectedName(); }, "Click: Hall / Plate / Shimmer / Freeze / Cathedral / Bloom" });
        helpers::registerSliderTooltip(store_, o, sizeSlider_,  params::ParamId::FxReverbSize,     fmt, "Drag: Room Size / Decay");
        helpers::registerSliderTooltip(store_, o, preSlider_,   params::ParamId::FxReverbPreDelay, fmt, "Drag: Pre-Delay");
        helpers::registerSliderTooltip(store_, o, dampSlider_,  params::ParamId::FxReverbDamping,  fmt, "Drag: High-Frequency Damping");
        helpers::registerSliderTooltip(store_, o, widthSlider_, params::ParamId::FxReverbWidth,    fmt, "Drag: Stereo Spread");
        helpers::registerSliderTooltip(store_, o, mixSlider_,   params::ParamId::FxReverbMix,      fmt, "Drag: Dry/Wet Mix");
    }
    void paint(juce::Graphics& g) override { fx_detail::drawPanelFrame(g, getLocalBounds(), "REVERB", powerBtn_.getToggleState()); }
    void resized() override {
        fx_detail::layoutHeaderAndKnobs(getLocalBounds(), powerBtn_, &modeBar_, 108,
            { { &sizeSlider_, &sizeIcon_ }, { &preSlider_, &preIcon_ }, { &dampSlider_, &dampIcon_ },
              { &widthSlider_, &widthIcon_ }, { &mixSlider_, &mixIcon_ } });
    }
private:
    static std::vector<IconChoiceItem> buildModes() {
        return { { "Hall",      ShieldIconFactory::createIconPath(KnobIconType::Width),        true },
                 { "Plate",     ShieldIconFactory::createIconPath(KnobIconType::Stretch),      true },
                 { "Shimmer",   ShieldIconFactory::createIconPath(KnobIconType::UnisonVoices), true },
                 { "Freeze",    ShieldIconFactory::createIconPath(KnobIconType::EnvHold),      true },
                 { "Cathedral", ShieldIconFactory::createIconPath(KnobIconType::Cathedral),    true },
                 { "Bloom",     ShieldIconFactory::createIconPath(KnobIconType::Bloom),        true } };
    }
    params::ParameterStore& store_;
    IconToggleButton powerBtn_{ KnobIconType::Width };
    IconChoiceBar modeBar_;
    juce::Slider sizeSlider_, preSlider_, dampSlider_, widthSlider_, mixSlider_;
    SilkscreenIcon sizeIcon_{ KnobIconType::EnvRelease }, preIcon_{ KnobIconType::EnvDelay },
                   dampIcon_{ KnobIconType::Cutoff }, widthIcon_{ KnobIconType::Width }, mixIcon_{ KnobIconType::Level };
};

class BusCompressorPanel : public juce::Component {
public:
    explicit BusCompressorPanel(params::ParameterStore& store)
        : store_(store), modeBar_(store, params::ParamId::FxCompMode, buildModes()) {
        powerBtn_.onToggleChanged = [this](bool on) { store_.commitBaseValueFromUi(params::ParamId::FxCompEnabled, on ? 1.0f : 0.0f); repaint(); };
        addAndMakeVisible(powerBtn_);
        addAndMakeVisible(modeBar_);
        helpers::setupKnob(*this, store_, threshSlider_, threshIcon_, params::ParamId::FxCompThreshold);
        helpers::setupKnob(*this, store_, ratioSlider_,  ratioIcon_,  params::ParamId::FxCompRatio);
        helpers::setupKnob(*this, store_, makeupSlider_, makeupIcon_, params::ParamId::FxCompMakeup);
        helpers::setupKnob(*this, store_, mixSlider_,    mixIcon_,    params::ParamId::FxCompMix);
        syncFromStore();
    }
    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        modeBar_.updateModulatedIndex(static_cast<int>(snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::FxCompMode)]));
        if (std::abs(snap.waveform.compGainReductionDb - grDb_) > 0.05f) {
            grDb_ = snap.waveform.compGainReductionDb;
            repaint();
        }
    }
    void syncFromStore() {
        powerBtn_.setToggleState(store_.getBaseValue(params::ParamId::FxCompEnabled) >= 0.5f, juce::dontSendNotification);
        modeBar_.repaint();
        helpers::syncSliderFromStore(store_, threshSlider_, params::ParamId::FxCompThreshold);
        helpers::syncSliderFromStore(store_, ratioSlider_,  params::ParamId::FxCompRatio);
        helpers::syncSliderFromStore(store_, makeupSlider_, params::ParamId::FxCompMakeup);
        helpers::syncSliderFromStore(store_, mixSlider_,    params::ParamId::FxCompMix);
        repaint();
    }
    void updateModArcs(const std::array<Sample, params::kNumParameters>& m) {
        helpers::updateSliderModArc(store_, threshSlider_, params::ParamId::FxCompThreshold, m);
        helpers::updateSliderModArc(store_, ratioSlider_,  params::ParamId::FxCompRatio,     m);
        helpers::updateSliderModArc(store_, makeupSlider_, params::ParamId::FxCompMakeup,    m);
        helpers::updateSliderModArc(store_, mixSlider_,    params::ParamId::FxCompMix,       m);
    }
    void registerModulationTargets(ModulationDragOverlay& o) {
        o.registerTarget(powerBtn_, params::ParamId::FxCompEnabled); o.registerTarget(modeBar_, params::ParamId::FxCompMode);
        o.registerTarget(threshSlider_, params::ParamId::FxCompThreshold); o.registerTarget(ratioSlider_, params::ParamId::FxCompRatio);
        o.registerTarget(makeupSlider_, params::ParamId::FxCompMakeup); o.registerTarget(mixSlider_, params::ParamId::FxCompMix);
    }
    void registerTooltips(HoverTooltipOverlay& o, std::function<juce::String(params::ParamId)> fmt) {
        helpers::registerSliderTooltip(store_, o, powerBtn_, params::ParamId::FxCompEnabled, fmt, "Click: Toggle Bus Compressor");
        o.registerControl(modeBar_, { "Compressor Mode", [this] { return modeBar_.getHoveredOrSelectedName(); }, "Click: VCA Glue / Opto Smooth / Console Color / Punch FET" });
        helpers::registerSliderTooltip(store_, o, threshSlider_, params::ParamId::FxCompThreshold, fmt, "Drag: Threshold (dB)");
        helpers::registerSliderTooltip(store_, o, ratioSlider_,  params::ParamId::FxCompRatio,     fmt, "Drag: Compression Ratio");
        helpers::registerSliderTooltip(store_, o, makeupSlider_, params::ParamId::FxCompMakeup,    fmt, "Drag: Makeup Gain (dB)");
        helpers::registerSliderTooltip(store_, o, mixSlider_,    params::ParamId::FxCompMix,       fmt, "Drag: Parallel Dry/Wet Mix");
    }
    void paint(juce::Graphics& g) override {
        fx_detail::drawPanelFrame(g, getLocalBounds(), "COMP", powerBtn_.getToggleState());
        fx_detail::drawGainReductionMeter(g, getLocalBounds(), grDb_);
    }
    void resized() override {
        fx_detail::layoutHeaderAndKnobs(getLocalBounds(), powerBtn_, &modeBar_, 74,
            { { &threshSlider_, &threshIcon_ }, { &ratioSlider_, &ratioIcon_ },
            { &makeupSlider_, &makeupIcon_ }, { &mixSlider_, &mixIcon_ } }, 10);
    }
private:
    static std::vector<IconChoiceItem> buildModes() {
        return { { "VCA Glue",      ShieldIconFactory::createIconPath(KnobIconType::Fold),     true },
                { "Opto Smooth",   ShieldIconFactory::createIconPath(KnobIconType::Slew),     true },
                { "Console Color", ShieldIconFactory::createIconPath(KnobIconType::Drive),    true },
                { "Punch FET",     ShieldIconFactory::createIconPath(KnobIconType::PunchFet), true } };
    }
    params::ParameterStore& store_;
    IconToggleButton powerBtn_{ KnobIconType::Fold };
    IconChoiceBar modeBar_;
    juce::Slider threshSlider_, ratioSlider_, makeupSlider_, mixSlider_;
    SilkscreenIcon threshIcon_{ KnobIconType::Bend }, ratioIcon_{ KnobIconType::Resonance },
                   makeupIcon_{ KnobIconType::Drive }, mixIcon_{ KnobIconType::Level };
    float grDb_{ 0.0f };
};

class LimiterPanel : public juce::Component {
public:
    explicit LimiterPanel(params::ParameterStore& store)
        : store_(store), modeBar_(store, params::ParamId::FxLimiterMode, buildModes()) {
        powerBtn_.onToggleChanged = [this](bool on) { store_.commitBaseValueFromUi(params::ParamId::FxLimiterEnabled, on ? 1.0f : 0.0f); repaint(); };
        addAndMakeVisible(powerBtn_);
        addAndMakeVisible(modeBar_);
        helpers::setupKnob(*this, store_, threshSlider_, threshIcon_, params::ParamId::FxLimiterThreshold);
        helpers::setupKnob(*this, store_, ceilSlider_,   ceilIcon_,   params::ParamId::FxLimiterCeiling);
        helpers::setupKnob(*this, store_, relSlider_,    relIcon_,    params::ParamId::FxLimiterRelease, { .isLog = true });
        syncFromStore();
    }
    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        modeBar_.updateModulatedIndex(static_cast<int>(snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::FxLimiterMode)]));
        if (std::abs(snap.waveform.limiterGainReductionDb - grDb_) > 0.05f) {
            grDb_ = snap.waveform.limiterGainReductionDb;
            repaint();
        }
    }
    void syncFromStore() {
        powerBtn_.setToggleState(store_.getBaseValue(params::ParamId::FxLimiterEnabled) >= 0.5f, juce::dontSendNotification);
        modeBar_.repaint();
        helpers::syncSliderFromStore(store_, threshSlider_, params::ParamId::FxLimiterThreshold);
        helpers::syncSliderFromStore(store_, ceilSlider_,   params::ParamId::FxLimiterCeiling);
        helpers::syncSliderFromStore(store_, relSlider_,    params::ParamId::FxLimiterRelease);
        repaint();
    }
    void updateModArcs(const std::array<Sample, params::kNumParameters>& m) {
        helpers::updateSliderModArc(store_, threshSlider_, params::ParamId::FxLimiterThreshold, m);
        helpers::updateSliderModArc(store_, ceilSlider_,   params::ParamId::FxLimiterCeiling,   m);
        helpers::updateSliderModArc(store_, relSlider_,    params::ParamId::FxLimiterRelease,   m);
    }
    void registerModulationTargets(ModulationDragOverlay& o) {
        o.registerTarget(powerBtn_, params::ParamId::FxLimiterEnabled); o.registerTarget(modeBar_, params::ParamId::FxLimiterMode);
        o.registerTarget(threshSlider_, params::ParamId::FxLimiterThreshold); o.registerTarget(ceilSlider_, params::ParamId::FxLimiterCeiling);
        o.registerTarget(relSlider_, params::ParamId::FxLimiterRelease);
    }
    void registerTooltips(HoverTooltipOverlay& o, std::function<juce::String(params::ParamId)> fmt) {
        helpers::registerSliderTooltip(store_, o, powerBtn_, params::ParamId::FxLimiterEnabled, fmt, "Click: Toggle Brickwall Limiter");
        o.registerControl(modeBar_, { "Limiter Mode", [this] { return modeBar_.getHoveredOrSelectedName(); }, "Click: Transparent / Punch / Warm Clip" });
        helpers::registerSliderTooltip(store_, o, threshSlider_, params::ParamId::FxLimiterThreshold, fmt, "Drag: Limiter Threshold (dB)");
        helpers::registerSliderTooltip(store_, o, ceilSlider_,   params::ParamId::FxLimiterCeiling,   fmt, "Drag: Output Ceiling (dB)");
        helpers::registerSliderTooltip(store_, o, relSlider_,    params::ParamId::FxLimiterRelease,   fmt, "Drag: Release Time");
    }
    void paint(juce::Graphics& g) override {
        fx_detail::drawPanelFrame(g, getLocalBounds(), "LIMITER", powerBtn_.getToggleState());
        fx_detail::drawGainReductionMeter(g, getLocalBounds(), grDb_);
    }
    void resized() override {
        fx_detail::layoutHeaderAndKnobs(getLocalBounds(), powerBtn_, &modeBar_, 58,
            { { &threshSlider_, &threshIcon_ }, { &ceilSlider_, &ceilIcon_ }, { &relSlider_, &relIcon_ } }, 10);
    }
private:
    static std::vector<IconChoiceItem> buildModes() {
        return { { "Transparent Mastering", ShieldIconFactory::createIconPath(KnobIconType::Level),   true },
                 { "Punch Glue",            ShieldIconFactory::createIconPath(KnobIconType::Bend),    true },
                 { "Warm Analog Clip",      ShieldIconFactory::createIconPath(KnobIconType::Drive),   true } };
    }
    params::ParameterStore& store_;
    IconToggleButton powerBtn_{ KnobIconType::Level };
    IconChoiceBar modeBar_;
    juce::Slider threshSlider_, ceilSlider_, relSlider_;
    SilkscreenIcon threshIcon_{ KnobIconType::Bend }, ceilIcon_{ KnobIconType::Level }, relIcon_{ KnobIconType::EnvRelease };
    float grDb_{ 0.0f };
};

} // namespace shield::ui
