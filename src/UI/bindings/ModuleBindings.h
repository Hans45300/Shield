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

    static constexpr ShapeParamIds forLfo1() noexcept {
        return {
            params::ParamId::Lfo1Shape,
            params::ParamId::Lfo1ShapeParam,
            params::ParamId::Lfo1EdgeSlew,
            params::ParamId::Lfo1PhaseOffset,
            params::ParamId::Lfo1PhaseStretch,
            params::ParamId::Lfo1Skew,
            params::ParamId::Lfo1Bend,
            params::ParamId::Lfo1Fold,
            params::ParamId::Lfo1Rectify,
            params::ParamId::Lfo1Category,
            params::ParamId::Lfo1FoldOffset,
            params::ParamId::Lfo1Depth,
            params::ParamId::Lfo1Bipolar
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
    params::ParamId level;
    params::ParamId pan;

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
            params::ParamId::Osc1Level,
            params::ParamId::Osc1Pan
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
            params::ParamId::Osc2Level,
            params::ParamId::Osc2Pan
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
    params::ParamId level;
    params::ParamId pan;

    static constexpr SubBinding forSub() noexcept {
        return {
            "SUB OSC",
            ShapeParamIds::forSub(),
            params::ParamId::SubFoldOffset,
            params::ParamId::SubOctaveDown,
            params::ParamId::SubUnisonVoices,
            params::ParamId::SubUnisonDetune,
            params::ParamId::SubUnisonHarmonize,
            params::ParamId::SubLevel,
            params::ParamId::SubPan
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

    static constexpr LfoBinding forLfo1() noexcept {
        return {
            "LFO 1",
            mod::ModSource::Lfo1,
            ShapeParamIds::forLfo1(),
            params::ParamId::Lfo1Rate,
            params::ParamId::Lfo1PeriodSec,
            params::ParamId::Lfo1Division,
            params::ParamId::Lfo1Modifier,
            params::ParamId::Lfo1TriggerMode,
            params::ParamId::Lfo1RateMode,
            params::ParamId::Lfo1FadeIn,
            params::ParamId::Lfo1OutputSlew,
            params::ParamId::Lfo1Depth,
            params::ParamId::Lfo1Bipolar,
            params::ParamId::Lfo1OneShot
        };
    }
};

struct EnvelopeBinding {
    const char* title{ "AMP AHDSR" };
    const char* badgeLabel{ "ENV 1" };
    mod::ModSource source{ mod::ModSource::Env1 };
    std::optional<params::ParamId> delay{ std::nullopt }; // Prêt pour l'évolution DAHDSR
    params::ParamId attack;
    params::ParamId hold;
    params::ParamId decay;
    params::ParamId sustain;
    params::ParamId release;

    static constexpr EnvelopeBinding forEnv1() noexcept {
        return {
            "AMP AHDSR",
            "ENV 1",
            mod::ModSource::Env1,
            std::nullopt,
            params::ParamId::Env1Attack,
            params::ParamId::Env1Hold,
            params::ParamId::Env1Decay,
            params::ParamId::Env1Sustain,
            params::ParamId::Env1Release
        };
    }
};

} // namespace shield::ui
