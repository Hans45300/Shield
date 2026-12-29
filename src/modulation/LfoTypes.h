#pragma once

#include "common/Types.h"
#include "dsp/shapes/ShapeEngine.h"
#include "dsp/shapes/ShapeTypes.h"
#include <array>
#include <cstdint>

namespace shield::mod {

enum class LfoTriggerMode : std::uint8_t {
    Free = 0,
    Retrigger,
    SyncToPlayhead,
    Count
};

enum class LfoRateMode : std::uint8_t {
    FrequencyHz = 0,
    Seconds,
    TempoSync,
    Count
};

// 14 divisions rythmiques de 64 temps à 1/128 de temps
enum class LfoTempoDivision : std::uint8_t {
    Bars16 = 0, // 64 temps
    Bars8,      // 32 temps
    Bars4,      // 16 temps
    Bars2,      // 8 temps
    Whole,      // 4 temps (Ronde)
    Half,       // 2 temps (Blanche)
    Quarter,    // 1 temps (Noire)
    Eighth,     // 1/2 temps (Croche)
    Sixteenth,  // 1/4 temps (Double-croche)
    ThirtySecond,
    SixtyFourth,
    HundredTwentyEighth,
    TwoHundredFiftySixth,
    FiveHundredTwelfth, // 1/128 de temps
    Count
};

enum class LfoTempoModifier : std::uint8_t {
    Straight = 0, // x 1.0
    Dotted,       // x 1.5
    Triplet,      // x 2/3
    Count
};

// Formes disponibles pour le LFO : les 14 BaseShapes + 6 formes stochastiques déterministes
enum class LfoShapeCategory : std::uint8_t {
    DeterministicWave = 0, // Utilise dsp::BaseShapeType
    SampleAndHold,
    SampleAndGlide,
    SmoothRandom,
    RandomWalk,
    Chaos,
    BernoulliGate
};

// Informations de transport extraites du DAW (AudioPlayHead) dans PluginProcessor
struct TransportInfo {
    double bpm{ 120.0 };
    double ppqPosition{ 0.0 };
    bool isPlaying{ false };
};

// Conversion constexpr des divisions et modificateurs en nombre de temps (beats) par cycle
constexpr double getCycleBeats(LfoTempoDivision div, LfoTempoModifier mod) noexcept {
    constexpr std::array<double, static_cast<std::size_t>(LfoTempoDivision::Count)> kBaseBeats = {
        64.0, 32.0, 16.0, 8.0, 4.0, 2.0, 1.0,
        0.5, 0.25, 0.125, 0.0625, 0.03125, 0.015625, 0.0078125 // 1/128 de temps
    };

    const auto idx = static_cast<std::size_t>(div);
    const double base = (idx < kBaseBeats.size()) ? kBaseBeats[idx] : 1.0;

    switch (mod) {
        case LfoTempoModifier::Dotted:  return base * 1.5;
        case LfoTempoModifier::Triplet: return base * (2.0 / 3.0);
        default:                        return base;
    }
}

struct AdvancedLfoParams {
    LfoShapeCategory category{ LfoShapeCategory::DeterministicWave };
    dsp::ShapeChainConfig shapeChain{}; // Utilisé en mode DeterministicWave + Processeurs (Bend, Fold, Skew, etc.)

    LfoTriggerMode triggerMode{ LfoTriggerMode::Retrigger };
    LfoRateMode rateMode{ LfoRateMode::FrequencyHz };

    Sample rateHz{ static_cast<Sample>(1.0) };
    Sample periodSeconds{ static_cast<Sample>(1.0) };
    LfoTempoDivision division{ LfoTempoDivision::Quarter };
    LfoTempoModifier modifier{ LfoTempoModifier::Straight };

    Sample startPhase{ static_cast<Sample>(0.0) };
    Sample fadeInSeconds{ static_cast<Sample>(0.0) };
    Sample outputSlewMs{ static_cast<Sample>(0.0) };
    Sample amplitude{ static_cast<Sample>(1.0)};

    bool bipolar{ true };
    bool oneShot{ false };
};

} // namespace shield::mod
