#pragma once

#include "common/TripleBuffer.h"
#include "common/Types.h"
#include "parameters/ParameterIds.h"
#include <array>
#include <cstddef>
#include <cstdint>

namespace shield::params {

inline constexpr std::size_t kSnapshotWaveformPoints = 1024;
inline constexpr std::size_t kScopeDisplayPoints = 256;
inline constexpr std::size_t kSnapshotFilterBins = 128;

struct WaveformSnapshot {
    std::array<Sample, kSnapshotWaveformPoints> samples{};
    std::array<Sample, kSnapshotWaveformPoints> samplesR{};
    Sample peakL{ static_cast<Sample>(0.0) };
    Sample peakR{ static_cast<Sample>(0.0) };
    Sample currentPhase{ static_cast<Sample>(0.0) };
    Sample compGainReductionDb{ static_cast<Sample>(0.0) };
    Sample limiterGainReductionDb{ static_cast<Sample>(0.0) };
};

struct FilterSnapshot {
    std::array<Sample, kSnapshotFilterBins> magnitudeResponse{};
    Sample modulatedCutoffHz{ static_cast<Sample>(20000.0) };
    Sample modulatedResonance{ static_cast<Sample>(0.0) };
};

struct ModulationLimits {
    bool belowMinimum{ false };
    bool aboveMaximum{ false };
};

struct ModulationSnapshot {
    std::array<Sample, kNumParameters> modulatedValues{};
    std::array<ModulationLimits, kNumParameters> limits{};
    std::array<Sample, 8> envPhase{};
    std::array<Sample, 8> envStageProgress{};
    std::array<Sample, 8> envValue{};
    std::array<Sample, 8> lfoPhase{};
    std::array<Sample, 8> lfoValue{};
};

struct SpatialSnapshot {
    std::array<Sample, kMaxPolyphony> voicePan{};   // [-1.0, +1.0]
    std::array<Sample, kMaxPolyphony> voiceLevel{}; // [0.0, 1.0]
};

struct VoiceSnapshot {
    std::array<bool, kMaxPolyphony> active{};
    std::array<Sample, kMaxPolyphony> midiNote{};
    std::uint8_t activeVoiceCount{ 0 };
};

struct EngineSnapshots {
    WaveformSnapshot waveform{};
    FilterSnapshot filter{};
    ModulationSnapshot modulation{};
    SpatialSnapshot spatial{};
    VoiceSnapshot voices{};
};

using SnapshotChannel = TripleBuffer<EngineSnapshots>;

} // namespace shield::params
