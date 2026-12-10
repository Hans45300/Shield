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

    // --- Filtre 1 ---
    Filter1Type,
    Filter1Cutoff,       // Audio-rate
    Filter1Resonance,
    Filter1Drive,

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

    // --- Spatial & Master ---
    SpatialWidth,
    SpatialRandomPos,
    MasterGain,

    Count
};

inline constexpr std::size_t kNumParameters = static_cast<std::size_t>(ParamId::Count);

// Clés textuelles stables utilisées pour la sérialisation JSON des presets et l'automatisation DAW.
// Ne jamais modifier une clé existante afin de garantir la compatibilité ascendante des presets.
constexpr std::string_view getStableKey(ParamId id) noexcept {
    switch (id) {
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

        case ParamId::Filter1Type:      return "filter1.type";
        case ParamId::Filter1Cutoff:    return "filter1.cutoff";
        case ParamId::Filter1Resonance: return "filter1.resonance";
        case ParamId::Filter1Drive:     return "filter1.drive";

        case ParamId::Env1Attack:       return "env1.attack";
        case ParamId::Env1Hold:         return "env1.hold";
        case ParamId::Env1Decay:        return "env1.decay";
        case ParamId::Env1Sustain:      return "env1.sustain";
        case ParamId::Env1Release:      return "env1.release";

        case ParamId::Lfo1Shape:        return "lfo1.shape";
        case ParamId::Lfo1Rate:         return "lfo1.rate";
        case ParamId::Lfo1Depth:        return "lfo1.depth";

        case ParamId::SpatialWidth:     return "spatial.width";
        case ParamId::SpatialRandomPos: return "spatial.random_pos";
        case ParamId::MasterGain:       return "master.gain";

        default:                        return "unknown";
    }
}

} // namespace shield::params
