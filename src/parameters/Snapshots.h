#pragma once

#include "common/TripleBuffer.h"
#include "common/Types.h"
#include "parameters/ParameterIds.h"
#include <array>
#include <cstddef>
#include <cstdint>

namespace shield::params {

inline constexpr std::size_t kSnapshotWaveformPoints = 256;
inline constexpr std::size_t kSnapshotFilterBins = 128;

// 1. Waveform Snapshot (sortie temps réel de l'oscillateur / master)
// 1. Waveform Snapshot (sortie temps réel stéréo + crêtes L/R)
struct WaveformSnapshot {
    std::array<Sample, kSnapshotWaveformPoints> samples{};
    std::array<Sample, kSnapshotWaveformPoints> samplesR{};
    Sample peakL{ static_cast<Sample>(0.0) };
    Sample peakR{ static_cast<Sample>(0.0) };
    Sample currentPhase{ static_cast<Sample>(0.0) };
};

// 2. Filter Snapshot (réponse en fréquence et fréquence de coupure modulée)
struct FilterSnapshot {
    std::array<Sample, kSnapshotFilterBins> magnitudeResponse{};
    Sample modulatedCutoffHz{ static_cast<Sample>(20000.0) };
    Sample modulatedResonance{ static_cast<Sample>(0.0) };
};

// 3. Modulation Snapshot (valeurs modulées résolues pour les anneaux visuels des potentiomètres)
struct ModulationSnapshot {
    std::array<Sample, kNumParameters> modulatedValues{};
    Sample env1Phase{ static_cast<Sample>(0.0) };
    Sample env1Value{ static_cast<Sample>(0.0) };
    Sample lfo1Phase{ static_cast<Sample>(0.0) };
    Sample lfo1Value{ static_cast<Sample>(0.0) };
};

// 4. Spatial Snapshot (position stéréo de chacune des 16 voix)
struct SpatialSnapshot {
    std::array<Sample, kMaxPolyphony> voicePan{};   // [-1.0, +1.0]
    std::array<Sample, kMaxPolyphony> voiceLevel{}; // [0.0, 1.0]
};

// 5. Voice Snapshot (état d'activité et hauteur de chacune des 16 voix)
struct VoiceSnapshot {
    std::array<bool, kMaxPolyphony> active{};
    std::array<Sample, kMaxPolyphony> midiNote{};
    std::uint8_t activeVoiceCount{ 0 };
};

// Agrégat complet publié périodiquement par le thread audio
struct EngineSnapshots {
    WaveformSnapshot waveform{};
    FilterSnapshot filter{};
    ModulationSnapshot modulation{};
    SpatialSnapshot spatial{};
    VoiceSnapshot voices{};
};

// Canal de publication prêt à l'emploi entre Audio Engine et UI
using SnapshotChannel = TripleBuffer<EngineSnapshots>;

} // namespace shield::params
