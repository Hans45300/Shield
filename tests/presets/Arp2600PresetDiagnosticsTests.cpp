#include <catch2/catch_test_macros.hpp>

#include "../dsp/filters/LadderDiagnostics.h"
#include "audio/AudioParameterReader.h"
#include "common/Math.h"
#include "common/Simd.h"
#include "dsp/filters/LadderFilter.h"
#include "modulation/AdvancedLfo.h"
#include "modulation/DahdsrEnvelope.h"
#include "modulation/ModulationMatrix.h"
#include "modulation/ModulationTypes.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "presets/PresetSerializer.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace shield;
using namespace shield::params;
using namespace shield::mod;
using json = nlohmann::ordered_json;

namespace {
json readJsonFile(const char* relativePath) {
    const std::array<const char*, 5> candidates{
        relativePath,
        "../",
        "../../",
        "../../../",
        "../../../../"
    };
    std::ifstream in;
    std::string resolved;
    for (const char* candidate : candidates) {
        resolved = std::string(candidate) + (candidate == relativePath ? "" : relativePath);
        in.open(resolved);
        if (in.good()) break;
        in.clear();
        in.close();
    }
    REQUIRE(in.good());
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return json::parse(buffer.str(), nullptr, false);
}

void compareLadderTails(const ParameterStore& store, const ModulationRoutingTable& routes,
                        const std::string& name, int velocity) {
    using audio::AudioParameterReader;
    using namespace shield::tests::ladder;
    constexpr Sample rate = static_cast<Sample>(kRate);
    constexpr std::size_t sinePeriod = kRate / 1000;
    constexpr std::size_t block = 256;
    constexpr std::size_t length = 4 * kRate;
    static_assert(length % block == 0 && block <= kMaxBlockSize);
    alignas(simd::kAlignment) std::array<Sample, block> env{};
    alignas(simd::kAlignment) std::array<Sample, block> lfo{};
    alignas(simd::kAlignment) std::array<Sample, block> scratch{};
    VoiceModSources sources{};
    sources.velocity = static_cast<Sample>(velocity) / 127.0f;
    sources.envBuffers[1] = env.data();
    sources.lfoBuffers[0] = lfo.data();
    ModulationMatrix matrix;
    matrix.evaluateVoice(routes, store, sources, block);
    const auto envParams = AudioParameterReader::readEnvParamsByIndex(store, matrix, 1);
    const auto lfoParams = AudioParameterReader::readLfoParamsByIndex(store, matrix, 0);
    DahdsrEnvelope env2;
    env2.prepare(rate);
    env2.noteOn(envParams);
    AdvancedLfo lfo1;
    lfo1.prepare(rate);
    lfo1.noteOn(lfoParams);

    dsp::LadderFilter withEnv, withoutEnv;
    withEnv.prepare(rate);
    withoutEnv.prepare(rate);
    std::vector<Sample> wet(length), reference(length);
    std::size_t silenceStart = length;
    std::ostringstream label;
    for (std::size_t start = 0; start < length; start += block) {
        env2.fillBuffer(envParams, env.data(), block);
        lfo1.fillBuffer(lfoParams, {}, lfo.data(), block);
        matrix.evaluateVoice(routes, store, sources, block);
        const auto voice = AudioParameterReader::buildVoiceBlockParams(
            store, matrix, nullptr, env.data(), nullptr, block, scratch.data());
        // MIDI 60: unity key tracking. Keep the same LFO1 cutoff path in both filters.
        const auto* base = matrix.getBuffer(ParamId::Filter1Cutoff);
        if (silenceStart == length) {
            REQUIRE(voice.filter1.type == dsp::FilterType::Ladder);
            REQUIRE(voice.filter1.cutoffModHz != nullptr);
            for (std::size_t i = 0; i < block; ++i) {
                if (env[i] == 1.0f) {
                    silenceStart = start + i;
                    label << name << " vel=" << velocity << " res=" << voice.filter1.resonance
                          << " amount=" << matrix.getBlockValue(ParamId::Filter1EnvAmount,
                                                              store.getBaseValue(ParamId::Filter1EnvAmount))
                          << " mute_ms=" << 1000.0 * static_cast<double>(silenceStart) / rate
                          << " target_hz=" << voice.filter1.cutoffModHz[i]
                          << " reference_hz=" << (base ? base[i] : voice.filter1.cutoffHz);
                    break;
                }
                const Sample phase = static_cast<Sample>((start + i) % sinePeriod)
                                   / static_cast<Sample>(sinePeriod);
                wet[start + i] = reference[start + i] = 0.25f * std::sin(math::kTwoPi * phase);
            }
        }
        const auto process = [&](dsp::LadderFilter& filter, const Sample* cutoff, Sample* data) {
            filter.processBlock(voice.filter1.cutoffHz, voice.filter1.resonance, voice.filter1.drive,
                                cutoff, data, block, voice.filter1.slope,
                                voice.filter1.resonanceMod, voice.filter1.driveMod);
        };
        process(withEnv, voice.filter1.cutoffModHz, wet.data() + start);
        process(withoutEnv, base, reference.data() + start);
    }
    REQUIRE(silenceStart < length);
    REQUIRE(env2.stage() == EnvelopeStage::Sustain);
    report(label.str() + " env2=on", wet, silenceStart);
    report(label.str() + " env2=off", reference, silenceStart);
}
}

