#pragma once

#include "common/Types.h"
#include "dsp/shapes/ShapeTypes.h"
#include "parameters/ParameterIds.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string_view>

namespace shield::params {

enum class DisplayMode : std::uint8_t {
    Linear = 0,
    Percentage,
    FrequencyHz,
    TimeMs,
    Semitones,
    Cents,
    Decibels,
    Choice,
    TimeSec,
    Toggle
};

enum class ParameterCurve : std::uint8_t {
    Linear = 0,
    Logarithmic
};

class ParameterStoreUiListener {
public:
    virtual ~ParameterStoreUiListener() = default;

    virtual void parameterChangedFromUi(ParamId id) = 0;
    virtual void parameterGestureStarted(ParamId id) = 0;
    virtual void parameterGestureEnded(ParamId id) = 0;
};

struct ParameterMeta {
    ParamId id{};
    std::string_view stableKey{};
    std::string_view displayName{};
    Sample minValue{ static_cast<Sample>(0.0) };
    Sample maxValue{ static_cast<Sample>(1.0) };
    Sample defaultValue{ static_cast<Sample>(0.0) };
    DisplayMode displayMode{ DisplayMode::Linear };
    ParameterCurve curve{ ParameterCurve::Linear };
    bool isAudioRate{ false };
};

using ParameterValueSnapshot = std::array<Sample, kNumParameters>;

class ParameterStore {
public:
    static_assert(std::atomic<Sample>::is_always_lock_free);
    static_assert(std::atomic<std::uint32_t>::is_always_lock_free);
    static_assert(std::atomic<std::uint8_t>::is_always_lock_free);

    class ReadScope {
    public:
        explicit ReadScope(const ParameterStore& store) noexcept
            : store_(store) {
            store_.beginPinnedRead();
        }
        ~ReadScope() noexcept { store_.endPinnedRead(); }
        ReadScope(const ReadScope&) = delete;
        ReadScope& operator=(const ReadScope&) = delete;
    private:
        const ParameterStore& store_;
    };

    ParameterStore() noexcept {
        initMetadata();
        resetToDefaults();
    }

    Sample getBaseValue(ParamId id) const noexcept {
        const auto idx = static_cast<std::size_t>(id);
        std::uint8_t bank = pinnedReadBank_.load(std::memory_order_acquire);
        if (bank == kNoPinnedBank) bank = activeBank_.load(std::memory_order_acquire);
        return baseValues_[bank][idx].load(std::memory_order_relaxed);
    }
    void setBaseValue(ParamId id, Sample value) noexcept {
        const auto idx = static_cast<std::size_t>(id);
        const auto& m = meta_[idx];
        if (!std::isfinite(value)) return;
        const Sample clamped = std::clamp(value, m.minValue, m.maxValue);
        std::uint8_t bank = activeBank_.load(std::memory_order_acquire);
        bool changed = false;
        do {
            auto& valueSlot = baseValues_[bank][idx];
            if (valueSlot.load(std::memory_order_relaxed) != clamped) {
                valueSlot.store(clamped, std::memory_order_relaxed);
                changed = true;
            }
            const std::uint8_t current = activeBank_.load(std::memory_order_acquire);
            if (current == bank) break;
            bank = current;
        } while (true);
        if (changed) revision_.fetch_add(1, std::memory_order_release);
    }

    void setBaseValueFromUi(ParamId id, Sample value) {
        setBaseValue(id, value);
        if (uiListener_ != nullptr) uiListener_->parameterChangedFromUi(id);
    }

    void beginParameterGesture(ParamId id) { if (uiListener_ != nullptr) uiListener_->parameterGestureStarted(id); }
    void endParameterGesture(ParamId id)   { if (uiListener_ != nullptr) uiListener_->parameterGestureEnded(id); }

    void commitBaseValueFromUi(ParamId id, Sample value) {
        beginParameterGesture(id);
        setBaseValueFromUi(id, value);
        endParameterGesture(id);
    }

    Sample getNormalizedValue(ParamId id) const noexcept {
        const auto idx = static_cast<std::size_t>(id);
        const auto& m = meta_[idx];
        const Sample range = m.maxValue - m.minValue;
        if (range <= static_cast<Sample>(0.0)) return static_cast<Sample>(0.0);
        if (m.curve == ParameterCurve::Logarithmic) {
            const Sample minValue = std::max(m.minValue, static_cast<Sample>(1e-6));
            const Sample current = std::clamp(getBaseValue(id), minValue, m.maxValue);
            return (std::log(current) - std::log(minValue)) / (std::log(m.maxValue) - std::log(minValue));
        }
        return (getBaseValue(id) - m.minValue) / range;
    }

    void setNormalizedValue(ParamId id, Sample normValue) noexcept {
        if (!std::isfinite(normValue)) return;
        const auto idx = static_cast<std::size_t>(id);
        const auto& m = meta_[idx];
        const Sample clampedNorm = std::clamp(normValue, static_cast<Sample>(0.0), static_cast<Sample>(1.0));
        if (m.curve == ParameterCurve::Logarithmic) {
            const Sample minValue = std::max(m.minValue, static_cast<Sample>(1e-6));
            setBaseValue(id, std::exp(std::log(minValue) + clampedNorm * (std::log(m.maxValue) - std::log(minValue))));
        } else {
            setBaseValue(id, m.minValue + clampedNorm * (m.maxValue - m.minValue));
        }
    }

    const ParameterMeta& getMeta(ParamId id) const noexcept { return meta_[static_cast<std::size_t>(id)]; }
    bool isAudioRate(ParamId id) const noexcept { return meta_[static_cast<std::size_t>(id)].isAudioRate; }
    void setUiListener(ParameterStoreUiListener* listener) noexcept { uiListener_ = listener; }
    std::uint32_t revision() const noexcept { return revision_.load(std::memory_order_acquire); }
    ReadScope pinReadBank() const noexcept { return ReadScope(*this); }

