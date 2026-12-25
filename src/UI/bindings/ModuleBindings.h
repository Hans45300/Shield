#pragma once

#include "modulation/ModulationTypes.h"
#include "parameters/ParameterIds.h"
#include <juce_core/juce_core.h>
#include <optional>

namespace shield::ui {

struct ShapeParamIds {
    params::ParamId shape;
    params::ParamId shapeParam;
    params::ParamId edgeSlew;
    params::ParamId phaseOffset;
    params::ParamId phaseStretch;
    params::ParamId skew;
    params::ParamId bend;
    params::ParamId fold;
    params::ParamId rectify;
    std::optional<params::ParamId> categoryId{ std::nullopt };
    std::optional<params::ParamId> foldOffsetId{ std::nullopt };
    std::optional<params::ParamId> amplitudeId{ std::nullopt };
    std::optional<params::ParamId> bipolarId{ std::nullopt };
    std::size_t lfoIndex{ 0 };

    static constexpr ShapeParamIds forLfoIndex(std::size_t idx) noexcept {
        using params::LfoField;
        using params::lfoParamId;
        return {
            lfoParamId(idx, LfoField::Shape),
            lfoParamId(idx, LfoField::ShapeParam),
            lfoParamId(idx, LfoField::EdgeSlew),
            lfoParamId(idx, LfoField::PhaseOffset),
            lfoParamId(idx, LfoField::PhaseStretch),
            lfoParamId(idx, LfoField::Skew),
            lfoParamId(idx, LfoField::Bend),
            lfoParamId(idx, LfoField::Fold),
            lfoParamId(idx, LfoField::Rectify),
            lfoParamId(idx, LfoField::Category),
            lfoParamId(idx, LfoField::FoldOffset),
            lfoParamId(idx, LfoField::Depth),
            lfoParamId(idx, LfoField::Bipolar),
            idx
        };
    }

    static constexpr ShapeParamIds forLfo1() noexcept { return forLfoIndex(0); }

    static constexpr ShapeParamIds forOsc1() noexcept {
        return {
            params::ParamId::Osc1Shape,
            params::ParamId::Osc1ShapeParam,
            params::ParamId::Osc1EdgeSlew,
            params::ParamId::Osc1PhaseOffset,
            params::ParamId::Osc1PhaseStretch,
            params::ParamId::Osc1Skew,
            params::ParamId::Osc1Bend,
            params::ParamId::Osc1Fold,
            params::ParamId::Osc1Rectify,
            std::nullopt,
            params::ParamId::Osc1FoldOffset,
            std::nullopt,
            std::nullopt
        };
    }

    static constexpr ShapeParamIds forOsc2() noexcept {
        return {
            params::ParamId::Osc2Shape,
            params::ParamId::Osc2ShapeParam,
            params::ParamId::Osc2EdgeSlew,
            params::ParamId::Osc2PhaseOffset,
            params::ParamId::Osc2PhaseStretch,
            params::ParamId::Osc2Skew,
            params::ParamId::Osc2Bend,
            params::ParamId::Osc2Fold,
            params::ParamId::Osc2Rectify,
            std::nullopt,
            params::ParamId::Osc2FoldOffset,
            std::nullopt,
            std::nullopt
        };
    }

    static constexpr ShapeParamIds forSub() noexcept {
        return {
            params::ParamId::SubShape,
            params::ParamId::SubShapeParam,
            params::ParamId::SubEdgeSlew,
            params::ParamId::SubPhaseOffset,
            params::ParamId::SubPhaseStretch,
            params::ParamId::SubSkew,
            params::ParamId::SubBend,
            params::ParamId::SubFold,
            params::ParamId::SubRectify,
            std::nullopt,
            params::ParamId::SubFoldOffset,
            std::nullopt,
            std::nullopt
        };
    }
};

struct OscillatorBinding {
    const char* title{ "OSC 1" };
    ShapeParamIds shape;
    params::ParamId pitchSemis;
    params::ParamId pitchCents;
    params::ParamId foldOffset;
    params::ParamId unisonVoices;
    params::ParamId unisonDetune;
    params::ParamId unisonHarmonize;
    params::ParamId unisonSpread;
    params::ParamId level;
    params::ParamId pan;
    params::ParamId pitchBendRange;
    params::ParamId feedbackAmount;
    params::ParamId feedbackTranspose;
    params::ParamId feedbackTune;
    params::ParamId drift;

