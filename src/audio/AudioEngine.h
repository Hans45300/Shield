#pragma once

#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"
#include "dsp/filters/SvfFilter.h"
#include "dsp/oscillators/Oscillator.h"
#include "dsp/voices/StereoVoice.h"
#include "modulation/AdvancedLfo.h"
#include "modulation/DahdsrEnvelope.h"
#include "modulation/ModulationMatrix.h"
#include "modulation/ModulationTypes.h"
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
            voiceVelocities_[i] = static_cast<Sample>(1.0);
        }

        globalLfo1_.prepare(sampleRate_);
        modMatrix_.prepare(kMaxBlockSize);
        ageCounter_ = 0;
        heldNotesCount_ = 0;
    }

    void reset() noexcept {
        for (std::size_t i = 0; i < kMaxPolyphony; ++i) {
            voices_[i].reset();
            ampEnvs_[i].reset();
            voiceAges_[i] = 0;
            voiceMidiNotes_[i] = -1;
            voiceVelocities_[i] = static_cast<Sample>(1.0);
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

    void setModWheel(Sample normalizedValue) noexcept {
        modWheel_ = math::clamp(normalizedValue, static_cast<Sample>(0.0), static_cast<Sample>(1.0));
    }

    void setPitchWheel(Sample bipolarValue) noexcept {
        pitchWheel_ = math::clamp(bipolarValue, static_cast<Sample>(-1.0), static_cast<Sample>(1.0));
    }

    void setChannelAftertouch(Sample normalizedValue) noexcept {
        channelAftertouch_ = math::clamp(normalizedValue, static_cast<Sample>(0.0), static_cast<Sample>(1.0));
    }

    void setPolyAftertouch(int midiNote, Sample normalizedValue) noexcept {
        if (midiNote >= 0 && midiNote < 128) {
            notePolyAftertouch_[static_cast<std::size_t>(midiNote)] =
                math::clamp(normalizedValue, static_cast<Sample>(0.0), static_cast<Sample>(1.0));
        }
    }

    void noteOn(int midiNote, Sample velocity, const params::ParameterStore& store) noexcept {
        notePolyAftertouch_[static_cast<std::size_t>(midiNote & 0x7F)] = static_cast<Sample>(0.0);
        const Sample vel = math::clamp(velocity, static_cast<Sample>(0.0), static_cast<Sample>(1.0));
        lastNoteVelocity_ = velocity;
        if (vel <= static_cast<Sample>(0.0)) {
            noteOff(midiNote);
            return;
        }

        const mod::DahdsrParams envParams = readEnvParams(store, modMatrix_);
        const mod::AdvancedLfoParams lfoParams = readAdvancedLfoParams(store, modMatrix_);

        if (voiceMode_ == VoiceMode::Mono || voiceMode_ == VoiceMode::Legato) {
            pushHeldNote(midiNote);
            const bool isLegatoTransition = (voiceMode_ == VoiceMode::Legato) && voices_[0].isActive() && (heldNotesCount_ > 1);

            voices_[0].noteOn(static_cast<Sample>(midiNote), vel, !isLegatoTransition);
            ampEnvs_[0].noteOn(envParams, !isLegatoTransition);
            voiceMidiNotes_[0] = midiNote;
            voiceVelocities_[0] = vel;
            voiceAges_[0] = ++ageCounter_;

            if (!isLegatoTransition) {
                globalLfo1_.noteOn(lfoParams);
            }
            return;
        }

        const std::size_t voiceIdx = allocatePolyVoice(midiNote);
        voices_[voiceIdx].noteOn(static_cast<Sample>(midiNote), vel, true);
        ampEnvs_[voiceIdx].noteOn(envParams, true);
        voiceMidiNotes_[voiceIdx] = midiNote;
        voiceVelocities_[voiceIdx] = vel;
        voiceAges_[voiceIdx] = ++ageCounter_;
        globalLfo1_.noteOn(lfoParams);
    }

    void noteOff(int midiNote) noexcept {
        if (voiceMode_ == VoiceMode::Mono || voiceMode_ == VoiceMode::Legato) {
            removeHeldNote(midiNote);
            if (heldNotesCount_ > 0) {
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
    void processBlock(const params::ParameterStore& store,
                      const mod::ModulationRoutingTable& modTable,
                      const mod::TransportInfo& transport,
                      params::SnapshotChannel& snapshotChannel,
                      Sample* alignedOutL,
                      Sample* alignedOutR,
                      std::size_t numSamples) noexcept {
        if (numSamples == 0) {
            return;
        }

        clearAlignedBuffer(alignedOutL, numSamples);
        clearAlignedBuffer(alignedOutR, numSamples);

        dsp::VoiceBlockParams voiceParams{};
        voiceParams.filterCutoffHz  = store.getBaseValue(params::ParamId::Filter1Cutoff);
        voiceParams.filterResonance = store.getBaseValue(params::ParamId::Filter1Resonance);
        voiceParams.filterMorph    = store.getBaseValue(params::ParamId::Filter1Morph);
        voiceParams.filterMorphMod = modMatrix_.getBuffer(params::ParamId::Filter1Morph);
        voiceParams.filterKeyTrack = modMatrix_.getBlockValue(params::ParamId::Filter1KeyTrack, store.getBaseValue(params::ParamId::Filter1KeyTrack));

        mod::VoiceModSources globalSources{};
        globalSources.env1Buffer        = envBuffer_.data();
        globalSources.lfo1Buffer        = lfoBuffer_.data();
        globalSources.velocity          = lastNoteVelocity_;
        globalSources.modWheel          = modWheel_;
        globalSources.pitchWheel        = pitchWheel_;
        globalSources.channelAftertouch = channelAftertouch_;
        globalSources.polyAftertouch    = notePolyAftertouch_[static_cast<std::size_t>(lastMidiNote_ & 0x7F)];
        globalSources.note              = static_cast<Sample>(lastMidiNote_ - 60) * static_cast<Sample>(1.0 / 60.0);
        modMatrix_.evaluateVoice(modTable, store, globalSources, numSamples);

        const mod::DahdsrParams envParams = readEnvParams(store, modMatrix_);
        const mod::AdvancedLfoParams lfoParams = readAdvancedLfoParams(store, modMatrix_);

        globalLfo1_.fillBuffer(lfoParams, transport, lfoBuffer_.data(), numSamples);
        clearAlignedBuffer(envBuffer_.data(), numSamples);

        for (std::size_t v = 0; v < kMaxPolyphony; ++v) {
            if (!voices_[v].isActive()) {
                continue;
            }

            ampEnvs_[v].fillBuffer(envParams, envBuffer_.data(), numSamples);
            voiceParams.ampEnvelopeBuffer = envBuffer_.data();

            const int noteNum = voiceMidiNotes_[v];
            const Sample polyAt = (noteNum >= 0 && noteNum < 128)
                ? notePolyAftertouch_[static_cast<std::size_t>(noteNum)]
                : static_cast<Sample>(0.0);
            const Sample normNote = (noteNum >= 0)
                ? static_cast<Sample>(noteNum - 60) * static_cast<Sample>(1.0 / 60.0)
                : static_cast<Sample>(0.0);

            mod::VoiceModSources sources{
                .env1Buffer        = envBuffer_.data(),
                .lfo1Buffer        = lfoBuffer_.data(),
                .velocity          = voiceVelocities_[v],
                .modWheel          = modWheel_,
                .pitchWheel        = pitchWheel_,
                .channelAftertouch = channelAftertouch_,
                .polyAftertouch    = polyAt,
                .note              = normNote
            };

            modMatrix_.evaluateVoice(modTable, store, sources, numSamples);

            voiceParams.pan          = modMatrix_.getBlockValue(params::ParamId::Osc1Pan, store.getBaseValue(params::ParamId::Osc1Pan));
            voiceParams.width        = modMatrix_.getBlockValue(params::ParamId::SpatialWidth, store.getBaseValue(params::ParamId::SpatialWidth));
            voiceParams.randomSpread = modMatrix_.getBlockValue(params::ParamId::SpatialRandomPos, store.getBaseValue(params::ParamId::SpatialRandomPos));

            // 1. Forme de base & paramètres scalaires (modulables par bloc)
            const auto shapeIndex = static_cast<std::uint8_t>(
                modMatrix_.getBlockValue(params::ParamId::Osc1Shape, store.getBaseValue(params::ParamId::Osc1Shape)));
            voiceParams.oscShape.type = (shapeIndex < static_cast<std::uint8_t>(dsp::BaseShapeType::Count))
                ? static_cast<dsp::BaseShapeType>(shapeIndex)
                : dsp::BaseShapeType::Saw;
            voiceParams.oscShape.shapeParam = modMatrix_.getBlockValue(params::ParamId::Osc1ShapeParam, store.getBaseValue(params::ParamId::Osc1ShapeParam));
            voiceParams.oscShape.bandLimited = true;
            voiceParams.oscEdgeSlew = modMatrix_.getBlockValue(params::ParamId::Osc1EdgeSlew, store.getBaseValue(params::ParamId::Osc1EdgeSlew));

            // 2. Entrées oscillateur (scalaires par bloc + buffers audio-rate)
            voiceParams.oscInput.pitchSemis      = store.getBaseValue(params::ParamId::Osc1PitchSemis);
            voiceParams.oscInput.pitchModSemis   = modMatrix_.getBuffer(params::ParamId::Osc1PitchSemis);
            voiceParams.oscInput.pitchCents      = modMatrix_.getBlockValue(params::ParamId::Osc1PitchCents, store.getBaseValue(params::ParamId::Osc1PitchCents));
            voiceParams.oscInput.phaseOffset     = store.getBaseValue(params::ParamId::Osc1PhaseOffset);
            voiceParams.oscInput.phaseMod        = modMatrix_.getBuffer(params::ParamId::Osc1PhaseOffset);
            voiceParams.oscInput.phaseStretch    = store.getBaseValue(params::ParamId::Osc1PhaseStretch);
            voiceParams.oscInput.phaseStretchMod = modMatrix_.getBuffer(params::ParamId::Osc1PhaseStretch);
            voiceParams.oscInput.skew            = modMatrix_.getBlockValue(params::ParamId::Osc1Skew, store.getBaseValue(params::ParamId::Osc1Skew));
            voiceParams.oscInput.bend            = store.getBaseValue(params::ParamId::Osc1Bend);
            voiceParams.oscInput.bendMod         = modMatrix_.getBuffer(params::ParamId::Osc1Bend);
            voiceParams.oscInput.fold            = store.getBaseValue(params::ParamId::Osc1Fold);
            voiceParams.oscInput.foldMod         = modMatrix_.getBuffer(params::ParamId::Osc1Fold);
            voiceParams.oscInput.foldOffset      = modMatrix_.getBlockValue(params::ParamId::Osc1FoldOffset, store.getBaseValue(params::ParamId::Osc1FoldOffset));
            voiceParams.oscInput.unisonVoices    = static_cast<std::uint8_t>(std::round(modMatrix_.getBlockValue(params::ParamId::Osc1UnisonVoices, store.getBaseValue(params::ParamId::Osc1UnisonVoices))));
            voiceParams.oscInput.unisonDetune    = modMatrix_.getBlockValue(params::ParamId::Osc1UnisonDetune, store.getBaseValue(params::ParamId::Osc1UnisonDetune));
            voiceParams.oscInput.unisonHarmonize = modMatrix_.getBlockValue(params::ParamId::Osc1UnisonHarmonize, store.getBaseValue(params::ParamId::Osc1UnisonHarmonize));
            voiceParams.oscInput.rectify         = modMatrix_.getBlockValue(params::ParamId::Osc1Rectify, store.getBaseValue(params::ParamId::Osc1Rectify));
            voiceParams.oscInput.level           = modMatrix_.getBlockValue(params::ParamId::Osc1Level, store.getBaseValue(params::ParamId::Osc1Level));


            const auto filterIndex = static_cast<std::uint8_t>(
                modMatrix_.getBlockValue(params::ParamId::Filter1Type, store.getBaseValue(params::ParamId::Filter1Type)));
            voiceParams.filterType = (filterIndex < static_cast<std::uint8_t>(dsp::FilterType::Count))
                ? static_cast<dsp::FilterType>(filterIndex)
                : dsp::FilterType::Morph;
            voiceParams.filterCutoffModHz        = modMatrix_.getBuffer(params::ParamId::Filter1Cutoff);
            voiceParams.filterResonanceMod       = modMatrix_.getBuffer(params::ParamId::Filter1Resonance);
            voiceParams.filterDrive              = modMatrix_.getBlockValue(params::ParamId::Filter1Drive, store.getBaseValue(params::ParamId::Filter1Drive));
            const auto slopeIndex = static_cast<std::uint8_t>(
                modMatrix_.getBlockValue(params::ParamId::Filter1Slope, store.getBaseValue(params::ParamId::Filter1Slope)));
            voiceParams.filterSlope = (slopeIndex < static_cast<std::uint8_t>(dsp::FilterSlope::Count))
                ? static_cast<dsp::FilterSlope>(slopeIndex)
                : dsp::FilterSlope::Slope12dB;

            voices_[v].renderAndAccumulate(voiceParams, alignedOutL, alignedOutR, numSamples);

            if (!ampEnvs_[v].isActive()) {
                voices_[v].kill();
                voiceMidiNotes_[v] = -1;
            }
        }

        const Sample masterGain = store.getBaseValue(params::ParamId::MasterGain);
        applyGain(alignedOutL, masterGain, numSamples);
        applyGain(alignedOutR, masterGain, numSamples);

        const Sample lastPolyAt = (lastMidiNote_ >= 0 && lastMidiNote_ < 128)
            ? notePolyAftertouch_[static_cast<std::size_t>(lastMidiNote_)]
            : static_cast<Sample>(0.0);
        const Sample lastNormNote = static_cast<Sample>(lastMidiNote_ - 60) * static_cast<Sample>(1.0 / 60.0);

        mod::VoiceModSources snapshotSources{
            .env1Buffer        = envBuffer_.data(),
            .lfo1Buffer        = lfoBuffer_.data(),
            .velocity          = lastNoteVelocity_,
            .modWheel          = modWheel_,
            .pitchWheel        = pitchWheel_,
            .channelAftertouch = channelAftertouch_,
            .polyAftertouch    = lastPolyAt,
            .note              = lastNormNote
        };

        publishSnapshots(store, modTable, snapshotSources, snapshotChannel, alignedOutL, numSamples);
    }

    void processBlock(const params::ParameterStore& store,
                      params::SnapshotChannel& snapshotChannel,
                      Sample* alignedOutL,
                      Sample* alignedOutR,
                      std::size_t numSamples) noexcept {
        static const mod::ModulationRoutingTable kEmptyTable{};
        processBlock(store, kEmptyTable, mod::TransportInfo{}, snapshotChannel, alignedOutL, alignedOutR, numSamples);
    }

private:
    static mod::DahdsrParams readEnvParams(const params::ParameterStore& store,
                                           const mod::ModulationMatrix& matrix) noexcept {
        auto getVal = [&](params::ParamId id) noexcept -> float {
            return matrix.getBlockValue(id, store.getBaseValue(id));
        };

        return mod::DahdsrParams{
            .delaySec     = static_cast<Sample>(0.0),
            .attackSec    = getVal(params::ParamId::Env1Attack),
            .holdSec      = getVal(params::ParamId::Env1Hold),
            .decaySec     = getVal(params::ParamId::Env1Decay),
            .sustainLevel = getVal(params::ParamId::Env1Sustain),
            .releaseSec   = getVal(params::ParamId::Env1Release),
            .curve        = static_cast<Sample>(0.0)
        };
    }

    static mod::AdvancedLfoParams readAdvancedLfoParams(const params::ParameterStore& store,
                                                        const mod::ModulationMatrix& matrix) noexcept {
        auto getVal = [&](params::ParamId id) noexcept -> float {
            return matrix.getBlockValue(id, store.getBaseValue(id));
        };

        mod::AdvancedLfoParams p{};

        const auto catIdx = static_cast<std::uint8_t>(getVal(params::ParamId::Lfo1Category));
        p.category = (catIdx <= 4) ? static_cast<mod::LfoShapeCategory>(catIdx) : mod::LfoShapeCategory::DeterministicWave;

        const auto shapeIndex = static_cast<std::uint8_t>(getVal(params::ParamId::Lfo1Shape));
        p.shapeChain.base.type = (shapeIndex < static_cast<std::uint8_t>(dsp::BaseShapeType::Count))
            ? static_cast<dsp::BaseShapeType>(shapeIndex)
            : dsp::BaseShapeType::Sine;
        p.shapeChain.base.shapeParam = getVal(params::ParamId::Lfo1ShapeParam);
        p.shapeChain.edgeSlewPreviewAmount = getVal(params::ParamId::Lfo1EdgeSlew);

        const float phaseOffset  = getVal(params::ParamId::Lfo1PhaseOffset);
        const float phaseStretch = getVal(params::ParamId::Lfo1PhaseStretch);
        const float skew         = getVal(params::ParamId::Lfo1Skew);
        const float bend         = getVal(params::ParamId::Lfo1Bend);
        const float fold         = getVal(params::ParamId::Lfo1Fold);
        const float foldOffset   = getVal(params::ParamId::Lfo1FoldOffset);
        const float rectify      = getVal(params::ParamId::Lfo1Rectify);
        const float amplitude    = getVal(params::ParamId::Lfo1Depth);

        p.shapeChain.processors[0] = { dsp::ShapeProcessorType::PhaseOffset,  phaseOffset != 0.0f,           phaseOffset,  0.0f };
        p.shapeChain.processors[1] = { dsp::ShapeProcessorType::PhaseStretch, phaseStretch != 1.0f,          phaseStretch, 0.0f };
        p.shapeChain.processors[2] = { dsp::ShapeProcessorType::Skew,         std::abs(skew - 0.5f) > 1e-4f, skew,         0.0f };
        p.shapeChain.processors[3] = { dsp::ShapeProcessorType::Bend,         bend != 0.0f,                  bend,         0.0f };
        p.shapeChain.processors[4] = { dsp::ShapeProcessorType::Fold,         fold > 1.001f || std::abs(foldOffset) > 1e-4f,                 fold,         foldOffset };
        p.shapeChain.processors[5] = { dsp::ShapeProcessorType::Rectify,      rectify > 1e-4f,               rectify,      0.0f };

        const auto trigIdx = static_cast<std::uint8_t>(getVal(params::ParamId::Lfo1TriggerMode));
        p.triggerMode = (trigIdx < static_cast<std::uint8_t>(mod::LfoTriggerMode::Count))
            ? static_cast<mod::LfoTriggerMode>(trigIdx) : mod::LfoTriggerMode::Retrigger;

        const auto rateModeIdx = static_cast<std::uint8_t>(getVal(params::ParamId::Lfo1RateMode));
        p.rateMode = (rateModeIdx < static_cast<std::uint8_t>(mod::LfoRateMode::Count))
            ? static_cast<mod::LfoRateMode>(rateModeIdx) : mod::LfoRateMode::FrequencyHz;

        p.rateHz        = getVal(params::ParamId::Lfo1Rate);
        p.periodSeconds = getVal(params::ParamId::Lfo1PeriodSec);

        const auto divIdx = static_cast<std::uint8_t>(getVal(params::ParamId::Lfo1Division));
        p.division = (divIdx < static_cast<std::uint8_t>(mod::LfoTempoDivision::Count))
            ? static_cast<mod::LfoTempoDivision>(divIdx) : mod::LfoTempoDivision::Quarter;

        const auto modIdx = static_cast<std::uint8_t>(getVal(params::ParamId::Lfo1Modifier));
        p.modifier = (modIdx < static_cast<std::uint8_t>(mod::LfoTempoModifier::Count))
            ? static_cast<mod::LfoTempoModifier>(modIdx) : mod::LfoTempoModifier::Straight;

        p.fadeInSeconds = getVal(params::ParamId::Lfo1FadeIn);
        p.outputSlewMs  = getVal(params::ParamId::Lfo1OutputSlew);
        p.bipolar       = getVal(params::ParamId::Lfo1Bipolar) >= 0.5f;
        p.oneShot       = getVal(params::ParamId::Lfo1OneShot) >= 0.5f;
        p.amplitude     = amplitude;
        
        return p;
    }

    std::size_t allocatePolyVoice(int midiNote) noexcept {
        for (std::size_t i = 0; i < kMaxPolyphony; ++i) {
            if (voices_[i].isActive() && voiceMidiNotes_[i] == midiNote) {
                return i;
            }
        }
        for (std::size_t i = 0; i < kMaxPolyphony; ++i) {
            if (!voices_[i].isActive()) {
                return i;
            }
        }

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
                          const mod::ModulationRoutingTable& modTable,
                          const mod::VoiceModSources& lastSources,
                          params::SnapshotChannel& channel,
                          const Sample* outL,
                          std::size_t numSamples) const noexcept {
        auto& snap = channel.writeBuffer();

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

        const std::size_t lastSampleIdx = (numSamples > 0) ? (numSamples - 1) : 0;

        std::size_t newestVoice = 0;
        std::uint64_t maxAge = 0;
        bool anyVoiceActive = false;

        for (std::size_t v = 0; v < kMaxPolyphony; ++v) {
            if (voices_[v].isActive() && ampEnvs_[v].isActive()) {
                if (!anyVoiceActive || voiceAges_[v] >= maxAge) {
                    maxAge = voiceAges_[v];
                    newestVoice = v;
                    anyVoiceActive = true;
                }
            }
        }

        if (anyVoiceActive) {
            snap.modulation.env1Phase = static_cast<Sample>(ampEnvs_[newestVoice].stage());
            snap.modulation.env1Value = ampEnvs_[newestVoice].currentValue();
        } else {
            snap.modulation.env1Phase = static_cast<Sample>(0.0);
            snap.modulation.env1Value = static_cast<Sample>(0.0);
        }
        modMatrix_.computeSnapshotValues(modTable, store, lastSources, lastSampleIdx, snap.modulation.modulatedValues);
        snap.modulation.lfo1Phase = globalLfo1_.currentPhase();
        snap.modulation.lfo1Value = globalLfo1_.currentValue();

        const auto filterIdx = static_cast<std::uint8_t>(store.getBaseValue(params::ParamId::Filter1Type));
        const auto filterType = (filterIdx < static_cast<std::uint8_t>(dsp::FilterType::Count))
            ? static_cast<dsp::FilterType>(filterIdx)
            : dsp::FilterType::Morph;
        const Sample modCutoff = snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::Filter1Cutoff)];
        const Sample modRes = snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::Filter1Resonance)];

        snap.filter.modulatedCutoffHz = modCutoff;
        snap.filter.modulatedResonance = modRes;
        dsp::SvfFilter::evaluateMagnitudeResponse(filterType, modCutoff, modRes, sampleRate_, snap.filter.magnitudeResponse);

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
    std::array<Sample, kMaxPolyphony> voiceVelocities_{};
    std::array<std::uint64_t, kMaxPolyphony> voiceAges_{};
    std::uint64_t ageCounter_{ 0 };

    mod::AdvancedLfo globalLfo1_{};
    mod::ModulationMatrix modMatrix_{};
    Sample modWheel_{ static_cast<Sample>(0.0) };
    Sample lastNoteVelocity_{ static_cast<Sample>(1.0) };   

    std::array<int, 32> heldNotes_{};
    std::size_t heldNotesCount_{ 0 };

    Sample pitchWheel_{ static_cast<Sample>(0.0) };
    Sample channelAftertouch_{ static_cast<Sample>(0.0) };
    std::array<Sample, 128> notePolyAftertouch_{};
    int lastMidiNote_{ 60 };

};

} // namespace shield::audio
