#pragma once

#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"
#include "dsp/core/HalfBand2xDecimator.h"
#include "dsp/oscillators/Oscillator.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace shield::dsp {

enum class OscModSource : std::uint8_t { Osc2 = 0, Sub = 1 };
enum class OscModFmMode : std::uint8_t { PhaseMod = 0, LinearFm = 1, CrossMod = 2 };
enum class OscModWarpMode : std::uint8_t { BendMod = 0, FoldMod = 1 };
enum class OscModAmpMode : std::uint8_t { RingMod = 0, AmpMod = 1 };
enum class OscModSyncMode : std::uint8_t { Off = 0, HardSync = 1, SoftSync = 2 };

struct OscillatorFeedbackParams {
    Sample feedbackAmount{ static_cast<Sample>(0.0) };
    Sample feedbackPitchSemitones{ static_cast<Sample>(0.0) };
    Sample feedbackFineTuneCents{ static_cast<Sample>(0.0) };
};

struct OscModParams {
    OscModSource source{ OscModSource::Osc2 };
    OscModFmMode fmMode{ OscModFmMode::PhaseMod };
    Sample fmDepth{ static_cast<Sample>(0.0) };
    OscModWarpMode warpMode{ OscModWarpMode::BendMod };
    Sample warpDepth{ static_cast<Sample>(0.0) };
    OscModAmpMode ampMode{ OscModAmpMode::RingMod };
    Sample ampMix{ static_cast<Sample>(0.0) };
    OscModSyncMode syncMode{ OscModSyncMode::Off };
};

class OscillatorModBank {
public:
    static constexpr std::size_t kMax2xBlockSize = kMaxBlockSize * 2;
    static constexpr std::size_t kMaxFeedbackDelaySamples = 8192;

    void prepare(Sample sampleRate, std::uint32_t voiceIndex = 0) noexcept {
        sampleRate_ = (sampleRate > 0.0f) ? sampleRate : 48000.0f;
        voiceIndex_ = voiceIndex;
        driftAlpha_ = 1.0f - std::exp(-2.0f * 3.14159265f * 0.28f / sampleRate_);
        osc1_.prepare(sampleRate_);
        osc2_.prepare(sampleRate_);
        subOsc_.prepare(sampleRate_);
        reset();
    }

    void reset() noexcept {
        osc1_.reset(); osc2_.reset(); subOsc_.reset();
        decimatorL_.reset(); decimatorR_.reset();
        splitDecimatorL_.reset(); splitDecimatorR_.reset();
        xmodLp1_ = xmodLp2_ = fmPhaseAcc_ = 0.0f;
        osc1GainL_.initialized = osc1GainR_.initialized = false;
        osc2GainL_.initialized = osc2GainR_.initialized = false;
        subGainL_.initialized = subGainR_.initialized = false;
        driftState_.fill(0.0f);
        for (std::size_t i = 0; i < 3; ++i) {
            driftRngState_[i] = 0xD1F70000ULL + static_cast<std::uint64_t>(voiceIndex_) * 9973ULL + i * 131ULL + 1ULL;
        }
        for (auto& feedback : feedbackLoops_) feedback.reset();
    }

    void render(Sample midiNote,
                const BaseShapeParams& osc1Shape, Sample osc1Slew, const OscillatorBlockInput& osc1InBase, Sample osc1Pan,
                const BaseShapeParams& osc2Shape, Sample osc2Slew, const OscillatorBlockInput& osc2InBase, Sample osc2Pan,
                const BaseShapeParams& subShape,  Sample subSlew,  const OscillatorBlockInput& subInBase,  Sample subPan,
                const OscModParams& mod,
                const std::array<OscillatorFeedbackParams, 3>& feedback,
                Sample* alignedOutL, Sample* alignedOutR,
                std::size_t numSamples) noexcept {
        render(midiNote, osc1Shape, osc1Slew, osc1InBase, osc1Pan,
               osc2Shape, osc2Slew, osc2InBase, osc2Pan,
               subShape, subSlew, subInBase, subPan,
               mod, feedback, { 0.0f, 0.0f, 0.0f }, alignedOutL, alignedOutR, numSamples);
    }
    void render(Sample midiNote,
                const BaseShapeParams& osc1Shape, Sample osc1Slew, const OscillatorBlockInput& osc1InBase, Sample osc1Pan,
                const BaseShapeParams& osc2Shape, Sample osc2Slew, const OscillatorBlockInput& osc2InBase, Sample osc2Pan,
                const BaseShapeParams& subShape,  Sample subSlew,  const OscillatorBlockInput& subInBase,  Sample subPan,
                const OscModParams& mod,
                const std::array<OscillatorFeedbackParams, 3>& feedback,
                const std::array<Sample, 3>& driftAmounts,
                Sample* alignedOutL, Sample* alignedOutR,
                std::size_t numSamples) noexcept {
        renderInternal(midiNote, osc1Shape, osc1Slew, osc1InBase, osc1Pan,
                       osc2Shape, osc2Slew, osc2InBase, osc2Pan,
                       subShape, subSlew, subInBase, subPan,
                       mod, feedback, driftAmounts, alignedOutL, alignedOutR, nullptr, nullptr, numSamples);
    }