    static constexpr OscillatorBinding forOsc1() noexcept {
        return {
            "OSC 1",
            ShapeParamIds::forOsc1(),
            params::ParamId::Osc1PitchSemis,
            params::ParamId::Osc1PitchCents,
            params::ParamId::Osc1FoldOffset,
            params::ParamId::Osc1UnisonVoices,
            params::ParamId::Osc1UnisonDetune,
            params::ParamId::Osc1UnisonHarmonize,
            params::ParamId::Osc1UnisonSpread,
            params::ParamId::Osc1Level,
            params::ParamId::Osc1Pan,
            params::ParamId::Osc1PitchBendRange,
            params::ParamId::Osc1FeedbackAmount,
            params::ParamId::Osc1FeedbackTranspose,
            params::ParamId::Osc1FeedbackTune,
            params::ParamId::Osc1Drift
        };
    }

    static constexpr OscillatorBinding forOsc2() noexcept {
        return {
            "OSC 2",
            ShapeParamIds::forOsc2(),
            params::ParamId::Osc2PitchSemis,
            params::ParamId::Osc2PitchCents,
            params::ParamId::Osc2FoldOffset,
            params::ParamId::Osc2UnisonVoices,
            params::ParamId::Osc2UnisonDetune,
            params::ParamId::Osc2UnisonHarmonize,
            params::ParamId::Osc2UnisonSpread,
            params::ParamId::Osc2Level,
            params::ParamId::Osc2Pan,
            params::ParamId::Osc2PitchBendRange,
            params::ParamId::Osc2FeedbackAmount,
            params::ParamId::Osc2FeedbackTranspose,
            params::ParamId::Osc2FeedbackTune,
            params::ParamId::Osc2Drift
        };
    }
};

struct SubBinding {
    const char* title{ "SUB OSC" };
    ShapeParamIds shape;
    params::ParamId foldOffset;
    params::ParamId octaveDown;
    params::ParamId unisonVoices;
    params::ParamId unisonDetune;
    params::ParamId unisonHarmonize;
    params::ParamId unisonSpread;
    params::ParamId level;
    params::ParamId pan;
    params::ParamId feedbackAmount;
    params::ParamId feedbackTranspose;
    params::ParamId feedbackTune;
    params::ParamId pitchBendRange;
    params::ParamId drift;

    static constexpr SubBinding forSub() noexcept {
        return {
            "SUB OSC",
            ShapeParamIds::forSub(),
            params::ParamId::SubFoldOffset,
            params::ParamId::SubOctaveDown,
            params::ParamId::SubUnisonVoices,
            params::ParamId::SubUnisonDetune,
            params::ParamId::SubUnisonHarmonize,
            params::ParamId::SubUnisonSpread,
            params::ParamId::SubLevel,
            params::ParamId::SubPan,
            params::ParamId::SubFeedbackAmount,
            params::ParamId::SubFeedbackTranspose,
            params::ParamId::SubFeedbackTune,
            params::ParamId::SubPitchBendRange,
            params::ParamId::SubDrift
        };
    }
};

struct NoiseBinding {
    const char* title{ "NOISE" };
    params::ParamId color;
    params::ParamId rate;
    params::ParamId density;
    params::ParamId resonance;
    params::ParamId drive;
    params::ParamId level;
    params::ParamId pan;

