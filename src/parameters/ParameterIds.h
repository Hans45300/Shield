#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace shield::params {

// Identifiants uniques et contigus de tous les paramètres de Shield.
// L'ordre sert d'index direct dans le ParameterStore (accès O(1) cache-friendly).
enum class ParamId : std::uint16_t {
    // --- Oscillateur 1 ---
    Osc1Shape = 0,
    Osc1ShapeParam,
    Osc1EdgeSlew,
    Osc1PitchSemis,      // Audio-rate
    Osc1PitchCents,      // Audio-rate
    Osc1PhaseOffset,     // Audio-rate
    Osc1PhaseStretch,    // Audio-rate
    Osc1Bend,            // Audio-rate
    Osc1Fold,            // Audio-rate
    Osc1Skew,            // Audio-rate
    Osc1Rectify,         // Audio-rate
    Osc1Level,
    Osc1Pan,
    Osc1FoldOffset,
    Osc1UnisonVoices,
    Osc1UnisonDetune,
    Osc1UnisonHarmonize,
    Osc1UnisonSpread,
    Osc1PitchBendRange,
    Osc1Drift,

    // --- Oscillateur 2 ---
    Osc2Shape,
    Osc2ShapeParam,
    Osc2EdgeSlew,
    Osc2PitchSemis,
    Osc2PitchCents,
    Osc2PhaseOffset,
    Osc2PhaseStretch,
    Osc2Bend,
    Osc2Fold,
    Osc2Skew,
    Osc2Rectify,
    Osc2Level,
    Osc2Pan,
    Osc2FoldOffset,
    Osc2UnisonVoices,
    Osc2UnisonDetune,
    Osc2UnisonHarmonize,
    Osc2UnisonSpread,
    Osc2PitchBendRange,
    Osc2Drift,

    // --- Sub Oscillator (chaîne Shape complète, -1 / -2 octaves, sans Pitch/Tune) ---
    SubShape,
    SubShapeParam,
    SubEdgeSlew,
    SubPhaseOffset,
    SubPhaseStretch,
    SubBend,
    SubFold,
    SubSkew,
    SubRectify,
    SubFoldOffset,
    SubUnisonVoices,
    SubUnisonDetune,
    SubUnisonHarmonize,
    SubUnisonSpread,
    SubOctaveDown,       // Toggle : 0 = -1 octave (-12 st), 1 = -2 octaves (-24 st)
    SubPitchBendRange,
    SubDrift,
    SubLevel,
    SubPan,

    // --- Noise Generator (Couleur, Rate, Densité, Filtre Résonant + Drive) ---
    NoiseColor,          // 0: White, 1: Pink, 2: Brown
    NoiseRate,           // Fréquence S&H (Hz)
    NoiseDensity,        // Densité de grains / impulsions (0..1, 1 = continu)
    NoiseResonance,      // Résonance du filtre de bruit (0..1)
    NoiseDrive,          // Saturation du filtre de bruit (1..10)
    NoiseLevel,
    NoisePan,

    // --- Modulation Inter-Oscillateurs (4 familles cumulables) ---
    OscModSource,     // 0: OSC 2, 1: SUB
    OscModFmMode,     // 0: PM, 1: Linear FM, 2: X-Mod (OSC 1 <-> OSC 2)
    OscModFmDepth,    // 0.0 .. 1.0
    OscModWarpMode,   // 0: Bend Mod, 1: Fold Mod
    OscModWarpDepth,  // -1.0 .. +1.0
    OscModAmpMode,    // 0: Ring Mod, 1: AM
    OscModAmpMix,     // 0.0 .. 1.0
    OscModSyncMode,   // 0: Off, 1: Hard Sync, 2: Soft Sync

    // --- Filtre 1 ---
    Filter1Type,
    Filter1Cutoff,       // Audio-rate
    Filter1Resonance,
    Filter1Drive,
    Filter1Slope,       // 0 = 12dB, 1 = 18 dB, 2 = 24 dB
    Filter1Morph,
    Filter1KeyTrack,
    Filter1EnvAmount,
    Filter1CutoffSpread,

    // --- Filtre Formant (Par voix, Stéréo X/Y) ---
    FormantEnabled,
    FormantX,
    FormantY,
    FormantShift,
    FormantResonance,
    FormantMix,
    FormantSpread,
    FormantMode,
    FormantDrive,

