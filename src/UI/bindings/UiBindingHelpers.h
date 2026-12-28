#pragma once

#include "modulation/ModulationTypes.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include "UI/items/HoverTooltipOverlay.h"
#include "UI/items/ShapeSelectorBar.h"
#include "UI/items/ShapeView.h"
#include "UI/items/SilkscreenIcon.h"
#include <array>
#include <cmath>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <tuple>

namespace shield::ui::helpers {

inline int knobDiameter(juce::Slider& slider, bool large = false) {
    const int diameter = slider.getLookAndFeel().getSliderThumbRadius(slider) * 2;
    return large ? diameter * 3 / 2 : diameter;
}

inline void layoutFeedbackKnobRow(
    juce::Rectangle<int> area,
    const std::array<std::pair<juce::Slider*, SilkscreenIcon*>, 3>& controls) {
    const int cellWidth = area.getWidth() / static_cast<int>(controls.size());
    for (const auto& [slider, icon] : controls) {
        auto cell = area.removeFromLeft(cellWidth).reduced(1, 0);
        const int iconWidth = juce::jmin(10, cell.getWidth() / 4);
        auto iconArea = cell.removeFromLeft(iconWidth);
        icon->setBounds(iconArea.withSizeKeepingCentre(iconWidth, juce::jmin(14, area.getHeight())));
        const int knobSize = juce::jmin(knobDiameter(*slider), cell.getWidth(), area.getHeight());
        slider->setBounds(cell.withSizeKeepingCentre(knobSize, knobSize));
    }
}

inline juce::Rectangle<int> fitAspectRatio(juce::Rectangle<int> area, float ratio) {
    const int width = juce::jmin(area.getWidth(), juce::roundToInt(static_cast<float>(area.getHeight()) * ratio));
    const int height = juce::jmin(area.getHeight(), juce::roundToInt(static_cast<float>(width) / ratio));
    return area.withSizeKeepingCentre(width, height);
}

inline void layoutShapeView(juce::Rectangle<int> area, juce::Component& view,
                            juce::Component& selector, juce::Slider& fold,
                            juce::Component& foldIcon, juce::Slider& foldOffset,
                            juce::Component& foldOffsetIcon, juce::Slider& phase,
                            juce::Component& phaseIcon, int gap) {
    const int selectorWidth = juce::jlimit(0, area.getWidth() / 3,
                                           juce::jlimit(24, 90, area.getWidth() / 4));
    selector.setBounds(area.removeFromRight(selectorWidth));
    area.removeFromRight(gap);

    const int trackWidth = juce::jlimit(6, 14, area.getWidth() / 10);
    const int phaseHeight = juce::jlimit(8, 14, area.getHeight() / 6);
    const int availableWidth = juce::jmax(0, area.getWidth() - 2 * trackWidth);
    const int availableHeight = juce::jmax(0, area.getHeight() - phaseHeight);
    const int viewWidth = juce::jmin(availableWidth, juce::roundToInt(static_cast<float>(availableHeight) * 1.6f));
    const int viewHeight = juce::jmin(availableHeight, juce::roundToInt(static_cast<float>(viewWidth) / 1.6f));
    auto content = area.withSizeKeepingCentre(viewWidth + 2 * trackWidth, viewHeight + phaseHeight);
    auto phaseRow = content.removeFromBottom(phaseHeight);
    phaseRow.removeFromLeft(trackWidth);
    phaseRow.removeFromRight(trackWidth);
    phaseIcon.setBounds(phaseRow.removeFromLeft(juce::jmin(phaseHeight, phaseRow.getWidth())));
    phase.setBounds(phaseRow);

    auto leftTrack = content.removeFromLeft(trackWidth);
    auto rightTrack = content.removeFromRight(trackWidth);
    foldIcon.setBounds(leftTrack.removeFromTop(juce::jmin(trackWidth, leftTrack.getHeight())));
    foldOffsetIcon.setBounds(rightTrack.removeFromTop(juce::jmin(trackWidth, rightTrack.getHeight())));
    fold.setBounds(leftTrack);
    foldOffset.setBounds(rightTrack);
    view.setBounds(content);
}

inline void syncSliderFromStore(const params::ParameterStore& store,
                                juce::Slider& slider,
                                params::ParamId id) {
    slider.setValue(store.getBaseValue(id), juce::dontSendNotification);
}
inline void updateSliderModArc(const params::ParameterStore& store,
                               juce::Slider& slider,
                               params::ParamId id,
                               const std::array<Sample, params::kNumParameters>& modValues) {
    const float baseVal = store.getBaseValue(id);
    const float modVal  = modValues[static_cast<std::size_t>(id)];
    const float normOffset = static_cast<float>(
        slider.valueToProportionOfLength(modVal) - slider.valueToProportionOfLength(baseVal));

    const float prevOffset = static_cast<float>(slider.getProperties().getWithDefault("modOffset", 0.0f));
    if (std::abs(normOffset - prevOffset) > 0.001f) {
        slider.getProperties().set("modOffset", normOffset);
        slider.repaint();
    }
}

inline void registerSliderTooltip(const params::ParameterStore& store,
                                  HoverTooltipOverlay& overlay,
                                  juce::Component& comp,
                                  params::ParamId id,
                                  const std::function<juce::String(params::ParamId)>& fmt,
                                  const juce::String& hint) {
    const auto& meta = store.getMeta(id);
    const juce::String displayName(meta.displayName.data(), meta.displayName.size());

    overlay.registerControl(comp, ControlHelpInfo{
        .title = displayName,
        .valueProvider = [fmt, id] { return fmt(id); },
        .actionsHint = hint,
        .hoverDelaySeconds = 0.55
    });

    const auto rawIconPtr = static_cast<std::intptr_t>(
        static_cast<juce::int64>(comp.getProperties().getWithDefault("silkscreenIconPtr", static_cast<juce::int64>(0))));
    if (rawIconPtr != 0) {
        auto* iconComp = reinterpret_cast<juce::Component*>(rawIconPtr);
        overlay.registerControl(*iconComp, ControlHelpInfo{
            .title = displayName,
            .valueProvider = [fmt, id] { return fmt(id); },
            .actionsHint = {},
            .hoverDelaySeconds = 0.20
        });
    }
}

template <typename ShapeBindingsT>
inline void registerShapeControlsTooltips(HoverTooltipOverlay& overlay,
                                          ShapeSelectorBar& selector,
                                          ShapeView& view,
                                          const ShapeBindingsT& shapeIds,
                                          params::ParamId foldOffsetId,
                                          const juce::String& moduleTitle,
                                          const std::function<juce::String(params::ParamId)>& fmt,
                                          const juce::String& extraViewLines = {}) {
    overlay.registerControl(selector, ControlHelpInfo{
        .title = moduleTitle + " Base Shape",
        .valueProvider = [&selector] {
            const int idx = (selector.getHoveredIndex() >= 0) ? selector.getHoveredIndex() : selector.getSelectedIndex();
            const auto desc = ShapeSelectorBar::getShapeDescription(idx);
            return desc.isNotEmpty()
                ? (ShapeSelectorBar::getShapeName(idx) + "\n" + desc)
                : ShapeSelectorBar::getShapeName(idx);
        },
        .actionsHint = "Click: Select Shape | Mouse Wheel: Cycle"
    });

    overlay.registerControl(view, ControlHelpInfo{
        .title = moduleTitle + " Shape (Direct Manipulation)",
        .valueProvider = [fmt, shapeIds, foldOffsetId, extraViewLines] {
            return "Bend: "        + fmt(shapeIds.bend)         + "\n"
                 + "Fold: "        + fmt(shapeIds.fold)         + " (Ofs: " + fmt(foldOffsetId) + ")\n"
                 + "Shape Param: " + fmt(shapeIds.shapeParam)   + "\n"
                 + "Edge Slew: "   + fmt(shapeIds.edgeSlew)     + "\n"
                 + "Phase: "       + fmt(shapeIds.phaseOffset)  + "\n"
                 + "Stretch: "     + fmt(shapeIds.phaseStretch) + "\n"
                 + "Skew: "        + fmt(shapeIds.skew)         + "\n"
                 + "Rectify: "     + fmt(shapeIds.rectify)      + extraViewLines;
        },
        .actionsHint = "Left Drag (X/Y): Bend / Fold\nRight Drag (X/Y): Shape / Slew (Click: Reset)\nShift+Left (X/Y): Phase / Stretch\nShift+Right (X/Y): Skew / Rectify"
    });
}
inline bool hasActiveRoutesForSource(const mod::ModulationRoutingTable& table,
                                     mod::ModSource src) noexcept {
    const std::size_t limit = table.highWaterMark();
    for (std::size_t i = 0; i < limit; ++i) {
        const auto s = table.getSlot(i);
        if (s.enabled && s.source == src) {
            return true;
        }
    }
    return false;
}

inline void setLogarithmicRange(juce::Slider& slider, double minVal, double maxVal, double interval = 0.0) {
    const double safeMin = std::max(1e-6, minVal);
    const double safeMax = std::max(safeMin * 1.001, maxVal);
    const double logMin  = std::log(safeMin);
    const double logMax  = std::log(safeMax);
    const double span    = logMax - logMin;

    juce::NormalisableRange<double> range(
        safeMin,
        safeMax,
        [logMin, span](double start, double end, double norm) {
            const double v = std::exp(logMin + norm * span);
            return juce::jlimit(start, end, v);
        },
        [logMin, span](double start, double end, double val) {
            const double clamped = juce::jlimit(start, end, val);
            return (std::log(clamped) - logMin) / span;
        },
        [interval](double start, double end, double val) {
            if (interval > 0.0) {
                val = start + std::round((val - start) / interval) * interval;
            }
            return juce::jlimit(start, end, val);
        }
    );
    slider.setNormalisableRange(range);
}

constexpr std::string_view getParamShortLabel(params::ParamId id) noexcept {
    using P = params::ParamId;
    const auto rawId = static_cast<std::uint16_t>(id);
    if (rawId >= static_cast<std::uint16_t>(P::Lfo1Shape) && rawId <= static_cast<std::uint16_t>(P::PolyLfo2OneShot)) {
        const auto offset = (rawId >= static_cast<std::uint16_t>(P::Lfo2Shape))
            ? (rawId - static_cast<std::uint16_t>(P::Lfo2Shape)) % params::kParamsPerLfo
            : (rawId - static_cast<std::uint16_t>(P::Lfo1Shape));
        switch (static_cast<params::LfoField>(offset)) {
            case params::LfoField::Rate:         return "RATE";
            case params::LfoField::Depth:        return "DPTH";
            case params::LfoField::ShapeParam:   return "SHP";
            case params::LfoField::EdgeSlew:     return "SLEW";
            case params::LfoField::PhaseOffset:  return "PHAS";
            case params::LfoField::PhaseStretch: return "STRC";
            case params::LfoField::Skew:         return "SKEW";
            case params::LfoField::Bend:         return "BEND";
            case params::LfoField::Fold:         return "FOLD";
            case params::LfoField::FoldOffset:   return "FOFS";
            case params::LfoField::Rectify:      return "RECT";
            case params::LfoField::PeriodSec:    return "PERD";
            case params::LfoField::FadeIn:       return "FADE";
            case params::LfoField::OutputSlew:   return "OSLW";
            default:                             return "";
        }
    }
    if (rawId >= static_cast<std::uint16_t>(P::Env1Attack) && rawId <= static_cast<std::uint16_t>(P::Env8Release)) {
        const auto f = (rawId <= static_cast<std::uint16_t>(P::Env1Release))
            ? static_cast<params::EnvField>(rawId - static_cast<std::uint16_t>(P::Env1Attack) + 1)
            : static_cast<params::EnvField>((rawId - static_cast<std::uint16_t>(P::Env2Delay)) % params::kParamsPerDahdsr);
        switch (f) {
            case params::EnvField::Delay:   return "DLY";
            case params::EnvField::Attack:  return "ATK";
            case params::EnvField::Hold:    return "HOLD";
            case params::EnvField::Decay:   return "DEC";
            case params::EnvField::Sustain: return "SUS";
            case params::EnvField::Release: return "REL";
            default:                        return "";
        }
    }
    switch (id) {
        case P::Osc1ShapeParam: case P::Osc2ShapeParam: case P::SubShapeParam: return "SHP";
        case P::Osc1EdgeSlew:   case P::Osc2EdgeSlew:   case P::SubEdgeSlew:   return "SLEW";
        case P::Osc1PitchSemis: case P::Osc2PitchSemis:                        return "SEMI";
        case P::Osc1PitchCents: case P::Osc2PitchCents:                        return "FINE";
        case P::Osc1PitchBendRange: case P::Osc2PitchBendRange: case P::SubPitchBendRange: return "PB";
        case P::Osc1PhaseOffset:  case P::Osc2PhaseOffset:  case P::SubPhaseOffset:  return "PHAS";
        case P::Osc1PhaseStretch: case P::Osc2PhaseStretch: case P::SubPhaseStretch: return "STRC";
        case P::Osc1Bend:         case P::Osc2Bend:         case P::SubBend:         return "BEND";
        case P::Osc1Fold:         case P::Osc2Fold:         case P::SubFold:         return "FOLD";
        case P::Osc1FoldOffset:   case P::Osc2FoldOffset:   case P::SubFoldOffset:   return "FOFS";
        case P::Osc1Skew:         case P::Osc2Skew:         case P::SubSkew:         return "SKEW";
        case P::Osc1Rectify:      case P::Osc2Rectify:      case P::SubRectify:      return "RECT";
        case P::Osc1Drift:        case P::Osc2Drift:        case P::SubDrift:        return "DRFT";
        case P::Osc1UnisonVoices: case P::Osc2UnisonVoices: case P::SubUnisonVoices: return "VOIC";
        case P::Osc1UnisonDetune: case P::Osc2UnisonDetune: case P::SubUnisonDetune: return "DETN";
        case P::Osc1UnisonHarmonize: case P::Osc2UnisonHarmonize: case P::SubUnisonHarmonize: return "HARM";
        case P::Osc1UnisonSpread: case P::Osc2UnisonSpread: case P::SubUnisonSpread: return "SPRD";
        case P::Osc1FeedbackAmount: case P::Osc2FeedbackAmount: case P::SubFeedbackAmount: return "FB";
        case P::Osc1FeedbackTranspose: case P::Osc2FeedbackTranspose: case P::SubFeedbackTranspose: return "FBPT";
        case P::Osc1FeedbackTune: case P::Osc2FeedbackTune: case P::SubFeedbackTune: return "FBTN";
        case P::Osc1Level: case P::Osc2Level: case P::SubLevel: case P::NoiseLevel: return "LVL";
        case P::Osc1Pan:   case P::Osc2Pan:   case P::SubPan:   case P::NoisePan:   return "PAN";
        case P::NoiseRate: return "RATE"; case P::NoiseDensity: return "DENS";
        case P::NoiseResonance: case P::Filter1Resonance: case P::Filter2Resonance: case P::FormantResonance: return "RES";
        case P::NoiseDrive: case P::Filter1Drive: case P::Filter2Drive: case P::FormantDrive: case P::FxDistDrive: return "DRIV";
        case P::OscModFmDepth: return "FM"; case P::OscModWarpDepth: return "WARP"; case P::OscModAmpMix: return "AM";
        case P::Filter1Cutoff: case P::Filter2Cutoff: return "CUT";
        case P::Filter1KeyTrack: case P::Filter2KeyTrack: return "KEY";
        case P::Filter1EnvAmount: case P::Filter2EnvAmount: return "ENV";
        case P::Filter1CutoffSpread: case P::Filter2CutoffSpread: case P::FormantSpread: case P::FxChorusSpread: return "SPRD";
        case P::FormantShift: return "SHFT";
        case P::FormantMix: case P::FxDistMix: case P::FxChorusMix: case P::FxDelayMix: case P::FxReverbMix: case P::FxCompMix: return "MIX";
        case P::ArpDivision: case P::FxDelayDivision: return "DIV";
        case P::ArpOctaves: return "OCT"; case P::ArpGate: return "GATE"; case P::ArpSwing: return "SWNG";
        case P::FxDistBias: return "BIAS"; case P::FxDistTone: case P::FxDelayTone: return "TONE";
        case P::FxChorusRate: return "RATE"; case P::FxChorusDepth: return "DPTH";
        case P::FxChorusFeedback: case P::FxDelayFeedback: return "FB";
        case P::FxDelayTimeMs: return "TIME"; case P::FxDelayMod: return "MOD";
        case P::FxReverbSize: return "SIZE"; case P::FxReverbPreDelay: return "PRE";
        case P::FxReverbDamping: return "DAMP"; case P::FxReverbWidth: return "WDTH"; case P::FxReverbLowCut: return "LCUT";
        case P::FxCompThreshold: case P::FxLimiterThreshold: return "THRS";
        case P::FxCompRatio: return "RATO"; case P::FxCompMakeup: return "MAKE"; case P::FxCompAttack: return "ATK";
        case P::FxLimiterCeiling: return "CEIL"; case P::FxLimiterRelease: return "REL"; case P::FxLimiterStereoLink: return "LINK";
        default: return "";
    }
}

struct KnobSetupOptions {
    bool bipolar{ false };
    bool isLog{ false };
    double interval{ 0.001 };
    std::function<void()> onChanged{};
};

inline void setupKnob(juce::Component& parent, params::ParameterStore& store, juce::Slider& slider,
                      params::ParamId id, KnobSetupOptions opts = {}) {
    const auto& meta = store.getMeta(id);
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    if (opts.isLog && meta.minValue > 0.0f) setLogarithmicRange(slider, meta.minValue, meta.maxValue, opts.interval);
    else slider.setRange(meta.minValue, meta.maxValue, opts.interval);
    slider.setDoubleClickReturnValue(true, meta.defaultValue);
    slider.getProperties().set("bipolar", opts.bipolar);
    slider.onDragStart = [&store, id] { store.beginParameterGesture(id); };
    slider.onDragEnd   = [&store, id] { store.endParameterGesture(id); };
    slider.onValueChange = [&store, &slider, id, cb = std::move(opts.onChanged)] {
        store.setBaseValueFromUi(id, static_cast<float>(slider.getValue()));
        if (cb) cb();
    };
    parent.addAndMakeVisible(slider);
}

inline void setupKnob(juce::Component& parent, params::ParameterStore& store, juce::Slider& slider,
                      SilkscreenIcon& icon, params::ParamId id, KnobSetupOptions opts = {}) {
    setupKnob(parent, store, slider, id, opts);
    const auto shortLbl = getParamShortLabel(id);
    if (!shortLbl.empty()) icon.setShortLabel(juce::String(shortLbl.data(), shortLbl.size()));
    slider.getProperties().set("silkscreenIconPtr", static_cast<juce::int64>(reinterpret_cast<std::intptr_t>(&icon)));
    parent.addAndMakeVisible(icon);
}
inline void setupFader(juce::Component& parent,
                       params::ParameterStore& store,
                       juce::Slider& slider,
                       SilkscreenIcon& icon,
                       params::ParamId id,
                       KnobSetupOptions opts = {}) {
    const auto& meta = store.getMeta(id);
    slider.setSliderStyle(juce::Slider::LinearVertical);
    slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    slider.setRange(meta.minValue, meta.maxValue, opts.interval);
    slider.setDoubleClickReturnValue(true, meta.defaultValue);
    slider.getProperties().set("bipolar", opts.bipolar);
    slider.onDragStart = [&store, id] { store.beginParameterGesture(id); };
    slider.onDragEnd   = [&store, id] { store.endParameterGesture(id); };
    slider.onValueChange = [&store, &slider, id, cb = std::move(opts.onChanged)] {
        store.setBaseValueFromUi(id, static_cast<float>(slider.getValue()));
        if (cb) cb();
    };

    const auto shortLbl = getParamShortLabel(id);
    if (!shortLbl.empty()) {
        icon.setShortLabel(juce::String(shortLbl.data(), shortLbl.size()));
    }
    slider.getProperties().set("silkscreenIconPtr", static_cast<juce::int64>(reinterpret_cast<std::intptr_t>(&icon)));
    parent.addAndMakeVisible(slider);
    parent.addAndMakeVisible(icon);
}

template <typename... Panels>
inline void initPanels(juce::Component& parent,
                       ModulationDragOverlay& dragOverlay,
                       HoverTooltipOverlay& tooltipOverlay,
                       const std::function<juce::String(params::ParamId)>& fmt,
                       Panels&... panels) {
    ([&](auto& p) {
        parent.addAndMakeVisible(p);
        p.registerModulationTargets(dragOverlay);
        p.registerTooltips(tooltipOverlay, fmt);
    }(panels), ...);
}

template <typename... Panels>
inline void syncPanels(Panels&... panels) {
    (panels.syncFromStore(), ...);
}

template <typename... Panels>
inline void updatePanelsFromSnapshot(const params::EngineSnapshots& snap, Panels&... panels) {
    ([&](auto& p) {
        if constexpr (requires { p.updateFromSnapshot(snap); }) {
            p.updateFromSnapshot(snap);
        }
        if constexpr (requires { p.updateModArcs(snap.modulation.modulatedValues); }) {
            p.updateModArcs(snap.modulation.modulatedValues);
        }
    }(panels), ...);
}

template <typename... Panels>
inline void refreshPanelsModState(const mod::ModulationRoutingTable& table, Panels&... panels) {
    ([&](auto& p) {
        if constexpr (requires { p.refreshBadgeState(table); }) {
            p.refreshBadgeState(table);
        }
        if constexpr (requires { p.refreshModulationState(table); }) {
            p.refreshModulationState(table);
        }
    }(panels), ...);
}

template <typename Tuple>
inline void initPanels(juce::Component& parent,
                       ModulationDragOverlay& dragOverlay,
                       HoverTooltipOverlay& tooltipOverlay,
                       const std::function<juce::String(params::ParamId)>& fmt,
                       Tuple&& panels) {
    std::apply([&](auto&... p) {
        initPanels(parent, dragOverlay, tooltipOverlay, fmt, p...);
    }, std::forward<Tuple>(panels));
}

template <typename Tuple>
inline void syncPanels(Tuple&& panels) {
    std::apply([](auto&... p) { syncPanels(p...); }, std::forward<Tuple>(panels));
}

template <typename Tuple>
inline void updatePanelsFromSnapshot(const params::EngineSnapshots& snap, Tuple&& panels) {
    std::apply([&](auto&... p) { updatePanelsFromSnapshot(snap, p...); }, std::forward<Tuple>(panels));
}

template <typename Tuple>
inline void refreshPanelsModState(const mod::ModulationRoutingTable& table, Tuple&& panels) {
    std::apply([&](auto&... p) { refreshPanelsModState(table, p...); }, std::forward<Tuple>(panels));
}

} // namespace shield::ui::helpers
