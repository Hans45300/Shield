#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "audio/AudioEngine.h"
#include "common/Simd.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include <array>
#include <memory>

using namespace shield;
using namespace shield::audio;
using namespace shield::params;

TEST_CASE("AudioEngine - Respects MaxPolyphony cap and releases excess voices", "[audio][polyphony]") {
    const auto storeOwner = std::make_unique<ParameterStore>();
    ParameterStore& store = *storeOwner;
    store.setBaseValue(ParamId::Env1Attack, 0.001f);
    store.setBaseValue(ParamId::Env1Sustain, 1.0f);
    store.setBaseValue(ParamId::Env1Release, 0.002f);
    store.setBaseValue(ParamId::MaxPolyphony, 4.0f);

    const auto engineOwner = std::make_unique<AudioEngine>();
    AudioEngine& engine = *engineOwner;
    engine.prepare(48000.0f);

    const auto channelOwner = std::make_unique<SnapshotChannel>();
    SnapshotChannel& snapChannel = *channelOwner;
    alignas(simd::kAlignment) std::array<Sample, 64> outL{};
    alignas(simd::kAlignment) std::array<Sample, 64> outR{};

    // Déclencher 6 notes alors que MaxPolyphony = 4
    for (int note = 60; note < 66; ++note) {
        engine.noteOn(note, 0.8f, store);
    }

    engine.processBlock(store, snapChannel, outL.data(), outR.data(), outL.size());
    REQUIRE(snapChannel.consume());
    REQUIRE(snapChannel.readBuffer().voices.activeVoiceCount == 4);
    REQUIRE(engine.maxPolyphony() == 4);

    // Réduction dynamique à 2 voix : les 2 voix excédentaires passent en Release puis s'éteignent
    store.setBaseValue(ParamId::MaxPolyphony, 2.0f);
    for (int block = 0; block < 10; ++block) {
        engine.processBlock(store, snapChannel, outL.data(), outR.data(), outL.size());
    }
    REQUIRE(snapChannel.consume());
    REQUIRE(snapChannel.readBuffer().voices.activeVoiceCount == 2);
    REQUIRE(engine.maxPolyphony() == 2);
}
