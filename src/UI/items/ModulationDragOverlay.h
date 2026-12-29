#pragma once

#include "midi/MidiCcMap.h"
#include "modulation/ModulationTypes.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include "UI/theme/ShieldThemeColors.h"
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>
#include <vector>

namespace shield::ui {

class ModDepthPopupSlider : public juce::Component {
public:
    std::function<void(float)> onDepthChanged;
    std::function<void()> onDismiss;

    ModDepthPopupSlider() {
        setWantsKeyboardFocus(true);
        slider_.setSliderStyle(juce::Slider::LinearVertical);
        slider_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        slider_.setRange(-1.0, 1.0, 0.001);
        slider_.setDoubleClickReturnValue(true, 0.0);
        slider_.getProperties().set("bipolar", true);
        slider_.onValueChange = [this] {
            repaint();
            if (onDepthChanged) onDepthChanged(static_cast<float>(slider_.getValue()));
        };
        addAndMakeVisible(slider_);
    }

    void configure(float initialDepth) {
        slider_.setValue(juce::jlimit(-1.0f, 1.0f, initialDepth), juce::dontSendNotification);
        repaint();
    }

    void updateLimits(bool belowMin, bool aboveMax) {
        auto& props = slider_.getProperties();
        if (static_cast<bool>(props.getWithDefault("modBelowMinimum", false)) != belowMin ||
            static_cast<bool>(props.getWithDefault("modAboveMaximum", false)) != aboveMax) {
            props.set("modBelowMinimum", belowMin);
            props.set("modAboveMaximum", aboveMax);
            slider_.repaint();
        }
    }

    void resized() override {
        slider_.setBounds(getLocalBounds().reduced(4, 15).withTrimmedBottom(4));
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto b = getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(c.panelBg.withAlpha(0.96f));
        g.fillRoundedRectangle(b, 5.0f);
        g.setColour(c.modAmberDeep);
        g.drawRoundedRectangle(b, 5.0f, 1.2f);

        const float val = static_cast<float>(slider_.getValue());
        const juce::String pct = (val >= 0.0f ? "+" : "") + juce::String(std::round(val * 100.0f), 0) + "%";
        g.setColour(c.textPrimary);
        g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
        g.drawText(pct, getLocalBounds().removeFromTop(15), juce::Justification::centred, false);
    }

    bool keyPressed(const juce::KeyPress& key) override {
        if (key == juce::KeyPress::escapeKey || key == juce::KeyPress::returnKey) {
            if (onDismiss) onDismiss();
            return true;
        }
        return false;
    }

private:
    juce::Slider slider_;
};
class ModulationDragOverlay : public juce::Component {
public:
    ModulationDragOverlay(params::ParameterStore& store,
                          mod::ModulationRoutingTable& table,
                          midi::MidiCcMap& midiCcMap)
        : store_(store), table_(table), midiCcMap_(midiCcMap) {
        setInterceptsMouseClicks(false, false);
        setAlwaysOnTop(true);
        depthPopup_.onDepthChanged = [this](float newDepth) {
            if (!activePopupSlot_.has_value()) return;
            auto slot = table_.getSlot(*activePopupSlot_);
            if (!slot.enabled) return;
            slot.depth = newDepth;
            table_.setSlot(*activePopupSlot_, slot);
            refreshTargetStates();
            if (onRoutingChanged) onRoutingChanged();
        };
        depthPopup_.onDismiss = [this] { hideDepthPopup(); };
        addChildComponent(depthPopup_);
    }

    ~ModulationDragOverlay() override {
        for (auto& t : targets_) {
            if (t.control != nullptr) t.control->removeMouseListener(this);
        }
        if (auto* parent = getParentComponent()) parent->removeMouseListener(this);
    }

    std::function<void()> onRoutingChanged;
    std::function<void()> onParameterValueChanged;
    std::function<void()> onMidiMappingChanged;
    std::function<juce::String(std::size_t)> macroNameResolver;