    static constexpr NoiseBinding forNoise() noexcept {
        return {
            "NOISE",
            params::ParamId::NoiseColor,
            params::ParamId::NoiseRate,
            params::ParamId::NoiseDensity,
            params::ParamId::NoiseResonance,
            params::ParamId::NoiseDrive,
            params::ParamId::NoiseLevel,
            params::ParamId::NoisePan
        };
    }
};


struct LfoBinding {
    const char* badgeLabel{ "LFO 1" };
    mod::ModSource source{ mod::ModSource::Lfo1 };
    ShapeParamIds shape;
    params::ParamId rate;
    params::ParamId periodSec;
    params::ParamId division;
    params::ParamId modifier;
    params::ParamId triggerMode;
    params::ParamId rateMode;
    params::ParamId fadeIn;
    params::ParamId outputSlew;
    params::ParamId depth;
    params::ParamId bipolar;
    params::ParamId oneShot;

    static constexpr LfoBinding forIndex(std::size_t idx) noexcept {
        using params::LfoField;
        using params::lfoParamId;
        constexpr std::array<const char*, 8> kLabels = {
            "LFO 1", "LFO 2", "LFO 3", "LFO 4", "LFO 5", "LFO 6", "PLFO 1", "PLFO 2"
        };
        const std::size_t safeIdx = (idx < 8) ? idx : 0;
        return {
            kLabels[safeIdx],
            mod::lfoSourceFromIndex(safeIdx),
            ShapeParamIds::forLfoIndex(safeIdx),
            lfoParamId(safeIdx, LfoField::Rate),
            lfoParamId(safeIdx, LfoField::PeriodSec),
            lfoParamId(safeIdx, LfoField::Division),
            lfoParamId(safeIdx, LfoField::Modifier),
            lfoParamId(safeIdx, LfoField::TriggerMode),
            lfoParamId(safeIdx, LfoField::RateMode),
            lfoParamId(safeIdx, LfoField::FadeIn),
            lfoParamId(safeIdx, LfoField::OutputSlew),
            lfoParamId(safeIdx, LfoField::Depth),
            lfoParamId(safeIdx, LfoField::Bipolar),
            lfoParamId(safeIdx, LfoField::OneShot)
        };
    }

    static constexpr LfoBinding forLfo1() noexcept { return forIndex(0); }
};

struct EnvelopeBinding {
    std::size_t envIndex{ 0 };
    const char* title{ "AMP" };
    const char* badgeLabel{ "ENV 1" };
    mod::ModSource source{ mod::ModSource::Env1 };
    std::optional<params::ParamId> delay{ std::nullopt }; // std::nullopt pour AMP (AHDSR), renseigné pour DAHDSR
    params::ParamId attack;
    params::ParamId hold;
    params::ParamId decay;
    params::ParamId sustain;
    params::ParamId release;

    static constexpr EnvelopeBinding forIndex(std::size_t idx) noexcept {
        using params::EnvField;
        using params::envParamId;
        constexpr std::array<const char*, 6> kTitles = {
            "AMP", "FILTER", "MOD 1", "MOD 2", "MOD 3", "MOD 4"
        };
        constexpr std::array<const char*, 6> kBadges = {
            "ENV 1", "ENV 2", "ENV 3", "ENV 4", "ENV 5", "ENV 6"
        };
        const std::size_t safeIdx = (idx < 6) ? idx : 0;
        return {
            safeIdx,
            kTitles[safeIdx],
            kBadges[safeIdx],
            mod::envSourceFromIndex(safeIdx),
            (safeIdx == 0) ? std::nullopt : std::optional<params::ParamId>(envParamId(safeIdx, EnvField::Delay)),
            envParamId(safeIdx, EnvField::Attack),
            envParamId(safeIdx, EnvField::Hold),
            envParamId(safeIdx, EnvField::Decay),
            envParamId(safeIdx, EnvField::Sustain),
            envParamId(safeIdx, EnvField::Release)
        };
    }

    static constexpr EnvelopeBinding forEnv1() noexcept { return forIndex(0); }
};

} // namespace shield::ui
