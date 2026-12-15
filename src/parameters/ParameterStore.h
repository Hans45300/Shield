#pragma once

#include "common/Types.h"
#include "parameters/ParameterIds.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <optional>
#include <string_view>
#include "dsp/shapes/ShapeTypes.h"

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

// Métadonnées statiques immuables d'un paramètre
struct ParameterMeta {
    ParamId id{};
    std::string_view stableKey{};
    std::string_view displayName{};
    Sample minValue{ static_cast<Sample>(0.0) };
    Sample maxValue{ static_cast<Sample>(1.0) };
    Sample defaultValue{ static_cast<Sample>(0.0) };
    DisplayMode displayMode{ DisplayMode::Linear };
    bool isAudioRate{ false }; // Règle "Audio Rate Aware" : identification explicite
};

// Stockage centralisé, lock-free et cache-friendly de tous les paramètres de Shield.
class ParameterStore {
public:
    ParameterStore() noexcept {
        initMetadata();
        resetToDefaults();
    }

    // --- Lecture / Écriture Lock-Free (UI, DAW, Audio, Modulation) ---

    Sample getBaseValue(ParamId id) const noexcept {
        const auto idx = static_cast<std::size_t>(id);
        return baseValues_[idx].load(std::memory_order_relaxed);
    }

    void setBaseValue(ParamId id, Sample value) noexcept {
        const auto idx = static_cast<std::size_t>(id);
        const auto& m = meta_[idx];
        const Sample clamped = std::clamp(value, m.minValue, m.maxValue);
        baseValues_[idx].store(clamped, std::memory_order_relaxed);
    }

    // Lecture / Écriture normalisée [0.0, 1.0] (indispensable pour les DAW VST3/AU)
    Sample getNormalizedValue(ParamId id) const noexcept {
        const auto idx = static_cast<std::size_t>(id);
        const auto& m = meta_[idx];
        const Sample range = m.maxValue - m.minValue;
        if (range <= static_cast<Sample>(0.0)) {
            return static_cast<Sample>(0.0);
        }
        return (getBaseValue(id) - m.minValue) / range;
    }

    void setNormalizedValue(ParamId id, Sample normValue) noexcept {
        const auto idx = static_cast<std::size_t>(id);
        const auto& m = meta_[idx];
        const Sample clampedNorm = std::clamp(normValue, static_cast<Sample>(0.0), static_cast<Sample>(1.0));
        setBaseValue(id, m.minValue + clampedNorm * (m.maxValue - m.minValue));
    }

    // --- Accès aux métadonnées ---

    const ParameterMeta& getMeta(ParamId id) const noexcept {
        return meta_[static_cast<std::size_t>(id)];
    }

    bool isAudioRate(ParamId id) const noexcept {
        return meta_[static_cast<std::size_t>(id)].isAudioRate;
    }

    // Recherche par clé stable (utilisé uniquement lors du chargement de presets, jamais en audio)
    std::optional<ParamId> findByStableKey(std::string_view key) const noexcept {
        for (const auto& m : meta_) {
            if (m.stableKey == key) {
                return m.id;
            }
        }
        return std::nullopt;
    }

    void resetToDefaults() noexcept {
        for (std::size_t i = 0; i < kNumParameters; ++i) {
            baseValues_[i].store(meta_[i].defaultValue, std::memory_order_relaxed);
        }
    }

private:
    void registerParam(ParamId id,
                       std::string_view name,
                       Sample minVal,
                       Sample maxVal,
                       Sample defVal,
                       DisplayMode mode,
                       bool audioRate = false) noexcept {
        const auto idx = static_cast<std::size_t>(id);
        meta_[idx] = ParameterMeta{
            .id = id,
            .stableKey = getStableKey(id),
            .displayName = name,
            .minValue = minVal,
            .maxValue = maxVal,
            .defaultValue = defVal,
            .displayMode = mode,
            .isAudioRate = audioRate
        };
    }

