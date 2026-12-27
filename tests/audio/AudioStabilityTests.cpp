#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "audio/AudioEngine.h"
#include "common/Types.h"
#include "dsp/oscillators/Oscillator.h"
#include "dsp/voices/StereoVoice.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"

#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <memory>
#include <thread>
#include <vector>

using namespace shield;

TEST_CASE("ParameterStore double-bank isolation under concurrent writes", "[audio][parameters][thread-safety]") {
    params::ParameterStore store;
    std::atomic<bool> stop{ false };
    std::atomic<bool> tornReadDetected{ false };

    // Thread rédacteur (simule l'UI / DAW chargeant des presets et modifiant des paramètres)
    std::thread writer([&]() {
        params::ParameterValueSnapshot snapA = store.defaultValues();
        params::ParameterValueSnapshot snapB = store.defaultValues();
        snapA[static_cast<std::size_t>(params::ParamId::Filter1Cutoff)] = 420.0f;
        snapA[static_cast<std::size_t>(params::ParamId::Filter1Type)]   = 2.0f;
        snapB[static_cast<std::size_t>(params::ParamId::Filter1Cutoff)] = 8400.0f;
        snapB[static_cast<std::size_t>(params::ParamId::Filter1Type)]   = 0.0f;

        bool toggle = false;
        while (!stop.load(std::memory_order_acquire)) {
            store.commitValues(toggle ? snapA : snapB);
            store.setBaseValue(params::ParamId::Osc1Level, toggle ? 0.78f : 0.45f);
            toggle = !toggle;
            std::this_thread::yield();
        }
    });

    // Thread lecteur (simule le thread audio épinglant sa banque pendant un bloc)
    const Sample defaultCut  = store.getMeta(params::ParamId::Filter1Cutoff).defaultValue;
    const Sample defaultType = store.getMeta(params::ParamId::Filter1Type).defaultValue;
    const Sample defaultLvl  = store.getMeta(params::ParamId::Osc1Level).defaultValue;

    for (int iter = 0; iter < 5000; ++iter) {
        const auto scope = store.pinReadBank();
        const Sample cut  = store.getBaseValue(params::ParamId::Filter1Cutoff);
        const Sample type = store.getBaseValue(params::ParamId::Filter1Type);
        const Sample lvl  = store.getBaseValue(params::ParamId::Osc1Level);

        const bool validCut  = (std::abs(cut - 420.0f) < 1e-3f) || (std::abs(cut - 8400.0f) < 1e-3f)
                            || (std::abs(cut - defaultCut) < 1e-3f);
        const bool validType = (std::abs(type - 2.0f) < 1e-3f) || (std::abs(type - 0.0f) < 1e-3f)
                            || (std::abs(type - defaultType) < 1e-3f);
        const bool validLvl  = (std::abs(lvl - 0.78f) < 1e-3f) || (std::abs(lvl - 0.45f) < 1e-3f)
                            || (std::abs(lvl - defaultLvl) < 1e-3f);

        if (!validCut || !validType || !validLvl) {
            tornReadDetected.store(true, std::memory_order_release);
            break;
        }
    }

    stop.store(true, std::memory_order_release);
    writer.join();

    REQUIRE_FALSE(tornReadDetected.load(std::memory_order_acquire));
}

