#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include "audio/SnapshotPublisher.h"
#include <array>
#include <memory>

using namespace shield;
using params::ParamId;

TEST_CASE("SnapshotPublisher - response curve follows filter type, slope and morph", "[audio][snapshot]") {
    struct State {
        params::ParameterStore store;
        mod::ModulationRoutingTable table;
        mod::ModulationMatrix matrix;
        mod::VoiceModSources sources;
        std::array<dsp::StereoVoice, kMaxPolyphony> voices;
        std::array<std::array<mod::DahdsrEnvelope, mod::kNumEnvelopes>, kMaxPolyphony> envs;
        audio::VoiceAllocator allocator;
        std::array<mod::AdvancedLfo, mod::kNumMonoLfos> globalLfos;
        std::array<std::array<mod::AdvancedLfo, mod::kNumPolyLfos>, kMaxPolyphony> polyLfos;
        params::SnapshotChannel channel;
        audio::SnapshotPublisher::FilterResponseCache cache;
    };
    const auto s = std::make_unique<State>();
    s->store.setBaseValue(ParamId::Filter1Cutoff, 1000.0f);
    s->store.setBaseValue(ParamId::Filter1Resonance, 0.4f);
    std::array<Sample, 32> silence{};

    // Un seul paramètre change à la fois pour certaines itérations : le cache doit être invalidé.
    for (int type = 0; type < static_cast<int>(dsp::FilterType::Count); ++type) {
        for (int slope = 0; slope < static_cast<int>(dsp::FilterSlope::Count); ++slope) {
            for (const Sample morph : { 0.0f, 0.5f, 1.0f }) {
                s->store.setBaseValue(ParamId::Filter1Type, static_cast<Sample>(type));
                s->store.setBaseValue(ParamId::Filter1Slope, static_cast<Sample>(slope));
                s->store.setBaseValue(ParamId::Filter1Morph, morph);
                const mod::ModulationRoutingTable::ReadScope read(s->table);
                audio::SnapshotPublisher::publish(s->store, s->table, s->matrix, s->sources, s->voices, s->envs,
                    s->allocator, s->globalLfos, s->polyLfos, 48000.0f, 0.0f, 0.0f, s->channel,
                    silence.data(), silence.data(), silence.size(), read.token(), &s->cache);
                REQUIRE(s->channel.consume());
                const auto& filter = s->channel.readBuffer().filter;

                auto expected = filter.magnitudeResponse;
                dsp::MultiModeFilter::evaluateMagnitudeResponse(static_cast<dsp::FilterType>(type),
                    filter.modulatedCutoffHz, filter.modulatedResonance, 48000.0f, expected,
                    static_cast<dsp::FilterSlope>(slope), morph);
                CAPTURE(type, slope, morph);
                for (std::size_t i = 0; i < expected.size(); ++i)
                    REQUIRE(filter.magnitudeResponse[i] == Catch::Approx(expected[i]).margin(1e-5f));
            }
        }
    }
}