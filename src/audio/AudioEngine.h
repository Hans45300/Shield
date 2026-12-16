#pragma once

#include "audio/AudioParameterReader.h"
#include "audio/SnapshotPublisher.h"
#include "audio/VoiceAllocator.h"
#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"
#include "dsp/effects/MasterEffectsRack.h"
#include "dsp/voices/StereoVoice.h"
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
        allocator_.reset();
    }

    void reset() noexcept {
        for (std::size_t i = 0; i < kMaxPolyphony; ++i) {
            voices_[i].reset();
            for (std::size_t e = 0; e < mod::kNumEnvelopes; ++e) envs_[i][e].reset();
            for (std::size_t p = 0; p < mod::kNumPolyLfos; ++p) polyLfos_[i][p].reset();
        }
        for (std::size_t m = 0; m < mod::kNumMonoLfos; ++m) globalLfos_[m].reset();
        notePerNotePitchSemis_.fill(0.0f);
        fxRack_.reset();
        allocator_.reset();
    }

    void setVoiceMode(VoiceMode mode) noexcept {
        if (allocator_.mode() != mode) {
            reset();
            allocator_.setMode(mode);
        }
    }

    VoiceMode voiceMode() const noexcept { return allocator_.mode(); }

    void setModWheel(Sample v) noexcept { modWheel_ = math::clamp(v, 0.0f, 1.0f); }
    void setPitchWheel(Sample v) noexcept { pitchWheel_ = math::clamp(v, -1.0f, 1.0f); }
    void setChannelAftertouch(Sample v) noexcept { channelAftertouch_ = math::clamp(v, 0.0f, 1.0f); }
    void setPolyAftertouch(int midiNote, Sample v) noexcept {
        if (midiNote >= 0 && midiNote < 128) {
            notePolyAftertouch_[static_cast<std::size_t>(midiNote)] = math::clamp(v, 0.0f, 1.0f);
        }
    }
    void setPerNotePitchBend(int midiNote, Sample semitones) noexcept {
        if (midiNote >= 0 && midiNote < 128) {
            notePerNotePitchSemis_[static_cast<std::size_t>(midiNote)] = semitones;
        }
    }
    void noteOn(int midiNote, Sample velocity, const params::ParameterStore& store) noexcept {
        const auto noteIdx = static_cast<std::size_t>(midiNote & 0x7F);
        notePolyAftertouch_[noteIdx] = 0.0f;
        notePerNotePitchSemis_[noteIdx] = 0.0f;

        const Sample vel = math::clamp(velocity, 0.0f, 1.0f);
        lastNoteVelocity_ = velocity;
        lastMidiNote_ = midiNote;
        if (vel <= 0.0f) { noteOff(midiNote); return; }

        bool anyVoiceActive = false;
        for (std::size_t i = 0; i < kMaxPolyphony; ++i) {
            if (voices_[i].isActive()) { anyVoiceActive = true; break; }
        }

        const auto decision = allocator_.allocateOnNoteOn(midiNote, vel, voices_, envs_);
        if (decision.stealFadeVoice < kMaxPolyphony) {
            voices_[decision.stealFadeVoice].noteOff();
            for (std::size_t e = 0; e < mod::kNumEnvelopes; ++e) envs_[decision.stealFadeVoice][e].noteOff();
        }

        const std::size_t vIdx = decision.voiceIndex;
        const bool retrigger = decision.retrigger;
        voices_[vIdx].noteOn(static_cast<Sample>(midiNote), vel, retrigger);

        for (std::size_t e = 0; e < mod::kNumEnvelopes; ++e) {
            envs_[vIdx][e].noteOn(AudioParameterReader::readEnvParamsByIndex(store, modMatrix_, e), retrigger);
        }
        if (retrigger) {
            if (!anyVoiceActive) {
                for (std::size_t m = 0; m < mod::kNumMonoLfos; ++m) {
                    globalLfos_[m].noteOn(AudioParameterReader::readLfoParamsByIndex(store, modMatrix_, m));
                }
            }
            for (std::size_t p = 0; p < mod::kNumPolyLfos; ++p) {
                polyLfos_[vIdx][p].noteOn(AudioParameterReader::readLfoParamsByIndex(store, modMatrix_, mod::kNumMonoLfos + p));
            }
        }
    }

    void noteOff(int midiNote) noexcept {
        if (allocator_.mode() == VoiceMode::Mono || allocator_.mode() == VoiceMode::Legato) {
            const auto action = allocator_.handleMonoNoteOff(midiNote, voices_, envs_);
            if (action.fallbackRetrigger) {
                if (action.fadeOutVoice < kMaxPolyphony) {
                    voices_[action.fadeOutVoice].noteOff();
                    for (std::size_t e = 0; e < mod::kNumEnvelopes; ++e) envs_[action.fadeOutVoice][e].noteOff();
                }
                voices_[action.targetVoice].noteOn(static_cast<Sample>(action.fallbackNote), 1.0f, action.retriggerOscAndEnv);
            } else {
                const std::size_t v = allocator_.activeMonoVoice();
                voices_[v].noteOff();
                for (std::size_t e = 0; e < mod::kNumEnvelopes; ++e) envs_[v][e].noteOff();
            }
            return;
        }
        for (std::size_t i = 0; i < kMaxPolyphony; ++i) {
            if (voices_[i].isActive() && allocator_.midiNote(i) == midiNote) {
                voices_[i].noteOff();
                for (std::size_t e = 0; e < mod::kNumEnvelopes; ++e) envs_[i][e].noteOff();
            }
        }
    }

    void processBlock(const params::ParameterStore& store,
                      const mod::ModulationRoutingTable& modTable,
                      const mod::TransportInfo& transport,
                      params::SnapshotChannel& snapshotChannel,
                      Sample* alignedOutL,
                      Sample* alignedOutR,
                      std::size_t numSamples) noexcept {
        if (numSamples == 0) return;

        const auto modeIdx = static_cast<int>(std::round(store.getBaseValue(params::ParamId::VoiceMode)));
        if (modeIdx >= 0 && modeIdx <= 2) setVoiceMode(static_cast<VoiceMode>(modeIdx));

        clearAlignedBuffer(alignedOutL, numSamples);
        clearAlignedBuffer(alignedOutR, numSamples);

        std::array<const Sample*, mod::kNumEnvelopes> envPtrs{};
        std::array<mod::DahdsrParams, mod::kNumEnvelopes> envParams{};
        for (std::size_t e = 0; e < mod::kNumEnvelopes; ++e) {
            envPtrs[e] = envBuffers_[e].data();
            clearAlignedBuffer(envBuffers_[e].data(), numSamples);
        }

        std::array<const Sample*, mod::kTotalLfos> lfoPtrs{};
        for (std::size_t k = 0; k < mod::kTotalLfos; ++k) lfoPtrs[k] = lfoBuffers_[k].data();

        const auto makeSources = [&](int noteNum, Sample vel) noexcept {
            const Sample polyAt = (noteNum >= 0 && noteNum < 128) ? notePolyAftertouch_[static_cast<std::size_t>(noteNum)] : 0.0f;
            const Sample normNote = (noteNum >= 0) ? static_cast<Sample>(noteNum - 60) * (1.0f / 60.0f) : 0.0f;
            return mod::VoiceModSources{ envPtrs, lfoPtrs, vel, modWheel_, pitchWheel_, channelAftertouch_, polyAt, normNote };
        };

        const auto globalSources = makeSources(lastMidiNote_, lastNoteVelocity_);
        modMatrix_.evaluateVoice(modTable, store, globalSources, numSamples);
        for (std::size_t e = 0; e < mod::kNumEnvelopes; ++e) {
            envParams[e] = AudioParameterReader::readEnvParamsByIndex(store, modMatrix_, e);
        }

        std::array<bool, mod::kNumPolyLfos> polyLfoActive{};
        for (std::size_t p = 0; p < mod::kNumPolyLfos; ++p) {
            polyLfoActive[p] = modTable.isSourceActive(mod::lfoSourceFromIndex(mod::kNumMonoLfos + p));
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
            const Sample perNotePitch = (vNote >= 0 && vNote < 128) ? notePerNotePitchSemis_[static_cast<std::size_t>(vNote)] : 0.0f;
            voices_[v].setPerNotePitchOffset(perNotePitch);

            modMatrix_.evaluateVoice(modTable, store, makeSources(vNote, allocator_.velocity(v)), numSamples);
            const auto voiceParams = AudioParameterReader::buildVoiceBlockParams(
                store, modMatrix_, envBuffers_[0].data(), envBuffers_[1].data(), numSamples, filterCutoffScratch_.data());
            voices_[v].renderAndAccumulate(voiceParams, alignedOutL, alignedOutR, numSamples);

            if (!envs_[v][0].isActive()) {
                voices_[v].kill();
                allocator_.clearVoice(v);
            }
        }

        const Sample masterGain = modMatrix_.getBlockValue(params::ParamId::MasterGain, store.getBaseValue(params::ParamId::MasterGain));
        applyGain(alignedOutL, masterGain, numSamples);
        applyGain(alignedOutR, masterGain, numSamples);

        const auto fxParams = AudioParameterReader::buildMasterEffectsParams(store, modMatrix_, transport.bpm);
        fxRack_.processBlock(fxParams, alignedOutL, alignedOutR, numSamples);

        SnapshotPublisher::publish(store, modTable, modMatrix_, globalSources, voices_, envs_, allocator_,
                                   globalLfos_, polyLfos_, sampleRate_, fxRack_.limiterGainReductionDb(),
                                   snapshotChannel, alignedOutL, alignedOutR, numSamples);
    }

    void processBlock(const params::ParameterStore& store, params::SnapshotChannel& snap,
                      Sample* outL, Sample* outR, std::size_t n) noexcept {
        static const mod::ModulationRoutingTable kEmptyTable{};
        processBlock(store, kEmptyTable, mod::TransportInfo{}, snap, outL, outR, n);
    }