TEST_CASE("StereoVoice voice stealing crossfade prevents amplitude clicks", "[audio][dsp][voice]") {
    constexpr Sample kSampleRate = 48000.0f;
    constexpr std::size_t kBlock = 128;

    auto voice = std::make_unique<dsp::StereoVoice>();
    voice->prepare(kSampleRate, 0);

    alignas(simd::kAlignment) std::array<Sample, kBlock> envBuf{};
    envBuf.fill(1.0f);

    dsp::VoiceBlockParams params{};
    params.oscShape.type = dsp::BaseShapeType::Sine;
    params.oscInput.level = 0.8f;
    params.filter1.enabled = false;
    params.filter2.enabled = false;
    params.ampEnvelopeBuffer = envBuf.data();

    alignas(simd::kAlignment) std::array<Sample, kBlock> outL{};
    alignas(simd::kAlignment) std::array<Sample, kBlock> outR{};

    // 1. Démarrage de la note initiale (C4) et stabilisation du signal
    voice->noteOn(60.0f, 0.9f, true);
    for (int b = 0; b < 4; ++b) {
        outL.fill(0.0f);
        outR.fill(0.0f);
        voice->renderAndAccumulate(params, outL.data(), outR.data(), kBlock);
    }
    const Sample lastSampleBeforeSteal = outL.back();

    // 2. Vol de la voix active par une nouvelle note (G5) -> déclenche le fade anti-clic de 3 ms
    voice->noteOn(79.0f, 0.95f, true);
    Sample prev = lastSampleBeforeSteal;
    Sample maxDelta = 0.0f;
    for (int b = 0; b < 3; ++b) {
        outL.fill(0.0f);
        outR.fill(0.0f);
        voice->renderAndAccumulate(params, outL.data(), outR.data(), kBlock);
        for (std::size_t i = 0; i < kBlock; ++i) {
            REQUIRE(std::isfinite(outL[i]));
            REQUIRE(std::isfinite(outR[i]));
            maxDelta = std::max(maxDelta, std::abs(outL[i] - prev));
            prev = outL[i];
        }
    }

    // Sans crossfade, le saut de phase + fréquence (261 Hz -> 784 Hz) dépasserait 0.7f ; avec le fade, il reste < 0.20f
    REQUIRE(maxDelta < 0.20f);
}

TEST_CASE("AudioEngine Prophet Dusk Brass stress test with SoftSync and 20-voice polyphony", "[audio][engine][regression]") {
    constexpr Sample kSampleRate = 48000.0f;
    constexpr std::size_t kBlock = 128;

    auto store = std::make_unique<params::ParameterStore>();
    store->setBaseValue(params::ParamId::Osc1Shape, 2.0f);
    store->setBaseValue(params::ParamId::Osc1UnisonVoices, 2.0f);
    store->setBaseValue(params::ParamId::Osc1UnisonDetune, 0.14f);
    store->setBaseValue(params::ParamId::Osc2Shape, 4.0f);
    store->setBaseValue(params::ParamId::Osc2UnisonVoices, 2.0f);
    store->setBaseValue(params::ParamId::Osc2UnisonDetune, 0.16f);
    store->setBaseValue(params::ParamId::OscModSyncMode, 2.0f); // SoftSync
    store->setBaseValue(params::ParamId::Filter1Type, 2.0f);    // DiodeFilter
    store->setBaseValue(params::ParamId::Filter1Cutoff, 420.0f);
    store->setBaseValue(params::ParamId::Filter1Drive, 2.1f);
    store->setBaseValue(params::ParamId::Env1Release, 0.48f);

    auto engine = std::make_unique<audio::AudioEngine>();
    engine->prepare(kSampleRate);
    auto snapChannel = std::make_unique<params::SnapshotChannel>();

    alignas(simd::kAlignment) std::array<Sample, kBlock> outL{};
    alignas(simd::kAlignment) std::array<Sample, kBlock> outR{};

    // Déclenche 20 notes successives pour forcer le voice stealing polyphonique avec SoftSync actif
    for (int n = 0; n < 20; ++n) {
        engine->noteOn(48 + n, 0.85f, *store);
        engine->processBlock(*store, *snapChannel, outL.data(), outR.data(), kBlock);
        engine->noteOff(48 + n, *store);

        for (std::size_t i = 0; i < kBlock; ++i) {
            REQUIRE(std::isfinite(outL[i]));
            REQUIRE(std::isfinite(outR[i]));
            REQUIRE(std::abs(outL[i]) <= 2.0f);
            REQUIRE(std::abs(outR[i]) <= 2.0f);
        }
    }
}