    void renderSplit(Sample midiNote,
                     const BaseShapeParams& osc1Shape, Sample osc1Slew, const OscillatorBlockInput& osc1InBase, Sample osc1Pan,
                     const BaseShapeParams& osc2Shape, Sample osc2Slew, const OscillatorBlockInput& osc2InBase, Sample osc2Pan,
                     const BaseShapeParams& subShape,  Sample subSlew,  const OscillatorBlockInput& subInBase,  Sample subPan,
                     const OscModParams& mod,
                     const std::array<OscillatorFeedbackParams, 3>& feedback,
                     const std::array<Sample, 3>& driftAmounts,
                     Sample* alignedOsc1OutL, Sample* alignedOsc1OutR,
                     Sample* alignedOsc2SubOutL, Sample* alignedOsc2SubOutR,
                     std::size_t numSamples) noexcept {
        renderInternal(midiNote, osc1Shape, osc1Slew, osc1InBase, osc1Pan,
                       osc2Shape, osc2Slew, osc2InBase, osc2Pan,
                       subShape, subSlew, subInBase, subPan,
                       mod, feedback, driftAmounts, alignedOsc1OutL, alignedOsc1OutR, alignedOsc2SubOutL, alignedOsc2SubOutR, numSamples);
    }

private:
    void renderInternal(Sample midiNote,
                        const BaseShapeParams& osc1Shape, Sample osc1Slew, const OscillatorBlockInput& osc1InBase, Sample osc1Pan,
                        const BaseShapeParams& osc2Shape, Sample osc2Slew, const OscillatorBlockInput& osc2InBase, Sample osc2Pan,
                        const BaseShapeParams& subShape,  Sample subSlew,  const OscillatorBlockInput& subInBase,  Sample subPan,
                        const OscModParams& mod,
                        const std::array<OscillatorFeedbackParams, 3>& feedback,
                        const std::array<Sample, 3>& driftAmounts,
                        Sample* alignedOutL, Sample* alignedOutR,
                        Sample* alignedSplitL, Sample* alignedSplitR,
                        std::size_t numSamples) noexcept {
        const bool hasFm   = std::abs(mod.fmDepth) > 1e-5f;
        const bool hasWarp = std::abs(mod.warpDepth) > 1e-5f;
        const bool hasAmp  = mod.ampMix > 1e-5f;
        const bool hasSync = (mod.syncMode != OscModSyncMode::Off);
        const bool use2x   = hasFm || hasWarp || hasAmp || hasSync;
        const bool isSplit = (alignedSplitL != nullptr && alignedSplitR != nullptr);
        const Sample activeRate = use2x ? (sampleRate_ * 2.0f) : sampleRate_;
        const Sample maxDelay = static_cast<Sample>(kMaxFeedbackDelaySamples) * (activeRate / sampleRate_) - 2.0f;
        std::array<Sample, 3> feedbackDelaySamples{};
        for (std::size_t i = 0; i < feedback.size(); ++i) {
            const auto& params = feedback[i];
            const Sample transpose = std::isfinite(params.feedbackPitchSemitones) ? math::clamp(params.feedbackPitchSemitones, -24.0f, 24.0f) : 0.0f;
            const Sample tune = std::isfinite(params.feedbackFineTuneCents) ? math::clamp(params.feedbackFineTuneCents, -100.0f, 100.0f) * 0.01f : 0.0f;
            const Sample note = math::clamp(midiNote + transpose + tune, -126.0f, 126.0f);
            const Sample frequency = midiNoteToFrequency(note);
            const Sample delay = (std::isfinite(frequency) && frequency > 0.0f) ? activeRate / frequency : maxDelay;
            feedbackDelaySamples[i] = math::clamp(delay, 2.0f, maxDelay);
        }
        osc1_.setSampleRate(activeRate);
        osc2_.setSampleRate(activeRate);
        subOsc_.setSampleRate(activeRate);

        const Sample blockAlpha = 1.0f - std::exp(-2.0f * 3.14159265f * 0.45f * static_cast<Sample>(numSamples) / sampleRate_);
        auto computeDriftCents = [&](std::size_t idx, Sample amount) noexcept -> Sample {
            const Sample safeAmt = std::isfinite(amount) ? math::clamp(amount, 0.0f, 1.0f) : 0.0f;
            if (safeAmt <= 1e-5f) { driftState_[idx] *= 0.995f; return 0.0f; }
            driftRngState_[idx] = driftRngState_[idx] * 6364136223846793005ULL + 1442695040888963407ULL;
            const Sample white = static_cast<Sample>(static_cast<std::int32_t>(driftRngState_[idx] >> 32)) * (1.0f / 2147483648.0f);
            driftState_[idx] += blockAlpha * (white * 2.4f - driftState_[idx]);
            return math::clamp(driftState_[idx], -1.0f, 1.0f) * safeAmt * 22.0f;
        };

        OscillatorBlockInput in1 = osc1InBase; in1.baseMidiNote = midiNote;
        in1.pitchCents += computeDriftCents(0, driftAmounts[0]);
        OscillatorBlockInput in2 = osc2InBase; in2.baseMidiNote = midiNote;
        in2.pitchCents += computeDriftCents(1, driftAmounts[1]);
        OscillatorBlockInput inSub = subInBase; inSub.baseMidiNote = midiNote;
        inSub.pitchCents += computeDriftCents(2, driftAmounts[2]);
        if (!use2x) {
            renderAtRate(sampleRate_, in1, osc1Shape, osc1Slew, osc1Pan,
                         in2, osc2Shape, osc2Slew, osc2Pan,
                         inSub, subShape, subSlew, subPan,
                         mod, feedback, feedbackDelaySamples, alignedOutL, alignedOutR, alignedSplitL, alignedSplitR, numSamples);
            return;
        }

        const std::size_t n2x = numSamples * 2;
        upsampleInput2x(in1, up1_, numSamples);
        upsampleInput2x(in2, up2_, numSamples);
        upsampleInput2x(inSub, upSub_, numSamples);

        renderAtRate(activeRate, in1, osc1Shape, osc1Slew, osc1Pan,
                     in2, osc2Shape, osc2Slew, osc2Pan,
                     inSub, subShape, subSlew, subPan,
                     mod, feedback, feedbackDelaySamples,
                     osOutL_.data(), osOutR_.data(),
                     isSplit ? osSplitL_.data() : nullptr, isSplit ? osSplitR_.data() : nullptr, n2x);

        decimatorL_.processBlock(osOutL_.data(), alignedOutL, numSamples);
        decimatorR_.processBlock(osOutR_.data(), alignedOutR, numSamples);
        if (isSplit) {
            splitDecimatorL_.processBlock(osSplitL_.data(), alignedSplitL, numSamples);
            splitDecimatorR_.processBlock(osSplitR_.data(), alignedSplitR, numSamples);
        }
    }