    std::optional<ParamId> findByStableKey(std::string_view key) const noexcept {
        for (const auto& m : meta_) if (m.stableKey == key) return m.id;
        return std::nullopt;
    }

    ParameterValueSnapshot snapshotValues() const noexcept {
        ParameterValueSnapshot snapshot{};
        std::uint8_t bank = activeBank_.load(std::memory_order_acquire);
        do {
            for (std::size_t i = 0; i < snapshot.size(); ++i) snapshot[i] = baseValues_[bank][i].load(std::memory_order_relaxed);
            const std::uint8_t current = activeBank_.load(std::memory_order_acquire);
            if (current == bank) break;
            bank = current;
        } while (true);
        return snapshot;
    }

    ParameterValueSnapshot defaultValues() const noexcept {
        ParameterValueSnapshot snapshot{};
        for (std::size_t i = 0; i < snapshot.size(); ++i) snapshot[i] = meta_[i].defaultValue;
        return snapshot;
    }
    void commitValues(const ParameterValueSnapshot& values) noexcept {
        const std::uint8_t current = activeBank_.load(std::memory_order_acquire);
        const std::uint8_t next = static_cast<std::uint8_t>(1 - current);
        for (std::size_t i = 0; i < values.size(); ++i) {
            const auto& meta = meta_[i];
            const Sample value = std::isfinite(values[i]) ? std::clamp(values[i], meta.minValue, meta.maxValue) : meta.defaultValue;
            baseValues_[next][i].store(value, std::memory_order_relaxed);
        }
        activeBank_.store(next, std::memory_order_release);
        revision_.fetch_add(1, std::memory_order_release);
    }

    void resetToDefaults() noexcept { commitValues(defaultValues()); }

private:
    static constexpr std::uint8_t kNoPinnedBank = 0xFF;
    void beginPinnedRead() const noexcept { pinnedReadBank_.store(activeBank_.load(std::memory_order_acquire), std::memory_order_release); }
    void endPinnedRead() const noexcept { pinnedReadBank_.store(kNoPinnedBank, std::memory_order_release); }

    void registerParam(ParamId id, std::string_view name, Sample minVal, Sample maxVal, Sample defVal, DisplayMode mode, bool audioRate = false) noexcept {
        const auto idx = static_cast<std::size_t>(id);
        meta_[idx] = { id, getStableKey(id), name, minVal, maxVal, defVal, mode, inferCurve(minVal, mode), audioRate };
    }

    static ParameterCurve inferCurve(Sample minValue, DisplayMode mode) noexcept {
        const bool logUnit = mode == DisplayMode::FrequencyHz || mode == DisplayMode::TimeMs || mode == DisplayMode::TimeSec;
        return (logUnit && minValue > static_cast<Sample>(0.0)) ? ParameterCurve::Logarithmic : ParameterCurve::Linear;
    }

