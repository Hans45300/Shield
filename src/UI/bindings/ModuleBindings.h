#pragma once

#include "modulation/ModulationTypes.h"
#include "parameters/ParameterIds.h"
#include <juce_core/juce_core.h>
#include <optional>

namespace shield::ui {

struct ShapeParamIds {
    params::ParamId shape, shapeParam, edgeSlew, phaseOffset, phaseStretch, skew, bend, fold, rectify;
    std::optional<params::ParamId> categoryId{ std::nullopt }, foldOffsetId{ std::nullopt };
    std::optional<params::ParamId> amplitudeId{ std::nullopt }, bipolarId{ std::nullopt };
    std::size_t lfoIndex{ 0 };

    static constexpr ShapeParamIds forLfoIndex(std::size_t idx) noexcept {
        using params::LfoField; using params::lfoParamId;
        return { lfoParamId(idx, LfoField::Shape), lfoParamId(idx, LfoField::ShapeParam), lfoParamId(idx, LfoField::EdgeSlew),
                 lfoParamId(idx, LfoField::PhaseOffset), lfoParamId(idx, LfoField::PhaseStretch), lfoParamId(idx, LfoField::Skew),
                 lfoParamId(idx, LfoField::Bend), lfoParamId(idx, LfoField::Fold), lfoParamId(idx, LfoField::Rectify),
                 lfoParamId(idx, LfoField::Category), lfoParamId(idx, LfoField::FoldOffset), lfoParamId(idx, LfoField::Depth),
                 lfoParamId(idx, LfoField::Bipolar), idx };
    }

    static constexpr ShapeParamIds forLfo1() noexcept { return forLfoIndex(0); }

    static constexpr ShapeParamIds forOsc1() noexcept {
        return { params::ParamId::Osc1Shape, params::ParamId::Osc1ShapeParam, params::ParamId::Osc1EdgeSlew,
                 params::ParamId::Osc1PhaseOffset, params::ParamId::Osc1PhaseStretch, params::ParamId::Osc1Skew,
                 params::ParamId::Osc1Bend, params::ParamId::Osc1Fold, params::ParamId::Osc1Rectify,
                 std::nullopt, params::ParamId::Osc1FoldOffset, std::nullopt, std::nullopt };
    }

    static constexpr ShapeParamIds forOsc2() noexcept {
        return { params::ParamId::Osc2Shape, params::ParamId::Osc2ShapeParam, params::ParamId::Osc2EdgeSlew,
                 params::ParamId::Osc2PhaseOffset, params::ParamId::Osc2PhaseStretch, params::ParamId::Osc2Skew,
                 params::ParamId::Osc2Bend, params::ParamId::Osc2Fold, params::ParamId::Osc2Rectify,
                 std::nullopt, params::ParamId::Osc2FoldOffset, std::nullopt, std::nullopt };
    }

    static constexpr ShapeParamIds forSub() noexcept {
        return { params::ParamId::SubShape, params::ParamId::SubShapeParam, params::ParamId::SubEdgeSlew,
                 params::ParamId::SubPhaseOffset, params::ParamId::SubPhaseStretch, params::ParamId::SubSkew,
                 params::ParamId::SubBend, params::ParamId::SubFold, params::ParamId::SubRectify,
                 std::nullopt, params::ParamId::SubFoldOffset, std::nullopt, std::nullopt };
    }
};

struct OscillatorBinding {
    const char* title{ "OSC 1" };
    ShapeParamIds shape;
    params::ParamId pitchSemis, pitchCents, foldOffset, unisonVoices, unisonDetune, unisonHarmonize, unisonSpread;
    params::ParamId level, pan, pitchBendRange, feedbackAmount, feedbackTranspose, feedbackTune, drift;

    static constexpr OscillatorBinding forOsc1() noexcept {
        return { "OSC 1", ShapeParamIds::forOsc1(), params::ParamId::Osc1PitchSemis, params::ParamId::Osc1PitchCents,
                 params::ParamId::Osc1FoldOffset, params::ParamId::Osc1UnisonVoices, params::ParamId::Osc1UnisonDetune,
                 params::ParamId::Osc1UnisonHarmonize, params::ParamId::Osc1UnisonSpread, params::ParamId::Osc1Level,
                 params::ParamId::Osc1Pan, params::ParamId::Osc1PitchBendRange, params::ParamId::Osc1FeedbackAmount,
                 params::ParamId::Osc1FeedbackTranspose, params::ParamId::Osc1FeedbackTune, params::ParamId::Osc1Drift };
    }

    static constexpr OscillatorBinding forOsc2() noexcept {
        return { "OSC 2", ShapeParamIds::forOsc2(), params::ParamId::Osc2PitchSemis, params::ParamId::Osc2PitchCents,
                 params::ParamId::Osc2FoldOffset, params::ParamId::Osc2UnisonVoices, params::ParamId::Osc2UnisonDetune,
                 params::ParamId::Osc2UnisonHarmonize, params::ParamId::Osc2UnisonSpread, params::ParamId::Osc2Level,
                 params::ParamId::Osc2Pan, params::ParamId::Osc2PitchBendRange, params::ParamId::Osc2FeedbackAmount,
                 params::ParamId::Osc2FeedbackTranspose, params::ParamId::Osc2FeedbackTune, params::ParamId::Osc2Drift };
    }
};
struct SubBinding {
    const char* title{ "SUB OSC" };
    ShapeParamIds shape;
    params::ParamId foldOffset, octaveDown, unisonVoices, unisonDetune, unisonHarmonize, unisonSpread;
    params::ParamId level, pan, feedbackAmount, feedbackTranspose, feedbackTune, pitchBendRange, drift;

