#pragma once

#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"
#include "dsp/filters/SvfFilter.h"
#include "dsp/oscillators/Oscillator.h"
#include "dsp/voices/StereoVoice.h"
#include "modulation/DahdsrEnvelope.h"
#include "modulation/ShapeLfo.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace shield::audio {

enum class VoiceMode : std::uint8_t {
    Poly = 0,
    Mono,
    Legato
};

// Orchestrateur temps réel du moteur de synthèse Shield.
// Gère les 16 voix stéréo, résout les modulations et publie les Snapshots lock-free.
class AudioEngine {
public:
    AudioEngine() noexcept = default;

    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > static_cast<Sample>(0.0)) ? sampleRate : static_cast<Sample>(48000.0);

        for (std::uint32_t i = 0; i < kMaxPolyphony; ++i) {
            voices_[i].prepare(sampleRate_, i);
            ampEnvs_[i].prepare(sampleRate_);
            voiceAges_[i] = 0;
            voiceMidiNotes_[i] = -1;
        }

        globalLfo1_.prepare(sampleRate_);
        ageCounter_ = 0;
        heldNotesCount_ = 0;
    }

    void reset() noexcept {
        for (std::size_t i = 0; i < kMaxPolyphony; ++i) {
            voices_[i].reset();
            ampEnvs_[i].reset();
            voiceAges_[i] = 0;
            voiceMidiNotes_[i] = -1;
        }
        globalLfo1_.reset();
        heldNotesCount_ = 0;
    }

    void setVoiceMode(VoiceMode mode) noexcept {
        if (voiceMode_ != mode) {
            reset();
            voiceMode_ = mode;
        }
    }

    VoiceMode voiceMode() const noexcept { return voiceMode_; }

    // --- Événements MIDI Temps Réel (Zéro allocation) ---

    void noteOn(int midiNote, Sample velocity, const params::ParameterStore& store) noexcept {
        const Sample vel = math::clamp(velocity, static_cast<Sample>(0.0), static_cast<Sample>(1.0));
        if (vel <= static_cast<Sample>(0.0)) {
            noteOff(midiNote);
            return;
        }

        const mod::DahdsrParams envParams = readEnvParams(store);
        const mod::ShapeLfoParams lfoParams = readLfoParams(store);

        if (voiceMode_ == VoiceMode::Mono || voiceMode_ == VoiceMode::Legato) {
            pushHeldNote(midiNote);
            const bool isLegatoTransition = (voiceMode_ == VoiceMode::Legato) && voices_[0].isActive() && (heldNotesCount_ > 1);

            voices_[0].noteOn(static_cast<Sample>(midiNote), vel, !isLegatoTransition);
            ampEnvs_[0].noteOn(envParams, !isLegatoTransition);
            voiceMidiNotes_[0] = midiNote;
            voiceAges_[0] = ++ageCounter_;

            if (!isLegatoTransition) {
                globalLfo1_.noteOn(lfoParams);
            }
            return;
        }

        // Mode Polyphonique (jusqu'à 16 voix)
        const std::size_t voiceIdx = allocatePolyVoice(midiNote);
        voices_[voiceIdx].noteOn(static_cast<Sample>(midiNote), vel, true);
        ampEnvs_[voiceIdx].noteOn(envParams, true);
        voiceMidiNotes_[voiceIdx] = midiNote;
        voiceAges_[voiceIdx] = ++ageCounter_;
        globalLfo1_.noteOn(lfoParams);
    }

    void noteOff(int midiNote) noexcept {
        if (voiceMode_ == VoiceMode::Mono || voiceMode_ == VoiceMode::Legato) {
            removeHeldNote(midiNote);
            if (heldNotesCount_ > 0) {
                // Retour à la dernière note encore maintenue (last-note priority)
                const int fallbackNote = heldNotes_[heldNotesCount_ - 1];
                const bool retrigger = (voiceMode_ == VoiceMode::Mono);
                voices_[0].noteOn(static_cast<Sample>(fallbackNote), static_cast<Sample>(1.0), retrigger);
                voiceMidiNotes_[0] = fallbackNote;
            } else {
                voices_[0].noteOff();
                ampEnvs_[0].noteOff();
            }
            return;
        }

        for (std::size_t i = 0; i < kMaxPolyphony; ++i) {
            if (voices_[i].isActive() && voiceMidiNotes_[i] == midiNote) {
                voices_[i].noteOff();
                ampEnvs_[i].noteOff();
            }
        }
    }

    // --- Traitement d'un bloc audio stéréo complet ---

    void processBlock(const params::ParameterStore& store,
                      params::SnapshotChannel& snapshotChannel,
                      Sample* alignedOutL,
                      Sample* alignedOutR,
                      std::size_t numSamples) noexcept {
        if (numSamples == 0) {
            return;
        }

        // 1. Mise à zéro des buffers de sortie stéréo (SIMD)
        clearAlignedBuffer(alignedOutL, numSamples);
        clearAlignedBuffer(alignedOutR, numSamples);

        // 2. Lecture des paramètres de base depuis le ParameterStore
        const auto shapeIndex = static_cast<std::uint8_t>(store.getBaseValue(params::ParamId::Osc1Shape));
        dsp::BaseShapeParams baseShape{};
        baseShape.type = (shapeIndex < static_cast<std::uint8_t>(dsp::BaseShapeType::Count))
            ? static_cast<dsp::BaseShapeType>(shapeIndex)
            : dsp::BaseShapeType::Saw;
        baseShape.shapeParam = store.getBaseValue(params::ParamId::Osc1ShapeParam);
        baseShape.bandLimited = true;

        const Sample edgeSlew = store.getBaseValue(params::ParamId::Osc1EdgeSlew);

        dsp::VoiceBlockParams voiceParams{};
        voiceParams.oscShape = baseShape;
        voiceParams.oscEdgeSlew = edgeSlew;
        voiceParams.oscInput.pitchSemis = store.getBaseValue(params::ParamId::Osc1PitchSemis);
        voiceParams.oscInput.pitchCents = store.getBaseValue(params::ParamId::Osc1PitchCents);
        voiceParams.oscInput.phaseOffset = store.getBaseValue(params::ParamId::Osc1PhaseOffset);
        voiceParams.oscInput.phaseStretch = store.getBaseValue(params::ParamId::Osc1PhaseStretch);
        voiceParams.oscInput.bend = store.getBaseValue(params::ParamId::Osc1Bend);
        voiceParams.oscInput.fold = store.getBaseValue(params::ParamId::Osc1Fold);
        voiceParams.oscInput.skew    = store.getBaseValue(params::ParamId::Osc1Skew);
        voiceParams.oscInput.rectify = store.getBaseValue(params::ParamId::Osc1Rectify);
        voiceParams.oscInput.level = store.getBaseValue(params::ParamId::Osc1Level);

        const auto filterIndex = static_cast<std::uint8_t>(store.getBaseValue(params::ParamId::Filter1Type));
        voiceParams.filterType = (filterIndex < static_cast<std::uint8_t>(dsp::FilterType::Count))
            ? static_cast<dsp::FilterType>(filterIndex)
            : dsp::FilterType::Lowpass;
        voiceParams.filterCutoffHz = store.getBaseValue(params::ParamId::Filter1Cutoff);
        voiceParams.filterResonance = store.getBaseValue(params::ParamId::Filter1Resonance);
        voiceParams.filterDrive = store.getBaseValue(params::ParamId::Filter1Drive);

        voiceParams.pan = store.getBaseValue(params::ParamId::Osc1Pan);
        voiceParams.width = store.getBaseValue(params::ParamId::SpatialWidth);
        voiceParams.randomSpread = store.getBaseValue(params::ParamId::SpatialRandomPos);

        const mod::DahdsrParams envParams = readEnvParams(store);
        const mod::ShapeLfoParams lfoParams = readLfoParams(store);

        // 3. Calcul du LFO global sur le bloc (utilisable en modulation audio-rate)
        globalLfo1_.fillBuffer(lfoParams, lfoBuffer_.data(), numSamples);

        // 4. Traitement de chaque voix active et libération automatique à la fin du Release
        std::size_t lastActiveVoice = 0;
        for (std::size_t v = 0; v < kMaxPolyphony; ++v) {
            if (!voices_[v].isActive()) {
                continue;
            }

            ampEnvs_[v].fillBuffer(envParams, envBuffer_.data(), numSamples);
            voiceParams.ampEnvelopeBuffer = envBuffer_.data();

            voices_[v].renderAndAccumulate(voiceParams, alignedOutL, alignedOutR, numSamples);
            lastActiveVoice = v;

            // Si l'enveloppe d'amplitude a fini sa phase Release, on désactive la voix
            if (!ampEnvs_[v].isActive()) {
                voices_[v].kill();
                voiceMidiNotes_[v] = -1;
            }
        }

        // 5. Application du gain maître (SIMD)
        const Sample masterGain = store.getBaseValue(params::ParamId::MasterGain);
        applyGain(alignedOutL, masterGain, numSamples);
        applyGain(alignedOutR, masterGain, numSamples);

        // 6. Publication des 5 Snapshots immuables vers l'UI (Lock-Free)
        publishSnapshots(store, snapshotChannel, alignedOutL, numSamples, lastActiveVoice);
    }