TEST_CASE("ARP2600 presets - Env2 envelope amounts and cutoff peaks remain measurable",
          "[presets][diagnostic][arp2600][env2]") {
    const json bundle = readJsonFile(
        "importable banks/ARP2600_Classics.json");
    REQUIRE(bundle.is_object());

    for (const auto& preset : bundle.at("presets")) {
        const auto& ps = preset.at("parameters");
        const Sample cutoff = ps.value("filter1.cutoff", 20000.0f);
        const Sample resonance = ps.value("filter1.resonance", 0.0f);
        const Sample envAmount = ps.value("filter1.env_amount", 0.0f);
        const Sample peak = cutoff * std::exp2(envAmount * mod::kFilterEnvelopeOctaves);

        INFO("preset=" << preset.at("meta").at("name").get<std::string>()
             << " cutoff=" << cutoff
             << " resonance=" << resonance
             << " env_amount=" << envAmount
             << " env2_peak_cutoff=" << peak);
        REQUIRE(std::isfinite(cutoff));
        REQUIRE(std::isfinite(resonance));
        REQUIRE(std::isfinite(envAmount));
        REQUIRE(std::isfinite(peak));
        REQUIRE(cutoff >= 20.0f);
        REQUIRE(cutoff <= 20000.0f);
        REQUIRE(resonance >= 0.0f);
        REQUIRE(resonance <= 1.0f);
        REQUIRE(envAmount >= -1.0f);
        REQUIRE(envAmount <= 1.0f);
    }
}

TEST_CASE("ARP2600 presets - Sample & Hold remains the weakest direct Env2 configuration",
          "[presets][diagnostic][arp2600][env2]") {
    const json bundle = readJsonFile(
        "importable banks/ARP2600_Classics.json");

    bool foundSampleAndHold = false;
    Sample strongestPositiveEnv = 0.0f;
    for (const auto& preset : bundle.at("presets")) {
        const auto& ps = preset.at("parameters");
        const Sample envAmount = ps.value("filter1.env_amount", 0.0f);
        strongestPositiveEnv = std::max(strongestPositiveEnv,
                                        std::max(envAmount, 0.0f));
        if (preset.at("meta").at("name").get<std::string>()
            == "Sample & Hold Computer") {
            foundSampleAndHold = true;
            INFO("Sample & Hold env_amount=" << envAmount);
            REQUIRE(envAmount <= 0.20f);
        }
    }
    REQUIRE(foundSampleAndHold);
    REQUIRE(strongestPositiveEnv >= 0.64f);
}

TEST_CASE("LadderFilter - ARP2600 tails after muting at the actual Env2 peak",
          "[dsp][filters][presets][diagnostic][ladder][arp2600][env2]") {
    const auto bundle = readJsonFile("importable banks/ARP2600_Classics.json");
    REQUIRE(bundle.is_object());
    const auto& patches = bundle.at("presets");
    REQUIRE(patches.is_array());
    REQUIRE(patches.size() == 6);

    bool foundControl = false;
    for (const auto& patch : patches) {
        ParameterStore store;
        ModulationRoutingTable routes;
        const auto doc = presets::PresetSerializer::deserializeFromJson(patch.dump(), store, &routes);
        REQUIRE(doc.has_value());
        const auto& name = doc->meta.name;
        CAPTURE(name);
        if (name == "Sample & Hold Computer") {
            foundControl = true;
            REQUIRE(routes.isSourceActive(ModSource::Lfo1));
        }
        for (const int velocity : { 32, 64, 96, 127 }) {
            CAPTURE(velocity);
            compareLadderTails(store, routes, name, velocity);
        }
    }
    REQUIRE(foundControl);
}