    void registerTarget(juce::Component& control, params::ParamId paramId) {
        targets_.push_back({ &control, paramId });
        control.addMouseListener(this, false);
    }

    static void applyModLimitProperties(juce::Component& comp, const params::ModulationLimits& limits) {
        auto& props = comp.getProperties();
        const bool wasBelow = static_cast<bool>(props.getWithDefault("modBelowMinimum", false));
        const bool wasAbove = static_cast<bool>(props.getWithDefault("modAboveMaximum", false));
        if (wasBelow != limits.belowMinimum || wasAbove != limits.aboveMaximum) {
            props.set("modBelowMinimum", limits.belowMinimum);
            props.set("modAboveMaximum", limits.aboveMaximum);
            comp.repaint();
        }
    }

    void updateModulationLimits(const params::ModulationSnapshot& snapshot) {
        for (const auto& target : targets_) {
            if (auto* slider = dynamic_cast<juce::Slider*>(target.control)) {
                applyModLimitProperties(*slider, snapshot.limits[static_cast<std::size_t>(target.paramId)]);
            }
        }
        if (depthPopup_.isVisible() && activePopupSlot_.has_value()) {
            const auto slot = table_.getSlot(*activePopupSlot_);
            const auto& limits = snapshot.limits[static_cast<std::size_t>(slot.destination)];
            depthPopup_.updateLimits(limits.belowMinimum, limits.aboveMaximum);
        }
    }
    void beginSourceDrag(mod::ModSource source, juce::Point<float> startPosInOverlay) {
        if (depthPopup_.isVisible()) hideDepthPopup();
        if (auto* parent = getParentComponent()) setBounds(parent->getLocalBounds());
        toFront(false);
        isDragging_ = true;
        dragSource_ = source;
        dragStartPos_ = startPosInOverlay;
        dragCurrentPos_ = startPosInOverlay;
        hoveredTarget_ = nullptr;
        repaint();
    }

    void updateSourceDrag(juce::Point<float> currentPosInOverlay) {
        if (!isDragging_) return;
        toFront(false);
        dragCurrentPos_ = currentPosInOverlay;
        hoveredTarget_ = findTargetAt(currentPosInOverlay);
        repaint();
    }

    void endSourceDrag(juce::Point<float> endPosInOverlay) {
        if (!isDragging_) return;
        if (auto* target = findTargetAt(endPosInOverlay)) {
            if (const auto slotIdx = prepareSlotForPopup(dragSource_, target->paramId); slotIdx.has_value()) {
                showDepthPopup(*slotIdx, *target);
            }
        }
        isDragging_ = false;
        hoveredTarget_ = nullptr;
        repaint();
    }

    void hideDepthPopup() {
        if (auto* parent = getParentComponent()) parent->removeMouseListener(this);
        activePopupSlot_.reset();
        depthPopup_.setVisible(false);
        setInterceptsMouseClicks(false, false);
    }

    void openSourceContextMenu(mod::ModSource source) {
        if (source == mod::ModSource::None) return;
        std::vector<std::size_t> activeSlots;
        const std::size_t limit = table_.highWaterMark();
        for (std::size_t i = 0; i < limit; ++i) {
            const auto s = table_.getSlot(i);
            if (s.enabled && s.source == source) activeSlots.push_back(i);
        }
        if (!activeSlots.empty()) {
            showSlotContextMenu(activeSlots, true,
                "Clear All Modulations from " + getSourceName(source, macroNameResolver), std::nullopt);
        }
    }

