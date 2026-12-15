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
            for (std::size_t p = 0; p < mod::kNumPolyLfos; ++p) {
                polyLfos_[i][p].prepare(sampleRate_, 0x2F05EEDULL + static_cast<std::uint64_t>(i * 2 + p) * 3571ULL);
            }
            voiceAges_[i] = 0;
            voiceMidiNotes_[i] = -1;
            voiceVelocities_[i] = static_cast<Sample>(1.0);
        }

        for (std::size_t m = 0; m < mod::kNumMonoLfos; ++m) {
            globalLfos_[m].prepare(sampleRate_, 0x1F05EEDULL + static_cast<std::uint64_t>(m) * 7919ULL);
        }

        modMatrix_.prepare(kMaxBlockSize);
        ageCounter_ = 0;
        heldNotesCount_ = 0;
    }

    void reset() noexcept {
        for (std::size_t i = 0; i < kMaxPolyphony; ++i) {
            voices_[i].reset();
            ampEnvs_[i].reset();
            for (std::size_t p = 0; p < mod::kNumPolyLfos; ++p) {
                polyLfos_[i][p].reset();
            }
            voiceAges_[i] = 0;
            voiceMidiNotes_[i] = -1;
            voiceVelocities_[i] = static_cast<Sample>(1.0);
        }
        for (std::size_t m = 0; m < mod::kNumMonoLfos; ++m) {
            globalLfos_[m].reset();
        }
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
        lastMidiNote_ = midiNote;
        if (vel <= static_cast<Sample>(0.0)) {
            noteOff(midiNote);
            return;
        }

        const mod::DahdsrParams envParams = readEnvParams(store, modMatrix_);

        auto triggerLfosForVoice = [&](std::size_t vIdx) noexcept {
            for (std::size_t m = 0; m < mod::kNumMonoLfos; ++m) {
                globalLfos_[m].noteOn(readLfoParamsByIndex(store, modMatrix_, m));
            }
            for (std::size_t p = 0; p < mod::kNumPolyLfos; ++p) {
                polyLfos_[vIdx][p].noteOn(readLfoParamsByIndex(store, modMatrix_, mod::kNumMonoLfos + p));
            }
        };

        if (voiceMode_ == VoiceMode::Mono || voiceMode_ == VoiceMode::Legato) {
            pushHeldNote(midiNote);
            const bool isLegatoTransition = (voiceMode_ == VoiceMode::Legato) && voices_[0].isActive() && (heldNotesCount_ > 1);

            voices_[0].noteOn(static_cast<Sample>(midiNote), vel, !isLegatoTransition);
            ampEnvs_[0].noteOn(envParams, !isLegatoTransition);
            voiceMidiNotes_[0] = midiNote;
            voiceVelocities_[0] = vel;
            voiceAges_[0] = ++ageCounter_;

            if (!isLegatoTransition) {
                triggerLfosForVoice(0);
            }
            return;
        }

        const std::size_t voiceIdx = allocatePolyVoice(midiNote);
        voices_[voiceIdx].noteOn(static_cast<Sample>(midiNote), vel, true);
        ampEnvs_[voiceIdx].noteOn(envParams, true);
        voiceMidiNotes_[voiceIdx] = midiNote;
        voiceVelocities_[voiceIdx] = vel;
        voiceAges_[voiceIdx] = ++ageCounter_;
        triggerLfosForVoice(voiceIdx);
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

        const auto modeIdx = static_cast<int>(std::round(store.getBaseValue(params::ParamId::VoiceMode)));
        if (modeIdx >= 0 && modeIdx <= 2) {
            setVoiceMode(static_cast<VoiceMode>(modeIdx));
        }

        clearAlignedBuffer(alignedOutL, numSamples);
        clearAlignedBuffer(alignedOutR, numSamples);

        dsp::VoiceBlockParams voiceParams{};
        voiceParams.filterCutoffHz  = store.getBaseValue(params::ParamId::Filter1Cutoff);
        voiceParams.filterResonance = store.getBaseValue(params::ParamId::Filter1Resonance);
        voiceParams.filterMorph     = store.getBaseValue(params::ParamId::Filter1Morph);
        voiceParams.filterMorphMod  = modMatrix_.getBuffer(params::ParamId::Filter1Morph);
        voiceParams.filterKeyTrack  = modMatrix_.getBlockValue(params::ParamId::Filter1KeyTrack, store.getBaseValue(params::ParamId::Filter1KeyTrack));

        clearAlignedBuffer(envBuffer_.data(), numSamples);

        std::array<const Sample*, mod::kTotalLfos> lfoPtrs{};
        for (std::size_t k = 0; k < mod::kTotalLfos; ++k) {
            lfoPtrs[k] = lfoBuffers_[k].data();
        }

        mod::VoiceModSources globalSources{};
        globalSources.env1Buffer        = envBuffer_.data();
        globalSources.lfoBuffers        = lfoPtrs;
        globalSources.velocity          = lastNoteVelocity_;
        globalSources.modWheel          = modWheel_;
        globalSources.pitchWheel        = pitchWheel_;
        globalSources.channelAftertouch = channelAftertouch_;
        globalSources.polyAftertouch    = notePolyAftertouch_[static_cast<std::size_t>(lastMidiNote_ & 0x7F)];
        globalSources.note              = static_cast<Sample>(lastMidiNote_ - 60) * static_cast<Sample>(1.0 / 60.0);
        modMatrix_.evaluateVoice(modTable, store, globalSources, numSamples);

        const mod::DahdsrParams envParams = readEnvParams(store, modMatrix_);

        // Évalue les 6 LFO monophoniques (LFO 1 toujours évalué pour l'UI, les autres seulement si actifs)
        std::array<bool, mod::kNumPolyLfos> polyLfoActive{};
        for (std::size_t p = 0; p < mod::kNumPolyLfos; ++p) {
            polyLfoActive[p] = modTable.isSourceActive(mod::lfoSourceFromIndex(mod::kNumMonoLfos + p));
            if (!polyLfoActive[p]) {
                clearAlignedBuffer(lfoBuffers_[mod::kNumMonoLfos + p].data(), numSamples);
            }
        }

        for (std::size_t m = 0; m < mod::kNumMonoLfos; ++m) {
            if (m == 0 || modTable.isSourceActive(mod::lfoSourceFromIndex(m))) {
                globalLfos_[m].fillBuffer(readLfoParamsByIndex(store, modMatrix_, m), transport, lfoBuffers_[m].data(), numSamples);
            } else {
                clearAlignedBuffer(lfoBuffers_[m].data(), numSamples);
            }
        }

        for (std::size_t v = 0; v < kMaxPolyphony; ++v) {
            if (!voices_[v].isActive()) {
                continue;
            }

            ampEnvs_[v].fillBuffer(envParams, envBuffer_.data(), numSamples);
            voiceParams.ampEnvelopeBuffer = envBuffer_.data();

            for (std::size_t p = 0; p < mod::kNumPolyLfos; ++p) {
                if (polyLfoActive[p]) {
                    const std::size_t lfoIdx = mod::kNumMonoLfos + p;
                    polyLfos_[v][p].fillBuffer(readLfoParamsByIndex(store, modMatrix_, lfoIdx), transport, lfoBuffers_[lfoIdx].data(), numSamples);
                }
            }

            const int noteNum = voiceMidiNotes_[v];
            const Sample polyAt = (noteNum >= 0 && noteNum < 128)
                ? notePolyAftertouch_[static_cast<std::size_t>(noteNum)]
                : static_cast<Sample>(0.0);
            const Sample normNote = (noteNum >= 0)
                ? static_cast<Sample>(noteNum - 60) * static_cast<Sample>(1.0 / 60.0)
                : static_cast<Sample>(0.0);

            mod::VoiceModSources sources{
                .env1Buffer        = envBuffer_.data(),
                .lfoBuffers        = lfoPtrs,
                .velocity          = voiceVelocities_[v],
                .modWheel          = modWheel_,
                .pitchWheel        = pitchWheel_,
                .channelAftertouch = channelAftertouch_,
                .polyAftertouch    = polyAt,
                .note              = normNote
            };

            modMatrix_.evaluateVoice(modTable, store, sources, numSamples);

            voiceParams.width        = modMatrix_.getBlockValue(params::ParamId::SpatialWidth, store.getBaseValue(params::ParamId::SpatialWidth));
            voiceParams.randomSpread = modMatrix_.getBlockValue(params::ParamId::SpatialRandomPos, store.getBaseValue(params::ParamId::SpatialRandomPos));

            const auto osc1 = readOscillatorParams(
                store, modMatrix_,
                params::ParamId::Osc1Shape, params::ParamId::Osc1ShapeParam, params::ParamId::Osc1EdgeSlew,
                params::ParamId::Osc1PitchSemis, params::ParamId::Osc1PitchCents,
                params::ParamId::Osc1PhaseOffset, params::ParamId::Osc1PhaseStretch,
                params::ParamId::Osc1Skew, params::ParamId::Osc1Bend,
                params::ParamId::Osc1Fold, params::ParamId::Osc1FoldOffset,
                params::ParamId::Osc1UnisonVoices, params::ParamId::Osc1UnisonDetune, params::ParamId::Osc1UnisonHarmonize,
                params::ParamId::Osc1Rectify, params::ParamId::Osc1Level, params::ParamId::Osc1Pan);

            voiceParams.oscShape    = osc1.shape;
            voiceParams.oscEdgeSlew = osc1.edgeSlew;
            voiceParams.oscInput    = osc1.input;
            voiceParams.pan         = osc1.pan;

            const auto osc2 = readOscillatorParams(
                store, modMatrix_,
                params::ParamId::Osc2Shape, params::ParamId::Osc2ShapeParam, params::ParamId::Osc2EdgeSlew,
                params::ParamId::Osc2PitchSemis, params::ParamId::Osc2PitchCents,
                params::ParamId::Osc2PhaseOffset, params::ParamId::Osc2PhaseStretch,
                params::ParamId::Osc2Skew, params::ParamId::Osc2Bend,
                params::ParamId::Osc2Fold, params::ParamId::Osc2FoldOffset,
                params::ParamId::Osc2UnisonVoices, params::ParamId::Osc2UnisonDetune, params::ParamId::Osc2UnisonHarmonize,
                params::ParamId::Osc2Rectify, params::ParamId::Osc2Level, params::ParamId::Osc2Pan);

            voiceParams.osc2Shape    = osc2.shape;
            voiceParams.osc2EdgeSlew = osc2.edgeSlew;
            voiceParams.osc2Input    = osc2.input;
            voiceParams.osc2Pan      = osc2.pan;

            const auto sub = readOscillatorParams(
                store, modMatrix_,
                params::ParamId::SubShape, params::ParamId::SubShapeParam, params::ParamId::SubEdgeSlew,
                params::ParamId::SubOctaveDown, params::ParamId::SubOctaveDown,
                params::ParamId::SubPhaseOffset, params::ParamId::SubPhaseStretch,
                params::ParamId::SubSkew, params::ParamId::SubBend,
                params::ParamId::SubFold, params::ParamId::SubFoldOffset,
                params::ParamId::SubUnisonVoices, params::ParamId::SubUnisonDetune, params::ParamId::SubUnisonHarmonize,
                params::ParamId::SubRectify, params::ParamId::SubLevel, params::ParamId::SubPan);

            const bool octDown = modMatrix_.getBlockValue(params::ParamId::SubOctaveDown, store.getBaseValue(params::ParamId::SubOctaveDown)) >= 0.5f;
            voiceParams.subShape            = sub.shape;
            voiceParams.subEdgeSlew         = sub.edgeSlew;
            voiceParams.subInput            = sub.input;
            voiceParams.subInput.pitchSemis = octDown ? static_cast<Sample>(-24.0) : static_cast<Sample>(-12.0);
            voiceParams.subInput.pitchCents = static_cast<Sample>(0.0);
            voiceParams.subInput.pitchModSemis = nullptr;
            voiceParams.subPan              = sub.pan;

            const auto noiseColorIdx = static_cast<std::uint8_t>(
                modMatrix_.getBlockValue(params::ParamId::NoiseColor, store.getBaseValue(params::ParamId::NoiseColor)));
            voiceParams.noise.color = (noiseColorIdx < static_cast<std::uint8_t>(dsp::NoiseColorType::Count))
                ? static_cast<dsp::NoiseColorType>(noiseColorIdx) : dsp::NoiseColorType::White;
            voiceParams.noise.rateHz    = modMatrix_.getBlockValue(params::ParamId::NoiseRate, store.getBaseValue(params::ParamId::NoiseRate));
            voiceParams.noise.density   = modMatrix_.getBlockValue(params::ParamId::NoiseDensity, store.getBaseValue(params::ParamId::NoiseDensity));
            voiceParams.noise.resonance = modMatrix_.getBlockValue(params::ParamId::NoiseResonance, store.getBaseValue(params::ParamId::NoiseResonance));
            voiceParams.noise.drive     = modMatrix_.getBlockValue(params::ParamId::NoiseDrive, store.getBaseValue(params::ParamId::NoiseDrive));
            voiceParams.noise.level     = modMatrix_.getBlockValue(params::ParamId::NoiseLevel, store.getBaseValue(params::ParamId::NoiseLevel));
            voiceParams.noise.pan       = modMatrix_.getBlockValue(params::ParamId::NoisePan, store.getBaseValue(params::ParamId::NoisePan));

            const auto filterIndex = static_cast<std::uint8_t>(
                modMatrix_.getBlockValue(params::ParamId::Filter1Type, store.getBaseValue(params::ParamId::Filter1Type)));
            voiceParams.filterType = (filterIndex < static_cast<std::uint8_t>(dsp::FilterType::Count))
                ? static_cast<dsp::FilterType>(filterIndex) : dsp::FilterType::Morph;
            voiceParams.filterCutoffModHz  = modMatrix_.getBuffer(params::ParamId::Filter1Cutoff);
            voiceParams.filterResonanceMod = modMatrix_.getBuffer(params::ParamId::Filter1Resonance);
            voiceParams.filterDrive        = modMatrix_.getBlockValue(params::ParamId::Filter1Drive, store.getBaseValue(params::ParamId::Filter1Drive));
            const auto slopeIndex = static_cast<std::uint8_t>(
                modMatrix_.getBlockValue(params::ParamId::Filter1Slope, store.getBaseValue(params::ParamId::Filter1Slope)));
            voiceParams.filterSlope = (slopeIndex < static_cast<std::uint8_t>(dsp::FilterSlope::Count))
                ? static_cast<dsp::FilterSlope>(slopeIndex) : dsp::FilterSlope::Slope12dB;

            voices_[v].renderAndAccumulate(voiceParams, alignedOutL, alignedOutR, numSamples);

            if (!ampEnvs_[v].isActive()) {
                voices_[v].kill();
                voiceMidiNotes_[v] = -1;
            }
        }

        const Sample masterGain = modMatrix_.getBlockValue(params::ParamId::MasterGain, store.getBaseValue(params::ParamId::MasterGain));
        applyGain(alignedOutL, masterGain, numSamples);
        applyGain(alignedOutR, masterGain, numSamples);

        const Sample lastPolyAt = (lastMidiNote_ >= 0 && lastMidiNote_ < 128)
            ? notePolyAftertouch_[static_cast<std::size_t>(lastMidiNote_)]
            : static_cast<Sample>(0.0);
        const Sample lastNormNote = static_cast<Sample>(lastMidiNote_ - 60) * static_cast<Sample>(1.0 / 60.0);

        mod::VoiceModSources snapshotSources{
            .env1Buffer        = envBuffer_.data(),
            .lfoBuffers        = lfoPtrs,
            .velocity          = lastNoteVelocity_,
            .modWheel          = modWheel_,
            .pitchWheel        = pitchWheel_,
            .channelAftertouch = channelAftertouch_,
            .polyAftertouch    = lastPolyAt,
            .note              = lastNormNote
        };

        publishSnapshots(store, modTable, snapshotSources, snapshotChannel, alignedOutL, alignedOutR, numSamples);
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

    static mod::AdvancedLfoParams readLfoParamsByIndex(const params::ParameterStore& store,
                                                       const mod::ModulationMatrix& modMatrix,
                                                       std::size_t idx) noexcept {
        using params::LfoField;
        using params::lfoParamId;
        auto val = [&](LfoField f) noexcept {
            const auto id = lfoParamId(idx, f);
            return modMatrix.getBlockValue(id, store.getBaseValue(id));
        };

        mod::AdvancedLfoParams p{};
        const auto catIdx = static_cast<std::uint8_t>(val(LfoField::Category));
        p.category = (catIdx <= static_cast<std::uint8_t>(mod::LfoShapeCategory::RandomWalk))
            ? static_cast<mod::LfoShapeCategory>(catIdx) : mod::LfoShapeCategory::DeterministicWave;

        p.shapeChain.base.type = static_cast<dsp::BaseShapeType>(static_cast<int>(val(LfoField::Shape)));
        p.shapeChain.base.shapeParam = val(LfoField::ShapeParam);
        p.shapeChain.base.bandLimited = false;
        p.shapeChain.edgeSlewTimeSeconds = val(LfoField::EdgeSlew) * static_cast<Sample>(0.02);

        const Sample phaseOfs = val(LfoField::PhaseOffset);
        const Sample stretch  = val(LfoField::PhaseStretch);
        const Sample skew     = val(LfoField::Skew);
        const Sample bend     = val(LfoField::Bend);
        const Sample fold     = val(LfoField::Fold);
        const Sample foldOfs  = val(LfoField::FoldOffset);
        const Sample rectify  = val(LfoField::Rectify);

        p.shapeChain.processors[0] = { dsp::ShapeProcessorType::PhaseOffset,  std::abs(phaseOfs) > 1e-4f, phaseOfs, 0.0f };
        p.shapeChain.processors[1] = { dsp::ShapeProcessorType::PhaseStretch, std::abs(stretch - 1.0f) > 1e-4f, stretch, 0.0f };
        p.shapeChain.processors[2] = { dsp::ShapeProcessorType::Skew,         std::abs(skew - 0.5f) > 1e-4f, skew, 0.0f };
        p.shapeChain.processors[3] = { dsp::ShapeProcessorType::Bend,         std::abs(bend) > 1e-4f, bend, 0.0f };
        p.shapeChain.processors[4] = { dsp::ShapeProcessorType::Fold,         fold > 1.001f || std::abs(foldOfs) > 1e-4f, fold, foldOfs };
        p.shapeChain.processors[5] = { dsp::ShapeProcessorType::Rectify,      rectify > 1e-4f, rectify, 0.0f };

        p.triggerMode   = static_cast<mod::LfoTriggerMode>(static_cast<int>(val(LfoField::TriggerMode)));
        p.rateMode      = static_cast<mod::LfoRateMode>(static_cast<int>(val(LfoField::RateMode)));
        p.rateHz        = val(LfoField::Rate);
        p.periodSeconds = val(LfoField::PeriodSec);
        p.division      = static_cast<mod::LfoTempoDivision>(static_cast<int>(val(LfoField::Division)));
        p.modifier      = static_cast<mod::LfoTempoModifier>(static_cast<int>(val(LfoField::Modifier)));
        p.fadeInSeconds = val(LfoField::FadeIn);
        p.outputSlewMs  = val(LfoField::OutputSlew);
        p.amplitude     = val(LfoField::Depth);
        p.bipolar       = (val(LfoField::Bipolar) >= 0.5f);
        p.oneShot       = (val(LfoField::OneShot) >= 0.5f);
        return p;
    }

    struct OscReadResult {
        dsp::BaseShapeParams shape{};
        Sample edgeSlew{ static_cast<Sample>(0.0) };
        dsp::OscillatorBlockInput input{};
        Sample pan{ static_cast<Sample>(0.0) };
    };

    static OscReadResult readOscillatorParams(const params::ParameterStore& store,
                                              const mod::ModulationMatrix& matrix,
                                              params::ParamId shapeId,
                                              params::ParamId shapeParamId,
                                              params::ParamId edgeSlewId,
                                              params::ParamId pitchSemisId,
                                              params::ParamId pitchCentsId,
                                              params::ParamId phaseOffsetId,
                                              params::ParamId phaseStretchId,
                                              params::ParamId skewId,
                                              params::ParamId bendId,
                                              params::ParamId foldId,
                                              params::ParamId foldOffsetId,
                                              params::ParamId unisonVoicesId,
                                              params::ParamId unisonDetuneId,
                                              params::ParamId unisonHarmId,
                                              params::ParamId rectifyId,
                                              params::ParamId levelId,
                                              params::ParamId panId) noexcept {
        OscReadResult res{};

        const auto shapeIdx = static_cast<std::uint8_t>(
            matrix.getBlockValue(shapeId, store.getBaseValue(shapeId)));
        res.shape.type = (shapeIdx < static_cast<std::uint8_t>(dsp::BaseShapeType::Count))
            ? static_cast<dsp::BaseShapeType>(shapeIdx)
            : dsp::BaseShapeType::Saw;
        res.shape.shapeParam  = matrix.getBlockValue(shapeParamId, store.getBaseValue(shapeParamId));
        res.shape.bandLimited = true;
        res.edgeSlew          = matrix.getBlockValue(edgeSlewId, store.getBaseValue(edgeSlewId));

        res.input.pitchSemis      = store.getBaseValue(pitchSemisId);
        res.input.pitchModSemis   = matrix.getBuffer(pitchSemisId);
        res.input.pitchCents      = matrix.getBlockValue(pitchCentsId, store.getBaseValue(pitchCentsId));
        res.input.phaseOffset     = store.getBaseValue(phaseOffsetId);
        res.input.phaseMod        = matrix.getBuffer(phaseOffsetId);
        res.input.phaseStretch    = store.getBaseValue(phaseStretchId);
        res.input.phaseStretchMod = matrix.getBuffer(phaseStretchId);
        res.input.skew            = matrix.getBlockValue(skewId, store.getBaseValue(skewId));
        res.input.bend            = store.getBaseValue(bendId);
        res.input.bendMod         = matrix.getBuffer(bendId);
        res.input.fold            = store.getBaseValue(foldId);
        res.input.foldMod         = matrix.getBuffer(foldId);
        res.input.foldOffset      = matrix.getBlockValue(foldOffsetId, store.getBaseValue(foldOffsetId));
        res.input.unisonVoices    = static_cast<std::uint8_t>(std::round(
            matrix.getBlockValue(unisonVoicesId, store.getBaseValue(unisonVoicesId))));
        res.input.unisonDetune    = matrix.getBlockValue(unisonDetuneId, store.getBaseValue(unisonDetuneId));
        res.input.unisonHarmonize = matrix.getBlockValue(unisonHarmId, store.getBaseValue(unisonHarmId));
        res.input.rectify         = matrix.getBlockValue(rectifyId, store.getBaseValue(rectifyId));
        res.input.level           = matrix.getBlockValue(levelId, store.getBaseValue(levelId));
        res.pan                   = matrix.getBlockValue(panId, store.getBaseValue(panId));

        return res;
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
                          const Sample* alignedOutL,
                          const Sample* alignedOutR,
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
        for (std::size_t m = 0; m < mod::kNumMonoLfos; ++m) {
            snap.modulation.lfoPhase[m] = globalLfos_[m].currentPhase();
            snap.modulation.lfoValue[m] = globalLfos_[m].currentValue();
        }
        const std::size_t refVoice = anyVoiceActive ? newestVoice : 0;
        for (std::size_t p = 0; p < mod::kNumPolyLfos; ++p) {
            snap.modulation.lfoPhase[mod::kNumMonoLfos + p] = polyLfos_[refVoice][p].currentPhase();
            snap.modulation.lfoValue[mod::kNumMonoLfos + p] = polyLfos_[refVoice][p].currentValue();
        }

        const auto filterIdx = static_cast<std::uint8_t>(store.getBaseValue(params::ParamId::Filter1Type));
        const auto filterType = (filterIdx < static_cast<std::uint8_t>(dsp::FilterType::Count))
            ? static_cast<dsp::FilterType>(filterIdx)
            : dsp::FilterType::Morph;
        const Sample modCutoff = snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::Filter1Cutoff)];
        const Sample modRes = snap.modulation.modulatedValues[static_cast<std::size_t>(params::ParamId::Filter1Resonance)];

        snap.filter.modulatedCutoffHz = modCutoff;
        snap.filter.modulatedResonance = modRes;
        dsp::SvfFilter::evaluateMagnitudeResponse(filterType, modCutoff, modRes, sampleRate_, snap.filter.magnitudeResponse);

        Sample peakL = static_cast<Sample>(0.0);
        Sample peakR = static_cast<Sample>(0.0);
        for (std::size_t i = 0; i < numSamples; ++i) {
            peakL = std::max(peakL, std::abs(alignedOutL[i]));
            peakR = std::max(peakR, std::abs(alignedOutR[i]));
        }
        snap.waveform.peakL = peakL;
        snap.waveform.peakR = peakR;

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

    std::array<mod::AdvancedLfo, mod::kNumMonoLfos> globalLfos_{};
    std::array<std::array<mod::AdvancedLfo, mod::kNumPolyLfos>, kMaxPolyphony> polyLfos_{};

    alignas(simd::kAlignment) std::array<std::array<Sample, kMaxBlockSize>, mod::kTotalLfos> lfoBuffers_{};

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