    // --- Enveloppe 1 : AMP (5 étages AHDSR) ---
    Env1Attack,
    Env1Hold,
    Env1Decay,
    Env1Sustain,
    Env1Release,

    // --- Enveloppes 2..6 : FILTER & MOD 1..4 (6 étages DAHDSR chacune) ---
    Env2Delay, Env2Attack, Env2Hold, Env2Decay, Env2Sustain, Env2Release,
    Env3Delay, Env3Attack, Env3Hold, Env3Decay, Env3Sustain, Env3Release,
    Env4Delay, Env4Attack, Env4Hold, Env4Decay, Env4Sustain, Env4Release,
    Env5Delay, Env5Attack, Env5Hold, Env5Decay, Env5Sustain, Env5Release,
    Env6Delay, Env6Attack, Env6Hold, Env6Decay, Env6Sustain, Env6Release,

    // --- LFO 1 ---
    Lfo1Shape,
    Lfo1Rate,
    Lfo1Depth,

    // --- LFO 1 Avancé (Forme + Synchro) ---
    Lfo1Category,      // 0: Wave, 1: S&H, 2: S&G, 3: SmoothRandom, 4: RandomWalk
    Lfo1ShapeParam,
    Lfo1EdgeSlew,
    Lfo1PhaseOffset,
    Lfo1PhaseStretch,
    Lfo1Skew,
    Lfo1Bend,
    Lfo1Fold,
    Lfo1FoldOffset,
    Lfo1Rectify,

    Lfo1TriggerMode,   // 0: Free, 1: Retrigger, 2: SyncToPlayhead
    Lfo1RateMode,      // 0: Hz, 1: Seconds, 2: TempoSync
    Lfo1PeriodSec,
    Lfo1Division,      // 0..13 (64 temps à 1/128)
    Lfo1Modifier,      // 0: Straight, 1: Dotted, 2: Triplet
    Lfo1FadeIn,
    Lfo1OutputSlew,
    Lfo1Bipolar,       // 0: Unipolar, 1: Bipolar
    Lfo1OneShot,       // 0: Loop, 1: OneShot

    // --- LFO 2..6 (Mono) & PLFO 1..2 (Poly) : exactement 21 paramètres contigus chacun ---
    Lfo2Shape, Lfo2Rate, Lfo2Depth, Lfo2Category, Lfo2ShapeParam, Lfo2EdgeSlew, Lfo2PhaseOffset, Lfo2PhaseStretch,
    Lfo2Skew, Lfo2Bend, Lfo2Fold, Lfo2FoldOffset, Lfo2Rectify, Lfo2TriggerMode, Lfo2RateMode, Lfo2PeriodSec,
    Lfo2Division, Lfo2Modifier, Lfo2FadeIn, Lfo2OutputSlew, Lfo2Bipolar, Lfo2OneShot,

    Lfo3Shape, Lfo3Rate, Lfo3Depth, Lfo3Category, Lfo3ShapeParam, Lfo3EdgeSlew, Lfo3PhaseOffset, Lfo3PhaseStretch,
    Lfo3Skew, Lfo3Bend, Lfo3Fold, Lfo3FoldOffset, Lfo3Rectify, Lfo3TriggerMode, Lfo3RateMode, Lfo3PeriodSec,
    Lfo3Division, Lfo3Modifier, Lfo3FadeIn, Lfo3OutputSlew, Lfo3Bipolar, Lfo3OneShot,

    Lfo4Shape, Lfo4Rate, Lfo4Depth, Lfo4Category, Lfo4ShapeParam, Lfo4EdgeSlew, Lfo4PhaseOffset, Lfo4PhaseStretch,
    Lfo4Skew, Lfo4Bend, Lfo4Fold, Lfo4FoldOffset, Lfo4Rectify, Lfo4TriggerMode, Lfo4RateMode, Lfo4PeriodSec,
    Lfo4Division, Lfo4Modifier, Lfo4FadeIn, Lfo4OutputSlew, Lfo4Bipolar, Lfo4OneShot,