private:
    static mod::DahdsrParams readEnvParams(const params::ParameterStore& store) noexcept {
        return mod::DahdsrParams{
            .delaySec = static_cast<Sample>(0.0),
            .attackSec = store.getBaseValue(params::ParamId::Env1Attack),
            .holdSec = store.getBaseValue(params::ParamId::Env1Hold),
            .decaySec = store.getBaseValue(params::ParamId::Env1Decay),
            .sustainLevel = store.getBaseValue(params::ParamId::Env1Sustain),
            .releaseSec = store.getBaseValue(params::ParamId::Env1Release),
            .curve = static_cast<Sample>(0.0)
        };
    }

    static mod::ShapeLfoParams readLfoParams(const params::ParameterStore& store) noexcept {
        const auto shapeIndex = static_cast<std::uint8_t>(store.getBaseValue(params::ParamId::Lfo1Shape));
        mod::ShapeLfoParams p{};
        p.shapeChain.base.type = (shapeIndex < static_cast<std::uint8_t>(dsp::BaseShapeType::Count))
            ? static_cast<dsp::BaseShapeType>(shapeIndex)
            : dsp::BaseShapeType::Sine;
        p.rateHz = store.getBaseValue(params::ParamId::Lfo1Rate);
        p.bipolar = true;
        p.retrigger = true;
        return p;
    }

    std::size_t allocatePolyVoice(int midiNote) noexcept {
        // 1. Réutiliser une voix déjà sur la même note (évite l'empilement sur une note répétée)
        for (std::size_t i = 0; i < kMaxPolyphony; ++i) {
            if (voices_[i].isActive() && voiceMidiNotes_[i] == midiNote) {
                return i;
            }
        }
        // 2. Chercher une voix totalement libre
        for (std::size_t i = 0; i < kMaxPolyphony; ++i) {
            if (!voices_[i].isActive()) {
                return i;
            }
        }
        // 3. Voice stealing : privilégier la voix la plus ancienne déjà en phase Release
        std::size_t oldestReleaseIdx = kMaxPolyphony;
        std::uint64_t oldestReleaseAge = UINT64_MAX;
        std::size_t oldestAnyIdx = 0;
        std::uint64_t oldestAnyAge = UINT64_MAX;
        for (std::size_t i = 0; i < kMaxPolyphony; ++i) {
            if (voiceAges_[i] < oldestAnyAge) {
                oldestAnyAge = voiceAges_[i];
                oldestAnyIdx = i;
            }
            if (ampEnvs_[i].stage() == mod::EnvelopeStage::Release && voiceAges_[i] < oldestReleaseAge) {
                oldestReleaseAge = voiceAges_[i];
                oldestReleaseIdx = i;
            }
    }
    return (oldestReleaseIdx < kMaxPolyphony) ? oldestReleaseIdx : oldestAnyIdx;
}