private:
    static void clearAlignedBuffer(Sample* dst, std::size_t n) noexcept {
        const simd::Batch<Sample> zero(0.0f);
        std::size_t i = 0;
        for (; i + simd::kWidth <= n; i += simd::kWidth) simd::store(&dst[i], zero);
        for (; i < n; ++i) dst[i] = 0.0f;
    }

    static void applyGain(Sample* dst, Sample gain, std::size_t n) noexcept {
        const simd::Batch<Sample> g(gain);
        std::size_t i = 0;
        for (; i + simd::kWidth <= n; i += simd::kWidth) simd::store(&dst[i], simd::load(&dst[i]) * g);
        for (; i < n; ++i) dst[i] *= gain;
    }

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324)
#endif
    alignas(simd::kAlignment) std::array<std::array<Sample, kMaxBlockSize>, mod::kNumEnvelopes> envBuffers_{};
    alignas(simd::kAlignment) std::array<std::array<Sample, kMaxBlockSize>, mod::kTotalLfos> lfoBuffers_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> filterCutoffScratch_{};
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

    Sample sampleRate_{ 48000.0f };
    VoiceAllocator allocator_{};
    std::array<dsp::StereoVoice, kMaxPolyphony> voices_{};
    std::array<std::array<mod::DahdsrEnvelope, mod::kNumEnvelopes>, kMaxPolyphony> envs_{};
    std::array<mod::AdvancedLfo, mod::kNumMonoLfos> globalLfos_{};
    std::array<std::array<mod::AdvancedLfo, mod::kNumPolyLfos>, kMaxPolyphony> polyLfos_{};
    mod::ModulationMatrix modMatrix_{};

    dsp::MasterEffectsRack fxRack_{};

    Sample modWheel_{ 0.0f }, pitchWheel_{ 0.0f }, channelAftertouch_{ 0.0f }, lastNoteVelocity_{ 1.0f };
    std::array<Sample, 128> notePolyAftertouch_{};
    std::array<Sample, 128> notePerNotePitchSemis_{};
    int lastMidiNote_{ 60 };
};

} // namespace shield::audio
