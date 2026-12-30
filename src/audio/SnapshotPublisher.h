#pragma once

#include "audio/AudioParameterReader.h"
#include "audio/VoiceAllocator.h"
#include "common/Types.h"
#include "dsp/filters/MultiModeFilter.h"
#include "dsp/voices/StereoVoice.h"
#include "modulation/AdvancedLfo.h"
#include "modulation/DahdsrEnvelope.h"
#include "modulation/ModulationMatrix.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <tuple>
namespace shield::audio {

class SnapshotPublisher {
public:
    struct FilterResponseCache {
        dsp::FilterType type{ static_cast<dsp::FilterType>(255) };
        Sample cutoffHz{ static_cast<Sample>(-1.0) };
        Sample resonance{ static_cast<Sample>(-1.0) };
        Sample sampleRate{ static_cast<Sample>(-1.0) };
        std::array<Sample, std::tuple_size_v<decltype(params::FilterSnapshot::magnitudeResponse)>> magnitudes{};
        dsp::FilterSlope slope{ dsp::FilterSlope::Slope12dB };
        Sample morph{ static_cast<Sample>(-1.0) };

        void reset() noexcept {
            type = static_cast<dsp::FilterType>(255);
            cutoffHz = static_cast<Sample>(-1.0);
            resonance = static_cast<Sample>(-1.0);
            sampleRate = static_cast<Sample>(-1.0);
            magnitudes.fill(static_cast<Sample>(0.0));
            slope = dsp::FilterSlope::Slope12dB;
            morph = static_cast<Sample>(-1.0);
        }
    };

