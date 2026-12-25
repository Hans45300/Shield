#pragma once

#include "common/Simd.h"
#include "common/Types.h"
#include "dsp/filters/SvfFilter.h"
#include "dsp/effects/MasterEffectsRack.h"
#include "dsp/oscillators/NoiseEngine.h"
#include "dsp/oscillators/Oscillator.h"
#include "dsp/voices/StereoVoice.h"
#include "modulation/AdvancedLfo.h"
#include "modulation/DahdsrEnvelope.h"
#include "modulation/ModulationMatrix.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
namespace shield::audio {

class AudioParameterReader {
public:
    static constexpr Sample kFilterEnvelopeOctaves = mod::kFilterEnvelopeOctaves;

    static mod::DahdsrParams readEnvParamsByIndex(const params::ParameterStore& store,
                                                  const mod::ModulationMatrix& matrix,
                                                  std::size_t envIdx) noexcept {
        using params::EnvField;
        using params::envParamId;
        auto getVal = [&](EnvField f) noexcept -> Sample {
            const auto id = envParamId(envIdx, f);
            return matrix.getBlockValue(id, store.getBaseValue(id));
        };

        return mod::DahdsrParams{
            .delaySec     = (envIdx == 0) ? static_cast<Sample>(0.0) : getVal(EnvField::Delay),
            .attackSec    = getVal(EnvField::Attack),
            .holdSec      = getVal(EnvField::Hold),
            .decaySec     = getVal(EnvField::Decay),
            .sustainLevel = getVal(EnvField::Sustain),
            .releaseSec   = getVal(EnvField::Release),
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
    static dsp::VoiceBlockParams buildVoiceBlockParams(const params::ParameterStore& store,
                                                       const mod::ModulationMatrix& matrix,
                                                       const Sample* ampEnvBuffer,
                                                       const Sample* env2Buffer,
                                                       std::size_t numSamples,
                                                       Sample* scratchCutoffBuf) noexcept {
        using params::ParamId;
        dsp::VoiceBlockParams vp{};
        vp.ampEnvelopeBuffer = ampEnvBuffer;

        vp.width        = matrix.getBlockValue(ParamId::SpatialWidth, store.getBaseValue(ParamId::SpatialWidth));
        vp.randomSpread = matrix.getBlockValue(ParamId::SpatialRandomPos, store.getBaseValue(ParamId::SpatialRandomPos));

        const auto osc1 = readOsc(store, matrix,
            ParamId::Osc1Shape, ParamId::Osc1ShapeParam, ParamId::Osc1EdgeSlew,
            ParamId::Osc1PitchSemis, ParamId::Osc1PitchCents,
            ParamId::Osc1PhaseOffset, ParamId::Osc1PhaseStretch,
            ParamId::Osc1Skew, ParamId::Osc1Bend, ParamId::Osc1Fold, ParamId::Osc1FoldOffset,
            ParamId::Osc1UnisonVoices, ParamId::Osc1UnisonDetune, ParamId::Osc1UnisonHarmonize,
            ParamId::Osc1UnisonSpread, ParamId::Osc1Rectify, ParamId::Osc1Level, ParamId::Osc1Pan);
        vp.oscShape = osc1.shape; vp.oscEdgeSlew = osc1.edgeSlew; vp.oscInput = osc1.input; vp.pan = osc1.pan;
        vp.oscPitchCentsMod = matrix.getBuffer(ParamId::Osc1PitchCents);
        vp.osc1Drift = matrix.getBlockValue(ParamId::Osc1Drift, store.getBaseValue(ParamId::Osc1Drift));

        const auto osc2 = readOsc(store, matrix,
            ParamId::Osc2Shape, ParamId::Osc2ShapeParam, ParamId::Osc2EdgeSlew,
            ParamId::Osc2PitchSemis, ParamId::Osc2PitchCents,
            ParamId::Osc2PhaseOffset, ParamId::Osc2PhaseStretch,
            ParamId::Osc2Skew, ParamId::Osc2Bend, ParamId::Osc2Fold, ParamId::Osc2FoldOffset,
            ParamId::Osc2UnisonVoices, ParamId::Osc2UnisonDetune, ParamId::Osc2UnisonHarmonize,
            ParamId::Osc2UnisonSpread, ParamId::Osc2Rectify, ParamId::Osc2Level, ParamId::Osc2Pan);
        vp.osc2Shape = osc2.shape; vp.osc2EdgeSlew = osc2.edgeSlew; vp.osc2Input = osc2.input; vp.osc2Pan = osc2.pan;
        vp.osc2PitchCentsMod = matrix.getBuffer(ParamId::Osc2PitchCents);
        vp.osc2Drift = matrix.getBlockValue(ParamId::Osc2Drift, store.getBaseValue(ParamId::Osc2Drift));

        const auto sub = readOsc(store, matrix,
            ParamId::SubShape, ParamId::SubShapeParam, ParamId::SubEdgeSlew,
            ParamId::SubOctaveDown, ParamId::SubOctaveDown,
            ParamId::SubPhaseOffset, ParamId::SubPhaseStretch,
            ParamId::SubSkew, ParamId::SubBend, ParamId::SubFold, ParamId::SubFoldOffset,
            ParamId::SubUnisonVoices, ParamId::SubUnisonDetune, ParamId::SubUnisonHarmonize,
            ParamId::SubUnisonSpread, ParamId::SubRectify, ParamId::SubLevel, ParamId::SubPan);
        const bool octDown = matrix.getBlockValue(ParamId::SubOctaveDown, store.getBaseValue(ParamId::SubOctaveDown)) >= 0.5f;
        vp.subShape = sub.shape; vp.subEdgeSlew = sub.edgeSlew; vp.subInput = sub.input; vp.subPan = sub.pan;
        vp.subInput.pitchSemis = octDown ? static_cast<Sample>(-24.0) : static_cast<Sample>(-12.0);
        vp.subInput.pitchCents = static_cast<Sample>(0.0);
        vp.subInput.pitchModSemis = nullptr;
        vp.subDrift = matrix.getBlockValue(ParamId::SubDrift, store.getBaseValue(ParamId::SubDrift));

        const auto readFeedback = [&](ParamId amountId, ParamId transposeId, ParamId tuneId) noexcept {
            return dsp::OscillatorFeedbackParams{
                matrix.getBlockValue(amountId, store.getBaseValue(amountId)),
                matrix.getBlockValue(transposeId, store.getBaseValue(transposeId)),
                matrix.getBlockValue(tuneId, store.getBaseValue(tuneId))
            };
        };
        vp.oscillatorFeedback[0] = readFeedback(
            ParamId::Osc1FeedbackAmount, ParamId::Osc1FeedbackTranspose, ParamId::Osc1FeedbackTune);
        vp.oscillatorFeedback[1] = readFeedback(
            ParamId::Osc2FeedbackAmount, ParamId::Osc2FeedbackTranspose, ParamId::Osc2FeedbackTune);
        vp.oscillatorFeedback[2] = readFeedback(
            ParamId::SubFeedbackAmount, ParamId::SubFeedbackTranspose, ParamId::SubFeedbackTune);

        vp.oscMod.source    = (matrix.getBlockValue(ParamId::OscModSource, store.getBaseValue(ParamId::OscModSource)) >= 0.5f)
            ? dsp::OscModSource::Sub : dsp::OscModSource::Osc2;
        vp.oscMod.fmMode    = static_cast<dsp::OscModFmMode>(std::clamp<int>(static_cast<int>(matrix.getBlockValue(ParamId::OscModFmMode, store.getBaseValue(ParamId::OscModFmMode))), 0, 2));
        vp.oscMod.fmDepth   = matrix.getBlockValue(ParamId::OscModFmDepth, store.getBaseValue(ParamId::OscModFmDepth));
        vp.oscMod.warpMode  = (matrix.getBlockValue(ParamId::OscModWarpMode, store.getBaseValue(ParamId::OscModWarpMode)) >= 0.5f)
            ? dsp::OscModWarpMode::FoldMod : dsp::OscModWarpMode::BendMod;
        vp.oscMod.warpDepth = matrix.getBlockValue(ParamId::OscModWarpDepth, store.getBaseValue(ParamId::OscModWarpDepth));
        vp.oscMod.ampMode   = (matrix.getBlockValue(ParamId::OscModAmpMode, store.getBaseValue(ParamId::OscModAmpMode)) >= 0.5f)
            ? dsp::OscModAmpMode::AmpMod : dsp::OscModAmpMode::RingMod;
        vp.oscMod.ampMix    = matrix.getBlockValue(ParamId::OscModAmpMix, store.getBaseValue(ParamId::OscModAmpMix));
        vp.oscMod.syncMode  = static_cast<dsp::OscModSyncMode>(std::clamp<int>(static_cast<int>(matrix.getBlockValue(ParamId::OscModSyncMode, store.getBaseValue(ParamId::OscModSyncMode))), 0, 2));

        vp.noise.color     = matrix.getBlockValue(ParamId::NoiseColor, store.getBaseValue(ParamId::NoiseColor));
        vp.noise.rateHz    = matrix.getBlockValue(ParamId::NoiseRate, store.getBaseValue(ParamId::NoiseRate));
        vp.noise.density   = matrix.getBlockValue(ParamId::NoiseDensity, store.getBaseValue(ParamId::NoiseDensity));
        vp.noise.resonance = matrix.getBlockValue(ParamId::NoiseResonance, store.getBaseValue(ParamId::NoiseResonance));
        vp.noise.drive     = matrix.getBlockValue(ParamId::NoiseDrive, store.getBaseValue(ParamId::NoiseDrive));
        vp.noise.level     = matrix.getBlockValue(ParamId::NoiseLevel, store.getBaseValue(ParamId::NoiseLevel));
        vp.noise.pan       = matrix.getBlockValue(ParamId::NoisePan, store.getBaseValue(ParamId::NoisePan));

        const auto fltIdx = static_cast<std::uint8_t>(matrix.getBlockValue(ParamId::Filter1Type, store.getBaseValue(ParamId::Filter1Type)));
        vp.filterType         = (fltIdx < static_cast<std::uint8_t>(dsp::FilterType::Count)) ? static_cast<dsp::FilterType>(fltIdx) : dsp::FilterType::SvfMorph;
        vp.filterCutoffHz     = store.getBaseValue(ParamId::Filter1Cutoff);
        vp.filterCutoffModHz  = resolveFilterCutoffMod(store, matrix, env2Buffer, numSamples, scratchCutoffBuf);
        vp.filterResonance    = store.getBaseValue(ParamId::Filter1Resonance);
        vp.filterResonanceMod = matrix.getBuffer(ParamId::Filter1Resonance);
        vp.filterDrive        = matrix.getBlockValue(ParamId::Filter1Drive, store.getBaseValue(ParamId::Filter1Drive));
        vp.filterDriveMod     = matrix.getBuffer(ParamId::Filter1Drive);
        const auto slpIdx     = static_cast<std::uint8_t>(matrix.getBlockValue(ParamId::Filter1Slope, store.getBaseValue(ParamId::Filter1Slope)));
        vp.filterSlope        = (slpIdx < static_cast<std::uint8_t>(dsp::FilterSlope::Count)) ? static_cast<dsp::FilterSlope>(slpIdx) : dsp::FilterSlope::Slope12dB;
        vp.filterMorph        = store.getBaseValue(ParamId::Filter1Morph);
        vp.filterMorphMod     = matrix.getBuffer(ParamId::Filter1Morph);
        vp.filterKeyTrack          = matrix.getBlockValue(ParamId::Filter1KeyTrack, store.getBaseValue(ParamId::Filter1KeyTrack));
        vp.filterCutoffSpreadSemis = matrix.getBlockValue(ParamId::Filter1CutoffSpread, store.getBaseValue(ParamId::Filter1CutoffSpread));

        vp.formant.enabled    = (matrix.getBlockValue(ParamId::FormantEnabled, store.getBaseValue(ParamId::FormantEnabled)) >= 0.5f);
        vp.formant.x          = matrix.getBlockValue(ParamId::FormantX, store.getBaseValue(ParamId::FormantX));
        vp.formant.y          = matrix.getBlockValue(ParamId::FormantY, store.getBaseValue(ParamId::FormantY));
        vp.formant.shiftSemis = matrix.getBlockValue(ParamId::FormantShift, store.getBaseValue(ParamId::FormantShift));
        vp.formant.resonance  = matrix.getBlockValue(ParamId::FormantResonance, store.getBaseValue(ParamId::FormantResonance));
        vp.formant.mix        = matrix.getBlockValue(ParamId::FormantMix, store.getBaseValue(ParamId::FormantMix));
        vp.formant.spread     = matrix.getBlockValue(ParamId::FormantSpread, store.getBaseValue(ParamId::FormantSpread));
        const auto fModeIdx   = static_cast<std::uint8_t>(std::clamp<int>(static_cast<int>(matrix.getBlockValue(ParamId::FormantMode, store.getBaseValue(ParamId::FormantMode))), 0, 3));
        vp.formant.mode       = static_cast<dsp::FormantMode>(fModeIdx);
        vp.formant.drive      = matrix.getBlockValue(ParamId::FormantDrive, store.getBaseValue(ParamId::FormantDrive));

        return vp;
    }

        static dsp::MasterEffectsParams buildMasterEffectsParams(const params::ParameterStore& store,
                                                             const mod::ModulationMatrix& matrix,
                                                             double bpm) noexcept {
        using params::ParamId;
        auto val = [&](ParamId id) noexcept { return matrix.getBlockValue(id, store.getBaseValue(id)); };

        dsp::MasterEffectsParams fx{};
        fx.routingOrder = static_cast<std::uint8_t>(std::clamp<int>(static_cast<int>(std::round(val(ParamId::FxRoutingOrder))), 0, dsp::kMaxFxOrderIndex));
        fx.distortion.enabled = (val(ParamId::FxDistEnabled) >= 0.5f);
        fx.distortion.mode    = static_cast<dsp::DistortionMode>(std::clamp<int>(static_cast<int>(val(ParamId::FxDistMode)), 0, 7));
        fx.distortion.drive   = val(ParamId::FxDistDrive);
        fx.distortion.toneHz  = val(ParamId::FxDistTone);
        fx.distortion.mix     = val(ParamId::FxDistMix);
        fx.distortion.bias = val(ParamId::FxDistBias);

        fx.chorus.enabled  = (val(ParamId::FxChorusEnabled) >= 0.5f);
        fx.chorus.mode     = static_cast<dsp::ChorusMode>(std::clamp<int>(static_cast<int>(val(ParamId::FxChorusMode)), 0, 6));
        fx.chorus.rateHz   = val(ParamId::FxChorusRate);
        fx.chorus.depth    = val(ParamId::FxChorusDepth);
        fx.chorus.feedback = val(ParamId::FxChorusFeedback);
        fx.chorus.mix      = val(ParamId::FxChorusMix);
        fx.chorus.spread = val(ParamId::FxChorusSpread);

        fx.delay.enabled   = (val(ParamId::FxDelayEnabled) >= 0.5f);
        fx.delay.mode      = static_cast<dsp::DelayMode>(std::clamp<int>(static_cast<int>(val(ParamId::FxDelayMode)), 0, 5));
        fx.delay.tempoSync = (val(ParamId::FxDelaySync) >= 0.5f);
        fx.delay.timeMs    = val(ParamId::FxDelayTimeMs);
        fx.delay.division  = static_cast<std::uint8_t>(std::clamp<int>(static_cast<int>(val(ParamId::FxDelayDivision)), 0, 8));
        fx.delay.feedback  = val(ParamId::FxDelayFeedback);
        fx.delay.toneHz    = val(ParamId::FxDelayTone);
        fx.delay.mix       = val(ParamId::FxDelayMix);
        fx.delay.bpm       = bpm;
        fx.delay.modDepth = val(ParamId::FxDelayMod);

        fx.reverb.enabled     = (val(ParamId::FxReverbEnabled) >= 0.5f);
        fx.reverb.mode        = static_cast<dsp::ReverbMode>(std::clamp<int>(static_cast<int>(val(ParamId::FxReverbMode)), 0, 5));
        fx.reverb.size        = val(ParamId::FxReverbSize);
        fx.reverb.preDelaySec = val(ParamId::FxReverbPreDelay);
        fx.reverb.damping     = val(ParamId::FxReverbDamping);
        fx.reverb.width       = val(ParamId::FxReverbWidth);
        fx.reverb.mix         = val(ParamId::FxReverbMix);
        fx.reverb.lowCutHz = val(ParamId::FxReverbLowCut);

        fx.compressor.enabled     = (val(ParamId::FxCompEnabled) >= 0.5f);
        fx.compressor.mode        = static_cast<dsp::CompressorMode>(std::clamp<int>(static_cast<int>(val(ParamId::FxCompMode)), 0, 3));
        fx.compressor.thresholdDb = val(ParamId::FxCompThreshold);
        fx.compressor.ratio       = val(ParamId::FxCompRatio);
        fx.compressor.makeupDb    = val(ParamId::FxCompMakeup);
        fx.compressor.mix         = val(ParamId::FxCompMix);
        fx.compressor.attackMs = val(ParamId::FxCompAttack);

        fx.limiter.enabled     = (val(ParamId::FxLimiterEnabled) >= 0.5f);
        fx.limiter.mode        = static_cast<dsp::LimiterMode>(std::clamp<int>(static_cast<int>(val(ParamId::FxLimiterMode)), 0, 2));
        fx.limiter.thresholdDb = val(ParamId::FxLimiterThreshold);
        fx.limiter.ceilingDb   = val(ParamId::FxLimiterCeiling);
        fx.limiter.releaseSec  = val(ParamId::FxLimiterRelease);
        fx.limiter.stereoLink = val(ParamId::FxLimiterStereoLink);

        return fx;
    }

private:
    struct OscReadResult {
        dsp::BaseShapeParams shape{};
        Sample edgeSlew{ static_cast<Sample>(0.0) };
        dsp::OscillatorBlockInput input{};
        Sample pan{ static_cast<Sample>(0.0) };
    };

    static OscReadResult readOsc(const params::ParameterStore& store, const mod::ModulationMatrix& matrix,
                                 params::ParamId shapeId, params::ParamId shapeParamId, params::ParamId edgeSlewId,
                                 params::ParamId pitchSemisId, params::ParamId pitchCentsId,
                                 params::ParamId phaseOffsetId, params::ParamId phaseStretchId,
                                 params::ParamId skewId, params::ParamId bendId, params::ParamId foldId, params::ParamId foldOffsetId,
                                 params::ParamId unisonVoicesId, params::ParamId unisonDetuneId, params::ParamId unisonHarmId,
                                 params::ParamId unisonSpreadId, params::ParamId rectifyId, params::ParamId levelId, params::ParamId panId) noexcept {
        OscReadResult res{};
        const auto shapeIdx = static_cast<std::uint8_t>(matrix.getBlockValue(shapeId, store.getBaseValue(shapeId)));
        res.shape.type          = (shapeIdx < static_cast<std::uint8_t>(dsp::BaseShapeType::Count))
            ? static_cast<dsp::BaseShapeType>(shapeIdx) : dsp::BaseShapeType::Saw;
        res.shape.shapeParam    = matrix.getBlockValue(shapeParamId, store.getBaseValue(shapeParamId));
        res.shape.shapeParamMod = matrix.getBuffer(shapeParamId);
        res.shape.bandLimited   = true;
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
        res.input.unisonVoices    = static_cast<std::uint8_t>(std::round(matrix.getBlockValue(unisonVoicesId, store.getBaseValue(unisonVoicesId))));
        res.input.unisonDetune    = matrix.getBlockValue(unisonDetuneId, store.getBaseValue(unisonDetuneId));
        res.input.unisonHarmonize = matrix.getBlockValue(unisonHarmId, store.getBaseValue(unisonHarmId));
        res.input.unisonSpread    = matrix.getBlockValue(unisonSpreadId, store.getBaseValue(unisonSpreadId));
        res.input.rectify         = matrix.getBlockValue(rectifyId, store.getBaseValue(rectifyId));
        res.input.level           = matrix.getBlockValue(levelId, store.getBaseValue(levelId));
        res.pan                   = matrix.getBlockValue(panId, store.getBaseValue(panId));
        return res;
    }

    static const Sample* resolveFilterCutoffMod(const params::ParameterStore& store,
                                                const mod::ModulationMatrix& matrix,
                                                const Sample* env2Buffer,
                                                std::size_t numSamples,
                                                Sample* alignedScratch) noexcept {
        using params::ParamId;
        const Sample envAmt = matrix.getBlockValue(ParamId::Filter1EnvAmount, store.getBaseValue(ParamId::Filter1EnvAmount));
        const Sample* matrixBuf = matrix.getBuffer(ParamId::Filter1Cutoff);

        if (env2Buffer == nullptr || std::abs(envAmt) < static_cast<Sample>(1e-5)) {
            return matrixBuf;
        }

        const auto& meta = store.getMeta(ParamId::Filter1Cutoff);
        const Sample baseCut = std::clamp(store.getBaseValue(ParamId::Filter1Cutoff), meta.minValue, meta.maxValue);

        if (matrixBuf != nullptr) {
            for (std::size_t i = 0; i < numSamples; ++i) {
                const Sample modHz = matrixBuf[i] * std::exp2(env2Buffer[i] * envAmt * kFilterEnvelopeOctaves);
                alignedScratch[i] = std::clamp(modHz, meta.minValue, meta.maxValue);
            }
        } else {
            for (std::size_t i = 0; i < numSamples; ++i) {
                const Sample modHz = baseCut * std::exp2(env2Buffer[i] * envAmt * kFilterEnvelopeOctaves);
                alignedScratch[i] = std::clamp(modHz, meta.minValue, meta.maxValue);
            }
        }
        return alignedScratch;
    }
};

} // namespace shield::audio
