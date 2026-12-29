#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "audio/SnapshotPublisher.h"
#include "audio/VoiceAllocator.h"
#include "dsp/voices/StereoVoice.h"
#include "modulation/AdvancedLfo.h"
#include "modulation/DahdsrEnvelope.h"
#include "modulation/ModulationMatrix.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include <array>
#include <memory>

using namespace shield;
using namespace shield::audio;
using Catch::Approx;

TEST_CASE("SnapshotPublisher - FilterResponseCache is isolated per instance", "[audio][snapshot]") {
    auto storeA = std::make_unique<params::ParameterStore>();
    auto storeB = std::make_unique<params::ParameterStore>();
    storeA->setBaseValue(params::ParamId::Filter1Cutoff, 300.0f);
    storeB->setBaseValue(params::ParamId::Filter1Cutoff, 8000.0f);

    mod::ModulationRoutingTable table{};
    mod::ModulationMatrix matrix{};
    matrix.prepare(64);
    mod::VoiceModSources sources{};
    auto voices = std::make_unique<std::array<dsp::StereoVoice, kMaxPolyphony>>();
    auto envs = std::make_unique<std::array<std::array<mod::DahdsrEnvelope, mod::kNumEnvelopes>, kMaxPolyphony>>();
    VoiceAllocator allocator{};
    std::array<mod::AdvancedLfo, mod::kNumMonoLfos> globalLfos{};
    std::array<std::array<mod::AdvancedLfo, mod::kNumPolyLfos>, kMaxPolyphony> polyLfos{};

    params::SnapshotChannel chanA{};
    params::SnapshotChannel chanB{};
    SnapshotPublisher::FilterResponseCache cacheA{};
    SnapshotPublisher::FilterResponseCache cacheB{};

    std::array<Sample, 32> bufL{};
    std::array<Sample, 32> bufR{};
    const mod::ModulationRoutingTable::ReadScope readScope(table);

    SnapshotPublisher::publish(*storeA, table, matrix, sources, *voices, *envs, allocator,
                               globalLfos, polyLfos, 48000.0f, 0.0f, 0.0f, chanA,
                               bufL.data(), bufR.data(), 32, readScope.token(), &cacheA);

    SnapshotPublisher::publish(*storeB, table, matrix, sources, *voices, *envs, allocator,
                               globalLfos, polyLfos, 48000.0f, 0.0f, 0.0f, chanB,
                               bufL.data(), bufR.data(), 32, readScope.token(), &cacheB);

    REQUIRE(chanA.consume());
    REQUIRE(chanB.consume());
    const auto& snapA = chanA.readBuffer();
    const auto& snapB = chanB.readBuffer();
    
    REQUIRE(snapA.filter.modulatedCutoffHz == Approx(300.0f));
    REQUIRE(snapB.filter.modulatedCutoffHz == Approx(8000.0f));
    const std::size_t highBin = snapA.filter.magnitudeResponse.size() - 4;
    REQUIRE(snapA.filter.magnitudeResponse[highBin] < snapB.filter.magnitudeResponse[highBin] * 0.25f);
}
