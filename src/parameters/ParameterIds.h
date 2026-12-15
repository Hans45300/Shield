#pragma once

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
    SubOctaveDown,       // Toggle : 0 = -1 octave (-12 st), 1 = -2 octaves (-24 st)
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

    // --- Filtre 1 ---
    Filter1Type,
    Filter1Cutoff,       // Audio-rate
    Filter1Resonance,
    Filter1Drive,
    Filter1Slope,       // 0 = 12dB, 1 = 18 dB, 2 = 24 dB
    Filter1Morph,
    Filter1KeyTrack,

    // --- Enveloppe Ampli (AHDSR) ---
    Env1Attack,
    Env1Hold,
    Env1Decay,
    Env1Sustain,
    Env1Release,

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

    // --- Spatial & Master ---
    SpatialWidth,
    SpatialRandomPos,
    MasterGain,

    VoiceMode,

    UiTheme,

    Count
};

inline constexpr std::size_t kNumParameters = static_cast<std::size_t>(ParamId::Count);

// Clés textuelles stables utilisées pour la sérialisation JSON des presets et l'automatisation DAW.
// Ne jamais modifier une clé existante afin de garantir la compatibilité ascendante des presets.
constexpr std::string_view getStableKey(ParamId id) noexcept {
    switch (id) {
        case ParamId::UiTheme:          return "ui.theme";
        case ParamId::Osc1Shape:        return "osc1.shape";
        case ParamId::Osc1ShapeParam:   return "osc1.shape_param";
        case ParamId::Osc1EdgeSlew:     return "osc1.edge_slew";
        case ParamId::Osc1PitchSemis:   return "osc1.pitch_semis";
        case ParamId::Osc1PitchCents:   return "osc1.pitch_cents";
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

        case ParamId::Osc2Shape:           return "osc2.shape";
        case ParamId::Osc2ShapeParam:      return "osc2.shape_param";
        case ParamId::Osc2EdgeSlew:        return "osc2.edge_slew";
        case ParamId::Osc2PitchSemis:      return "osc2.pitch_semis";
        case ParamId::Osc2PitchCents:      return "osc2.pitch_cents";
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

        case ParamId::NoiseColor:         return "noise.color";
        case ParamId::NoiseRate:          return "noise.rate";
        case ParamId::NoiseDensity:       return "noise.density";
        case ParamId::NoiseResonance:     return "noise.resonance";
        case ParamId::NoiseDrive:         return "noise.drive";
        case ParamId::NoiseLevel:         return "noise.level";
        case ParamId::NoisePan:           return "noise.pan";

        case ParamId::Filter1Type:      return "filter1.type";
        case ParamId::Filter1Cutoff:    return "filter1.cutoff";
        case ParamId::Filter1Resonance: return "filter1.resonance";
        case ParamId::Filter1Drive:     return "filter1.drive";
        case ParamId::Filter1Slope:     return "filter1.slope";
        case ParamId::Filter1Morph:     return "filter1.morph";
        case ParamId::Filter1KeyTrack:   return "filter1.key_track";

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

        case ParamId::VoiceMode: return "engine.voice_mode";

        default:                        return "unknown";
    }
}

} // namespace shield::params