    struct UpsampledModBuffers {
        alignas(simd::kAlignment) std::array<Sample, kMax2xBlockSize> pitch{}, phase{}, stretch{}, bend{}, fold{};
    };

    static void upsampleArray2x(const Sample*& ptr, Sample* dst, std::size_t n1x) noexcept {
        if (ptr == nullptr) return;
        for (std::size_t i = 0; i < n1x; ++i) {
            const Sample a = ptr[i], b = (i + 1 < n1x) ? ptr[i + 1] : a;
            dst[i * 2] = a; dst[i * 2 + 1] = 0.5f * (a + b);
        }
        ptr = dst;
    }

    static void upsampleInput2x(OscillatorBlockInput& in, UpsampledModBuffers& bufs, std::size_t n1x) noexcept {
        upsampleArray2x(in.pitchModSemis, bufs.pitch.data(), n1x);
        upsampleArray2x(in.phaseMod, bufs.phase.data(), n1x);
        upsampleArray2x(in.phaseStretchMod, bufs.stretch.data(), n1x);
        upsampleArray2x(in.bendMod, bufs.bend.data(), n1x);
        upsampleArray2x(in.foldMod, bufs.fold.data(), n1x);
    }

    void renderAtRate(Sample rate,
                      OscillatorBlockInput& in1, const BaseShapeParams& osc1Shape, Sample osc1Slew, Sample osc1Pan,
                      OscillatorBlockInput& in2, const BaseShapeParams& osc2Shape, Sample osc2Slew, Sample osc2Pan,
                      OscillatorBlockInput& inSub, const BaseShapeParams& subShape, Sample subSlew, Sample subPan,
                      const OscModParams& mod,
                      const std::array<OscillatorFeedbackParams, 3>& feedback,
                      const std::array<Sample, 3>& feedbackDelaySamples,
                      Sample* outL, Sample* outR, Sample* splitL, Sample* splitR, std::size_t numSamples) noexcept {
        const Sample targetLevel1 = math::clamp(in1.level, 0.0f, 1.0f);
        const Sample targetLevel2 = math::clamp(in2.level, 0.0f, 1.0f);
        const Sample targetSubLevel = math::clamp(inSub.level, 0.0f, 1.0f);
        const bool hasFm   = std::abs(mod.fmDepth) > 1e-5f;
        const bool hasWarp = std::abs(mod.warpDepth) > 1e-5f;
        const bool hasAmp  = mod.ampMix > 1e-5f;
        const bool hasSync = (mod.syncMode != OscModSyncMode::Off);
        const bool isXMod  = hasFm && (mod.fmMode == OscModFmMode::CrossMod);

        if (isXMod || hasSync) {
            renderSampleCoupled(rate, osc1Shape, osc1Slew, in1, osc1Pan, osc2Shape, osc2Slew, in2, osc2Pan,
                                subShape, subSlew, inSub, subPan, mod, feedback, feedbackDelaySamples,
                                targetLevel1, targetLevel2, targetSubLevel, outL, outR, splitL, splitR, numSamples);
            return;
        }

        const bool needModSignal = hasFm || hasWarp || hasAmp;
        const bool useSubAsMod = (mod.source == OscModSource::Sub);

        if (needsSource(targetLevel2, osc2GainL_, osc2GainR_) || (needModSignal && !useSubAsMod)) {
            OscillatorBlockInput in2Pre = in2; in2Pre.level = 1.0f;
            osc2_.processBlockStereo(osc2Shape, osc2Slew, in2Pre, osc2BufL_.data(), osc2BufR_.data(), numSamples);
        } else {
            clearBuf(osc2BufL_.data(), numSamples); clearBuf(osc2BufR_.data(), numSamples);
        }
        if (needsSource(targetSubLevel, subGainL_, subGainR_) || (needModSignal && useSubAsMod)) {
            OscillatorBlockInput inSubPre = inSub; inSubPre.level = 1.0f;
            subOsc_.processBlockStereo(subShape, subSlew, inSubPre, subBufL_.data(), subBufR_.data(), numSamples);
        } else {
            clearBuf(subBufL_.data(), numSamples); clearBuf(subBufR_.data(), numSamples);
        }

        const Sample* modL = useSubAsMod ? subBufL_.data() : osc2BufL_.data();
        const Sample* modR = useSubAsMod ? subBufR_.data() : osc2BufR_.data();

        if (hasFm) { prepareFmPhaseMod(rate, modL, modR, mod, in1, numSamples); in1.phaseMod = scratchPhaseMod_.data(); }
        if (hasWarp) { prepareWarpMod(modL, modR, mod, in1, numSamples); }

        OscillatorBlockInput in1Pre = in1; in1Pre.level = 1.0f;
        osc1_.processBlockStereo(osc1Shape, osc1Slew, in1Pre, outL, outR, numSamples);
        if (hasAmp) { applyAmpOrRingMod(outL, outR, modL, modR, mod, numSamples); }

        mixSmoothedSources(rate, feedback, feedbackDelaySamples, targetLevel1, osc1Pan, targetLevel2, osc2Pan,
                           targetSubLevel, subPan, outL, outR, splitL, splitR, osc2BufL_.data(), osc2BufR_.data(), subBufL_.data(), subBufR_.data(), numSamples);
    }