    Lfo5Shape, Lfo5Rate, Lfo5Depth, Lfo5Category, Lfo5ShapeParam, Lfo5EdgeSlew, Lfo5PhaseOffset, Lfo5PhaseStretch,
    Lfo5Skew, Lfo5Bend, Lfo5Fold, Lfo5FoldOffset, Lfo5Rectify, Lfo5TriggerMode, Lfo5RateMode, Lfo5PeriodSec,
    Lfo5Division, Lfo5Modifier, Lfo5FadeIn, Lfo5OutputSlew, Lfo5Bipolar, Lfo5OneShot,

    Lfo6Shape, Lfo6Rate, Lfo6Depth, Lfo6Category, Lfo6ShapeParam, Lfo6EdgeSlew, Lfo6PhaseOffset, Lfo6PhaseStretch,
    Lfo6Skew, Lfo6Bend, Lfo6Fold, Lfo6FoldOffset, Lfo6Rectify, Lfo6TriggerMode, Lfo6RateMode, Lfo6PeriodSec,
    Lfo6Division, Lfo6Modifier, Lfo6FadeIn, Lfo6OutputSlew, Lfo6Bipolar, Lfo6OneShot,

    PolyLfo1Shape, PolyLfo1Rate, PolyLfo1Depth, PolyLfo1Category, PolyLfo1ShapeParam, PolyLfo1EdgeSlew, PolyLfo1PhaseOffset, PolyLfo1PhaseStretch,
    PolyLfo1Skew, PolyLfo1Bend, PolyLfo1Fold, PolyLfo1FoldOffset, PolyLfo1Rectify, PolyLfo1TriggerMode, PolyLfo1RateMode, PolyLfo1PeriodSec,
    PolyLfo1Division, PolyLfo1Modifier, PolyLfo1FadeIn, PolyLfo1OutputSlew, PolyLfo1Bipolar, PolyLfo1OneShot,

    PolyLfo2Shape, PolyLfo2Rate, PolyLfo2Depth, PolyLfo2Category, PolyLfo2ShapeParam, PolyLfo2EdgeSlew, PolyLfo2PhaseOffset, PolyLfo2PhaseStretch,
    PolyLfo2Skew, PolyLfo2Bend, PolyLfo2Fold, PolyLfo2FoldOffset, PolyLfo2Rectify, PolyLfo2TriggerMode, PolyLfo2RateMode, PolyLfo2PeriodSec,
    PolyLfo2Division, PolyLfo2Modifier, PolyLfo2FadeIn, PolyLfo2OutputSlew, PolyLfo2Bipolar, PolyLfo2OneShot,

    // --- Spatial & Master ---
    SpatialWidth,
    SpatialRandomPos,
    MasterGain,
    MasterBpm,

    // --- Arpégiateur ---
    ArpEnabled,
    ArpLatch,
    ArpPattern,
    ArpDivision,
    ArpModifier,
    ArpOctaves,
    ArpGate,
    ArpSwing,
    ArpVelocityMode,

    VoiceMode,

    UiTheme,

        // --- Effets Post-Voix (Distortion, Chorus, Delay, Reverb, Limiter) ---
    FxRoutingOrder,
    FxDistEnabled, FxDistMode, FxDistDrive, FxDistTone, FxDistMix,
    FxChorusEnabled, FxChorusMode, FxChorusRate, FxChorusDepth, FxChorusFeedback, FxChorusMix,
    FxDelayEnabled, FxDelayMode, FxDelaySync, FxDelayTimeMs, FxDelayDivision, FxDelayFeedback, FxDelayTone, FxDelayMix,
    FxReverbEnabled, FxReverbMode, FxReverbSize, FxReverbPreDelay, FxReverbDamping, FxReverbWidth, FxReverbMix,
    FxCompEnabled, FxCompMode, FxCompThreshold, FxCompRatio, FxCompMakeup, FxCompMix,
    FxLimiterEnabled, FxLimiterMode, FxLimiterThreshold, FxLimiterCeiling, FxLimiterRelease,
    FxDistBias, FxChorusSpread, FxDelayMod, FxReverbLowCut, FxCompAttack, FxLimiterStereoLink,

    Osc1FeedbackAmount, Osc1FeedbackTranspose, Osc1FeedbackTune,
    Osc2FeedbackAmount, Osc2FeedbackTranspose, Osc2FeedbackTune,
    SubFeedbackAmount, SubFeedbackTranspose, SubFeedbackTune,

    Count
};

inline constexpr std::size_t kNumParameters = static_cast<std::size_t>(ParamId::Count);

