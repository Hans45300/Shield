#pragma once

#include "parameters/ParameterIds.h"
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
    std::optional<params::ParamId> categoryId{ std::nullopt };   // Présent uniquement pour les LFO
    std::optional<params::ParamId> foldOffsetId{ std::nullopt }; // Oscillateur et LFO
    std::optional<params::ParamId> amplitudeId{ std::nullopt };  // Présent uniquement pour les LFO (Depth)
    std::optional<params::ParamId> bipolarId{ std::nullopt };    // Présent uniquement pour les LFO (BI)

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
            std::nullopt,                    // categoryId
            params::ParamId::Osc1FoldOffset, // foldOffsetId
            std::nullopt,                    // amplitudeId
            std::nullopt                     // bipolarId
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
            params::ParamId::Lfo1Category,   // categoryId
            params::ParamId::Lfo1FoldOffset, // foldOffsetId
            params::ParamId::Lfo1Depth,      // amplitudeId
            params::ParamId::Lfo1Bipolar     // bipolarId
        };
    }
};

} // namespace shield::ui
