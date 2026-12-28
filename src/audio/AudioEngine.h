#pragma once

#include "audio/AudioParameterReader.h"
#include "audio/SnapshotPublisher.h"
#include "audio/VoiceAllocator.h"
#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"
#include "dsp/core/ParameterSmoother.h"
#include "dsp/effects/MasterEffectsRack.h"
#include "dsp/voices/StereoVoice.h"
#include "midi/ArpeggiatorEngine.h"
#include "modulation/AdvancedLfo.h"
#include "modulation/DahdsrEnvelope.h"
#include "modulation/ModulationMatrix.h"
#include "modulation/ModulationTypes.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace shield::audio {

class AudioEngine {
public:
    AudioEngine() noexcept = default;

    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > static_cast<Sample>(0.0)) ? sampleRate : static_cast<Sample>(48000.0);
        for (std::uint32_t i = 0; i < kMaxPolyphony; ++i) {
            voices_[i].prepare(sampleRate_, i);
            for (std::size_t e = 0; e < mod::kNumEnvelopes; ++e) envs_[i][e].prepare(sampleRate_);
            for (std::size_t p = 0; p < mod::kNumPolyLfos; ++p) {
                polyLfos_[i][p].prepare(sampleRate_, 0x2F05EEDULL + static_cast<std::uint64_t>(i * 2 + p) * 3571ULL);
            }
        }
        for (std::size_t m = 0; m < mod::kNumMonoLfos; ++m) {
            globalLfos_[m].prepare(sampleRate_, 0x1F05EEDULL + static_cast<std::uint64_t>(m) * 7919ULL);
        }
        modMatrix_.prepare(kMaxBlockSize);
        fxRack_.prepare(sampleRate_);
        masterGainSmoother_.prepare(sampleRate_, static_cast<Sample>(5.0));
        for (auto& voiceSmoothers : pitchBendSmoothers_) {
            for (auto& smoother : voiceSmoothers) {
                smoother.prepare(sampleRate_, static_cast<Sample>(5.0));
                smoother.reset(static_cast<Sample>(0.0));
            }
        }
        masterGainInitialized_ = false;
        allocator_.reset();
        filterResponseCache_.reset();
        arpeggiator_.prepare(sampleRate_);
    }

    void reset() noexcept {
        for (std::size_t i = 0; i < kMaxPolyphony; ++i) {
            voices_[i].reset();
            for (std::size_t e = 0; e < mod::kNumEnvelopes; ++e) envs_[i][e].reset();
            for (std::size_t p = 0; p < mod::kNumPolyLfos; ++p) polyLfos_[i][p].reset();
        }
        for (std::size_t m = 0; m < mod::kNumMonoLfos; ++m) globalLfos_[m].reset();
        notePerNotePitchSemis_.fill(0.0f);
        mpeVoices_.fill({});
        lastMpeVoice_ = kMaxPolyphony;
        fxRack_.reset();
        masterGainSmoother_.reset(static_cast<Sample>(1.0));
        for (auto& voiceSmoothers : pitchBendSmoothers_)
            for (auto& smoother : voiceSmoothers) smoother.reset(static_cast<Sample>(0.0));
        masterGainInitialized_ = false;
        allocator_.reset();
        arpeggiator_.reset();
        filterResponseCache_.reset();
    }

    void setVoiceMode(VoiceMode mode) noexcept {
        if (allocator_.mode() != mode) {
            for (std::size_t v = 0; v < kMaxPolyphony; ++v) {
                if (!voices_[v].isActive()) {
                    continue;
                }
                voices_[v].noteOff();
                for (std::size_t e = 0; e < mod::kNumEnvelopes; ++e) {
                    envs_[v][e].noteOff();
                }
            }
            allocator_.setMode(mode);
        }
    }

    VoiceMode voiceMode() const noexcept { return allocator_.mode(); }
    int latencySamples() const noexcept { return fxRack_.latencySamples(); }

    void setMaxPolyphony(std::size_t maxVoices) noexcept {
        const std::size_t clamped = (maxVoices < 1) ? 1 : (maxVoices > kMaxPolyphony ? kMaxPolyphony : maxVoices);
        if (allocator_.maxPolyphony() == clamped) return;
        allocator_.setMaxPolyphony(clamped);
        for (std::size_t v = clamped; v < kMaxPolyphony; ++v) {
            if (voices_[v].isActive()) {
                releaseVoice(v);
            }
        }
    }
    std::size_t maxPolyphony() const noexcept { return allocator_.maxPolyphony(); }

    void setModWheel(Sample v) noexcept { modWheel_ = math::clamp(v, 0.0f, 1.0f); }
    void setPitchWheel(Sample v) noexcept { pitchWheel_ = math::clamp(v, -1.0f, 1.0f); }
    void setChannelAftertouch(Sample v) noexcept { channelAftertouch_ = math::clamp(v, 0.0f, 1.0f); }
    void setPolyAftertouch(int midiNote, Sample v, int mpeChannel = 0) noexcept {
        const Sample pressure = math::clamp(v, 0.0f, 1.0f);
        if (mpeChannel != 0) {
            updateMpeVoices(midiNote, mpeChannel, [pressure](auto& expression) { expression.pressure = pressure; });
        } else if (midiNote >= 0 && midiNote < 128) {
            notePolyAftertouch_[static_cast<std::size_t>(midiNote)] = pressure;
        }
    }
    void setPerNotePitchBend(int midiNote, Sample semitones, int mpeChannel = 0) noexcept {
        if (mpeChannel != 0) {
            updateMpeVoices(midiNote, mpeChannel, [semitones](auto& expression) { expression.pitchSemis = semitones; });
        } else if (midiNote >= 0 && midiNote < 128) {
            notePerNotePitchSemis_[static_cast<std::size_t>(midiNote)] = semitones;
        }
    }
    void noteOn(int midiNote, Sample velocity, const params::ParameterStore& store) noexcept {
        noteOn(midiNote, velocity, store, 0);
    }

    bool noteOn(int midiNote, Sample velocity, const params::ParameterStore& store, int mpeChannel) noexcept {
        const auto readScope = store.pinReadBank();
        syncVoiceMode(store);
        syncMaxPolyphony(store);
        const auto arpParams = readArpParams(store);
        if (mpeChannel != 0 && allocator_.mode() == VoiceMode::Poly && !arpParams.enabled) {
            triggerVoiceNoteOn(midiNote & 0x7F, velocity, store, mpeChannel);
            return true;
        }
        arpeggiator_.noteOn(
            static_cast<std::uint8_t>(midiNote & 0x7F),
            math::clamp(velocity, 0.0f, 1.0f),
            arpParams,
            [this, &store](std::uint8_t n, Sample v) noexcept { triggerVoiceNoteOn(static_cast<int>(n), v, store); },
            [this, &store](std::uint8_t n) noexcept { noteOffImpl(static_cast<int>(n), &store); });
        return false;
    }

    void noteOffMpe(int midiNote, int channel) noexcept {
        for (std::size_t voice = 0; voice < kMaxPolyphony; ++voice) {
            if (mpeVoices_[voice].channel == channel && allocator_.midiNote(voice) == midiNote) releaseVoice(voice);
        }
    }

    void allMpeNotesOff() noexcept {
        for (std::size_t voice = 0; voice < kMaxPolyphony; ++voice) {
            if (mpeVoices_[voice].channel != 0) releaseVoice(voice);
        }
    }

    void noteOff(int midiNote) noexcept {
        if (arpeggiator_.isActive()) {
            midi::ArpParams offParams{};
            offParams.enabled = true;
            arpeggiator_.noteOff(
                static_cast<std::uint8_t>(midiNote & 0x7F), offParams,
                [](std::uint8_t, Sample) noexcept {},
                [this](std::uint8_t n) noexcept { noteOffImpl(static_cast<int>(n), nullptr); });
            return;
        }
        noteOffImpl(midiNote, nullptr);
    }

    void noteOff(int midiNote, const params::ParameterStore& store) noexcept {
        const auto readScope = store.pinReadBank();
        syncVoiceMode(store);
        syncMaxPolyphony(store);
        const auto arpParams = readArpParams(store);
        arpeggiator_.noteOff(
            static_cast<std::uint8_t>(midiNote & 0x7F),
            arpParams,
            [this, &store](std::uint8_t n, Sample v) noexcept { triggerVoiceNoteOn(static_cast<int>(n), v, store); },
            [this, &store](std::uint8_t n) noexcept { noteOffImpl(static_cast<int>(n), &store); });
    }

    void processBlock(const params::ParameterStore& store,
                      const mod::ModulationRoutingTable& modTable,
                      const mod::TransportInfo& transport,
                      params::SnapshotChannel& snapshotChannel,
                      Sample* alignedOutL,
                      Sample* alignedOutR,
                      std::size_t numSamples,
                      bool standardPitchBendEnabled = true,
                      bool publishSnapshot = true) noexcept {
        if (numSamples == 0) return;
                if (standardPitchBendEnabled) notePerNotePitchSemis_.fill(0.0f);

        const auto readScope = store.pinReadBank();
        const mod::ModulationRoutingTable::ReadScope routingRead(modTable);
        const auto routingToken = routingRead.token();
        syncVoiceMode(store);
        syncMaxPolyphony(store);
        const auto arpParams = readArpParams(store);
        arpeggiator_.processBlock(
            arpParams, transport.bpm, numSamples,
            [this, &store](std::uint8_t n, Sample v) noexcept { triggerVoiceNoteOn(static_cast<int>(n), v, store); },
            [this, &store](std::uint8_t n) noexcept { noteOffImpl(static_cast<int>(n), &store); });

        clearAlignedBuffer(alignedOutL, numSamples);
        clearAlignedBuffer(alignedOutR, numSamples);

        const std::array<params::ParamId, 3> pitchBendRangeIds = {
            params::ParamId::Osc1PitchBendRange,
            params::ParamId::Osc2PitchBendRange,
            params::ParamId::SubPitchBendRange
        };

        std::array<const Sample*, mod::kNumEnvelopes> envPtrs{};
        std::array<mod::DahdsrParams, mod::kNumEnvelopes> envParams{};
        for (std::size_t e = 0; e < mod::kNumEnvelopes; ++e) {
            envPtrs[e] = envBuffers_[e].data();
            clearAlignedBuffer(envBuffers_[e].data(), numSamples);
        }

        std::array<const Sample*, mod::kTotalLfos> lfoPtrs{};
        for (std::size_t k = 0; k < mod::kTotalLfos; ++k) lfoPtrs[k] = lfoBuffers_[k].data();

        const std::array<Sample, mod::kNumMacros> macroValues = {
            math::clamp(store.getBaseValue(params::ParamId::Macro1), 0.0f, 1.0f),
            math::clamp(store.getBaseValue(params::ParamId::Macro2), 0.0f, 1.0f),
            math::clamp(store.getBaseValue(params::ParamId::Macro3), 0.0f, 1.0f),
            math::clamp(store.getBaseValue(params::ParamId::Macro4), 0.0f, 1.0f)
        };

        const auto makeSources = [&](int noteNum, Sample vel, const MpeVoiceExpression* expression) noexcept {
            const Sample polyAt = expression != nullptr && !standardPitchBendEnabled
                ? expression->pressure
                : (noteNum >= 0 && noteNum < 128) ? notePolyAftertouch_[static_cast<std::size_t>(noteNum)] : 0.0f;
            const Sample normNote = (noteNum >= 0) ? static_cast<Sample>(noteNum - 60) * (1.0f / 60.0f) : 0.0f;
            return mod::VoiceModSources{ envPtrs, lfoPtrs, vel, modWheel_, pitchWheel_, channelAftertouch_, polyAt, normNote, macroValues };
        };

        const auto* lastExpression = lastMpeVoice_ < kMaxPolyphony && mpeVoices_[lastMpeVoice_].channel != 0
            ? &mpeVoices_[lastMpeVoice_] : nullptr;
        const auto globalSources = makeSources(lastMidiNote_, lastNoteVelocity_, lastExpression);
        modMatrix_.evaluateVoice(
            modTable, store, globalSources, numSamples, routingToken);
        for (std::size_t e = 0; e < mod::kNumEnvelopes; ++e) {
            envParams[e] = AudioParameterReader::readEnvParamsByIndex(store, modMatrix_, e);
        }

        std::array<bool, mod::kNumPolyLfos> polyLfoActive{};
        for (std::size_t p = 0; p < mod::kNumPolyLfos; ++p) {
            polyLfoActive[p] = modTable.isSourceActive(
                mod::lfoSourceFromIndex(mod::kNumMonoLfos + p),
                routingToken);
            if (!polyLfoActive[p]) clearAlignedBuffer(lfoBuffers_[mod::kNumMonoLfos + p].data(), numSamples);
        }
        for (std::size_t m = 0; m < mod::kNumMonoLfos; ++m) {
            if (m == 0 || modTable.isSourceActive(mod::lfoSourceFromIndex(m))) {
                globalLfos_[m].fillBuffer(AudioParameterReader::readLfoParamsByIndex(store, modMatrix_, m), transport, lfoBuffers_[m].data(), numSamples);
            } else {
                clearAlignedBuffer(lfoBuffers_[m].data(), numSamples);
            }
        }

        for (std::size_t v = 0; v < kMaxPolyphony; ++v) {
            if (!voices_[v].isActive()) continue;

            for (std::size_t e = 0; e < mod::kNumEnvelopes; ++e) {
                if (e == 0 || envs_[v][e].isActive()) {
                    envs_[v][e].fillBuffer(envParams[e], envBuffers_[e].data(), numSamples);
                } else {
                    clearAlignedBuffer(envBuffers_[e].data(), numSamples);
                }
            }
            for (std::size_t p = 0; p < mod::kNumPolyLfos; ++p) {
                if (polyLfoActive[p]) {
                    const std::size_t lfoIdx = mod::kNumMonoLfos + p;
                    polyLfos_[v][p].fillBuffer(AudioParameterReader::readLfoParamsByIndex(store, modMatrix_, lfoIdx), transport, lfoBuffers_[lfoIdx].data(), numSamples);
                }
            }

            const int vNote = allocator_.midiNote(v);
            auto& expression = mpeVoices_[v];
            if (standardPitchBendEnabled) expression.pitchSemis = 0.0f;
            const Sample perNotePitch = expression.channel != 0 ? expression.pitchSemis
                : (vNote >= 0 && vNote < 128) ? notePerNotePitchSemis_[static_cast<std::size_t>(vNote)] : 0.0f;
            voices_[v].setPerNotePitchOffset(perNotePitch);

            modMatrix_.evaluateVoice(
                modTable, store,
                makeSources(vNote, allocator_.velocity(v), expression.channel != 0 ? &expression : nullptr),
                numSamples, routingToken);
            auto voiceParams = AudioParameterReader::buildVoiceBlockParams(
                store, modMatrix_, envBuffers_[0].data(), envBuffers_[1].data(), envBuffers_[2].data(),
                numSamples, filterCutoffScratch_.data(), filterCutoffScratch2_.data());
            const auto applyPitchBend = [&](dsp::OscillatorBlockInput& input, std::size_t osc) noexcept {
                auto& smoother = pitchBendSmoothers_[v][osc];
                if (!standardPitchBendEnabled) {
                    smoother.reset(static_cast<Sample>(0.0));
                    return;
                }
                const Sample range = modMatrix_.getBlockValue(pitchBendRangeIds[osc], store.getBaseValue(pitchBendRangeIds[osc]));
                const Sample target = std::isfinite(range) && std::isfinite(pitchWheel_)
                    ? math::clamp(range, static_cast<Sample>(-24.0), static_cast<Sample>(24.0)) * pitchWheel_
                    : static_cast<Sample>(0.0);
                smoother.setTarget(target);
                if (!smoother.isSmoothing() && target == static_cast<Sample>(0.0)) return;
                auto& scratch = pitchBendScratch_[osc];
                for (std::size_t sample = 0; sample < numSamples; ++sample) {
                    const Sample pitch = input.pitchModSemis != nullptr ? input.pitchModSemis[sample] : input.pitchSemis;
                    scratch[sample] = pitch + smoother.next();
                }
                input.pitchSemis = static_cast<Sample>(0.0);
                input.pitchModSemis = scratch.data();
            };
            applyPitchBend(voiceParams.oscInput, 0);
            applyPitchBend(voiceParams.osc2Input, 1);
            applyPitchBend(voiceParams.subInput, 2);
            voices_[v].renderAndAccumulate(voiceParams, alignedOutL, alignedOutR, numSamples);

            if (!envs_[v][0].isActive()) {
                voices_[v].kill();
                allocator_.clearVoice(v);
                mpeVoices_[v] = {};
            }
        }

        const Sample rawMasterGain = modMatrix_.getBlockValue(
            params::ParamId::MasterGain,
            store.getBaseValue(params::ParamId::MasterGain));
        const Sample masterGain = std::isfinite(rawMasterGain)
            ? math::clamp(rawMasterGain, static_cast<Sample>(0.0), static_cast<Sample>(1.5))
            : static_cast<Sample>(0.8);
        if (!masterGainInitialized_) {
            masterGainSmoother_.reset(masterGain);
            masterGainInitialized_ = true;
        } else {
            masterGainSmoother_.setTarget(masterGain);
        }
        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample smoothGain = masterGainSmoother_.next();
            alignedOutL[i] *= smoothGain;
            alignedOutR[i] *= smoothGain;
        }

        const auto fxParams = AudioParameterReader::buildMasterEffectsParams(store, modMatrix_, transport.bpm);
        fxRack_.processBlock(fxParams, alignedOutL, alignedOutR, numSamples);

        if (publishSnapshot) {
            SnapshotPublisher::publish(store, modTable, modMatrix_, globalSources, voices_, envs_, allocator_,
                                       globalLfos_, polyLfos_, sampleRate_, fxRack_.compGainReductionDb(), fxRack_.limiterGainReductionDb(),
                                       snapshotChannel, alignedOutL, alignedOutR, numSamples,
                                       routingToken, &filterResponseCache_);
        }
    }

    void processBlock(const params::ParameterStore& store, params::SnapshotChannel& snap,
                      Sample* outL, Sample* outR, std::size_t n) noexcept {
        static const mod::ModulationRoutingTable kEmptyTable{};
        processBlock(store, kEmptyTable, mod::TransportInfo{}, snap, outL, outR, n);
    }