// Clés textuelles stables utilisées pour la sérialisation JSON des presets et l'automatisation DAW.
// Ne jamais modifier une clé existante afin de garantir la compatibilité ascendante des presets.
enum class LfoField : std::uint16_t {
    Shape = 0, Rate, Depth, Category, ShapeParam, EdgeSlew, PhaseOffset, PhaseStretch,
    Skew, Bend, Fold, FoldOffset, Rectify, TriggerMode, RateMode, PeriodSec,
    Division, Modifier, FadeIn, OutputSlew, Bipolar, OneShot,
    Count
};

inline constexpr std::uint16_t kParamsPerLfo = static_cast<std::uint16_t>(LfoField::Count); // 22

constexpr ParamId lfoParamId(std::size_t lfoIdx, LfoField field) noexcept {
    const auto f = static_cast<std::uint16_t>(field);
    if (lfoIdx == 0) {
        return static_cast<ParamId>(static_cast<std::uint16_t>(ParamId::Lfo1Shape) + f);
    }
    return static_cast<ParamId>(static_cast<std::uint16_t>(ParamId::Lfo2Shape)
                                + static_cast<std::uint16_t>(lfoIdx - 1) * kParamsPerLfo + f);
}

inline constexpr std::array<std::array<std::string_view, kParamsPerLfo>, 7> kLfoKeys = {{
    { "lfo2.shape","lfo2.rate","lfo2.depth","lfo2.category","lfo2.shape_param","lfo2.edge_slew","lfo2.phase_offset","lfo2.phase_stretch","lfo2.phase_skew","lfo2.bend","lfo2.fold","lfo2.fold_offset","lfo2.rectify","lfo2.trigger_mode","lfo2.rate_mode","lfo2.period_sec","lfo2.division","lfo2.modifier","lfo2.fade_in","lfo2.output_slew","lfo2.bipolar","lfo2.one_shot" },
    { "lfo3.shape","lfo3.rate","lfo3.depth","lfo3.category","lfo3.shape_param","lfo3.edge_slew","lfo3.phase_offset","lfo3.phase_stretch","lfo3.phase_skew","lfo3.bend","lfo3.fold","lfo3.fold_offset","lfo3.rectify","lfo3.trigger_mode","lfo3.rate_mode","lfo3.period_sec","lfo3.division","lfo3.modifier","lfo3.fade_in","lfo3.output_slew","lfo3.bipolar","lfo3.one_shot" },
    { "lfo4.shape","lfo4.rate","lfo4.depth","lfo4.category","lfo4.shape_param","lfo4.edge_slew","lfo4.phase_offset","lfo4.phase_stretch","lfo4.phase_skew","lfo4.bend","lfo4.fold","lfo4.fold_offset","lfo4.rectify","lfo4.trigger_mode","lfo4.rate_mode","lfo4.period_sec","lfo4.division","lfo4.modifier","lfo4.fade_in","lfo4.output_slew","lfo4.bipolar","lfo4.one_shot" },
    { "lfo5.shape","lfo5.rate","lfo5.depth","lfo5.category","lfo5.shape_param","lfo5.edge_slew","lfo5.phase_offset","lfo5.phase_stretch","lfo5.phase_skew","lfo5.bend","lfo5.fold","lfo5.fold_offset","lfo5.rectify","lfo5.trigger_mode","lfo5.rate_mode","lfo5.period_sec","lfo5.division","lfo5.modifier","lfo5.fade_in","lfo5.output_slew","lfo5.bipolar","lfo5.one_shot" },
    { "lfo6.shape","lfo6.rate","lfo6.depth","lfo6.category","lfo6.shape_param","lfo6.edge_slew","lfo6.phase_offset","lfo6.phase_stretch","lfo6.phase_skew","lfo6.bend","lfo6.fold","lfo6.fold_offset","lfo6.rectify","lfo6.trigger_mode","lfo6.rate_mode","lfo6.period_sec","lfo6.division","lfo6.modifier","lfo6.fade_in","lfo6.output_slew","lfo6.bipolar","lfo6.one_shot" },
    { "plfo1.shape","plfo1.rate","plfo1.depth","plfo1.category","plfo1.shape_param","plfo1.edge_slew","plfo1.phase_offset","plfo1.phase_stretch","plfo1.phase_skew","plfo1.bend","plfo1.fold","plfo1.fold_offset","plfo1.rectify","plfo1.trigger_mode","plfo1.rate_mode","plfo1.period_sec","plfo1.division","plfo1.modifier","plfo1.fade_in","plfo1.output_slew","plfo1.bipolar","plfo1.one_shot" },
    { "plfo2.shape","plfo2.rate","plfo2.depth","plfo2.category","plfo2.shape_param","plfo2.edge_slew","plfo2.phase_offset","plfo2.phase_stretch","plfo2.phase_skew","plfo2.bend","plfo2.fold","plfo2.fold_offset","plfo2.rectify","plfo2.trigger_mode","plfo2.rate_mode","plfo2.period_sec","plfo2.division","plfo2.modifier","plfo2.fade_in","plfo2.output_slew","plfo2.bipolar","plfo2.one_shot" }
}};

