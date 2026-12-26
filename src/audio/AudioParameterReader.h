#pragma once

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
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace shield::audio {

struct AudioParameterReader {
    static constexpr Sample kFilterEnvelopeOctaves = mod::kFilterEnvelopeOctaves;

    static dsp::VoiceBlockParams buildVoiceBlockParams(const params::ParameterStore& store,
                                                       const mod::ModulationMatrix& matrix,
                                                       const Sample* env1Buffer,
                                                       const Sample* env2Buffer,
                                                       const Sample* env3Buffer,
                                                       std::size_t numSamples,
                                                       Sample* filterCutoffScratch1,
                                                       Sample* filterCutoffScratch2 = nullptr) noexcept {
        using params::ParamId;
        dsp::VoiceBlockParams vp{};
        vp.ampEnvelopeBuffer = env1Buffer;

        auto readOsc = [&](ParamId sh, ParamId sp, ParamId sk, ParamId rc, ParamId sl,
                           ParamId ps, ParamId pc, ParamId po, ParamId st, ParamId bd,
                           ParamId fd, ParamId fo, ParamId lv, ParamId uv, ParamId ud,
                           ParamId uh, ParamId us,
                           dsp::OscillatorBlockInput& outIn, dsp::BaseShapeParams& outSh, Sample& outSlew) noexcept {
            outSh.type        = static_cast<dsp::BaseShapeType>(std::clamp<int>(static_cast<int>(matrix.getBlockValue(sh, store.getBaseValue(sh))), 0, 12));
            outSh.shapeParam  = matrix.getBlockValue(sp, store.getBaseValue(sp));
            outSlew           = matrix.getBlockValue(sl, store.getBaseValue(sl));
            outIn.skew        = matrix.getBlockValue(sk, store.getBaseValue(sk));
            outIn.rectify     = matrix.getBlockValue(rc, store.getBaseValue(rc));
            outIn.pitchSemis  = matrix.getBlockValue(ps, store.getBaseValue(ps));
            outIn.pitchCents  = matrix.getBlockValue(pc, store.getBaseValue(pc));
            outIn.phaseOffset = matrix.getBlockValue(po, store.getBaseValue(po));
            outIn.phaseStretch= matrix.getBlockValue(st, store.getBaseValue(st));
            outIn.bend        = matrix.getBlockValue(bd, store.getBaseValue(bd));
            outIn.fold        = matrix.getBlockValue(fd, store.getBaseValue(fd));
            outIn.foldOffset  = matrix.getBlockValue(fo, store.getBaseValue(fo));
            outIn.level       = matrix.getBlockValue(lv, store.getBaseValue(lv));
            outIn.unisonVoices    = static_cast<std::uint8_t>(std::clamp<int>(static_cast<int>(matrix.getBlockValue(uv, store.getBaseValue(uv))), 1, 8));
            outIn.unisonDetune    = matrix.getBlockValue(ud, store.getBaseValue(ud));
            outIn.unisonHarmonize = matrix.getBlockValue(uh, store.getBaseValue(uh));
            outIn.unisonSpread    = matrix.getBlockValue(us, store.getBaseValue(us));
            outIn.pitchModSemis   = matrix.getBuffer(ps);
            outIn.phaseMod        = matrix.getBuffer(po);
            outIn.phaseStretchMod = matrix.getBuffer(st);
            outIn.bendMod         = matrix.getBuffer(bd);
            outIn.foldMod         = matrix.getBuffer(fd);
        };

        readOsc(ParamId::Osc1Shape, ParamId::Osc1ShapeParam, ParamId::Osc1Skew, ParamId::Osc1Rectify, ParamId::Osc1EdgeSlew,
                ParamId::Osc1PitchSemis, ParamId::Osc1PitchCents, ParamId::Osc1PhaseOffset, ParamId::Osc1PhaseStretch,
                ParamId::Osc1Bend, ParamId::Osc1Fold, ParamId::Osc1FoldOffset, ParamId::Osc1Level,
                ParamId::Osc1UnisonVoices, ParamId::Osc1UnisonDetune, ParamId::Osc1UnisonHarmonize, ParamId::Osc1UnisonSpread,
                vp.oscInput, vp.oscShape, vp.oscEdgeSlew);
        vp.oscPitchCentsMod = matrix.getBuffer(ParamId::Osc1PitchCents);
        vp.osc1Drift        = matrix.getBlockValue(ParamId::Osc1Drift, store.getBaseValue(ParamId::Osc1Drift));
        vp.pan              = matrix.getBlockValue(ParamId::Osc1Pan,   store.getBaseValue(ParamId::Osc1Pan));

        readOsc(ParamId::Osc2Shape, ParamId::Osc2ShapeParam, ParamId::Osc2Skew, ParamId::Osc2Rectify, ParamId::Osc2EdgeSlew,
                ParamId::Osc2PitchSemis, ParamId::Osc2PitchCents, ParamId::Osc2PhaseOffset, ParamId::Osc2PhaseStretch,
                ParamId::Osc2Bend, ParamId::Osc2Fold, ParamId::Osc2FoldOffset, ParamId::Osc2Level,
                ParamId::Osc2UnisonVoices, ParamId::Osc2UnisonDetune, ParamId::Osc2UnisonHarmonize, ParamId::Osc2UnisonSpread,
                vp.osc2Input, vp.osc2Shape, vp.osc2EdgeSlew);
        vp.osc2PitchCentsMod = matrix.getBuffer(ParamId::Osc2PitchCents);
        vp.osc2Drift         = matrix.getBlockValue(ParamId::Osc2Drift, store.getBaseValue(ParamId::Osc2Drift));
        vp.osc2Pan           = matrix.getBlockValue(ParamId::Osc2Pan,   store.getBaseValue(ParamId::Osc2Pan));
        readOsc(ParamId::SubShape, ParamId::SubShapeParam, ParamId::SubSkew, ParamId::SubRectify, ParamId::SubEdgeSlew,
                ParamId::SubOctaveDown, ParamId::SubOctaveDown, ParamId::SubPhaseOffset, ParamId::SubPhaseStretch,
                ParamId::SubBend, ParamId::SubFold, ParamId::SubFoldOffset, ParamId::SubLevel,
                ParamId::SubUnisonVoices, ParamId::SubUnisonDetune, ParamId::SubUnisonHarmonize, ParamId::SubUnisonSpread,
                vp.subInput, vp.subShape, vp.subEdgeSlew);
        vp.subInput.pitchSemis    = (matrix.getBlockValue(ParamId::SubOctaveDown, store.getBaseValue(ParamId::SubOctaveDown)) >= 0.5f) ? -24.0f : -12.0f;
        vp.subInput.pitchCents    = 0.0f;
        vp.subInput.pitchModSemis = nullptr;
        vp.subDrift               = matrix.getBlockValue(ParamId::SubDrift, store.getBaseValue(ParamId::SubDrift));
        vp.subPan                 = matrix.getBlockValue(ParamId::SubPan,   store.getBaseValue(ParamId::SubPan));

        vp.oscillatorFeedback[0] = { matrix.getBlockValue(ParamId::Osc1FeedbackAmount, store.getBaseValue(ParamId::Osc1FeedbackAmount)),
                                     matrix.getBlockValue(ParamId::Osc1FeedbackTranspose, store.getBaseValue(ParamId::Osc1FeedbackTranspose)),
                                     matrix.getBlockValue(ParamId::Osc1FeedbackTune, store.getBaseValue(ParamId::Osc1FeedbackTune)) };
        vp.oscillatorFeedback[1] = { matrix.getBlockValue(ParamId::Osc2FeedbackAmount, store.getBaseValue(ParamId::Osc2FeedbackAmount)),
                                     matrix.getBlockValue(ParamId::Osc2FeedbackTranspose, store.getBaseValue(ParamId::Osc2FeedbackTranspose)),
                                     matrix.getBlockValue(ParamId::Osc2FeedbackTune, store.getBaseValue(ParamId::Osc2FeedbackTune)) };
        vp.oscillatorFeedback[2] = { matrix.getBlockValue(ParamId::SubFeedbackAmount, store.getBaseValue(ParamId::SubFeedbackAmount)),
                                     matrix.getBlockValue(ParamId::SubFeedbackTranspose, store.getBaseValue(ParamId::SubFeedbackTranspose)),
                                     matrix.getBlockValue(ParamId::SubFeedbackTune, store.getBaseValue(ParamId::SubFeedbackTune)) };

        vp.oscMod.source    = static_cast<dsp::OscModSource>(std::clamp<int>(static_cast<int>(matrix.getBlockValue(ParamId::OscModSource, store.getBaseValue(ParamId::OscModSource))), 0, 1));
        vp.oscMod.fmMode    = static_cast<dsp::OscModFmMode>(std::clamp<int>(static_cast<int>(matrix.getBlockValue(ParamId::OscModFmMode, store.getBaseValue(ParamId::OscModFmMode))), 0, 2));
        vp.oscMod.fmDepth   = matrix.getBlockValue(ParamId::OscModFmDepth,   store.getBaseValue(ParamId::OscModFmDepth));
        vp.oscMod.warpMode  = static_cast<dsp::OscModWarpMode>(std::clamp<int>(static_cast<int>(matrix.getBlockValue(ParamId::OscModWarpMode, store.getBaseValue(ParamId::OscModWarpMode))), 0, 1));
        vp.oscMod.warpDepth = matrix.getBlockValue(ParamId::OscModWarpDepth, store.getBaseValue(ParamId::OscModWarpDepth));
        vp.oscMod.ampMode   = static_cast<dsp::OscModAmpMode>(std::clamp<int>(static_cast<int>(matrix.getBlockValue(ParamId::OscModAmpMode, store.getBaseValue(ParamId::OscModAmpMode))), 0, 1));
        vp.oscMod.ampMix    = matrix.getBlockValue(ParamId::OscModAmpMix,    store.getBaseValue(ParamId::OscModAmpMix));
        vp.oscMod.syncMode  = static_cast<dsp::OscModSyncMode>(std::clamp<int>(static_cast<int>(matrix.getBlockValue(ParamId::OscModSyncMode, store.getBaseValue(ParamId::OscModSyncMode))), 0, 2));

        vp.noise.color     = matrix.getBlockValue(ParamId::NoiseColor,     store.getBaseValue(ParamId::NoiseColor));
        vp.noise.rateHz    = matrix.getBlockValue(ParamId::NoiseRate,      store.getBaseValue(ParamId::NoiseRate));
        vp.noise.density   = matrix.getBlockValue(ParamId::NoiseDensity,   store.getBaseValue(ParamId::NoiseDensity));
        vp.noise.resonance = matrix.getBlockValue(ParamId::NoiseResonance, store.getBaseValue(ParamId::NoiseResonance));
        vp.noise.drive     = matrix.getBlockValue(ParamId::NoiseDrive,     store.getBaseValue(ParamId::NoiseDrive));
        vp.noise.level     = matrix.getBlockValue(ParamId::NoiseLevel,     store.getBaseValue(ParamId::NoiseLevel));
        vp.noise.pan       = matrix.getBlockValue(ParamId::NoisePan,       store.getBaseValue(ParamId::NoisePan));

        auto readFilter = [&](ParamId enId, ParamId tyId, ParamId cutId, ParamId resId, ParamId drvId,
                              ParamId slpId, ParamId mrpId, ParamId ktId, ParamId envId, ParamId sprId,
                              const Sample* envBuf, Sample* scratch) noexcept {
            dsp::FilterStageParams f{};
            f.enabled           = matrix.getBlockValue(enId, store.getBaseValue(enId)) >= 0.5f;
            f.type              = static_cast<dsp::FilterType>(std::clamp<int>(static_cast<int>(matrix.getBlockValue(tyId, store.getBaseValue(tyId))), 0, 5));
            f.cutoffHz          = matrix.getBlockValue(cutId, store.getBaseValue(cutId));
            f.resonance         = matrix.getBlockValue(resId, store.getBaseValue(resId));
            f.drive             = matrix.getBlockValue(drvId, store.getBaseValue(drvId));
            f.cutoffModHz       = matrix.getBuffer(cutId);
            f.resonanceMod      = matrix.getBuffer(resId);
            f.driveMod          = matrix.getBuffer(drvId);
            f.slope             = static_cast<dsp::FilterSlope>(std::clamp<int>(static_cast<int>(matrix.getBlockValue(slpId, store.getBaseValue(slpId))), 0, 3));
            f.morph             = matrix.getBlockValue(mrpId, store.getBaseValue(mrpId));
            f.morphMod          = matrix.getBuffer(mrpId);
            f.keyTrack          = matrix.getBlockValue(ktId,  store.getBaseValue(ktId));
            f.cutoffSpreadSemis = matrix.getBlockValue(sprId, store.getBaseValue(sprId));

            const Sample envAmt = matrix.getBlockValue(envId, store.getBaseValue(envId));
            if (envBuf != nullptr && scratch != nullptr && numSamples > 0 && std::abs(envAmt) > 1e-5f) {
                const Sample* baseBuf = f.cutoffModHz;
                const Sample baseHz = f.cutoffHz;
                const Sample logMin = std::log2(20.0f), logMax = std::log2(20000.0f);
                for (std::size_t i = 0; i < numSamples; ++i) {
                    const Sample curHz = (baseBuf != nullptr) ? baseBuf[i] : baseHz;
                    const Sample oct = std::log2(math::clamp(curHz, 20.0f, 20000.0f)) + envBuf[i] * envAmt * kFilterEnvelopeOctaves;
                    scratch[i] = math::clamp(std::exp2(math::clamp(oct, logMin, logMax)), 20.0f, 20000.0f);
                }
                f.cutoffModHz = scratch;
                f.cutoffHz = scratch[0];
            }
            return f;
        };

        vp.filterRouting = static_cast<dsp::FilterRouting>(std::clamp<int>(static_cast<int>(matrix.getBlockValue(ParamId::FilterRouting, store.getBaseValue(ParamId::FilterRouting))), 0, 2));
        vp.filter1 = readFilter(ParamId::Filter1Enabled, ParamId::Filter1Type, ParamId::Filter1Cutoff, ParamId::Filter1Resonance,
                                ParamId::Filter1Drive, ParamId::Filter1Slope, ParamId::Filter1Morph, ParamId::Filter1KeyTrack,
                                ParamId::Filter1EnvAmount, ParamId::Filter1CutoffSpread, env2Buffer, filterCutoffScratch1);
        vp.filter2 = readFilter(ParamId::Filter2Enabled, ParamId::Filter2Type, ParamId::Filter2Cutoff, ParamId::Filter2Resonance,
                                ParamId::Filter2Drive, ParamId::Filter2Slope, ParamId::Filter2Morph, ParamId::Filter2KeyTrack,
                                ParamId::Filter2EnvAmount, ParamId::Filter2CutoffSpread, env3Buffer, filterCutoffScratch2);

        vp.formant.enabled   = matrix.getBlockValue(ParamId::FormantEnabled,   store.getBaseValue(ParamId::FormantEnabled)) >= 0.5f;
        vp.formant.x         = matrix.getBlockValue(ParamId::FormantX,         store.getBaseValue(ParamId::FormantX));
        vp.formant.y         = matrix.getBlockValue(ParamId::FormantY,         store.getBaseValue(ParamId::FormantY));
        vp.formant.shiftSemis= matrix.getBlockValue(ParamId::FormantShift,     store.getBaseValue(ParamId::FormantShift));
        vp.formant.resonance = matrix.getBlockValue(ParamId::FormantResonance, store.getBaseValue(ParamId::FormantResonance));
        vp.formant.mix       = matrix.getBlockValue(ParamId::FormantMix,       store.getBaseValue(ParamId::FormantMix));
        vp.formant.spread    = matrix.getBlockValue(ParamId::FormantSpread,    store.getBaseValue(ParamId::FormantSpread));
        vp.formant.mode      = static_cast<dsp::FormantMode>(std::clamp<int>(static_cast<int>(matrix.getBlockValue(ParamId::FormantMode, store.getBaseValue(ParamId::FormantMode))), 0, 3));
        vp.formant.drive     = matrix.getBlockValue(ParamId::FormantDrive,     store.getBaseValue(ParamId::FormantDrive));

        vp.width        = matrix.getBlockValue(ParamId::SpatialWidth,     store.getBaseValue(ParamId::SpatialWidth));
        vp.randomSpread = matrix.getBlockValue(ParamId::SpatialRandomPos, store.getBaseValue(ParamId::SpatialRandomPos));
        return vp;
    }
    static mod::DahdsrParams readEnvParamsByIndex(const params::ParameterStore& store,
                                                  const mod::ModulationMatrix& matrix,
                                                  std::size_t envIdx) noexcept {
        using params::EnvField; using params::envParamId;
        auto val = [&](EnvField f) noexcept {
            const auto id = envParamId(envIdx, f);
            return matrix.getBlockValue(id, store.getBaseValue(id));
        };
        mod::DahdsrParams p{};
        p.delaySec     = (envIdx == 0) ? 0.0f : val(EnvField::Delay);
        p.attackSec    = val(EnvField::Attack);
        p.holdSec      = val(EnvField::Hold);
        p.decaySec     = val(EnvField::Decay);
        p.sustainLevel = val(EnvField::Sustain);
        p.releaseSec   = val(EnvField::Release);
        return p;
    }

    static mod::AdvancedLfoParams readLfoParamsByIndex(const params::ParameterStore& store,
                                                       const mod::ModulationMatrix& matrix,
                                                       std::size_t lfoIdx) noexcept {
        using params::LfoField; using params::lfoParamId;
        auto val = [&](LfoField f) noexcept {
            const auto id = lfoParamId(lfoIdx, f);
            return matrix.getBlockValue(id, store.getBaseValue(id));
        };
        mod::AdvancedLfoParams p{};
        p.category                   = static_cast<mod::LfoShapeCategory>(std::clamp<int>(static_cast<int>(val(LfoField::Category)), 0, 4));
        p.shapeChain.base.type       = static_cast<dsp::BaseShapeType>(std::clamp<int>(static_cast<int>(val(LfoField::Shape)), 0, 12));
        p.shapeChain.base.shapeParam = val(LfoField::ShapeParam);

        const Sample slewNorm = math::clamp(val(LfoField::EdgeSlew), 0.0f, 1.0f);
        p.shapeChain.edgeSlewTimeSeconds   = slewNorm * 0.002f;
        p.shapeChain.edgeSlewPreviewAmount = slewNorm;

        const Sample ph = val(LfoField::PhaseOffset), st = val(LfoField::PhaseStretch), sk = val(LfoField::Skew);
        const Sample bd = val(LfoField::Bend), fd = val(LfoField::Fold), fo = val(LfoField::FoldOffset), rc = val(LfoField::Rectify);
        p.shapeChain.processors[0] = { dsp::ShapeProcessorType::PhaseOffset,  std::abs(ph) > 1e-4f, ph, 0.0f };
        p.shapeChain.processors[1] = { dsp::ShapeProcessorType::PhaseStretch, std::abs(st - 1.0f) > 1e-4f, st, 0.0f };
        p.shapeChain.processors[2] = { dsp::ShapeProcessorType::Skew,         std::abs(sk - 0.5f) > 1e-4f, sk, 0.0f };
        p.shapeChain.processors[3] = { dsp::ShapeProcessorType::Bend,         std::abs(bd) > 1e-4f, bd, 0.0f };
        p.shapeChain.processors[4] = { dsp::ShapeProcessorType::Fold,         fd > 1.001f || std::abs(fo) > 1e-4f, fd, fo };
        p.shapeChain.processors[5] = { dsp::ShapeProcessorType::Rectify,      rc > 1e-4f, rc, 0.0f };

        p.triggerMode   = static_cast<mod::LfoTriggerMode>(std::clamp<int>(static_cast<int>(val(LfoField::TriggerMode)), 0, 2));
        p.rateMode      = static_cast<mod::LfoRateMode>(std::clamp<int>(static_cast<int>(val(LfoField::RateMode)), 0, 2));
        p.rateHz        = val(LfoField::Rate);
        p.periodSeconds = val(LfoField::PeriodSec);
        p.division      = static_cast<mod::LfoTempoDivision>(std::clamp<int>(static_cast<int>(val(LfoField::Division)), 0, 13));
        p.modifier      = static_cast<mod::LfoTempoModifier>(std::clamp<int>(static_cast<int>(val(LfoField::Modifier)), 0, 2));
        p.fadeInSeconds = val(LfoField::FadeIn);
        p.outputSlewMs  = val(LfoField::OutputSlew);
        p.amplitude     = val(LfoField::Depth);
        p.bipolar       = val(LfoField::Bipolar) >= 0.5f;
        p.oneShot       = val(LfoField::OneShot) >= 0.5f;
        return p;
    }

    static dsp::MasterEffectsParams buildMasterEffectsParams(const params::ParameterStore& store,
                                                             const mod::ModulationMatrix& matrix,
                                                             double bpm) noexcept {
        using params::ParamId;
        auto val = [&](ParamId id) noexcept { return matrix.getBlockValue(id, store.getBaseValue(id)); };
        dsp::MasterEffectsParams fx{};
        fx.routingOrder = static_cast<std::uint8_t>(std::clamp<int>(static_cast<int>(std::round(val(ParamId::FxRoutingOrder))), 0, 119));
        fx.distortion = { val(ParamId::FxDistEnabled) >= 0.5f, static_cast<dsp::DistortionMode>(std::clamp<int>(static_cast<int>(val(ParamId::FxDistMode)), 0, 7)),
                          val(ParamId::FxDistDrive), val(ParamId::FxDistTone), val(ParamId::FxDistMix), val(ParamId::FxDistBias) };
        fx.chorus     = { val(ParamId::FxChorusEnabled) >= 0.5f, static_cast<dsp::ChorusMode>(std::clamp<int>(static_cast<int>(val(ParamId::FxChorusMode)), 0, 6)),
                          val(ParamId::FxChorusRate), val(ParamId::FxChorusDepth), val(ParamId::FxChorusFeedback), val(ParamId::FxChorusMix), val(ParamId::FxChorusSpread) };
        fx.delay      = { val(ParamId::FxDelayEnabled) >= 0.5f, static_cast<dsp::DelayMode>(std::clamp<int>(static_cast<int>(val(ParamId::FxDelayMode)), 0, 5)),
                          val(ParamId::FxDelaySync) >= 0.5f, val(ParamId::FxDelayTimeMs), static_cast<std::uint8_t>(std::clamp<int>(static_cast<int>(val(ParamId::FxDelayDivision)), 0, 8)),
                          val(ParamId::FxDelayFeedback), val(ParamId::FxDelayTone), val(ParamId::FxDelayMix), val(ParamId::FxDelayMod), bpm };
        fx.reverb     = { val(ParamId::FxReverbEnabled) >= 0.5f, static_cast<dsp::ReverbMode>(std::clamp<int>(static_cast<int>(val(ParamId::FxReverbMode)), 0, 5)),
                          val(ParamId::FxReverbSize), val(ParamId::FxReverbPreDelay), val(ParamId::FxReverbDamping), val(ParamId::FxReverbWidth), val(ParamId::FxReverbMix), val(ParamId::FxReverbLowCut) };
        fx.compressor = { val(ParamId::FxCompEnabled) >= 0.5f, static_cast<dsp::CompressorMode>(std::clamp<int>(static_cast<int>(val(ParamId::FxCompMode)), 0, 3)),
                          val(ParamId::FxCompThreshold), val(ParamId::FxCompRatio), val(ParamId::FxCompMakeup), val(ParamId::FxCompMix), val(ParamId::FxCompAttack) };
        fx.limiter    = { val(ParamId::FxLimiterEnabled) >= 0.5f, static_cast<dsp::LimiterMode>(std::clamp<int>(static_cast<int>(val(ParamId::FxLimiterMode)), 0, 2)),
                          val(ParamId::FxLimiterThreshold), val(ParamId::FxLimiterCeiling), val(ParamId::FxLimiterRelease), val(ParamId::FxLimiterStereoLink) };
        return fx;
    }
};

} // namespace shield::audio