    void paint(juce::Graphics& g) override {
        if (const auto learnId = midiCcMap_.learningParam(); learnId.has_value()) {
            for (const auto& t : targets_) {
                if (t.paramId == *learnId && t.control != nullptr && t.control->isShowing()) {
                    const auto b = getLocalArea(t.control, t.control->getLocalBounds()).toFloat().expanded(3.0f);
                    const auto cyan = theme::current().accentCyan;
                    g.setColour(cyan.withAlpha(0.25f));
                    g.fillRect(b);
                    g.setColour(cyan);
                    g.drawRect(b, 1.8f);
                    break;
                }
            }
        }

        if (!isDragging_) return;

        const auto amber = theme::current().modAmber;
        if (hoveredTarget_ != nullptr && hoveredTarget_->control != nullptr) {
            const auto targetBounds = getLocalArea(hoveredTarget_->control, hoveredTarget_->control->getLocalBounds()).toFloat().expanded(3.0f);
            g.setColour(amber.withAlpha(0.22f));
            auto* hoveredSlider = dynamic_cast<juce::Slider*>(hoveredTarget_->control);
            if (hoveredSlider != nullptr && hoveredSlider->isRotary()) {
                g.fillEllipse(targetBounds);
                g.setColour(amber);
                g.drawEllipse(targetBounds, 1.8f);
            } else {
                g.fillRect(targetBounds);
                g.setColour(amber);
                g.drawRect(targetBounds, 1.8f);
            }
        }
        juce::Path cable;
        cable.startNewSubPath(dragStartPos_);
        const float midY = (dragStartPos_.y + dragCurrentPos_.y) * 0.5f;
        cable.cubicTo(dragStartPos_.x, midY, dragCurrentPos_.x, midY, dragCurrentPos_.x, dragCurrentPos_.y);
        g.setColour(amber.withAlpha(0.35f));
        g.strokePath(cable, juce::PathStrokeType(5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(amber);
        g.strokePath(cable, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.fillEllipse(dragCurrentPos_.x - 4.0f, dragCurrentPos_.y - 4.0f, 8.0f, 8.0f);
    }

    void refreshTargetStates() noexcept {
        const std::size_t limit = table_.highWaterMark();
        for (auto& entry : targets_) {
            if (entry.control == nullptr) continue;
            bool modulated = false;
            for (std::size_t i = 0; i < limit; ++i) {
                const auto slot = table_.getSlot(i);
                if (slot.enabled && slot.source != mod::ModSource::None && slot.destination == entry.paramId) {
                    modulated = true;
                    break;
                }
            }
            const bool prev = static_cast<bool>(entry.control->getProperties().getWithDefault("isModulated", false));
            if (prev != modulated) {
                entry.control->getProperties().set("isModulated", modulated);
                entry.control->repaint();
            }
        }
    }

    bool isDragging() const noexcept { return isDragging_; }

private:
    struct TargetEntry {
        juce::Component* control{ nullptr };
        params::ParamId paramId{};
    };

    TargetEntry* findTargetAt(juce::Point<float> posInOverlay) noexcept {
        for (auto& entry : targets_) {
            if (entry.control != nullptr && entry.control->isShowing()) {
                const auto bounds = getLocalArea(entry.control, entry.control->getLocalBounds()).toFloat();
                if (bounds.expanded(3.0f).contains(posInOverlay)) return &entry;
            }
        }
        return nullptr;
    }

    void mouseDown(const juce::MouseEvent& e) override {
        if (depthPopup_.isVisible() && e.eventComponent != nullptr) {
            const auto posInOverlay = getLocalPoint(e.eventComponent, e.position).roundToInt();
            if (!depthPopup_.getBounds().expanded(4).contains(posInOverlay)) {
                hideDepthPopup();
            }
        }
        if (!e.mods.isPopupMenu() || e.eventComponent == nullptr) return;
        params::ParamId targetId{};
        bool found = false;
        for (const auto& t : targets_) {
            if (t.control == e.eventComponent) { targetId = t.paramId; found = true; break; }
        }
        if (!found) return;

        std::vector<std::size_t> activeSlots;
        const std::size_t limit = table_.highWaterMark();
        for (std::size_t i = 0; i < limit; ++i) {
            const auto s = table_.getSlot(i);
            if (s.enabled && s.source != mod::ModSource::None && s.destination == targetId) activeSlots.push_back(i);
        }
        showSlotContextMenu(activeSlots, false, "Clear All Modulations on Control", targetId);
    }
    void showSlotContextMenu(const std::vector<std::size_t>& activeSlots,
                             bool showDestinationAsLabel,
                             const juce::String& clearAllText,
                             std::optional<params::ParamId> targetParamOpt) {
        juce::PopupMenu menu;
        if (targetParamOpt.has_value()) {
            const auto targetParam = *targetParamOpt;
            const bool isLearningThis = (midiCcMap_.learningParam() == targetParam);
            menu.addItem(88881, isLearningThis ? "Cancel MIDI Learn" : "MIDI Learn");

            if (const auto binding = midiCcMap_.findBindingForParam(targetParam); binding.has_value()) {
                menu.addItem(88882, "MIDI Forget (Ch " + juce::String(binding->channel)
                                    + " / CC " + juce::String(binding->ccNumber) + ")");
            }

            menu.addSeparator();
            menu.addItem(88883, "Set value...");
            menu.addItem(88884, "Reset to default value");

            if (!activeSlots.empty()) {
                menu.addSeparator();
            }
        }

        for (std::size_t slotIdx : activeSlots) {
            const auto s = table_.getSlot(slotIdx);
            const juce::String pctStr = juce::String(s.depth * 100.0f, 1) + "%";
            const juce::String targetName = showDestinationAsLabel
                ? resolveParamName(s.destination)
                : getSourceName(s.source, macroNameResolver);
            const juce::String label = targetName + " (" + (s.depth >= 0.0f ? "+" : "") + pctStr + ")";

            juce::PopupMenu sub;
            sub.addItem(static_cast<int>(slotIdx * 10 + 1), "Set Mod Value (-100% .. +100%)...");
            sub.addSeparator();
            sub.addItem(static_cast<int>(slotIdx * 10 + 2), "Increase 10%");
            sub.addItem(static_cast<int>(slotIdx * 10 + 3), "Decrease 10%");
            sub.addItem(static_cast<int>(slotIdx * 10 + 4), "Invert Polarity");
            sub.addSeparator();
            sub.addItem(static_cast<int>(slotIdx * 10 + 5), "Delete modulation");
            menu.addSubMenu(label, sub);
        }

        if (!activeSlots.empty()) {
            menu.addSeparator();
            menu.addItem(99999, clearAllText);
        }
        menu.showMenuAsync(juce::PopupMenu::Options(), [this, activeSlots, targetParamOpt](int res) {
            if (res == 0) return;
            if (res == 88881 && targetParamOpt.has_value()) {
                if (midiCcMap_.learningParam() == *targetParamOpt) midiCcMap_.cancelLearn();
                else midiCcMap_.startLearn(*targetParamOpt);
                repaint();
                return;
            }
            if (res == 88882 && targetParamOpt.has_value()) {
                midiCcMap_.clearParam(*targetParamOpt);
                if (onMidiMappingChanged) onMidiMappingChanged();
                repaint();
                return;
            }
            if (res == 88883 && targetParamOpt.has_value()) {
                const auto paramId = *targetParamOpt;
                const auto& meta = store_.getMeta(paramId);
                const juce::String name = resolveParamName(paramId);
                const juce::String bounds = " [" + juce::String(meta.minValue, 3) + " .. " + juce::String(meta.maxValue, 3) + "]";
                auto* aw = new juce::AlertWindow("Set value", name + bounds + ":", juce::MessageBoxIconType::NoIcon);
                aw->addTextEditor("paramVal", juce::String(store_.getBaseValue(paramId), 4), "Value:");
                aw->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
                aw->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
                aw->enterModalState(true, juce::ModalCallbackFunction::create([this, aw, paramId](int result) {
                    std::unique_ptr<juce::AlertWindow> cleanup(aw);
                    if (result == 1) {
                        store_.commitBaseValueFromUi(paramId, aw->getTextEditorContents("paramVal").getFloatValue());
                        if (onParameterValueChanged) onParameterValueChanged();
                    }
                }));
                return;
            }
            if (res == 88884 && targetParamOpt.has_value()) {
                const auto paramId = *targetParamOpt;
                store_.commitBaseValueFromUi(paramId, store_.getMeta(paramId).defaultValue);
                if (onParameterValueChanged) onParameterValueChanged();
                return;
            }
            if (res == 99999) {
                for (std::size_t slotIdx : activeSlots) table_.setSlot(slotIdx, mod::ModSlotState{});
                refreshTargetStates();
                if (onRoutingChanged) onRoutingChanged();
                return;
            }

            const std::size_t slotIdx = static_cast<std::size_t>(res / 10);
            const int action = res % 10;
            auto s = table_.getSlot(slotIdx);
            if (action == 1) {
                auto* aw = new juce::AlertWindow("Set Mod Value",
                    getSourceName(s.source, macroNameResolver) + " -> " + resolveParamName(s.destination) + " [-100% .. +100%]:",
                    juce::MessageBoxIconType::NoIcon);
                aw->addTextEditor("depthPct", juce::String(s.depth * 100.0f, 1), "Depth (%):");
                aw->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
                aw->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
                aw->enterModalState(true, juce::ModalCallbackFunction::create([this, aw, slotIdx](int result) {
                    std::unique_ptr<juce::AlertWindow> cleanup(aw);
                    if (result == 1) {
                        auto updated = table_.getSlot(slotIdx);
                        updated.depth = juce::jlimit(-1.0f, 1.0f, aw->getTextEditorContents("depthPct").getFloatValue() * 0.01f);
                        table_.setSlot(slotIdx, updated);
                        refreshTargetStates();
                        if (onRoutingChanged) onRoutingChanged();
                    }
                }));
                return;
            }
            if (action == 2)      s.depth = juce::jlimit(-1.0f, 1.0f, s.depth + 0.10f);
            else if (action == 3) s.depth = juce::jlimit(-1.0f, 1.0f, s.depth - 0.10f);
            else if (action == 4) s.depth = -s.depth;
            else if (action == 5) s = mod::ModSlotState{};
            table_.setSlot(slotIdx, s);
            refreshTargetStates();
            if (onRoutingChanged) onRoutingChanged();
        });
    }

    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override {
        if (!e.mods.isShiftDown() || std::abs(wheel.deltaY) < 0.001f || e.eventComponent == nullptr) return;
        for (const auto& t : targets_) {
            if (t.control == e.eventComponent) {
                const std::size_t limit = table_.highWaterMark();
                for (std::size_t i = 0; i < limit; ++i) {
                    auto s = table_.getSlot(i);
                    if (s.enabled && s.source != mod::ModSource::None && s.destination == t.paramId) {
                        s.depth = juce::jlimit(-1.0f, 1.0f, s.depth + wheel.deltaY * 0.15f);
                        table_.setSlot(i, s);
                        refreshTargetStates();
                        if (onRoutingChanged) onRoutingChanged();
                        break;
                    }
                }
                break;
            }
        }
    }

    std::optional<std::size_t> prepareSlotForPopup(mod::ModSource source, params::ParamId dest) {
        const std::size_t limit = table_.highWaterMark();
        int freeSlot = -1;
        for (std::size_t i = 0; i < mod::kMaxModulationSlots; ++i) {
            const auto slot = table_.getSlot(i);
            if (slot.enabled && slot.source == source && slot.destination == dest) {
                return i;
            }
            if (freeSlot < 0 && !slot.enabled) freeSlot = static_cast<int>(i);
            if (i >= limit && freeSlot >= 0) break;
        }
        if (freeSlot >= 0) {
            const auto idx = static_cast<std::size_t>(freeSlot);
            table_.setSlot(idx, mod::ModSlotState{ source, dest, 0.0f, true });
            refreshTargetStates();
            if (onRoutingChanged) onRoutingChanged();
            return idx;
        }
        return std::nullopt;
    }

    void showDepthPopup(std::size_t slotIdx, const TargetEntry& target) {
        if (target.control == nullptr) return;
        const auto slot = table_.getSlot(slotIdx);
        activePopupSlot_ = slotIdx;
        depthPopup_.configure(slot.depth);

        constexpr int popW = 42, popH = 104;
        const auto ctrlBounds = getLocalArea(target.control, target.control->getLocalBounds());
        int x = ctrlBounds.getRight() + 6;
        if (x + popW > getWidth() - 4) x = juce::jmax(4, ctrlBounds.getX() - popW - 6);
        const int y = juce::jlimit(4, juce::jmax(4, getHeight() - popH - 4), ctrlBounds.getCentreY() - popH / 2);

        depthPopup_.setBounds(x, y, popW, popH);
        setInterceptsMouseClicks(false, true);
        depthPopup_.setVisible(true);
        depthPopup_.toFront(true);
        depthPopup_.grabKeyboardFocus();
        if (auto* parent = getParentComponent()) parent->addMouseListener(this, true);
    }

    juce::String resolveParamName(params::ParamId id) const {
        const auto raw = static_cast<std::uint16_t>(id);
        const auto m1 = static_cast<std::uint16_t>(params::ParamId::Macro1);
        const auto m4 = static_cast<std::uint16_t>(params::ParamId::Macro4);
        if (raw >= m1 && raw <= m4 && macroNameResolver) {
            const auto custom = macroNameResolver(static_cast<std::size_t>(raw - m1)).trim();
            if (custom.isNotEmpty()) return custom;
        }
        const auto& meta = store_.getMeta(id);
        return juce::String(meta.displayName.data(), meta.displayName.size());
    }

    static juce::String getSourceName(mod::ModSource src,
                                      const std::function<juce::String(std::size_t)>& macroResolver = {}) {
        if (mod::isEnvSource(src)) {
            return "ENV " + juce::String(static_cast<int>(mod::envIndexFromSource(src) + 1));
        }
        if (mod::isLfoSource(src)) {
            const auto idx = mod::lfoIndexFromSource(src);
            return (idx < mod::kNumMonoLfos)
                ? ("LFO " + juce::String(static_cast<int>(idx + 1)))
                : ("PLFO " + juce::String(static_cast<int>(idx - mod::kNumMonoLfos + 1)));
        }
        if (mod::isMacroSource(src)) {
            const auto idx = mod::macroIndexFromSource(src);
            if (macroResolver) {
                const auto custom = macroResolver(idx).trim();
                if (custom.isNotEmpty()) return custom;
            }
            return "MACRO " + juce::String(static_cast<int>(idx + 1));
        }
        switch (src) {
            case mod::ModSource::Velocity:          return "VELOCITY";
            case mod::ModSource::ModWheel:          return "MOD WHEEL";
            case mod::ModSource::PitchWheel:        return "PITCH BEND";
            case mod::ModSource::ChannelAftertouch: return "AFTERTOUCH";
            case mod::ModSource::PolyAftertouch:    return "POLY AT";
            case mod::ModSource::Note:              return "NOTE TRACK";
            default:                                return "NONE";
        }
    }

    params::ParameterStore& store_;
    mod::ModulationRoutingTable& table_;
    midi::MidiCcMap& midiCcMap_;
    std::vector<TargetEntry> targets_;
    bool isDragging_{ false };
    mod::ModSource dragSource_{ mod::ModSource::None };
    juce::Point<float> dragStartPos_{}, dragCurrentPos_{};
    TargetEntry* hoveredTarget_{ nullptr };
    ModDepthPopupSlider depthPopup_;
    std::optional<std::size_t> activePopupSlot_;
};

} // namespace shield::ui