    void initMetadata() noexcept {
        registerParam(ParamId::UiTheme, "UI Theme", 0.0f, 1.0f, 0.0f, DisplayMode::Choice, false);

        registerParam(ParamId::Osc1Shape,        "Osc 1 Shape",             0.0f, 13.0f,   2.0f, DisplayMode::Choice,     false);
        registerParam(ParamId::Osc1ShapeParam,   "Osc 1 Shape Param",       0.0f,  1.0f,   0.5f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc1EdgeSlew,     "Osc 1 Edge Slew",         0.0f,  1.0f,   0.1f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc1PitchSemis,   "Osc 1 Source Pitch",    -48.0f, 48.0f,   0.0f, DisplayMode::Semitones,  true);
        registerParam(ParamId::Osc1PitchCents,   "Osc 1 Source Fine Tune",-100.0f,100.0f,   0.0f, DisplayMode::Cents,      true);
        registerParam(ParamId::Osc1PitchBendRange,"Osc 1 Pitch Bend Range",-24.0f, 24.0f,   2.0f, DisplayMode::Semitones,  false);
        registerParam(ParamId::Osc1PhaseOffset,  "Osc 1 Phase",             0.0f,  1.0f,   0.0f, DisplayMode::Percentage, true);
        registerParam(ParamId::Osc1PhaseStretch, "Osc 1 Stretch",           0.1f,  8.0f,   1.0f, DisplayMode::Linear,     true);
        registerParam(ParamId::Osc1Bend,         "Osc 1 Bend",             -0.98f, 0.98f,  0.0f, DisplayMode::Percentage, true);
        registerParam(ParamId::Osc1Fold,         "Osc 1 Fold",              1.0f, 12.0f,   1.0f, DisplayMode::Linear,     true);
        registerParam(ParamId::Osc1Skew,         "Osc 1 Skew",              0.05f, 0.95f,  0.5f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc1Rectify,      "Osc 1 Rectify",           0.0f,  1.0f,   0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc1Level,        "Osc 1 Level",             0.0f,  1.0f,   0.8f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc1Pan,          "Osc 1 Pan",              -1.0f,  1.0f,   0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc1FoldOffset,   "Osc 1 Fold Offset",      -1.0f,  1.0f,   0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc1UnisonVoices, "Osc 1 Unison Voices",     1.0f,  8.0f,   1.0f, DisplayMode::Choice,     false);
        registerParam(ParamId::Osc1UnisonDetune, "Osc 1 Unison Detune",     0.0f,  1.0f,   0.2f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc1UnisonHarmonize,"Osc 1 Unison Harmonize",0.0f,  1.0f,   0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc1UnisonSpread, "Osc 1 Unison Spread",     0.0f,  1.0f,  0.85f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc1Drift,        "Osc 1 Analog Drift",      0.0f,  1.0f,   0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc1FeedbackAmount,    "Osc 1 Feedback Amount",    -1.0f, 1.0f, 0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc1FeedbackTranspose, "Osc 1 Feedback Pitch",    -24.0f,24.0f, 0.0f, DisplayMode::Semitones,  false);
        registerParam(ParamId::Osc1FeedbackTune,      "Osc 1 Feedback Fine Tune",-100.0f,100.0f,0.0f, DisplayMode::Cents,      false);

        registerParam(ParamId::Osc2Shape,           "Osc 2 Shape",             0.0f, 13.0f,   1.0f, DisplayMode::Choice,     false);
        registerParam(ParamId::Osc2ShapeParam,      "Osc 2 Shape Param",       0.0f,  1.0f,   0.5f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc2EdgeSlew,        "Osc 2 Edge Slew",         0.0f,  1.0f,   0.1f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc2PitchSemis,      "Osc 2 Source Pitch",    -48.0f, 48.0f,   0.0f, DisplayMode::Semitones,  true);
        registerParam(ParamId::Osc2PitchCents,      "Osc 2 Source Fine Tune",-100.0f,100.0f,   0.0f, DisplayMode::Cents,      true);
        registerParam(ParamId::Osc2PitchBendRange,  "Osc 2 Pitch Bend Range",-24.0f, 24.0f,   2.0f, DisplayMode::Semitones,  false);
        registerParam(ParamId::Osc2PhaseOffset,     "Osc 2 Phase",             0.0f,  1.0f,   0.0f, DisplayMode::Percentage, true);
        registerParam(ParamId::Osc2PhaseStretch,    "Osc 2 Stretch",           0.1f,  8.0f,   1.0f, DisplayMode::Linear,     true);
        registerParam(ParamId::Osc2Bend,            "Osc 2 Bend",             -0.98f, 0.98f,  0.0f, DisplayMode::Percentage, true);
        registerParam(ParamId::Osc2Fold,            "Osc 2 Fold",              1.0f, 12.0f,   1.0f, DisplayMode::Linear,     true);
        registerParam(ParamId::Osc2Skew,            "Osc 2 Skew",              0.05f, 0.95f,  0.5f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc2Rectify,         "Osc 2 Rectify",           0.0f,  1.0f,   0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc2Level,           "Osc 2 Level",             0.0f,  1.0f,   0.8f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc2Pan,             "Osc 2 Pan",              -1.0f,  1.0f,   0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc2FoldOffset,      "Osc 2 Fold Offset",      -1.0f,  1.0f,   0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc2UnisonVoices,    "Osc 2 Unison Voices",     1.0f,  8.0f,   1.0f, DisplayMode::Choice,     false);
        registerParam(ParamId::Osc2UnisonDetune,    "Osc 2 Unison Detune",     0.0f,  1.0f,   0.2f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc2UnisonHarmonize, "Osc 2 Unison Harmonize",  0.0f,  1.0f,   0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc2UnisonSpread,    "Osc 2 Unison Spread",     0.0f,  1.0f,  0.85f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc2Drift,           "Osc 2 Analog Drift",      0.0f,  1.0f,   0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc2FeedbackAmount,    "Osc 2 Feedback Amount",    -1.0f, 1.0f, 0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc2FeedbackTranspose, "Osc 2 Feedback Pitch",    -24.0f,24.0f, 0.0f, DisplayMode::Semitones,  false);
        registerParam(ParamId::Osc2FeedbackTune,      "Osc 2 Feedback Fine Tune",-100.0f,100.0f,0.0f, DisplayMode::Cents,      false);

        registerParam(ParamId::SubShape,           "Sub Shape",             0.0f, 13.0f,  0.0f, DisplayMode::Choice,     false);
        registerParam(ParamId::SubShapeParam,      "Sub Shape Param",       0.0f,  1.0f,  0.5f, DisplayMode::Percentage, false);
        registerParam(ParamId::SubEdgeSlew,        "Sub Edge Slew",         0.0f,  1.0f,  0.1f, DisplayMode::Percentage, false);
        registerParam(ParamId::SubPhaseOffset,     "Sub Phase",             0.0f,  1.0f,  0.0f, DisplayMode::Percentage, true);
        registerParam(ParamId::SubPhaseStretch,    "Sub Stretch",           0.1f,  8.0f,  1.0f, DisplayMode::Linear,     true);
        registerParam(ParamId::SubBend,            "Sub Bend",             -0.98f, 0.98f, 0.0f, DisplayMode::Percentage, true);
        registerParam(ParamId::SubFold,            "Sub Fold",              1.0f, 12.0f,  1.0f, DisplayMode::Linear,     true);
        registerParam(ParamId::SubSkew,            "Sub Skew",              0.05f, 0.95f, 0.5f, DisplayMode::Percentage, false);
        registerParam(ParamId::SubRectify,         "Sub Rectify",           0.0f,  1.0f,  0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::SubFoldOffset,      "Sub Fold Offset",      -1.0f,  1.0f,  0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::SubUnisonVoices,    "Sub Unison Voices",     1.0f,  8.0f,  1.0f, DisplayMode::Choice,     false);
        registerParam(ParamId::SubUnisonDetune,    "Sub Unison Detune",     0.0f,  1.0f,  0.2f, DisplayMode::Percentage, false);
        registerParam(ParamId::SubUnisonHarmonize, "Sub Unison Harmonize",  0.0f,  1.0f,  0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::SubUnisonSpread,    "Sub Unison Spread",     0.0f,  1.0f, 0.85f, DisplayMode::Percentage, false);
        registerParam(ParamId::SubOctaveDown,      "Sub -2 Octaves",        0.0f,  1.0f,  0.0f, DisplayMode::Toggle,     false);
        registerParam(ParamId::SubLevel,           "Sub Level",             0.0f,  1.0f,  0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::SubPan,             "Sub Pan",              -1.0f,  1.0f,  0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::SubPitchBendRange,  "Sub Pitch Bend Range", -24.0f, 24.0f,  2.0f, DisplayMode::Semitones,  false);
        registerParam(ParamId::SubDrift,           "Sub Analog Drift",      0.0f,  1.0f,  0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::SubFeedbackAmount,    "Sub Feedback Amount",    -1.0f, 1.0f, 0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::SubFeedbackTranspose, "Sub Feedback Pitch",    -24.0f,24.0f, 0.0f, DisplayMode::Semitones,  false);
        registerParam(ParamId::SubFeedbackTune,      "Sub Feedback Fine Tune",-100.0f,100.0f,0.0f, DisplayMode::Cents,      false);

        registerParam(ParamId::OscModSource,    "Osc Mod Source",     0.0f, 1.0f, 0.0f, DisplayMode::Choice,     false);
        registerParam(ParamId::OscModFmMode,    "Osc Mod FM Mode",    0.0f, 2.0f, 0.0f, DisplayMode::Choice,     false);
        registerParam(ParamId::OscModFmDepth,   "Osc Mod FM/X-Depth", 0.0f, 1.0f, 0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::OscModWarpMode,  "Osc Mod Warp Mode",  0.0f, 1.0f, 0.0f, DisplayMode::Choice,     false);
        registerParam(ParamId::OscModWarpDepth, "Osc Mod Warp Depth",-1.0f, 1.0f, 0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::OscModAmpMode,   "Osc Mod Amp Mode",   0.0f, 1.0f, 0.0f, DisplayMode::Choice,     false);
        registerParam(ParamId::OscModAmpMix,    "Osc Mod RM/AM Mix",  0.0f, 1.0f, 0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::OscModSyncMode,  "Osc Mod Sync Mode",  0.0f, 2.0f, 0.0f, DisplayMode::Choice,     false);

        registerParam(ParamId::NoiseColor,     "Noise Color",     -1.0f,     1.0f,     0.0f, DisplayMode::Percentage,  false);
        registerParam(ParamId::NoiseRate,      "Noise Rate",      10.0f, 24000.0f, 24000.0f, DisplayMode::FrequencyHz, false);
        registerParam(ParamId::NoiseDensity,   "Noise Density",    0.0f,     1.0f,     1.0f, DisplayMode::Percentage,  false);
        registerParam(ParamId::NoiseResonance, "Noise Resonance",  0.0f,     1.0f,     0.0f, DisplayMode::Percentage,  false);
        registerParam(ParamId::NoiseDrive,     "Noise Drive",      1.0f,    10.0f,     1.0f, DisplayMode::Linear,      false);
        registerParam(ParamId::NoiseLevel,     "Noise Level",      0.0f,     1.0f,     0.0f, DisplayMode::Percentage,  false);
        registerParam(ParamId::NoisePan,       "Noise Pan",       -1.0f,     1.0f,     0.0f, DisplayMode::Percentage,  false);

        registerParam(ParamId::Filter1Type,         "Filter 1 Type",          0.0f,  5.0f,     0.0f, DisplayMode::Choice,      false);
        registerParam(ParamId::Filter1Cutoff,       "Filter 1 Cutoff",       20.0f, 20000.0f, 20000.0f, DisplayMode::FrequencyHz, true);
        registerParam(ParamId::Filter1Resonance,    "Filter 1 Resonance",     0.0f,  1.0f,     0.0f, DisplayMode::Percentage,  false);
        registerParam(ParamId::Filter1Drive,        "Filter 1 Drive",         1.0f, 10.0f,     1.0f, DisplayMode::Linear,      false);
        registerParam(ParamId::Filter1Slope,        "Filter 1 Slope",         0.0f,  3.0f,     0.0f, DisplayMode::Choice,      false);
        registerParam(ParamId::Filter1Morph,        "Filter 1 Morph",         0.0f,  1.0f,     0.0f, DisplayMode::Percentage,  true);
        registerParam(ParamId::Filter1KeyTrack,     "Filter 1 Key Track",     0.0f,  1.0f,     0.0f, DisplayMode::Percentage,  false);
        registerParam(ParamId::Filter1EnvAmount,    "Filter 1 Env Amount",   -1.0f,  1.0f,     0.0f, DisplayMode::Percentage,  false);
        registerParam(ParamId::Filter1CutoffSpread, "Filter 1 Cutoff Spread",-12.0f, 12.0f,     0.0f, DisplayMode::Semitones,   false);
        registerParam(ParamId::Filter1Enabled,      "Filter 1 On",            0.0f,  1.0f,     1.0f, DisplayMode::Toggle,      false);
        registerParam(ParamId::FilterRouting,       "Filter Routing",         0.0f,  2.0f,     0.0f, DisplayMode::Choice,      false);

        registerParam(ParamId::Filter2Enabled,      "Filter 2 On",            0.0f,  1.0f,     0.0f, DisplayMode::Toggle,      false);
        registerParam(ParamId::Filter2Type,         "Filter 2 Type",          0.0f,  5.0f,     0.0f, DisplayMode::Choice,      false);
        registerParam(ParamId::Filter2Cutoff,       "Filter 2 Cutoff",       20.0f, 20000.0f, 20000.0f, DisplayMode::FrequencyHz, true);
        registerParam(ParamId::Filter2Resonance,    "Filter 2 Resonance",     0.0f,  1.0f,     0.0f, DisplayMode::Percentage,  false);
        registerParam(ParamId::Filter2Drive,        "Filter 2 Drive",         1.0f, 10.0f,     1.0f, DisplayMode::Linear,      false);
        registerParam(ParamId::Filter2Slope,        "Filter 2 Slope",         0.0f,  3.0f,     0.0f, DisplayMode::Choice,      false);
        registerParam(ParamId::Filter2Morph,        "Filter 2 Morph",         0.0f,  1.0f,     0.0f, DisplayMode::Percentage,  true);
        registerParam(ParamId::Filter2KeyTrack,     "Filter 2 Key Track",     0.0f,  1.0f,     0.0f, DisplayMode::Percentage,  false);
        registerParam(ParamId::Filter2EnvAmount,    "Filter 2 Env Amount",   -1.0f,  1.0f,     0.0f, DisplayMode::Percentage,  false);
        registerParam(ParamId::Filter2CutoffSpread, "Filter 2 Cutoff Spread",-12.0f, 12.0f,     0.0f, DisplayMode::Semitones,   false);

        registerParam(ParamId::FormantEnabled,   "Formant On",            0.0f,  1.0f, 0.0f, DisplayMode::Toggle,     false);
        registerParam(ParamId::FormantX,         "Formant X",             0.0f,  1.0f, 0.5f, DisplayMode::Percentage, false);
        registerParam(ParamId::FormantY,         "Formant Y",           0.0f,  1.0f, 0.5f, DisplayMode::Percentage, false);
        registerParam(ParamId::FormantShift,     "Formant Shift",       -24.0f, 24.0f, 0.0f, DisplayMode::Semitones,  false);
        registerParam(ParamId::FormantResonance, "Formant Resonance",     0.0f,  1.0f, 0.5f, DisplayMode::Percentage, false);
        registerParam(ParamId::FormantMix,       "Formant Mix",           0.0f,  1.0f, 1.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::FormantSpread,    "Formant Stereo Spread", 0.0f,  1.0f, 0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::FormantMode,      "Formant Character",     0.0f,  3.0f, 0.0f, DisplayMode::Choice,     false);
        registerParam(ParamId::FormantDrive,     "Formant Pre-Drive",     1.0f,  6.0f, 1.0f, DisplayMode::Linear,     false);
        registerParam(ParamId::Env1Attack,  "Env 1 Attack",  0.001f, 10.0f, 0.01f, DisplayMode::TimeSec,    false);
        registerParam(ParamId::Env1Hold,    "Env 1 Hold",    0.0f,   5.0f,  0.0f,  DisplayMode::TimeSec,    false);
        registerParam(ParamId::Env1Decay,   "Env 1 Decay",   0.001f, 10.0f, 0.3f,  DisplayMode::TimeSec,    false);
        registerParam(ParamId::Env1Sustain, "Env 1 Sustain", 0.0f,   1.0f,  0.8f,  DisplayMode::Percentage, false);
        registerParam(ParamId::Env1Release, "Env 1 Release", 0.001f, 15.0f, 0.25f, DisplayMode::TimeSec,    false);

        static constexpr std::array<std::string_view, 7> kEnvNames = {
            "Env 2", "Env 3", "Env 4", "Env 5", "Env 6", "Env 7", "Env 8"
        };
        static constexpr std::array<std::string_view, kParamsPerDahdsr> kEnvSuffixes = {
            "Delay", "Attack", "Hold", "Decay", "Sustain", "Release"
        };
        struct EnvLabel { char data[20]{}; std::size_t len{ 0 }; constexpr std::string_view view() const noexcept { return { data, len }; } };
        static constexpr auto kEnvLabels = []() constexpr {
            std::array<std::array<EnvLabel, kParamsPerDahdsr>, 7> table{};
            for (std::size_t i = 0; i < 7; ++i)
                for (std::size_t f = 0; f < kParamsPerDahdsr; ++f) {
                    auto& dst = table[i][f];
                    for (char c : kEnvNames[i]) dst.data[dst.len++] = c;
                    dst.data[dst.len++] = ' ';
                    for (char c : kEnvSuffixes[f]) dst.data[dst.len++] = c;
                }
            return table;
        }();

        for (std::size_t envIdx = 1; envIdx < kNumEnvelopes; ++envIdx) {
            const auto& lbls = kEnvLabels[envIdx - 1];
            auto lbl = [&](EnvField f) noexcept { return lbls[static_cast<std::size_t>(f)].view(); };
            registerParam(envParamId(envIdx, EnvField::Delay),   lbl(EnvField::Delay),   0.0f,   10.0f, 0.0f,  DisplayMode::TimeSec,    false);
            registerParam(envParamId(envIdx, EnvField::Attack),  lbl(EnvField::Attack),  0.001f, 10.0f, 0.01f, DisplayMode::TimeSec,    false);
            registerParam(envParamId(envIdx, EnvField::Hold),    lbl(EnvField::Hold),    0.0f,   5.0f,  0.0f,  DisplayMode::TimeSec,    false);
            registerParam(envParamId(envIdx, EnvField::Decay),   lbl(EnvField::Decay),   0.001f, 10.0f, 0.35f, DisplayMode::TimeSec,    false);
            registerParam(envParamId(envIdx, EnvField::Sustain), lbl(EnvField::Sustain), 0.0f,   1.0f,  0.0f,  DisplayMode::Percentage, false);
            registerParam(envParamId(envIdx, EnvField::Release), lbl(EnvField::Release), 0.001f, 15.0f, 0.25f, DisplayMode::TimeSec,    false);
        }

        static constexpr std::array<std::string_view, 8> kLfoPrefixes = { "LFO 1", "LFO 2", "LFO 3", "LFO 4", "LFO 5", "LFO 6", "Poly LFO 1", "Poly LFO 2" };
        static constexpr std::array<std::string_view, kParamsPerLfo> kLfoSuffixes = {
            "Shape", "Rate", "Depth", "Category", "Shape Param", "Edge Slew", "Phase", "Stretch",
            "Skew", "Bend", "Fold", "Fold Offset", "Rectify", "Trigger", "Rate Mode", "Period",
            "Division", "Modifier", "Fade In", "Slew", "Bipolar", "One-Shot"
        };
        struct FixedLabel { char data[28]{}; std::size_t len{ 0 }; constexpr std::string_view view() const noexcept { return { data, len }; } };
        static constexpr auto kLfoDisplayLabels = []() constexpr {
            std::array<std::array<FixedLabel, kParamsPerLfo>, 8> table{};
            for (std::size_t i = 0; i < 8; ++i)
                for (std::size_t f = 0; f < kParamsPerLfo; ++f) {
                    auto& dst = table[i][f];
                    for (char c : kLfoPrefixes[i]) dst.data[dst.len++] = c;
                    dst.data[dst.len++] = ' ';
                    for (char c : kLfoSuffixes[f]) dst.data[dst.len++] = c;
                }
            return table;
        }();

        for (std::size_t idx = 0; idx < 8; ++idx) {
            const auto& labels = kLfoDisplayLabels[idx];
            auto lbl = [&](LfoField f) noexcept { return labels[static_cast<std::size_t>(f)].view(); };
            registerParam(lfoParamId(idx, LfoField::Shape),        lbl(LfoField::Shape),        0.0f,  13.0f,  0.0f, DisplayMode::Choice,      false);
            registerParam(lfoParamId(idx, LfoField::Rate),         lbl(LfoField::Rate),         0.01f, 100.0f, 1.0f, DisplayMode::FrequencyHz, false);
            registerParam(lfoParamId(idx, LfoField::Depth),        lbl(LfoField::Depth),        0.0f,  1.0f,   1.0f, DisplayMode::Percentage,  false);
            registerParam(lfoParamId(idx, LfoField::Category),     lbl(LfoField::Category),     0.0f,  5.0f,   0.0f, DisplayMode::Choice,      false);            registerParam(lfoParamId(idx, LfoField::ShapeParam),   lbl(LfoField::ShapeParam),   0.0f,  1.0f,   0.5f, DisplayMode::Percentage,  false);
            registerParam(lfoParamId(idx, LfoField::EdgeSlew),     lbl(LfoField::EdgeSlew),     0.0f,  1.0f,   0.0f, DisplayMode::Percentage,  false);
            registerParam(lfoParamId(idx, LfoField::PhaseOffset),  lbl(LfoField::PhaseOffset),  0.0f,  1.0f,   0.0f, DisplayMode::Percentage,  false);
            registerParam(lfoParamId(idx, LfoField::PhaseStretch), lbl(LfoField::PhaseStretch), 0.1f,  8.0f,   1.0f, DisplayMode::Linear,      false);
            registerParam(lfoParamId(idx, LfoField::Skew),         lbl(LfoField::Skew),         0.05f, 0.95f,  0.5f, DisplayMode::Percentage,  false);
            registerParam(lfoParamId(idx, LfoField::Bend),         lbl(LfoField::Bend),        -0.98f, 0.98f,  0.0f, DisplayMode::Percentage,  false);
            registerParam(lfoParamId(idx, LfoField::Fold),         lbl(LfoField::Fold),         1.0f,  12.0f,  1.0f, DisplayMode::Linear,      false);
            registerParam(lfoParamId(idx, LfoField::FoldOffset),   lbl(LfoField::FoldOffset),  -1.0f,  1.0f,   0.0f, DisplayMode::Percentage,  false);
            registerParam(lfoParamId(idx, LfoField::Rectify),      lbl(LfoField::Rectify),      0.0f,  1.0f,   0.0f, DisplayMode::Percentage,  false);
            registerParam(lfoParamId(idx, LfoField::TriggerMode),  lbl(LfoField::TriggerMode),  0.0f,  2.0f,   1.0f, DisplayMode::Choice,      false);
            registerParam(lfoParamId(idx, LfoField::RateMode),     lbl(LfoField::RateMode),     0.0f,  2.0f,   0.0f, DisplayMode::Choice,      false);
            registerParam(lfoParamId(idx, LfoField::PeriodSec),    lbl(LfoField::PeriodSec),    0.002f,60.0f,  1.0f, DisplayMode::TimeSec,     false);
            registerParam(lfoParamId(idx, LfoField::Division),     lbl(LfoField::Division),     0.0f,  13.0f,  6.0f, DisplayMode::Choice,      false);
            registerParam(lfoParamId(idx, LfoField::Modifier),     lbl(LfoField::Modifier),     0.0f,  2.0f,   0.0f, DisplayMode::Choice,      false);
            registerParam(lfoParamId(idx, LfoField::FadeIn),       lbl(LfoField::FadeIn),       0.0f,  10.0f,  0.0f, DisplayMode::TimeSec,     false);
            registerParam(lfoParamId(idx, LfoField::OutputSlew),   lbl(LfoField::OutputSlew),   0.0f,  500.0f, 0.0f, DisplayMode::TimeMs,      false);
            registerParam(lfoParamId(idx, LfoField::Bipolar),      lbl(LfoField::Bipolar),      0.0f,  1.0f,   1.0f, DisplayMode::Toggle,      false);
            registerParam(lfoParamId(idx, LfoField::OneShot),      lbl(LfoField::OneShot),      0.0f,  1.0f,   0.0f, DisplayMode::Toggle,      false);
        }
        registerParam(ParamId::SpatialWidth,     "Spatial Width",  0.0f,   2.0f,   1.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::SpatialRandomPos, "Voice Spread",   0.0f,   1.0f,   0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::MasterGain,       "Master Gain",    0.0f,   1.5f,   0.8f, DisplayMode::Percentage, false);
        registerParam(ParamId::MasterBpm,        "Master Tempo",  40.0f, 300.0f, 120.0f, DisplayMode::Linear,     false);

        registerParam(ParamId::ArpEnabled,      "Arp On",       0.0f, 1.0f,  0.0f, DisplayMode::Toggle,     false);
        registerParam(ParamId::ArpLatch,        "Arp Latch",    0.0f, 1.0f,  0.0f, DisplayMode::Toggle,     false);
        registerParam(ParamId::ArpPattern,      "Arp Pattern",  0.0f, 8.0f,  0.0f, DisplayMode::Choice,     false);
        registerParam(ParamId::ArpDivision,     "Arp Division", 0.0f, 8.0f,  6.0f, DisplayMode::Choice,     false);
        registerParam(ParamId::ArpModifier,     "Arp Modifier", 0.0f, 2.0f,  0.0f, DisplayMode::Choice,     false);
        registerParam(ParamId::ArpOctaves,      "Arp Octaves",  1.0f, 4.0f,  1.0f, DisplayMode::Linear,     false);
        registerParam(ParamId::ArpGate,         "Arp Gate",     0.05f,1.0f,  0.5f, DisplayMode::Percentage, false);
        registerParam(ParamId::ArpSwing,        "Arp Swing",    0.0f, 0.75f, 0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::ArpVelocityMode, "Arp Velocity", 0.0f, 3.0f,  0.0f, DisplayMode::Choice,     false);
        registerParam(ParamId::VoiceMode,       "Voice Mode",     0.0f, 2.0f,  0.0f, DisplayMode::Choice, false);
        registerParam(ParamId::MaxPolyphony,    "Max Polyphony",  1.0f, static_cast<Sample>(kMaxPolyphony), static_cast<Sample>(kMaxPolyphony), DisplayMode::Linear, false);

        registerParam(ParamId::FxRoutingOrder,     "Effects Order",       0.0f, 119.0f,   0.0f,   DisplayMode::Choice,      false);
        registerParam(ParamId::FxDistEnabled,      "Distortion On",       0.0f,   1.0f,   0.0f,   DisplayMode::Toggle,      false);
        registerParam(ParamId::FxDistMode,         "Distortion Mode",     0.0f,   7.0f,   0.0f,   DisplayMode::Choice,      false);
        registerParam(ParamId::FxDistDrive,        "Distortion Drive",    1.0f,  20.0f,   2.5f,   DisplayMode::Linear,      false);
        registerParam(ParamId::FxDistTone,         "Distortion Tone",   200.0f, 18000.0f, 8500.0f, DisplayMode::FrequencyHz, false);
        registerParam(ParamId::FxDistMix,          "Distortion Mix",      0.0f,   1.0f,   0.5f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::FxDistBias,         "Distortion Bias",     0.0f,   1.0f,   0.0f,   DisplayMode::Percentage,  false);

        registerParam(ParamId::FxChorusEnabled,    "Chorus On",           0.0f,   1.0f,   0.0f,   DisplayMode::Toggle,      false);
        registerParam(ParamId::FxChorusMode,       "Chorus Mode",         0.0f,   6.0f,   0.0f,   DisplayMode::Choice,      false);
        registerParam(ParamId::FxChorusRate,       "Chorus Rate",         0.05f,  8.0f,   0.65f,  DisplayMode::FrequencyHz, false);
        registerParam(ParamId::FxChorusDepth,      "Chorus Depth",        0.0f,   1.0f,   0.45f,  DisplayMode::Percentage,  false);
        registerParam(ParamId::FxChorusFeedback,   "Chorus Feedback",    -0.85f,  0.85f,  0.15f,  DisplayMode::Percentage,  false);
        registerParam(ParamId::FxChorusMix,        "Chorus Mix",          0.0f,   1.0f,   0.45f,  DisplayMode::Percentage,  false);
        registerParam(ParamId::FxChorusSpread,     "Chorus Spread",       0.0f,   1.0f,   0.5f,   DisplayMode::Percentage,  false);

        registerParam(ParamId::FxDelayEnabled,     "Delay On",            0.0f,   1.0f,   0.0f,   DisplayMode::Toggle,      false);
        registerParam(ParamId::FxDelayMode,        "Delay Mode",          0.0f,   5.0f,   1.0f,   DisplayMode::Choice,      false);
        registerParam(ParamId::FxDelaySync,        "Delay Tempo Sync",    0.0f,   1.0f,   1.0f,   DisplayMode::Toggle,      false);
        registerParam(ParamId::FxDelayTimeMs,      "Delay Time",         10.0f, 2000.0f, 375.0f,  DisplayMode::TimeMs,      false);
        registerParam(ParamId::FxDelayDivision,    "Delay Division",      0.0f,   8.0f,   4.0f,   DisplayMode::Choice,      false);
        registerParam(ParamId::FxDelayFeedback,    "Delay Feedback",      0.0f,   0.95f,  0.42f,  DisplayMode::Percentage,  false);
        registerParam(ParamId::FxDelayTone,        "Delay Tone",        300.0f, 16000.0f, 5500.0f, DisplayMode::FrequencyHz, false);
        registerParam(ParamId::FxDelayMix,         "Delay Mix",           0.0f,   1.0f,   0.35f,  DisplayMode::Percentage,  false);
        registerParam(ParamId::FxDelayMod,         "Delay Modulation",    0.0f,   1.0f,   0.0f,   DisplayMode::Percentage,  false);

        registerParam(ParamId::FxReverbEnabled,    "Reverb On",           0.0f,   1.0f,   0.0f,   DisplayMode::Toggle,      false);
        registerParam(ParamId::FxReverbMode,       "Reverb Mode",         0.0f,   5.0f,   0.0f,   DisplayMode::Choice,      false);
        registerParam(ParamId::FxReverbSize,       "Reverb Size",         0.05f,  1.0f,   0.62f,  DisplayMode::Percentage,  false);
        registerParam(ParamId::FxReverbPreDelay,   "Reverb Pre-Delay",    0.0f,   0.15f,  0.015f, DisplayMode::TimeSec,     false);
        registerParam(ParamId::FxReverbDamping,    "Reverb Damping",      0.0f,   1.0f,   0.45f,  DisplayMode::Percentage,  false);
        registerParam(ParamId::FxReverbWidth,      "Reverb Width",        0.0f,   1.0f,   0.90f,  DisplayMode::Percentage,  false);
        registerParam(ParamId::FxReverbMix,        "Reverb Mix",          0.0f,   1.0f,   0.32f,  DisplayMode::Percentage,  false);
        registerParam(ParamId::FxReverbLowCut,     "Reverb Low-Cut",     20.0f, 600.0f,  85.0f,   DisplayMode::FrequencyHz, false);

        registerParam(ParamId::FxCompEnabled,      "Compressor On",       0.0f,   1.0f,   0.0f,   DisplayMode::Toggle,      false);
        registerParam(ParamId::FxCompMode,         "Compressor Mode",     0.0f,   3.0f,   0.0f,   DisplayMode::Choice,      false);
        registerParam(ParamId::FxCompThreshold,    "Compressor Threshold",-30.0f,  0.0f, -12.0f,   DisplayMode::Decibels,    false);
        registerParam(ParamId::FxCompRatio,        "Compressor Ratio",     1.5f,  10.0f,   3.0f,   DisplayMode::Linear,      false);
        registerParam(ParamId::FxCompMakeup,       "Compressor Makeup",    0.0f,  12.0f,   0.0f,   DisplayMode::Decibels,    false);
        registerParam(ParamId::FxCompMix,          "Compressor Mix",       0.0f,   1.0f,   1.0f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::FxCompAttack,       "Compressor Attack",    0.5f,  80.0f,  10.0f,   DisplayMode::TimeMs,      false);

        registerParam(ParamId::FxLimiterEnabled,   "Limiter On",          0.0f,   1.0f,   1.0f,   DisplayMode::Toggle,      false);
        registerParam(ParamId::FxLimiterMode,      "Limiter Mode",        0.0f,   2.0f,   0.0f,   DisplayMode::Choice,      false);
        registerParam(ParamId::FxLimiterThreshold, "Limiter Threshold", -24.0f,   0.0f,  -2.0f,   DisplayMode::Decibels,    false);
        registerParam(ParamId::FxLimiterCeiling,   "Limiter Ceiling",   -12.0f,   0.0f,  -0.3f,   DisplayMode::Decibels,    false);
        registerParam(ParamId::FxLimiterRelease,   "Limiter Release",     0.01f,  0.50f,  0.08f,  DisplayMode::TimeSec,     false);
        registerParam(ParamId::FxLimiterStereoLink,"Limiter Stereo Link", 0.0f,   1.0f,   1.0f,   DisplayMode::Percentage,  false);

        registerParam(ParamId::Osc1FeedbackAmount,    "Osc 1 Feedback Amount",    -1.0f, 1.0f, 0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc1FeedbackTranspose, "Osc 1 Feedback Pitch",    -24.0f,24.0f, 0.0f, DisplayMode::Semitones,  false);
        registerParam(ParamId::Osc1FeedbackTune,      "Osc 1 Feedback Fine Tune",-100.0f,100.0f,0.0f, DisplayMode::Cents,      false);
        registerParam(ParamId::Osc2FeedbackAmount,    "Osc 2 Feedback Amount",    -1.0f, 1.0f, 0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc2FeedbackTranspose, "Osc 2 Feedback Pitch",    -24.0f,24.0f, 0.0f, DisplayMode::Semitones,  false);
        registerParam(ParamId::Osc2FeedbackTune,      "Osc 2 Feedback Fine Tune",-100.0f,100.0f,0.0f, DisplayMode::Cents,      false);
        registerParam(ParamId::SubFeedbackAmount,     "Sub Feedback Amount",    -1.0f, 1.0f, 0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::SubFeedbackTranspose,  "Sub Feedback Pitch",    -24.0f,24.0f, 0.0f, DisplayMode::Semitones,  false);
        registerParam(ParamId::SubFeedbackTune,       "Sub Feedback Fine Tune",-100.0f,100.0f,0.0f, DisplayMode::Cents,      false);

        registerParam(ParamId::Macro1, "Macro 1", 0.0f, 1.0f, 0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::Macro2, "Macro 2", 0.0f, 1.0f, 0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::Macro3, "Macro 3", 0.0f, 1.0f, 0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::Macro4, "Macro 4", 0.0f, 1.0f, 0.0f, DisplayMode::Percentage, false);
    }

    std::array<ParameterMeta, kNumParameters> meta_{};
    std::array<std::array<std::atomic<Sample>, kNumParameters>, 2> baseValues_{};
    std::atomic<std::uint8_t> activeBank_{ 0 };
    mutable std::atomic<std::uint8_t> pinnedReadBank_{ kNoPinnedBank };
    std::atomic<std::uint32_t> revision_{ 0 };
    ParameterStoreUiListener* uiListener_{ nullptr };
};

} // namespace shield::params
