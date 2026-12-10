#pragma once

#include "common/Types.h"
#include <cstdint>

namespace shield::dsp {

// Les 11 formes fondamentales définies dans l'architecture de Shield
enum class BaseShapeType : std::uint8_t {
    Sine = 0,
    Triangle,
    Saw,
    Square,
    SawTriangle,
    Supersaw,
    HalfSine,
    Trapezoid,
    Sharkfin,
    Stepped,
    PulseTriangle,
    OctaveSine,
    FormantSync,
    Count
};

// Types de processeurs de forme extensibles
enum class ShapeProcessorType : std::uint8_t {
    PhaseOffset = 0,
    PhaseStretch,
    Bend,
    Fold,
    Skew,
    Rectify,
    Clip,
    PhaseDistortion,
    HardSync,
    Count
};

// Contexte d'évaluation d'une forme (partagé entre Oscillateurs, LFO et UI)
struct BaseShapeParams {
    BaseShapeType type{ BaseShapeType::Sine };
    Sample shapeParam{ static_cast<Sample>(0.5) }; // Paramètre primaire (ex: Pulse Width, Détune Supersaw, Nombre de pas Stepped)
    bool bandLimited{ true };                      // true = Oscillateur audio (PolyBLEP), false = LFO / Preview UI
};

} // namespace shield::dsp