    static void publish(const params::ParameterStore& store,
                        const mod::ModulationRoutingTable& modTable,
                        const mod::ModulationMatrix& modMatrix,
                        const mod::VoiceModSources& lastSources,
                        const std::array<dsp::StereoVoice, kMaxPolyphony>& voices,
                        const std::array<std::array<mod::DahdsrEnvelope, mod::kNumEnvelopes>, kMaxPolyphony>& envs,
                        const VoiceAllocator& allocator,
                        const std::array<mod::AdvancedLfo, mod::kNumMonoLfos>& globalLfos,
                        const std::array<std::array<mod::AdvancedLfo, mod::kNumPolyLfos>, kMaxPolyphony>& polyLfos,
                        Sample sampleRate,
                        Sample compGainReductionDb,
                        Sample limiterGainReductionDb,
                        params::SnapshotChannel& channel,
                        const Sample* alignedOutL,
                        const Sample* alignedOutR,
                        std::size_t numSamples,
                        mod::ModulationRoutingTable::ReadToken routingToken,
                        FilterResponseCache* filterCache = nullptr) noexcept {
        auto& snap = channel.writeBuffer();

        std::uint8_t activeCount = 0;
        const Sample basePan = store.getBaseValue(params::ParamId::Osc1Pan);
        const Sample randomSpread = store.getBaseValue(params::ParamId::SpatialRandomPos);

        std::size_t newestVoice = 0;
        std::uint64_t maxAge = 0;
        bool anyVoiceActive = false;

        for (std::size_t v = 0; v < kMaxPolyphony; ++v) {
            const bool act = voices[v].isActive();
            snap.voices.active[v] = act;
            snap.voices.midiNote[v] = voices[v].midiNote();
            snap.spatial.voicePan[v] = voices[v].effectivePan(basePan, randomSpread);
            snap.spatial.voiceLevel[v] = envs[v][0].currentValue();
            if (act) {
                ++activeCount;
                if (envs[v][0].isActive() && (!anyVoiceActive || allocator.age(v) >= maxAge)) {
                    maxAge = allocator.age(v);
                    newestVoice = v;
                    anyVoiceActive = true;
                }
            }
        }
        snap.voices.activeVoiceCount = activeCount;

        for (std::size_t e = 0; e < mod::kNumEnvelopes; ++e) {
            if (anyVoiceActive) {
                snap.modulation.envPhase[e]         = static_cast<Sample>(envs[newestVoice][e].stage());
                snap.modulation.envStageProgress[e] = envs[newestVoice][e].stageProgress();
                snap.modulation.envValue[e]         = envs[newestVoice][e].currentValue();
            } else {
                snap.modulation.envPhase[e]         = static_cast<Sample>(0.0);
                snap.modulation.envStageProgress[e] = static_cast<Sample>(0.0);
                snap.modulation.envValue[e]         = static_cast<Sample>(0.0);
            }
        }
        const std::size_t lastSampleIdx = (numSamples > 0) ? (numSamples - 1) : 0;
        modMatrix.computeSnapshotValues(
            modTable, store, lastSources, lastSampleIdx,
            snap.modulation.modulatedValues, routingToken, &snap.modulation.limits);

        auto applyPreviewEnv2 = [&](params::ParamId envAmtId, params::ParamId cutId, std::size_t envIdx) noexcept {
            const Sample envAmt = snap.modulation.modulatedValues[static_cast<std::size_t>(envAmtId)];
            if (std::abs(envAmt) <= static_cast<Sample>(1e-5)) return;
            const auto& meta = store.getMeta(cutId);
            const auto cutIdx = static_cast<std::size_t>(cutId);
            const Sample boosted = snap.modulation.modulatedValues[cutIdx]
                                 * std::exp2(snap.modulation.envValue[envIdx] * envAmt * AudioParameterReader::kFilterEnvelopeOctaves);
            auto& limits = snap.modulation.limits[cutIdx];
            limits.belowMinimum = limits.belowMinimum || boosted < meta.minValue;
            limits.aboveMaximum = limits.aboveMaximum || boosted > meta.maxValue;
            snap.modulation.modulatedValues[cutIdx] = std::clamp(boosted, meta.minValue, meta.maxValue);
        };
        applyPreviewEnv2(params::ParamId::Filter1EnvAmount, params::ParamId::Filter1Cutoff, 1);
        applyPreviewEnv2(params::ParamId::Filter2EnvAmount, params::ParamId::Filter2Cutoff, 2);

        for (std::size_t m = 0; m < mod::kNumMonoLfos; ++m) {
            snap.modulation.lfoPhase[m] = globalLfos[m].currentPhase();
            snap.modulation.lfoValue[m] = globalLfos[m].currentValue();
        }
        const std::size_t refVoice = anyVoiceActive ? newestVoice : 0;
        for (std::size_t p = 0; p < mod::kNumPolyLfos; ++p) {
            snap.modulation.lfoPhase[mod::kNumMonoLfos + p] = polyLfos[refVoice][p].currentPhase();
            snap.modulation.lfoValue[mod::kNumMonoLfos + p] = polyLfos[refVoice][p].currentValue();
        }

        const auto filterIdx = static_cast<std::uint8_t>(store.getBaseValue(params::ParamId::Filter1Type));
        const auto filterType = (filterIdx < static_cast<std::uint8_t>(dsp::FilterType::Count))
            ? static_cast<dsp::FilterType>(filterIdx) : dsp::FilterType::SvfMorph;
        const Sample modCutoff = snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::Filter1Cutoff)];
        const Sample modRes    = snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::Filter1Resonance)];
        snap.filter.modulatedCutoffHz  = modCutoff;
        snap.filter.modulatedResonance = modRes;

        const Sample slopeValue = snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::Filter1Slope)];
        const auto slope = static_cast<dsp::FilterSlope>(static_cast<std::uint8_t>(std::clamp(slopeValue, 0.0f, 3.0f)));
        const Sample morph = snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::Filter1Morph)];

        if (filterCache != nullptr) {
            if (filterType != filterCache->type
                || slope != filterCache->slope
                || std::abs(morph - filterCache->morph) > 1e-4f
                || std::abs(modCutoff - filterCache->cutoffHz) > 0.05f
                || std::abs(modRes - filterCache->resonance) > 1e-4f
                || std::abs(sampleRate - filterCache->sampleRate) > 1.0f) {
                dsp::MultiModeFilter::evaluateMagnitudeResponse(filterType, modCutoff, modRes, sampleRate,
                                                                filterCache->magnitudes, slope, morph);
                filterCache->type = filterType;
                filterCache->slope = slope;
                filterCache->morph = morph;
                filterCache->cutoffHz = modCutoff;
                filterCache->resonance = modRes;
                filterCache->sampleRate = sampleRate;
            }
            snap.filter.magnitudeResponse = filterCache->magnitudes;
        } else {
            dsp::MultiModeFilter::evaluateMagnitudeResponse(filterType, modCutoff, modRes, sampleRate,
                                                            snap.filter.magnitudeResponse, slope, morph);
        }

        Sample peakL = static_cast<Sample>(0.0);
        Sample peakR = static_cast<Sample>(0.0);
        for (std::size_t i = 0; i < numSamples; ++i) {
            peakL = std::max(peakL, std::abs(alignedOutL[i]));
            peakR = std::max(peakR, std::abs(alignedOutR[i]));
        }
        snap.waveform.peakL = peakL;
        snap.waveform.peakR = peakR;
        snap.waveform.compGainReductionDb = compGainReductionDb;
        snap.waveform.limiterGainReductionDb = limiterGainReductionDb;

        const std::size_t copyCount = std::min<std::size_t>(params::kSnapshotWaveformPoints, numSamples);
        if (copyCount > 0) {
            if (copyCount < params::kSnapshotWaveformPoints) {
                const std::size_t shift = params::kSnapshotWaveformPoints - copyCount;
                std::memmove(snap.waveform.samples.data(), snap.waveform.samples.data() + copyCount, shift * sizeof(Sample));
                std::memmove(snap.waveform.samplesR.data(), snap.waveform.samplesR.data() + copyCount, shift * sizeof(Sample));
            }
            const std::size_t dstOffset = params::kSnapshotWaveformPoints - copyCount;
            std::memcpy(snap.waveform.samples.data() + dstOffset, alignedOutL + (numSamples - copyCount), copyCount * sizeof(Sample));
            std::memcpy(snap.waveform.samplesR.data() + dstOffset, alignedOutR + (numSamples - copyCount), copyCount * sizeof(Sample));
        }

        channel.publish();
    }
};

} // namespace shield::audio
