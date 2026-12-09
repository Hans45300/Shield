#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "audio/AudioEngine.h"
#include "common/Simd.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include <array>
#include <cmath>

using namespace shield;
using namespace shield::audio;
using namespace shield::params;
using Catch::Approx;

TEST_CASE("AudioEngine - Polyphony, voice stealing, and automatic release cleanup", "[audio][engine]") {
    constexpr Sample sampleRate = 48000.0f;
    constexpr std::size_t blockSize = 256;

    ParameterStore store;
    store.setBaseValue(ParamId::Env1Attack, 0.002f);
    store.setBaseValue(ParamId::Env1Decay, 0.01f);
    store.setBaseValue(ParamId::Env1Sustain, 0.8f);
    store.setBaseValue(ParamId::Env1Release, 0.005f); // 5 ms = 240 échantillons à 48 kHz

    SnapshotChannel snapshots;
    AudioEngine engine;
    engine.prepare(sampleRate);

    alignas(simd::kAlignment) std::array<Sample, blockSize> outL{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> outR{};

    // 1. Déclenche 20 notes en mode Poly (capacité max = 16 voix)
    for (int n = 0; n < 20; ++n) {
        engine.noteOn(48 + n, 0.8f, store);
    }

    engine.processBlock(store, snapshots, outL.data(), outR.data(), blockSize);

    REQUIRE(snapshots.consume());
    const auto& snap1 = snapshots.readBuffer();
    // Le voice stealing doit plafonner exactement à kMaxPolyphony (16)
    REQUIRE(snap1.voices.activeVoiceCount == kMaxPolyphony);

    // Vérifie qu'un signal audio est bien produit
    Sample peak = 0.0f;
    for (std::size_t i = 0; i < blockSize; ++i) {
        REQUIRE(std::isfinite(outL[i]));
        REQUIRE(std::isfinite(outR[i]));
        peak = std::max(peak, std::abs(outL[i]));
    }
    REQUIRE(peak > 0.05f);

    // 2. Relâche toutes les notes et laisse passer 2 blocs (> 5 ms de Release)
    for (int n = 0; n < 20; ++n) {
        engine.noteOff(48 + n);
    }

    engine.processBlock(store, snapshots, outL.data(), outR.data(), blockSize);
    engine.processBlock(store, snapshots, outL.data(), outR.data(), blockSize);

    REQUIRE(snapshots.consume());
    // Toutes les voix doivent s'être éteintes automatiquement
    REQUIRE(snapshots.readBuffer().voices.activeVoiceCount == 0);

    // Le bloc suivant doit être totalement silencieux
    engine.processBlock(store, snapshots, outL.data(), outR.data(), blockSize);
    for (std::size_t i = 0; i < blockSize; ++i) {
        REQUIRE(outL[i] == 0.0f);
        REQUIRE(outR[i] == 0.0f);
    }
}

TEST_CASE("AudioEngine - Mono and Legato voice modes with last-note priority", "[audio][engine]") {
    constexpr Sample sampleRate = 48000.0f;
    constexpr std::size_t blockSize = 128;

    ParameterStore store;
    SnapshotChannel snapshots;
    AudioEngine engine;
    engine.prepare(sampleRate);
    engine.setVoiceMode(VoiceMode::Legato);

    alignas(simd::kAlignment) std::array<Sample, blockSize> outL{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> outR{};

    // Joue C4 (60), puis E4 (64) sans relâcher C4
    engine.noteOn(60, 0.9f, store);
    engine.noteOn(64, 0.9f, store);
    engine.processBlock(store, snapshots, outL.data(), outR.data(), blockSize);

    REQUIRE(snapshots.consume());
    REQUIRE(snapshots.readBuffer().voices.activeVoiceCount == 1);
    REQUIRE(snapshots.readBuffer().voices.midiNote[0] == Approx(64.0f));

    // Relâche E4 (64) : la voix doit revenir automatiquement sur C4 (60)
    engine.noteOff(64);
    engine.processBlock(store, snapshots, outL.data(), outR.data(), blockSize);

    REQUIRE(snapshots.consume());
    REQUIRE(snapshots.readBuffer().voices.activeVoiceCount == 1);
    REQUIRE(snapshots.readBuffer().voices.midiNote[0] == Approx(60.0f));
}

TEST_CASE("AudioEngine - Publishes all 5 Snapshots coherently", "[audio][snapshots]") {
    constexpr Sample sampleRate = 48000.0f;
    constexpr std::size_t blockSize = 512;

    ParameterStore store;
    store.setBaseValue(ParamId::Filter1Cutoff, 1500.0f);
    store.setBaseValue(ParamId::Osc1Pan, -0.5f);

    SnapshotChannel snapshots;
    AudioEngine engine;
    engine.prepare(sampleRate);

    alignas(simd::kAlignment) std::array<Sample, blockSize> outL{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> outR{};

    engine.noteOn(69, 1.0f, store);
    engine.processBlock(store, snapshots, outL.data(), outR.data(), blockSize);

    REQUIRE(snapshots.consume());
    const auto& snap = snapshots.readBuffer();

    // Filter Snapshot
    REQUIRE(snap.filter.modulatedCutoffHz == Approx(1500.0f));
    REQUIRE(snap.filter.magnitudeResponse.front() > 0.5f);

    // Spatial Snapshot
    REQUIRE(snap.spatial.voicePan[0] == Approx(-0.5f));

    // Modulation Snapshot
    REQUIRE(snap.modulation.modulatedValues[static_cast<std::size_t>(ParamId::Filter1Cutoff)] == Approx(1500.0f));

    // Waveform Snapshot
    bool hasWaveformEnergy = false;
    for (Sample s : snap.waveform.samples) {
        if (std::abs(s) > 0.01f) {
            hasWaveformEnergy = true;
            break;
        }
    }
    REQUIRE(hasWaveformEnergy);
}