    void renderSampleCoupled(Sample rate,
                             const BaseShapeParams& osc1Shape, Sample osc1Slew, OscillatorBlockInput& in1, Sample osc1Pan,
                             const BaseShapeParams& osc2Shape, Sample osc2Slew, OscillatorBlockInput& in2, Sample osc2Pan,
                             const BaseShapeParams& subShape,  Sample subSlew,  OscillatorBlockInput& inSub, Sample subPan,
                             const OscModParams& mod,
                             const std::array<OscillatorFeedbackParams, 3>& feedback,
                             const std::array<Sample, 3>& feedbackDelaySamples,
                             Sample targetLevel1, Sample targetLevel2, Sample targetSubLevel,
                             Sample* outL, Sample* outR, Sample* splitL, Sample* splitR, std::size_t numSamples) noexcept {
        if (needsSource(targetSubLevel, subGainL_, subGainR_) || mod.source == OscModSource::Sub) {
            OscillatorBlockInput inSubPre = inSub; inSubPre.level = 1.0f;
            subOsc_.processBlockStereo(subShape, subSlew, inSubPre, subBufL_.data(), subBufR_.data(), numSamples);
        } else {
            clearBuf(subBufL_.data(), numSamples); clearBuf(subBufR_.data(), numSamples);
        }

        const bool isXMod  = (mod.fmMode == OscModFmMode::CrossMod) && (std::abs(mod.fmDepth) > 1e-5f);
        const bool isPm    = (mod.fmMode == OscModFmMode::PhaseMod) && (std::abs(mod.fmDepth) > 1e-5f);
        const bool isLinFm = (mod.fmMode == OscModFmMode::LinearFm) && (std::abs(mod.fmDepth) > 1e-5f);
        const Sample xmodScale = mod.fmDepth * 0.45f, pmScale = mod.fmDepth * 0.50f, linFmInc = mod.fmDepth * 2500.0f / rate;
        in1.level = in2.level = 1.0f;
        const auto plan1 = osc1_.prepareSampleStereoPlan(osc1Shape, osc1Slew, in1);

        if (!isXMod) {
            osc2_.processBlockStereo(osc2Shape, osc2Slew, in2, osc2BufL_.data(), osc2BufR_.data(), numSamples,
                                     (mod.source != OscModSource::Sub) ? osc2WrapBuf_.data() : nullptr);

            const bool useSub = (mod.source == OscModSource::Sub);
            if (useSub) {
                osc2WrapBuf_[0] = false;
                for (std::size_t i = 1; i < numSamples; ++i) {
                    osc2WrapBuf_[i] = (subBufL_[i - 1] < 0.0f && subBufL_[i] >= 0.0f);
                }
            }

            if (isPm || isLinFm) {
                for (std::size_t i = 0; i < numSamples; ++i) {
                    const Sample modMono = useSub ? 0.5f * (subBufL_[i] + subBufR_[i]) : 0.5f * (osc2BufL_[i] + osc2BufR_[i]);
                    if (isPm) {
                        scratchPhaseMod_[i] = modMono * pmScale;
                    } else {
                        fmPhaseAcc_ = math::wrapPhase(fmPhaseAcc_ + modMono * linFmInc);
                        scratchPhaseMod_[i] = fmPhaseAcc_;
                    }
                }
            }

            const bool hasSync = (mod.syncMode != OscModSyncMode::Off);
            osc1_.processBlockStereoSynced(osc1Shape, osc1Slew, in1,
                                           (isPm || isLinFm) ? scratchPhaseMod_.data() : nullptr,
                                           hasSync ? osc2WrapBuf_.data() : nullptr,
                                           mod.syncMode == OscModSyncMode::HardSync,
                                           mod.syncMode == OscModSyncMode::SoftSync,
                                           outL, outR, numSamples);

            if (mod.ampMix > 1e-5f) {
                const Sample* mL = useSub ? subBufL_.data() : osc2BufL_.data();
                const Sample* mR = useSub ? subBufR_.data() : osc2BufR_.data();
                applyAmpOrRingMod(outL, outR, mL, mR, mod, numSamples);
            }

            mixSmoothedSources(rate, feedback, feedbackDelaySamples, targetLevel1, osc1Pan, targetLevel2, osc2Pan,
                               targetSubLevel, subPan, outL, outR, splitL, splitR, osc2BufL_.data(), osc2BufR_.data(), subBufL_.data(), subBufR_.data(), numSamples);
            return;
        }

        const auto plan2 = osc2_.prepareSampleStereoPlan(osc2Shape, osc2Slew, in2);
        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample extraPm2 = xmodLp1_ * xmodScale;
            Sample s2L = 0.0f, s2R = 0.0f; bool osc2Wrapped = false;
            osc2_.processSampleStereo(plan2, i, extraPm2, false, false, s2L, s2R, osc2Wrapped);
            osc2BufL_[i] = s2L; osc2BufR_[i] = s2R;

            const Sample extraPm1 = xmodLp2_ * xmodScale;

            const bool doSync = (mod.source == OscModSource::Sub) ? (i > 0 && subBufL_[i - 1] < 0.0f && subBufL_[i] >= 0.0f) : osc2Wrapped;
            Sample s1L = 0.0f, s1R = 0.0f; bool osc1Wrapped = false;
            osc1_.processSampleStereo(plan1, i, extraPm1,
                                      doSync && (mod.syncMode == OscModSyncMode::HardSync),
                                      doSync && (mod.syncMode == OscModSyncMode::SoftSync), s1L, s1R, osc1Wrapped);

            xmodLp1_ += 0.45f * (0.5f * (s1L + s1R) - xmodLp1_);
            xmodLp2_ += 0.45f * (0.5f * (s2L + s2R) - xmodLp2_);

            if (mod.ampMix > 1e-5f) {
                const Sample mL = (mod.source == OscModSource::Sub) ? subBufL_[i] : s2L;
                const Sample mR = (mod.source == OscModSource::Sub) ? subBufR_[i] : s2R;
                const Sample ringL = (mod.ampMode == OscModAmpMode::RingMod) ? (s1L * mL) : (s1L * (0.5f + 0.5f * mL));
                const Sample ringR = (mod.ampMode == OscModAmpMode::RingMod) ? (s1R * mR) : (s1R * (0.5f + 0.5f * mR));
                s1L += mod.ampMix * (ringL - s1L); s1R += mod.ampMix * (ringR - s1R);
            }
            outL[i] = s1L; outR[i] = s1R;
        }