enum class EnvField : std::uint16_t {
    Delay = 0, Attack, Hold, Decay, Sustain, Release,
    Count
};

inline constexpr std::size_t kNumEnvelopes       = 6;
inline constexpr std::uint16_t kParamsPerDahdsr  = static_cast<std::uint16_t>(EnvField::Count); // 6

constexpr ParamId envParamId(std::size_t envIdx, EnvField field) noexcept {
    const auto f = static_cast<std::uint16_t>(field);
    if (envIdx == 0) {
        // ENV 1 (AMP) n'a pas de Delay : field >= Attack (1) -> offset (f - 1)
        const auto offset = (f > 0) ? static_cast<std::uint16_t>(f - 1) : static_cast<std::uint16_t>(0);
        return static_cast<ParamId>(static_cast<std::uint16_t>(ParamId::Env1Attack) + offset);
    }
    return static_cast<ParamId>(static_cast<std::uint16_t>(ParamId::Env2Delay)
                                + static_cast<std::uint16_t>(envIdx - 1) * kParamsPerDahdsr + f);
}

inline constexpr std::array<std::array<std::string_view, kParamsPerDahdsr>, 5> kEnvKeys = {{
    { "env2.delay", "env2.attack", "env2.hold", "env2.decay", "env2.sustain", "env2.release" },
    { "env3.delay", "env3.attack", "env3.hold", "env3.decay", "env3.sustain", "env3.release" },
    { "env4.delay", "env4.attack", "env4.hold", "env4.decay", "env4.sustain", "env4.release" },
    { "env5.delay", "env5.attack", "env5.hold", "env5.decay", "env5.sustain", "env5.release" },
    { "env6.delay", "env6.attack", "env6.hold", "env6.decay", "env6.sustain", "env6.release" }
}};