    static constexpr SubBinding forSub() noexcept {
        return { "SUB OSC", ShapeParamIds::forSub(), params::ParamId::SubFoldOffset, params::ParamId::SubOctaveDown,
                 params::ParamId::SubUnisonVoices, params::ParamId::SubUnisonDetune, params::ParamId::SubUnisonHarmonize,
                 params::ParamId::SubUnisonSpread, params::ParamId::SubLevel, params::ParamId::SubPan,
                 params::ParamId::SubFeedbackAmount, params::ParamId::SubFeedbackTranspose, params::ParamId::SubFeedbackTune,
                 params::ParamId::SubPitchBendRange, params::ParamId::SubDrift };
    }
};

struct FilterBinding {
    const char* title{ "FILTER 1" };
    const char* envBadgeLabel{ "ENV 2" };
    bool hasRoutingSelector{ true };
    params::ParamId enabled, type, cutoff, resonance, drive, slope, morph, keyTrack, envAmount, cutoffSpread;

    static constexpr FilterBinding forFilter1() noexcept {
        return { "FILTER 1", "ENV 2", true, params::ParamId::Filter1Enabled, params::ParamId::Filter1Type,
                 params::ParamId::Filter1Cutoff, params::ParamId::Filter1Resonance, params::ParamId::Filter1Drive,
                 params::ParamId::Filter1Slope, params::ParamId::Filter1Morph, params::ParamId::Filter1KeyTrack,
                 params::ParamId::Filter1EnvAmount, params::ParamId::Filter1CutoffSpread };
    }

    static constexpr FilterBinding forFilter2() noexcept {
        return { "FILTER 2", "ENV 3", false, params::ParamId::Filter2Enabled, params::ParamId::Filter2Type,
                 params::ParamId::Filter2Cutoff, params::ParamId::Filter2Resonance, params::ParamId::Filter2Drive,
                 params::ParamId::Filter2Slope, params::ParamId::Filter2Morph, params::ParamId::Filter2KeyTrack,
                 params::ParamId::Filter2EnvAmount, params::ParamId::Filter2CutoffSpread };
    }
};

struct NoiseBinding {
    const char* title{ "NOISE" };
    params::ParamId color, rate, density, resonance, drive, level, pan;
    static constexpr NoiseBinding forNoise() noexcept {
        return { "NOISE", params::ParamId::NoiseColor, params::ParamId::NoiseRate, params::ParamId::NoiseDensity,
                 params::ParamId::NoiseResonance, params::ParamId::NoiseDrive, params::ParamId::NoiseLevel, params::ParamId::NoisePan };
    }
};

struct LfoBinding {
    const char* badgeLabel{ "LFO 1" };
    mod::ModSource source{ mod::ModSource::Lfo1 };
    ShapeParamIds shape;
    params::ParamId rate, periodSec, division, modifier, triggerMode, rateMode, fadeIn, outputSlew, depth, bipolar, oneShot;

    static constexpr LfoBinding forIndex(std::size_t idx) noexcept {
        using params::LfoField; using params::lfoParamId;
        constexpr std::array<const char*, 8> kLabels = { "LFO 1", "LFO 2", "LFO 3", "LFO 4", "LFO 5", "LFO 6", "PLFO 1", "PLFO 2" };
        const std::size_t s = (idx < 8) ? idx : 0;
        return { kLabels[s], mod::lfoSourceFromIndex(s), ShapeParamIds::forLfoIndex(s),
                 lfoParamId(s, LfoField::Rate), lfoParamId(s, LfoField::PeriodSec), lfoParamId(s, LfoField::Division),
                 lfoParamId(s, LfoField::Modifier), lfoParamId(s, LfoField::TriggerMode), lfoParamId(s, LfoField::RateMode),
                 lfoParamId(s, LfoField::FadeIn), lfoParamId(s, LfoField::OutputSlew), lfoParamId(s, LfoField::Depth),
                 lfoParamId(s, LfoField::Bipolar), lfoParamId(s, LfoField::OneShot) };
    }
    static constexpr LfoBinding forLfo1() noexcept { return forIndex(0); }
};

struct EnvelopeBinding {
    std::size_t envIndex{ 0 };
    const char* title{ "AMP" };
    const char* badgeLabel{ "ENV 1" };
    mod::ModSource source{ mod::ModSource::Env1 };
    std::optional<params::ParamId> delay{ std::nullopt };
    params::ParamId attack, hold, decay, sustain, release;

    static constexpr EnvelopeBinding forIndex(std::size_t idx) noexcept {
        using params::EnvField; using params::envParamId;
        constexpr std::array<const char*, 8> kTitles = { "AMP", "FILTER 1", "FILTER 2", "MOD 1", "MOD 2", "MOD 3", "MOD 4", "MOD 5" };
        constexpr std::array<const char*, 8> kBadges = { "ENV 1", "ENV 2", "ENV 3", "ENV 4", "ENV 5", "ENV 6", "ENV 7", "ENV 8" };
        const std::size_t s = (idx < 8) ? idx : 0;
        return { s, kTitles[s], kBadges[s], mod::envSourceFromIndex(s),
                 (s == 0) ? std::nullopt : std::optional<params::ParamId>(envParamId(s, EnvField::Delay)),
                 envParamId(s, EnvField::Attack), envParamId(s, EnvField::Hold), envParamId(s, EnvField::Decay),
                 envParamId(s, EnvField::Sustain), envParamId(s, EnvField::Release) };
    }
    static constexpr EnvelopeBinding forEnv1() noexcept { return forIndex(0); }
};

} // namespace shield::ui