        mixSmoothedSources(rate, feedback, feedbackDelaySamples, targetLevel1, osc1Pan, targetLevel2, osc2Pan,
                           targetSubLevel, subPan, outL, outR, splitL, splitR, osc2BufL_.data(), osc2BufR_.data(), subBufL_.data(), subBufR_.data(), numSamples);
    }
    void mixSmoothedSources(Sample rate,
                            const std::array<OscillatorFeedbackParams, 3>& feedback,
                            const std::array<Sample, 3>& feedbackDelaySamples,
                            Sample targetLevel1, Sample targetPan1, Sample targetLevel2, Sample targetPan2, Sample targetSubLevel, Sample targetSubPan,
                            Sample* outL, Sample* outR, Sample* splitL, Sample* splitR,
                            const Sample* osc2L, const Sample* osc2R, const Sample* subL, const Sample* subR,
                            std::size_t numSamples) noexcept {
        const Sample coefficient = 1.0f - std::exp(-1.0f / (rate * 0.005f));
        const Sample feedbackSmoothing = 1.0f - std::exp(-1.0f / (rate * 0.005f));
        const bool isSplit = (splitL != nullptr && splitR != nullptr);

        Sample target1L = 0.0f, target1R = 0.0f, target2L = 0.0f, target2R = 0.0f, targetSubL = 0.0f, targetSubR = 0.0f;
        constantPowerGains(targetLevel1, targetPan1, target1L, target1R);
        constantPowerGains(targetLevel2, targetPan2, target2L, target2R);
        constantPowerGains(targetSubLevel, targetSubPan, targetSubL, targetSubR);

        initializeGain(osc1GainL_, target1L); initializeGain(osc1GainR_, target1R);
        initializeGain(osc2GainL_, target2L); initializeGain(osc2GainR_, target2R);
        initializeGain(subGainL_, targetSubL); initializeGain(subGainR_, targetSubR);

        const bool fb0Active = feedbackLoops_[0].isActive(feedback[0].feedbackAmount);
        const bool fb1Active = feedbackLoops_[1].isActive(feedback[1].feedbackAmount);
        const bool fb2Active = feedbackLoops_[2].isActive(feedback[2].feedbackAmount);

        for (std::size_t i = 0; i < numSamples; ++i) {
            advanceGain(osc1GainL_, target1L, coefficient); advanceGain(osc1GainR_, target1R, coefficient);
            advanceGain(osc2GainL_, target2L, coefficient); advanceGain(osc2GainR_, target2R, coefficient);
            advanceGain(subGainL_, targetSubL, coefficient); advanceGain(subGainR_, targetSubR, coefficient);

            const Sample in1L = outL[i] * osc1GainL_.current, in1R = outR[i] * osc1GainR_.current;
            const Sample in2L = osc2L[i] * osc2GainL_.current, in2R = osc2R[i] * osc2GainR_.current;
            const Sample inSubL = subL[i] * subGainL_.current, inSubR = subR[i] * subGainR_.current;

            const auto s1 = fb0Active
                ? feedbackLoops_[0].process(in1L, in1R, feedback[0].feedbackAmount, feedbackDelaySamples[0], feedbackSmoothing)
                : std::array<Sample, 2>{ in1L, in1R };
            const auto s2 = fb1Active
                ? feedbackLoops_[1].process(in2L, in2R, feedback[1].feedbackAmount, feedbackDelaySamples[1], feedbackSmoothing)
                : std::array<Sample, 2>{ in2L, in2R };
            const auto sSub = fb2Active
                ? feedbackLoops_[2].process(inSubL, inSubR, feedback[2].feedbackAmount, feedbackDelaySamples[2], feedbackSmoothing)
                : std::array<Sample, 2>{ inSubL, inSubR };

            if (isSplit) {
                outL[i] = s1[0]; outR[i] = s1[1];
                splitL[i] = s2[0] + sSub[0]; splitR[i] = s2[1] + sSub[1];
            } else {
                outL[i] = s1[0] + s2[0] + sSub[0]; outR[i] = s1[1] + s2[1] + sSub[1];
            }
        }
    }

    struct FeedbackLoop {
        static constexpr std::size_t kBufferSize = kMaxFeedbackDelaySamples * 2;
        static constexpr std::size_t kBufferMask = kBufferSize - 1;
        static_assert((kBufferSize & kBufferMask) == 0, "kBufferSize must be a power of two");

        void reset() noexcept { writePos = validSamples = 0; amount = 0.0f; initialized = false; }
        bool isActive(Sample targetAmount) const noexcept {
            const Sample safeTarget = std::isfinite(targetAmount) ? targetAmount : 0.0f;
            return std::abs(safeTarget) > 1e-5f || (initialized && std::abs(amount) > 1e-5f);
        }
        std::array<Sample, 2> process(Sample inputL, Sample inputR, Sample targetAmount, Sample targetDelay, Sample smoothing = 0.0f) noexcept {
            targetAmount = std::isfinite(targetAmount) ? math::clamp(targetAmount, -1.0f, 1.0f) : 0.0f;
            targetDelay = std::isfinite(targetDelay) ? math::clamp(targetDelay, 2.0f, static_cast<Sample>(kBufferSize - 2)) : 2.0f;
            if (!initialized) { amount = targetAmount; delaySamples = targetDelay; initialized = true; }
            else { amount += smoothing * (targetAmount - amount); delaySamples += smoothing * (targetDelay - delaySamples); }
            if (std::abs(amount) <= 1e-6f && std::abs(targetAmount) <= 1e-6f) {
                amount = 0.0f;
                return { inputL, inputR };
            }
            const auto integerDelay = static_cast<std::size_t>(delaySamples);
            const Sample fraction = delaySamples - static_cast<Sample>(integerDelay);
            const std::size_t index0 = (writePos + kBufferSize - integerDelay) & kBufferMask;
            const std::size_t index1 = (index0 + kBufferSize - 1) & kBufferMask;
            const Sample sL0 = (integerDelay <= validSamples) ? left[index0] : 0.0f, sL1 = (integerDelay + 1 <= validSamples) ? left[index1] : 0.0f;
            const Sample sR0 = (integerDelay <= validSamples) ? right[index0] : 0.0f, sR1 = (integerDelay + 1 <= validSamples) ? right[index1] : 0.0f;
            const Sample outL = bounded(inputL + (sL0 + fraction * (sL1 - sL0)) * amount);
            const Sample outR = bounded(inputR + (sR0 + fraction * (sR1 - sR0)) * amount);
            left[writePos] = outL; right[writePos] = outR;
            writePos = (writePos + 1) & kBufferMask; validSamples = std::min(validSamples + 1, kBufferSize);
            return { outL, outR };
        }
    private:
        static Sample bounded(Sample v) noexcept { return std::isfinite(v) ? std::clamp(v, -8.0f, 8.0f) : 0.0f; }
        std::array<Sample, kBufferSize> left{}, right{};
        std::size_t writePos{ 0 }, validSamples{ 0 };
        Sample amount{ 0.0f }, delaySamples{ 2.0f };
        bool initialized{ false };
    };

    struct SmoothedGain { Sample current{ 0.0f }; bool initialized{ false }; };
    static bool needsSource(Sample t, const SmoothedGain& gL, const SmoothedGain& gR) noexcept {
        return t > 1e-5f || (std::abs(gL.current) > 1e-5f && gL.initialized) || (std::abs(gR.current) > 1e-5f && gR.initialized);
    }
    static void initializeGain(SmoothedGain& g, Sample t) noexcept { if (!g.initialized) { g.current = t; g.initialized = true; } }
    static void advanceGain(SmoothedGain& g, Sample t, Sample c) noexcept { g.current += c * (t - g.current); }
    static void constantPowerGains(Sample level, Sample pan, Sample& gainL, Sample& gainR) noexcept {
        constexpr Sample kSqrt2 = 1.41421356237309504880f;
        const Sample l = std::isfinite(level) ? math::clamp(level, 0.0f, 1.0f) : 0.0f;
        const Sample p = std::isfinite(pan) ? math::clamp(pan, -1.0f, 1.0f) : 0.0f;
        const Sample angle = (p + 1.0f) * 0.78539816339744830962f;
        gainL = l * std::cos(angle) * kSqrt2; gainR = l * std::sin(angle) * kSqrt2;
    }

    void prepareFmPhaseMod(Sample rate, const Sample* modL, const Sample* modR, const OscModParams& mod, const OscillatorBlockInput& in1, std::size_t n) noexcept {
        const Sample scale = (mod.fmMode == OscModFmMode::LinearFm) ? (mod.fmDepth * 2500.0f / rate) : (mod.fmDepth * 0.50f);
        for (std::size_t i = 0; i < n; ++i) {
            const Sample m = 0.5f * (modL[i] + modR[i]);
            Sample pm = 0.0f;
            if (mod.fmMode == OscModFmMode::LinearFm) { fmPhaseAcc_ = math::wrapPhase(fmPhaseAcc_ + m * scale); pm = fmPhaseAcc_; }
            else { pm = m * scale; }
            scratchPhaseMod_[i] = math::wrapPhase(((in1.phaseMod != nullptr) ? in1.phaseMod[i] : 0.0f) + pm);
        }
    }

    void prepareWarpMod(const Sample* modL, const Sample* modR, const OscModParams& mod, OscillatorBlockInput& in1, std::size_t n) noexcept {
        if (mod.warpMode == OscModWarpMode::BendMod) {
            for (std::size_t i = 0; i < n; ++i) scratchWarpMod_[i] = std::clamp(((in1.bendMod != nullptr) ? in1.bendMod[i] : in1.bend) + 0.5f * (modL[i] + modR[i]) * mod.warpDepth, -1.0f, 1.0f);
            in1.bendMod = scratchWarpMod_.data();
        } else {
            for (std::size_t i = 0; i < n; ++i) scratchWarpMod_[i] = std::clamp(((in1.foldMod != nullptr) ? in1.foldMod[i] : in1.fold) + 0.5f * (modL[i] + modR[i]) * mod.warpDepth * 4.0f, 1.0f, 8.0f);
            in1.foldMod = scratchWarpMod_.data();
        }
    }

    static void applyAmpOrRingMod(Sample* outL, Sample* outR, const Sample* modL, const Sample* modR, const OscModParams& mod, std::size_t n) noexcept {
        for (std::size_t i = 0; i < n; ++i) {
            const Sample rL = (mod.ampMode == OscModAmpMode::RingMod) ? (outL[i] * modL[i]) : (outL[i] * (0.5f + 0.5f * modL[i]));
            const Sample rR = (mod.ampMode == OscModAmpMode::RingMod) ? (outR[i] * modR[i]) : (outR[i] * (0.5f + 0.5f * modR[i]));
            outL[i] += mod.ampMix * (rL - outL[i]); outR[i] += mod.ampMix * (rR - outR[i]);
        }
    }

    static void clearBuf(Sample* dst, std::size_t n) noexcept { std::fill_n(dst, n, 0.0f); }

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324)
#endif
    alignas(simd::kAlignment) std::array<Sample, kMax2xBlockSize> osc2BufL_{}, osc2BufR_{}, subBufL_{}, subBufR_{};
    std::array<bool, kMax2xBlockSize> osc2WrapBuf_{};
    alignas(simd::kAlignment) std::array<Sample, kMax2xBlockSize> scratchPhaseMod_{}, scratchWarpMod_{}, osOutL_{}, osOutR_{}, osSplitL_{}, osSplitR_{};
    UpsampledModBuffers up1_{}, up2_{}, upSub_{};
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

    Sample sampleRate_{ 48000.0f }, driftAlpha_{ 0.000036f };
    std::uint32_t voiceIndex_{ 0 };
    std::array<std::uint64_t, 3> driftRngState_{};
    std::array<Sample, 3> driftState_{};
    Oscillator osc1_{}, osc2_{}, subOsc_{};
    HalfBand2xDecimator decimatorL_{}, decimatorR_{}, splitDecimatorL_{}, splitDecimatorR_{};
    Sample xmodLp1_{ 0.0f }, xmodLp2_{ 0.0f }, fmPhaseAcc_{ 0.0f };
    SmoothedGain osc1GainL_{}, osc1GainR_{}, osc2GainL_{}, osc2GainR_{}, subGainL_{}, subGainR_{};
    std::array<FeedbackLoop, 3> feedbackLoops_{};
};

} // namespace shield::dsp