    void initMetadata() noexcept {
        registerParam(ParamId::UiTheme, "UI Theme", 0.0f, 1.0f, 0.0f, DisplayMode::Choice, false);

        // Oscillateur 1 (les 6 paramètres audio-rate sont explicitement marqués true)
        registerParam(ParamId::Osc1Shape,        "Osc 1 Shape",         0.0f, 12.0f,    2.0f,   DisplayMode::Choice,      false);
        registerParam(ParamId::Osc1ShapeParam,   "Osc 1 Shape Param",   0.0f, 1.0f,     0.5f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::Osc1EdgeSlew,     "Osc 1 Edge Slew",     0.0f, 1.0f,     0.1f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::Osc1PitchSemis,   "Osc 1 Pitch",       -48.0f, 48.0f,    0.0f,   DisplayMode::Semitones,   true);
        registerParam(ParamId::Osc1PitchCents,   "Osc 1 Fine",       -100.0f, 100.0f,   0.0f,   DisplayMode::Cents,       true);
        registerParam(ParamId::Osc1PhaseOffset,  "Osc 1 Phase",         0.0f, 1.0f,     0.0f,   DisplayMode::Percentage,  true);
        registerParam(ParamId::Osc1PhaseStretch, "Osc 1 Stretch",       0.1f, 8.0f,     1.0f,   DisplayMode::Linear,      true);
        registerParam(ParamId::Osc1Bend,         "Osc 1 Bend",         -0.98f, 0.98f,   0.0f,   DisplayMode::Percentage,  true);
        registerParam(ParamId::Osc1Fold,         "Osc 1 Fold",          1.0f, 12.0f,    1.0f,   DisplayMode::Linear,      true);
        registerParam(ParamId::Osc1Skew,         "Osc 1 Skew",          0.05f, 0.95f,   0.5f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::Osc1Rectify,      "Osc 1 Rectify",       0.0f, 1.0f,     0.0f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::Osc1Level,        "Osc 1 Level",         0.0f, 1.0f,     0.8f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::Osc1Pan,          "Osc 1 Pan",          -1.0f, 1.0f,     0.0f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::Osc1FoldOffset,      "Osc 1 Fold Offset",      -1.0f, 1.0f, 0.0f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc1UnisonVoices,    "Osc 1 Unison Voices",     1.0f, 8.0f, 1.0f, DisplayMode::Choice,     false);
        registerParam(ParamId::Osc1UnisonDetune,    "Osc 1 Unison Detune",     0.0f, 1.0f, 0.2f, DisplayMode::Percentage, false);
        registerParam(ParamId::Osc1UnisonHarmonize, "Osc 1 Unison Harmonize",  0.0f, 1.0f, 0.0f, DisplayMode::Percentage, false);

        // Oscillateur 2
        registerParam(ParamId::Osc2Shape,           "Osc 2 Shape",            0.0f, 12.0f,    1.0f,   DisplayMode::Choice,      false);
        registerParam(ParamId::Osc2ShapeParam,      "Osc 2 Shape Param",      0.0f, 1.0f,     0.5f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::Osc2EdgeSlew,        "Osc 2 Edge Slew",        0.0f, 1.0f,     0.1f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::Osc2PitchSemis,      "Osc 2 Pitch",          -48.0f, 48.0f,    0.0f,   DisplayMode::Semitones,   true);
        registerParam(ParamId::Osc2PitchCents,      "Osc 2 Fine",          -100.0f, 100.0f,   0.0f,   DisplayMode::Cents,       true);
        registerParam(ParamId::Osc2PhaseOffset,     "Osc 2 Phase",            0.0f, 1.0f,     0.0f,   DisplayMode::Percentage,  true);
        registerParam(ParamId::Osc2PhaseStretch,    "Osc 2 Stretch",          0.1f, 8.0f,     1.0f,   DisplayMode::Linear,      true);
        registerParam(ParamId::Osc2Bend,            "Osc 2 Bend",            -0.98f, 0.98f,   0.0f,   DisplayMode::Percentage,  true);
        registerParam(ParamId::Osc2Fold,            "Osc 2 Fold",             1.0f, 12.0f,    1.0f,   DisplayMode::Linear,      true);
        registerParam(ParamId::Osc2Skew,            "Osc 2 Skew",             0.05f, 0.95f,   0.5f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::Osc2Rectify,         "Osc 2 Rectify",          0.0f, 1.0f,     0.0f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::Osc2Level,           "Osc 2 Level",            0.0f, 1.0f,     0.8f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::Osc2Pan,             "Osc 2 Pan",             -1.0f, 1.0f,     0.0f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::Osc2FoldOffset,      "Osc 2 Fold Offset",     -1.0f, 1.0f,     0.0f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::Osc2UnisonVoices,    "Osc 2 Unison Voices",    1.0f, 8.0f,     1.0f,   DisplayMode::Choice,      false);
        registerParam(ParamId::Osc2UnisonDetune,    "Osc 2 Unison Detune",    0.0f, 1.0f,     0.2f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::Osc2UnisonHarmonize, "Osc 2 Unison Harmonize", 0.0f, 1.0f,     0.0f,   DisplayMode::Percentage,  false);

        // Sub Oscillator
        registerParam(ParamId::SubShape,           "Sub Shape",            0.0f,  12.0f,  0.0f,   DisplayMode::Choice,      false);
        registerParam(ParamId::SubShapeParam,      "Sub Shape Param",      0.0f,   1.0f,  0.5f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::SubEdgeSlew,        "Sub Edge Slew",        0.0f,   1.0f,  0.1f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::SubPhaseOffset,     "Sub Phase",            0.0f,   1.0f,  0.0f,   DisplayMode::Percentage,  true);
        registerParam(ParamId::SubPhaseStretch,    "Sub Stretch",          0.1f,   8.0f,  1.0f,   DisplayMode::Linear,      true);
        registerParam(ParamId::SubBend,            "Sub Bend",            -0.98f,  0.98f, 0.0f,   DisplayMode::Percentage,  true);
        registerParam(ParamId::SubFold,            "Sub Fold",             1.0f,  12.0f,  1.0f,   DisplayMode::Linear,      true);
        registerParam(ParamId::SubSkew,            "Sub Skew",             0.05f,  0.95f, 0.5f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::SubRectify,         "Sub Rectify",          0.0f,   1.0f,  0.0f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::SubFoldOffset,      "Sub Fold Offset",     -1.0f,   1.0f,  0.0f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::SubUnisonVoices,    "Sub Unison Voices",    1.0f,   8.0f,  1.0f,   DisplayMode::Choice,      false);
        registerParam(ParamId::SubUnisonDetune,    "Sub Unison Detune",    0.0f,   1.0f,  0.2f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::SubUnisonHarmonize, "Sub Unison Harmonize", 0.0f,   1.0f,  0.0f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::SubOctaveDown,      "Sub -2 Octaves",       0.0f,   1.0f,  0.0f,   DisplayMode::Toggle,      false);
        registerParam(ParamId::SubLevel,           "Sub Level",            0.0f,   1.0f,  0.0f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::SubPan,             "Sub Pan",             -1.0f,   1.0f,  0.0f,   DisplayMode::Percentage,  false);

        // Noise Generator
        registerParam(ParamId::NoiseColor,         "Noise Color",          0.0f,   2.0f,  0.0f,   DisplayMode::Choice,      false);
        registerParam(ParamId::NoiseRate,          "Noise Rate",          10.0f, 24000.0f, 24000.0f, DisplayMode::FrequencyHz, false);
        registerParam(ParamId::NoiseDensity,       "Noise Density",        0.0f,   1.0f,  1.0f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::NoiseResonance,     "Noise Resonance",      0.0f,   1.0f,  0.0f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::NoiseDrive,         "Noise Drive",          1.0f,  10.0f,  1.0f,   DisplayMode::Linear,      false);
        registerParam(ParamId::NoiseLevel,         "Noise Level",          0.0f,   1.0f,  0.0f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::NoisePan,           "Noise Pan",           -1.0f,   1.0f,  0.0f,   DisplayMode::Percentage,  false);
        
        // Filtre 1 (Cutoff marqué audio-rate)
        registerParam(ParamId::Filter1Type,      "Filter 1 Type",       0.0f, 1.0f,     0.0f,   DisplayMode::Choice,      false);
        registerParam(ParamId::Filter1Cutoff,    "Filter 1 Cutoff",    20.0f, 20000.0f, 20000.0f, DisplayMode::FrequencyHz, true);
        registerParam(ParamId::Filter1Resonance, "Filter 1 Resonance",  0.0f, 1.0f,     0.0f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::Filter1Drive,     "Filter 1 Drive",      1.0f, 10.0f,    1.0f,   DisplayMode::Linear,      false);
        registerParam(ParamId::Filter1Slope,     "Filter 1 Slope",      0.0f, 2.0f,     0.0f,   DisplayMode::Choice,      false);
        registerParam(ParamId::Filter1Morph,     "Filter 1 Morph",      0.0f, 1.0f,     0.0f,   DisplayMode::Percentage,  true);
        registerParam(ParamId::Filter1KeyTrack,  "Filter 1 Key Track",  0.0f, 1.0f,     0.0f,   DisplayMode::Percentage,  false);

        // Enveloppe 1
        registerParam(ParamId::Env1Attack,       "Env 1 Attack",        0.001f, 10.0f,  0.01f,  DisplayMode::TimeMs,      false);
        registerParam(ParamId::Env1Hold,         "Env 1 Hold",          0.0f, 5.0f,     0.0f,   DisplayMode::TimeMs,      false);
        registerParam(ParamId::Env1Decay,        "Env 1 Decay",         0.001f, 10.0f,  0.3f,   DisplayMode::TimeMs,      false);
        registerParam(ParamId::Env1Sustain,      "Env 1 Sustain",       0.0f, 1.0f,     0.8f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::Env1Release,      "Env 1 Release",       0.001f, 15.0f,  0.25f,  DisplayMode::TimeMs,      false);

        static constexpr std::array<std::string_view, 8> kLfoDisplayNames = {
            "LFO 1", "LFO 2", "LFO 3", "LFO 4", "LFO 5", "LFO 6", "Poly LFO 1", "Poly LFO 2"
        };
        for (std::size_t idx = 0; idx < 8; ++idx) {
            const auto base = kLfoDisplayNames[idx];
            registerParam(lfoParamId(idx, LfoField::Shape),        base, 0.0f,  10.0f,  0.0f, DisplayMode::Choice,      false);
            registerParam(lfoParamId(idx, LfoField::Rate),         base, 0.01f, 100.0f, 1.0f, DisplayMode::FrequencyHz, false);
            registerParam(lfoParamId(idx, LfoField::Depth),        base, 0.0f,  1.0f,   1.0f, DisplayMode::Percentage,  false);
            registerParam(lfoParamId(idx, LfoField::Category),     base, 0.0f,  4.0f,   0.0f, DisplayMode::Choice,      false);
            registerParam(lfoParamId(idx, LfoField::ShapeParam),   base, 0.0f,  1.0f,   0.5f, DisplayMode::Percentage,  false);
            registerParam(lfoParamId(idx, LfoField::EdgeSlew),     base, 0.0f,  1.0f,   0.0f, DisplayMode::Percentage,  false);
            registerParam(lfoParamId(idx, LfoField::PhaseOffset),  base, 0.0f,  1.0f,   0.0f, DisplayMode::Percentage,  false);
            registerParam(lfoParamId(idx, LfoField::PhaseStretch), base, 0.1f,  8.0f,   1.0f, DisplayMode::Linear,      false);
            registerParam(lfoParamId(idx, LfoField::Skew),         base, 0.05f, 0.95f,  0.5f, DisplayMode::Percentage,  false);
            registerParam(lfoParamId(idx, LfoField::Bend),         base,-0.98f, 0.98f,  0.0f, DisplayMode::Percentage,  false);
            registerParam(lfoParamId(idx, LfoField::Fold),         base, 1.0f,  12.0f,  1.0f, DisplayMode::Linear,      false);
            registerParam(lfoParamId(idx, LfoField::FoldOffset),   base,-1.0f,  1.0f,   0.0f, DisplayMode::Percentage,  false);
            registerParam(lfoParamId(idx, LfoField::Rectify),      base, 0.0f,  1.0f,   0.0f, DisplayMode::Percentage,  false);
            registerParam(lfoParamId(idx, LfoField::TriggerMode),  base, 0.0f,  2.0f,   1.0f, DisplayMode::Choice,      false);
            registerParam(lfoParamId(idx, LfoField::RateMode),     base, 0.0f,  2.0f,   0.0f, DisplayMode::Choice,      false);
            registerParam(lfoParamId(idx, LfoField::PeriodSec),    base, 0.002f,60.0f,  1.0f, DisplayMode::TimeSec,     false);
            registerParam(lfoParamId(idx, LfoField::Division),     base, 0.0f,  13.0f,  6.0f, DisplayMode::Choice,      false);
            registerParam(lfoParamId(idx, LfoField::Modifier),     base, 0.0f,  2.0f,   0.0f, DisplayMode::Choice,      false);
            registerParam(lfoParamId(idx, LfoField::FadeIn),       base, 0.0f,  10.0f,  0.0f, DisplayMode::TimeSec,     false);
            registerParam(lfoParamId(idx, LfoField::OutputSlew),   base, 0.0f,  500.0f, 0.0f, DisplayMode::Linear,      false);
            registerParam(lfoParamId(idx, LfoField::Bipolar),      base, 0.0f,  1.0f,   1.0f, DisplayMode::Toggle,      false);
            registerParam(lfoParamId(idx, LfoField::OneShot),      base, 0.0f,  1.0f,   0.0f, DisplayMode::Toggle,      false);
        }

        // Spatial & Master
        registerParam(ParamId::SpatialWidth,     "Spatial Width",       0.0f, 2.0f,     1.0f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::SpatialRandomPos, "Voice Spread",        0.0f, 1.0f,     0.0f,   DisplayMode::Percentage,  false);
        registerParam(ParamId::MasterGain,       "Master Gain",         0.0f, 1.5f,     0.8f,   DisplayMode::Percentage,  false);

        registerParam(ParamId::VoiceMode, "Voice Mode", 0.0f, 2.0f, 0.0f, DisplayMode::Choice, false);
    }

    std::array<ParameterMeta, kNumParameters> meta_{};
    std::array<std::atomic<Sample>, kNumParameters> baseValues_{};
};

} // namespace shield::params