void pushHeldNote(int midiNote) noexcept {
    removeHeldNote(midiNote);
    if (heldNotesCount_ < heldNotes_.size()) {
        heldNotes_[heldNotesCount_++] = midiNote;
    }
}

void removeHeldNote(int midiNote) noexcept {
    for (std::size_t i = 0; i < heldNotesCount_; ++i) {
        if (heldNotes_[i] == midiNote) {
            for (std::size_t j = i; j + 1 < heldNotesCount_; ++j) {
                heldNotes_[j] = heldNotes_[j + 1];
            }
            --heldNotesCount_;
            return;
        }
    }
}

    void publishSnapshots(const params::ParameterStore& store,
                          params::SnapshotChannel& channel,
                          const Sample* outL,
                          std::size_t numSamples,
                          std::size_t lastActiveVoice) const noexcept {
        auto& snap = channel.writeBuffer();

        // 1. Voice & Spatial Snapshots
        std::uint8_t activeCount = 0;
        const Sample basePan = store.getBaseValue(params::ParamId::Osc1Pan);
        const Sample randomSpread = store.getBaseValue(params::ParamId::SpatialRandomPos);

        for (std::size_t v = 0; v < kMaxPolyphony; ++v) {
            const bool act = voices_[v].isActive();
            snap.voices.active[v] = act;
            snap.voices.midiNote[v] = voices_[v].midiNote();
            snap.spatial.voicePan[v] = voices_[v].effectivePan(basePan, randomSpread);
            snap.spatial.voiceLevel[v] = ampEnvs_[v].currentValue();
            if (act) {
                ++activeCount;
            }
        }
        snap.voices.activeVoiceCount = activeCount;

        // 2. Modulation Snapshot
        for (std::size_t p = 0; p < params::kNumParameters; ++p) {
            snap.modulation.modulatedValues[p] = store.getBaseValue(static_cast<params::ParamId>(p));
        }
        snap.modulation.env1Value = ampEnvs_[lastActiveVoice].currentValue();
        snap.modulation.env1Phase = ampEnvs_[lastActiveVoice].stageProgress();
        snap.modulation.lfo1Phase = globalLfo1_.currentPhase();
        snap.modulation.lfo1Value = globalLfo1_.currentValue();

        // 3. Filter Snapshot
        const auto filterIdx = static_cast<std::uint8_t>(store.getBaseValue(params::ParamId::Filter1Type));
        const auto filterType = (filterIdx < static_cast<std::uint8_t>(dsp::FilterType::Count))
            ? static_cast<dsp::FilterType>(filterIdx)
            : dsp::FilterType::Lowpass;
        const Sample cutoff = store.getBaseValue(params::ParamId::Filter1Cutoff);
        const Sample res = store.getBaseValue(params::ParamId::Filter1Resonance);

        snap.filter.modulatedCutoffHz = cutoff;
        snap.filter.modulatedResonance = res;
        dsp::SvfFilter::evaluateMagnitudeResponse(filterType, cutoff, res, sampleRate_, snap.filter.magnitudeResponse);

        // 4. Waveform Snapshot (sous-échantillonnage déterministe du bloc courant)
        const std::size_t step = std::max<std::size_t>(1, numSamples / params::kSnapshotWaveformPoints);
        for (std::size_t i = 0; i < params::kSnapshotWaveformPoints; ++i) {
            const std::size_t srcIdx = std::min(i * step, numSamples - 1);
            snap.waveform.samples[i] = outL[srcIdx];
        }

        channel.publish();
    }

    static void clearAlignedBuffer(Sample* dst, std::size_t numSamples) noexcept {
        const simd::Batch<Sample> zero(static_cast<Sample>(0.0));
        std::size_t i = 0;
        const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
        for (; i < vecEnd; i += simd::kWidth) {
            simd::store(&dst[i], zero);
        }
        for (; i < numSamples; ++i) {
            dst[i] = static_cast<Sample>(0.0);
        }
    }

    static void applyGain(Sample* dst, Sample gain, std::size_t numSamples) noexcept {
        const simd::Batch<Sample> gainBatch(gain);
        std::size_t i = 0;
        const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
        for (; i < vecEnd; i += simd::kWidth) {
            simd::store(&dst[i], simd::load(&dst[i]) * gainBatch);
        }
        for (; i < numSamples; ++i) {
            dst[i] *= gain;
        }
    }

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324)
#endif
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> envBuffer_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> lfoBuffer_{};
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

    Sample sampleRate_{ static_cast<Sample>(48000.0) };
    VoiceMode voiceMode_{ VoiceMode::Poly };

    std::array<dsp::StereoVoice, kMaxPolyphony> voices_{};
    std::array<mod::DahdsrEnvelope, kMaxPolyphony> ampEnvs_{};
    std::array<int, kMaxPolyphony> voiceMidiNotes_{};
    std::array<std::uint64_t, kMaxPolyphony> voiceAges_{};
    std::uint64_t ageCounter_{ 0 };

    mod::ShapeLfo globalLfo1_{};

    std::array<int, 32> heldNotes_{};
    std::size_t heldNotesCount_{ 0 };
};

} // namespace shield::audio
