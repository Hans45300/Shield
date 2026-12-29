#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "presets/HelmBoyImporter.h"

using Catch::Matchers::WithinRel;
using Catch::Matchers::WithinAbs;

TEST_CASE("HelmBoyImporter converts parameters, scales and modulations accurately", "[presets][helmboy]") {
    const char* samplePatch = R"({
      "patch_name": "Acid Lead",
      "author": "Marc",
      "folder_name": "Lead",
      "synth_version": "0.9.5",
      "metadata": {
        "helmboy": {
          "version": 1,
          "tags": ["acid", "lead"],
          "comment": "Imported from helmBoy"
        }
      },
      "settings": {
        "lfo_tempo_index_version": 2,
        "osc_1_waveform": 4.0,
        "osc_1_transpose": 12.0,
        "osc_1_phase_offset": 0.0,
        "osc_1_fold_amount": 0.5,
        "cutoff": 69.0,
        "resonance": 0.75,
        "filter_style": 1.0,
        "amp_attack": 0.05,
        "mono_lfo_1_frequency": 2.0,
        "delay_on": 1.0,
        "delay_ping_pong": 1.0,
        "delay_frequency": 1.0,
        "modulations": [
          { "source": "fil_envelope", "destination": "cutoff", "amount": 33.0 },
          { "source": "mono_lfo_1", "destination": "osc_1_fold_amount", "amount": 0.5 }
        ]
      }
    })";

    shield::params::ParameterStore store;
    shield::mod::ModulationRoutingTable modTable;

    auto res = shield::presets::HelmBoyImporter::importFromJson(samplePatch, store, &modTable);
    REQUIRE(res.has_value());
    CHECK(res->document.meta.name == "Acid Lead");
    CHECK(res->document.meta.author == "Marc");
    CHECK(res->document.meta.category == "Lead");
    CHECK(res->document.meta.tags.size() == 3);
    CHECK(res->document.meta.tags.back() == "helmboy");
    
    CHECK_THAT(store.getBaseValue(shield::params::ParamId::Filter1Cutoff), WithinRel(440.0f, 1e-3f));
    CHECK_THAT(store.getBaseValue(shield::params::ParamId::Filter1Slope), WithinAbs(2.0f, 1e-4f));
    CHECK_THAT(store.getBaseValue(shield::params::ParamId::Lfo1Rate), WithinRel(4.0f, 1e-3f));
    CHECK_THAT(store.getBaseValue(shield::params::ParamId::FxDelayTimeMs), WithinRel(500.0f, 1e-3f));
    CHECK_THAT(store.getBaseValue(shield::params::ParamId::FxDelayMode), WithinAbs(1.0f, 1e-4f));

    REQUIRE(modTable.highWaterMark() == 2);
    const auto slot0 = modTable.getSlot(0);
    CHECK(slot0.source == shield::mod::ModSource::Env2);
    CHECK(slot0.destination == shield::params::ParamId::Filter1Cutoff);
    CHECK_THAT(slot0.depth, WithinRel(0.5f, 1e-3f));
}
TEST_CASE("HelmBoyImporter handles legacy presets and PresetManager disk import", "[presets][helmboy]") {
    const char* legacyPatch = R"({
      "patch_name": "Retro Pad",
      "synth_version": "0.4.1",
      "poly_lfo_frequency": 1.0,
      "poly_lfo_tempo": 5.0,
      "osc_1_phase_offset": 90.0,
      "noise_color": 0.0,
      "pitch_bend_range": 7.0,
      "mono_lfo_1_retrigger": 0.0,
      "cross_modulation": 0.25,
      "modulations": [
        { "source": "aftertouch", "destination": "poly_lfo_frequency", "amount": 6.5 }
      ]
    })";

    shield::params::ParameterStore store;
    shield::mod::ModulationRoutingTable modTable;
    auto res = shield::presets::HelmBoyImporter::importFromJson(legacyPatch, store, &modTable);
    REQUIRE(res.has_value());
    CHECK(res->document.meta.name == "Retro Pad");
    CHECK_THAT(store.getBaseValue(shield::params::ParamId::Osc1PhaseOffset), WithinRel(0.25f, 1e-3f));
    CHECK_THAT(store.getBaseValue(shield::params::ParamId::NoiseColor), WithinAbs(-1.0f, 1e-4f));
    CHECK_THAT(store.getBaseValue(shield::params::ParamId::PolyLfo1Rate), WithinRel(2.0f, 1e-3f));
    CHECK_THAT(store.getBaseValue(shield::params::ParamId::PolyLfo1Division), WithinAbs(6.0f, 1e-4f));
    CHECK_THAT(store.getBaseValue(shield::params::ParamId::Osc1PitchBendRange), WithinAbs(7.0f, 1e-4f));
    CHECK_THAT(store.getBaseValue(shield::params::ParamId::Osc2PitchBendRange), WithinAbs(7.0f, 1e-4f));
    CHECK_THAT(store.getBaseValue(shield::params::ParamId::SubPitchBendRange),  WithinAbs(7.0f, 1e-4f));
    CHECK_THAT(store.getBaseValue(shield::params::ParamId::Lfo1TriggerMode),    WithinAbs(0.0f, 1e-4f));
    CHECK_THAT(store.getBaseValue(shield::params::ParamId::OscModFmMode),       WithinAbs(2.0f, 1e-4f));
    CHECK_THAT(store.getBaseValue(shield::params::ParamId::OscModFmDepth),      WithinRel(0.5f, 1e-3f));

    REQUIRE(modTable.highWaterMark() == 1);
    CHECK(modTable.getSlot(0).source == shield::mod::ModSource::ChannelAftertouch);
    CHECK(modTable.getSlot(0).destination == shield::params::ParamId::PolyLfo1Rate);
    CHECK_THAT(modTable.getSlot(0).depth, WithinRel(0.5f, 1e-3f));
}