constexpr std::string_view getStableKey(ParamId id) noexcept {
    const auto rawId = static_cast<std::uint16_t>(id);
    const auto lfo2Start = static_cast<std::uint16_t>(ParamId::Lfo2Shape);
    const auto lfoEnd    = static_cast<std::uint16_t>(ParamId::PolyLfo2OneShot);
    if (rawId >= lfo2Start && rawId <= lfoEnd) {
        const auto offset = rawId - lfo2Start;
        return kLfoKeys[offset / kParamsPerLfo][offset % kParamsPerLfo];
    }

    const auto env2Start = static_cast<std::uint16_t>(ParamId::Env2Delay);
    const auto envEnd    = static_cast<std::uint16_t>(ParamId::Env6Release);
    if (rawId >= env2Start && rawId <= envEnd) {
        const auto offset = rawId - env2Start;
        return kEnvKeys[offset / kParamsPerDahdsr][offset % kParamsPerDahdsr];
    }

    switch (id) {
        case ParamId::UiTheme:          return "ui.theme";
        case ParamId::Osc1Shape:        return "osc1.shape";
        case ParamId::Osc1ShapeParam:   return "osc1.shape_param";
        case ParamId::Osc1EdgeSlew:     return "osc1.edge_slew";
        case ParamId::Osc1PitchSemis:   return "osc1.pitch_semis";
        case ParamId::Osc1PitchCents:   return "osc1.pitch_cents";
        case ParamId::Osc1PitchBendRange: return "osc1.pitch_bend_range";
        case ParamId::Osc1PhaseOffset:  return "osc1.phase_offset";
        case ParamId::Osc1PhaseStretch: return "osc1.phase_stretch";
        case ParamId::Osc1Bend:         return "osc1.bend";
        case ParamId::Osc1Fold:         return "osc1.fold";
        case ParamId::Osc1Level:        return "osc1.level";
        case ParamId::Osc1Pan:          return "osc1.pan";
        case ParamId::Osc1Skew:         return "osc1.skew";
        case ParamId::Osc1Rectify: return "osc1.rectify";
        case ParamId::Osc1FoldOffset:   return "osc1.fold_offset";
        case ParamId::Osc1UnisonVoices: return "osc1.unison_voices";
        case ParamId::Osc1UnisonDetune: return "osc1.unison_detune";
        case ParamId::Osc1UnisonHarmonize:  return "osc1.unison_harmonize";
        case ParamId::Osc1UnisonSpread: return "osc1.unison_spread";
        case ParamId::Osc1Drift:         return "osc1.drift";

        case ParamId::Osc2Shape:           return "osc2.shape";
        case ParamId::Osc2ShapeParam:      return "osc2.shape_param";
        case ParamId::Osc2EdgeSlew:        return "osc2.edge_slew";
        case ParamId::Osc2PitchSemis:      return "osc2.pitch_semis";
        case ParamId::Osc2PitchCents:      return "osc2.pitch_cents";
        case ParamId::Osc2PitchBendRange:  return "osc2.pitch_bend_range";
        case ParamId::Osc2PhaseOffset:     return "osc2.phase_offset";
        case ParamId::Osc2PhaseStretch:    return "osc2.phase_stretch";
        case ParamId::Osc2Bend:            return "osc2.bend";
        case ParamId::Osc2Fold:            return "osc2.fold";
        case ParamId::Osc2Skew:            return "osc2.skew";
        case ParamId::Osc2Rectify:         return "osc2.rectify";
        case ParamId::Osc2Level:           return "osc2.level";
        case ParamId::Osc2Pan:             return "osc2.pan";
        case ParamId::Osc2FoldOffset:      return "osc2.fold_offset";
        case ParamId::Osc2UnisonVoices:    return "osc2.unison_voices";
        case ParamId::Osc2UnisonDetune:    return "osc2.unison_detune";
        case ParamId::Osc2UnisonHarmonize: return "osc2.unison_harmonize";
        case ParamId::Osc2UnisonSpread: return "osc2.unison_spread";
        case ParamId::Osc2Drift:         return "osc2.drift";

        case ParamId::SubShape:           return "sub.shape";
        case ParamId::SubShapeParam:      return "sub.shape_param";
        case ParamId::SubEdgeSlew:        return "sub.edge_slew";
        case ParamId::SubPhaseOffset:     return "sub.phase_offset";
        case ParamId::SubPhaseStretch:    return "sub.phase_stretch";
        case ParamId::SubBend:            return "sub.bend";
        case ParamId::SubFold:            return "sub.fold";
        case ParamId::SubSkew:            return "sub.skew";
        case ParamId::SubRectify:         return "sub.rectify";
        case ParamId::SubFoldOffset:      return "sub.fold_offset";
        case ParamId::SubUnisonVoices:    return "sub.unison_voices";
        case ParamId::SubUnisonDetune:    return "sub.unison_detune";
        case ParamId::SubUnisonHarmonize: return "sub.unison_harmonize";
        case ParamId::SubOctaveDown:      return "sub.octave_down";
        case ParamId::SubLevel:           return "sub.level";
        case ParamId::SubPan:             return "sub.pan";
        case ParamId::SubUnisonSpread:  return "sub.unison_spread";
        case ParamId::SubPitchBendRange: return "sub.pitch_bend_range";
        case ParamId::SubDrift:          return "sub.drift";

        case ParamId::NoiseColor:         return "noise.color";
        case ParamId::NoiseRate:          return "noise.rate";
        case ParamId::NoiseDensity:       return "noise.density";
        case ParamId::NoiseResonance:     return "noise.resonance";
        case ParamId::NoiseDrive:         return "noise.drive";
        case ParamId::NoiseLevel:         return "noise.level";
        case ParamId::NoisePan:           return "noise.pan";

        case ParamId::OscModSource:    return "osc_mod.source";
        case ParamId::OscModFmMode:    return "osc_mod.fm_mode";
        case ParamId::OscModFmDepth:   return "osc_mod.fm_depth";
        case ParamId::OscModWarpMode:  return "osc_mod.warp_mode";
        case ParamId::OscModWarpDepth: return "osc_mod.warp_depth";
        case ParamId::OscModAmpMode:   return "osc_mod.amp_mode";
        case ParamId::OscModAmpMix:    return "osc_mod.amp_mix";
        case ParamId::OscModSyncMode:  return "osc_mod.sync_mode";

        case ParamId::Filter1Type:      return "filter1.type";
        case ParamId::Filter1Cutoff:    return "filter1.cutoff";
        case ParamId::Filter1Resonance: return "filter1.resonance";
        case ParamId::Filter1Drive:     return "filter1.drive";
        case ParamId::Filter1Slope:     return "filter1.slope";
        case ParamId::Filter1Morph:     return "filter1.morph";
        case ParamId::Filter1KeyTrack:   return "filter1.key_track";
        case ParamId::Filter1EnvAmount:     return "filter1.env_amount";
        case ParamId::Filter1CutoffSpread:  return "filter1.cutoff_spread";

        case ParamId::FormantEnabled:   return "formant.enabled";
        case ParamId::FormantX:         return "formant.x";
        case ParamId::FormantY:         return "formant.y";
        case ParamId::FormantShift:     return "formant.shift";
        case ParamId::FormantResonance: return "formant.resonance";
        case ParamId::FormantMix:       return "formant.mix";
        case ParamId::FormantSpread:  return "formant.spread";
        case ParamId::FormantMode:    return "formant.mode";
        case ParamId::FormantDrive:   return "formant.drive";

        case ParamId::Env1Attack:       return "env1.attack";
        case ParamId::Env1Hold:         return "env1.hold";
        case ParamId::Env1Decay:        return "env1.decay";
        case ParamId::Env1Sustain:      return "env1.sustain";
        case ParamId::Env1Release:      return "env1.release";

        case ParamId::Lfo1Shape:        return "lfo1.shape";
        case ParamId::Lfo1Rate:         return "lfo1.rate";
        case ParamId::Lfo1Depth:        return "lfo1.depth";
        case ParamId::Lfo1Category:     return "lfo1.category";
        case ParamId::Lfo1ShapeParam:   return "lfo1.shape_param";
        case ParamId::Lfo1EdgeSlew:     return "lfo1.edge_slew";
        case ParamId::Lfo1PhaseOffset:  return "lfo1.phase_offset";
        case ParamId::Lfo1PhaseStretch: return "lfo1.phase_stretch";
        case ParamId::Lfo1Skew:         return "lfo1.phase_skew";
        case ParamId::Lfo1Bend:         return "lfo1.bend";
        case ParamId::Lfo1Fold:         return "lfo1.fold";
        case ParamId::Lfo1FoldOffset:         return "lfo1.fold_offset";
        case ParamId::Lfo1Rectify:      return "lfo1.rectify";
        case ParamId::Lfo1TriggerMode:  return "lfo1.trigger_mode";
        case ParamId::Lfo1RateMode:     return "lfo1.rate_mode";
        case ParamId::Lfo1PeriodSec:    return "lfo1.period_sec";
        case ParamId::Lfo1Division:     return "lfo1.division";
        case ParamId::Lfo1Modifier:     return "lfo1.modifier";
        case ParamId::Lfo1FadeIn:       return "lfo1.fade_in";
        case ParamId::Lfo1OutputSlew:   return "lfo1.output_slew";
        case ParamId::Lfo1Bipolar:      return "lfo1.bipolar";
        case ParamId::Lfo1OneShot:      return "lfo1.one_shot";

        case ParamId::SpatialWidth:     return "spatial.width";
        case ParamId::SpatialRandomPos: return "spatial.random_pos";
        case ParamId::MasterGain:       return "master.gain";
        case ParamId::MasterBpm:        return "master.bpm";

        case ParamId::ArpEnabled:       return "arp.enabled";
        case ParamId::ArpLatch:         return "arp.latch";
        case ParamId::ArpPattern:       return "arp.pattern";
        case ParamId::ArpDivision:      return "arp.division";
        case ParamId::ArpModifier:      return "arp.modifier";
        case ParamId::ArpOctaves:       return "arp.octaves";
        case ParamId::ArpGate:          return "arp.gate";
        case ParamId::ArpSwing:         return "arp.swing";
        case ParamId::ArpVelocityMode:  return "arp.velocity_mode";

        case ParamId::VoiceMode: return "engine.voice_mode";

        case ParamId::FxRoutingOrder:     return "fx.routing.order";

        case ParamId::FxDistEnabled:      return "fx.dist.enabled";
        case ParamId::FxDistMode:         return "fx.dist.mode";
        case ParamId::FxDistDrive:        return "fx.dist.drive";
        case ParamId::FxDistTone:         return "fx.dist.tone";
        case ParamId::FxDistMix:          return "fx.dist.mix";
        case ParamId::FxDistBias:         return "fx.dist.bias";

        case ParamId::FxChorusEnabled:    return "fx.chorus.enabled";
        case ParamId::FxChorusMode:       return "fx.chorus.mode";
        case ParamId::FxChorusRate:       return "fx.chorus.rate";
        case ParamId::FxChorusDepth:      return "fx.chorus.depth";
        case ParamId::FxChorusFeedback:   return "fx.chorus.feedback";
        case ParamId::FxChorusMix:        return "fx.chorus.mix";
        case ParamId::FxChorusSpread:     return "fx.chorus.spread";

        case ParamId::FxDelayEnabled:     return "fx.delay.enabled";
        case ParamId::FxDelayMod:         return "fx.delay.mod";
        case ParamId::FxDelayMode:        return "fx.delay.mode";
        case ParamId::FxDelaySync:        return "fx.delay.sync";
        case ParamId::FxDelayTimeMs:      return "fx.delay.time_ms";
        case ParamId::FxDelayDivision:    return "fx.delay.division";
        case ParamId::FxDelayFeedback:    return "fx.delay.feedback";
        case ParamId::FxDelayTone:        return "fx.delay.tone";
        case ParamId::FxDelayMix:         return "fx.delay.mix";

        case ParamId::FxReverbEnabled:    return "fx.reverb.enabled";
        case ParamId::FxReverbMode:       return "fx.reverb.mode";
        case ParamId::FxReverbSize:       return "fx.reverb.size";
        case ParamId::FxReverbPreDelay:   return "fx.reverb.pre_delay";
        case ParamId::FxReverbDamping:    return "fx.reverb.damping";
        case ParamId::FxReverbWidth:      return "fx.reverb.width";
        case ParamId::FxReverbMix:        return "fx.reverb.mix";
        case ParamId::FxReverbLowCut:     return "fx.reverb.low_cut";

        case ParamId::FxCompEnabled:      return "fx.comp.enabled";
        case ParamId::FxCompMode:         return "fx.comp.mode";
        case ParamId::FxCompThreshold:    return "fx.comp.threshold";
        case ParamId::FxCompRatio:        return "fx.comp.ratio";
        case ParamId::FxCompMakeup:       return "fx.comp.makeup";
        case ParamId::FxCompMix:          return "fx.comp.mix";
        case ParamId::FxCompAttack:       return "fx.comp.attack";

        case ParamId::FxLimiterEnabled:   return "fx.limiter.enabled";
        case ParamId::FxLimiterMode:      return "fx.limiter.mode";
        case ParamId::FxLimiterThreshold: return "fx.limiter.threshold";
        case ParamId::FxLimiterCeiling:   return "fx.limiter.ceiling";
        case ParamId::FxLimiterRelease:   return "fx.limiter.release";
        case ParamId::FxLimiterStereoLink:return "fx.limiter.stereo_link";

        case ParamId::Osc1FeedbackAmount:    return "osc1.feedback_amount";
        case ParamId::Osc1FeedbackTranspose: return "osc1.feedback_transpose";
        case ParamId::Osc1FeedbackTune:      return "osc1.feedback_tune";
        case ParamId::Osc2FeedbackAmount:    return "osc2.feedback_amount";
        case ParamId::Osc2FeedbackTranspose: return "osc2.feedback_transpose";
        case ParamId::Osc2FeedbackTune:      return "osc2.feedback_tune";
        case ParamId::SubFeedbackAmount:     return "sub.feedback_amount";
        case ParamId::SubFeedbackTranspose:  return "sub.feedback_transpose";
        case ParamId::SubFeedbackTune:       return "sub.feedback_tune";

        default:                        return "unknown";
    }
}

} // namespace shield::params