private:

    struct MpeVoiceExpression {
        int channel{ 0 };
        Sample pressure{ 0.0f };
        Sample pitchSemis{ 0.0f };
    };

    void updateMpeVoices(int midiNote, int channel, auto&& update) noexcept {
        for (std::size_t voice = 0; voice < kMaxPolyphony; ++voice) {
            if (mpeVoices_[voice].channel == channel && allocator_.midiNote(voice) == midiNote) update(mpeVoices_[voice]);
        }
    }

    void syncMaxPolyphony(const params::ParameterStore& store) noexcept {
        const auto maxVoices = static_cast<int>(
            std::round(store.getBaseValue(params::ParamId::MaxPolyphony)));
        if (maxVoices >= 1 && maxVoices <= static_cast<int>(kMaxPolyphony)) {
            setMaxPolyphony(static_cast<std::size_t>(maxVoices));
        }
    }

    static midi::ArpParams readArpParams(const params::ParameterStore& store) noexcept {
        midi::ArpParams p{};
        p.enabled      = (store.getBaseValue(params::ParamId::ArpEnabled) >= 0.5f);
        p.latch        = (store.getBaseValue(params::ParamId::ArpLatch) >= 0.5f);
        p.pattern      = static_cast<midi::ArpPattern>(std::clamp(static_cast<int>(std::round(store.getBaseValue(params::ParamId::ArpPattern))), 0, static_cast<int>(midi::ArpPattern::Count) - 1));
        p.division     = static_cast<midi::ArpDivision>(std::clamp(static_cast<int>(std::round(store.getBaseValue(params::ParamId::ArpDivision))), 0, 8));
        p.modifier     = static_cast<midi::ArpModifier>(std::clamp(static_cast<int>(std::round(store.getBaseValue(params::ParamId::ArpModifier))), 0, 2));
        p.octaves      = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::round(store.getBaseValue(params::ParamId::ArpOctaves))), 1, 4));
        p.gate         = math::clamp(store.getBaseValue(params::ParamId::ArpGate), 0.05f, 1.0f);
        p.swing        = math::clamp(store.getBaseValue(params::ParamId::ArpSwing), 0.0f, 0.75f);
        p.velocityMode = static_cast<midi::ArpVelocityMode>(std::clamp(static_cast<int>(std::round(store.getBaseValue(params::ParamId::ArpVelocityMode))), 0, static_cast<int>(midi::ArpVelocityMode::Count) - 1));
        return p;
    }

    void triggerVoiceNoteOn(int midiNote, Sample velocity, const params::ParameterStore& store, int mpeChannel = 0) noexcept {
        const auto noteIdx = static_cast<std::size_t>(midiNote & 0x7F);
        if (mpeChannel == 0) {
            notePolyAftertouch_[noteIdx] = 0.0f;
            notePerNotePitchSemis_[noteIdx] = 0.0f;
        }

        const Sample vel = math::clamp(velocity, 0.0f, 1.0f);
        lastNoteVelocity_ = vel;
        lastMidiNote_ = midiNote;
        if (vel <= 0.0f) { noteOffImpl(midiNote, &store); return; }

        bool anyVoiceActive = false;
        for (std::size_t i = 0; i < kMaxPolyphony; ++i) {
            if (voices_[i].isActive()) { anyVoiceActive = true; break; }
        }

        const auto decision = allocator_.allocateOnNoteOn(midiNote, vel, voices_, envs_);
        const std::size_t vIdx = decision.voiceIndex;
        mpeVoices_[vIdx] = { mpeChannel };
        lastMpeVoice_ = mpeChannel != 0 ? vIdx : kMaxPolyphony;
        const bool retrigger = decision.retrigger;
        voices_[vIdx].noteOn(static_cast<Sample>(midiNote), vel, retrigger);

        for (std::size_t e = 0; e < mod::kNumEnvelopes; ++e) {
            const auto envParams = AudioParameterReader::readEnvParamsByIndex(store, modMatrix_, e);
            envTriggerParams_[vIdx][e] = envParams;
            envs_[vIdx][e].noteOn(envParams, retrigger);
        }
        if (retrigger) {
            if (!anyVoiceActive) {
                for (std::size_t m = 0; m < mod::kNumMonoLfos; ++m) {
                    globalLfos_[m].noteOn(AudioParameterReader::readLfoParamsByIndex(store, modMatrix_, m));
                }
            }
            for (std::size_t p = 0; p < mod::kNumPolyLfos; ++p) {
                const auto lfoParams = AudioParameterReader::readLfoParamsByIndex(
                    store, modMatrix_, mod::kNumMonoLfos + p);
                polyLfoTriggerParams_[vIdx][p] = lfoParams;
                polyLfos_[vIdx][p].noteOn(lfoParams);
            }
        }
    }

    void syncVoiceMode(const params::ParameterStore& store) noexcept {
        const auto modeIdx = static_cast<int>(
            std::round(store.getBaseValue(params::ParamId::VoiceMode)));
        if (modeIdx >= 0 && modeIdx <= 2) {
            setVoiceMode(static_cast<VoiceMode>(modeIdx));
        }
    }

    void noteOffImpl(int midiNote, const params::ParameterStore* store) noexcept {
        if (allocator_.mode() == VoiceMode::Mono || allocator_.mode() == VoiceMode::Legato) {
            const auto action = allocator_.handleMonoNoteOff(midiNote);
            if (!action.handled) {
                return;
            }
            if (action.fallbackRetrigger) {
                lastMidiNote_ = action.fallbackNote;
                lastNoteVelocity_ = action.fallbackVelocity;
                voices_[action.targetVoice].noteOn(static_cast<Sample>(action.fallbackNote),
                                                   action.fallbackVelocity,
                                                   action.retriggerOscAndEnv);
                if (action.retriggerOscAndEnv) {
                    for (std::size_t e = 0; e < mod::kNumEnvelopes; ++e) {
                        const auto envParams = (store != nullptr)
                            ? AudioParameterReader::readEnvParamsByIndex(*store, modMatrix_, e)
                            : envTriggerParams_[action.targetVoice][e];
                        envTriggerParams_[action.targetVoice][e] = envParams;
                        envs_[action.targetVoice][e].noteOn(envParams, true);
                    }
                    for (std::size_t p = 0; p < mod::kNumPolyLfos; ++p) {
                        const auto lfoParams = (store != nullptr)
                            ? AudioParameterReader::readLfoParamsByIndex(
                                *store, modMatrix_, mod::kNumMonoLfos + p)
                            : polyLfoTriggerParams_[action.targetVoice][p];
                        polyLfoTriggerParams_[action.targetVoice][p] = lfoParams;
                        polyLfos_[action.targetVoice][p].noteOn(lfoParams);
                    }
                }
            } else {
                const std::size_t v = allocator_.activeMonoVoice();
                voices_[v].noteOff();
                for (std::size_t e = 0; e < mod::kNumEnvelopes; ++e) envs_[v][e].noteOff();
            }
            return;
        }
        for (std::size_t i = 0; i < kMaxPolyphony; ++i) {
            if (mpeVoices_[i].channel == 0 && voices_[i].isActive() && allocator_.midiNote(i) == midiNote) releaseVoice(i);
        }
    }

    void releaseVoice(std::size_t voice) noexcept {
        voices_[voice].noteOff();
        for (auto& envelope : envs_[voice]) envelope.noteOff();
    }
    static void clearAlignedBuffer(Sample* dst, std::size_t n) noexcept {
        const simd::Batch<Sample> zero(0.0f);
        std::size_t i = 0;
        for (; i + simd::kWidth <= n; i += simd::kWidth) simd::store(&dst[i], zero);
        for (; i < n; ++i) dst[i] = 0.0f;
    }

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324)
#endif
    alignas(simd::kAlignment) std::array<std::array<Sample, kMaxBlockSize>, mod::kNumEnvelopes> envBuffers_{};
    alignas(simd::kAlignment) std::array<std::array<Sample, kMaxBlockSize>, mod::kTotalLfos> lfoBuffers_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> filterCutoffScratch_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> filterCutoffScratch2_{};
    alignas(simd::kAlignment) std::array<std::array<Sample, kMaxBlockSize>, 3> pitchBendScratch_{};
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

    Sample sampleRate_{ 48000.0f };
    VoiceAllocator allocator_{};
    midi::ArpeggiatorEngine arpeggiator_{};
    std::array<dsp::StereoVoice, kMaxPolyphony> voices_{};
    std::array<std::array<mod::DahdsrEnvelope, mod::kNumEnvelopes>, kMaxPolyphony> envs_{};
    std::array<std::array<mod::DahdsrParams, mod::kNumEnvelopes>, kMaxPolyphony> envTriggerParams_{};
    std::array<mod::AdvancedLfo, mod::kNumMonoLfos> globalLfos_{};
    std::array<std::array<mod::AdvancedLfo, mod::kNumPolyLfos>, kMaxPolyphony> polyLfos_{};
    std::array<std::array<mod::AdvancedLfoParams, mod::kNumPolyLfos>, kMaxPolyphony> polyLfoTriggerParams_{};
    mod::ModulationMatrix modMatrix_{};
    dsp::ParameterSmoother masterGainSmoother_{};
    std::array<std::array<dsp::ParameterSmoother, 3>, kMaxPolyphony> pitchBendSmoothers_{};
    bool masterGainInitialized_{ false };

    dsp::MasterEffectsRack fxRack_{};
    SnapshotPublisher::FilterResponseCache filterResponseCache_{};

    Sample modWheel_{ 0.0f }, pitchWheel_{ 0.0f }, channelAftertouch_{ 0.0f }, lastNoteVelocity_{ 1.0f };
    std::array<Sample, 128> notePolyAftertouch_{};
    std::array<Sample, 128> notePerNotePitchSemis_{};
    std::array<MpeVoiceExpression, kMaxPolyphony> mpeVoices_{};
    std::size_t lastMpeVoice_{ kMaxPolyphony };
    int lastMidiNote_{ 60 };
};

} // namespace shield::audio
