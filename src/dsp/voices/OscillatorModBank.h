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

    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > 0.0f) ? sampleRate : 48000.0f;
        osc1_.prepare(sampleRate_);
        osc2_.prepare(sampleRate_);
        subOsc_.prepare(sampleRate_);
        reset();
    }

    void reset() noexcept {
        osc1_.reset();
        osc2_.reset();
        subOsc_.reset();
        decimatorL_.reset();
        decimatorR_.reset();
        xmodLp1_ = 0.0f;
        xmodLp2_ = 0.0f;
        fmPhaseAcc_ = 0.0f;
        osc1GainL_.initialized = false;
        osc1GainR_.initialized = false;
        osc2GainL_.initialized = false;
        osc2GainR_.initialized = false;
        subGainL_.initialized = false;
        subGainR_.initialized = false;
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
        const bool hasFm   = std::abs(mod.fmDepth) > 1e-5f;
        const bool hasWarp = std::abs(mod.warpDepth) > 1e-5f;
        const bool hasAmp  = mod.ampMix > 1e-5f;
        const bool hasSync = (mod.syncMode != OscModSyncMode::Off);
        const bool use2x   = hasFm || hasWarp || hasAmp || hasSync;

        const Sample activeRate = use2x ? (sampleRate_ * 2.0f) : sampleRate_;
        const Sample maxDelay = static_cast<Sample>(kMaxFeedbackDelaySamples) * (activeRate / sampleRate_) - 2.0f;
        std::array<Sample, 3> feedbackDelaySamples{};
        for (std::size_t i = 0; i < feedback.size(); ++i) {
            const auto& params = feedback[i];
            const Sample transpose = std::isfinite(params.feedbackPitchSemitones)
                ? math::clamp(params.feedbackPitchSemitones, -24.0f, 24.0f) : 0.0f;
            const Sample tune = std::isfinite(params.feedbackFineTuneCents)
                ? math::clamp(params.feedbackFineTuneCents, -100.0f, 100.0f) * 0.01f : 0.0f;
            const Sample note = math::clamp(midiNote + transpose + tune, -126.0f, 126.0f);
            const Sample frequency = midiNoteToFrequency(note);
            const Sample delay = (std::isfinite(frequency) && frequency > 0.0f)
                ? activeRate / frequency : maxDelay;
            feedbackDelaySamples[i] = math::clamp(delay, 2.0f, maxDelay);
        }
        osc1_.setSampleRate(activeRate);
        osc2_.setSampleRate(activeRate);
        subOsc_.setSampleRate(activeRate);

        OscillatorBlockInput in1 = osc1InBase; in1.baseMidiNote = midiNote;
        OscillatorBlockInput in2 = osc2InBase; in2.baseMidiNote = midiNote;
        OscillatorBlockInput inSub = subInBase; inSub.baseMidiNote = midiNote;

        if (!use2x) {
            renderAtRate(sampleRate_, in1, osc1Shape, osc1Slew, osc1Pan,
                         in2, osc2Shape, osc2Slew, osc2Pan,
                         inSub, subShape, subSlew, subPan,
                         mod, feedback, feedbackDelaySamples, alignedOutL, alignedOutR, numSamples);
            return;
        }

        const std::size_t n2x = numSamples * 2;
        upsampleInput2x(in1, up1_, numSamples);
        upsampleInput2x(in2, up2_, numSamples);
        upsampleInput2x(inSub, upSub_, numSamples);

        renderAtRate(activeRate, in1, osc1Shape, osc1Slew, osc1Pan,
                     in2, osc2Shape, osc2Slew, osc2Pan,
                     inSub, subShape, subSlew, subPan,
                 mod, feedback, feedbackDelaySamples, osOutL_.data(), osOutR_.data(), n2x);

        decimatorL_.processBlock(osOutL_.data(), alignedOutL, numSamples);
        decimatorR_.processBlock(osOutR_.data(), alignedOutR, numSamples);
    }
private:
    struct UpsampledModBuffers {
        alignas(simd::kAlignment) std::array<Sample, kMax2xBlockSize> pitch{};
        alignas(simd::kAlignment) std::array<Sample, kMax2xBlockSize> phase{};
        alignas(simd::kAlignment) std::array<Sample, kMax2xBlockSize> stretch{};
        alignas(simd::kAlignment) std::array<Sample, kMax2xBlockSize> bend{};
        alignas(simd::kAlignment) std::array<Sample, kMax2xBlockSize> fold{};
    };

    static void upsampleArray2x(const Sample*& ptr, Sample* dst, std::size_t n1x) noexcept {
        if (ptr == nullptr) return;
        for (std::size_t i = 0; i < n1x; ++i) {
            const Sample a = ptr[i];
            const Sample b = (i + 1 < n1x) ? ptr[i + 1] : a;
            dst[i * 2]     = a;
            dst[i * 2 + 1] = 0.5f * (a + b);
        }
        ptr = dst;
    }

    static void upsampleInput2x(OscillatorBlockInput& in, UpsampledModBuffers& bufs, std::size_t n1x) noexcept {
        upsampleArray2x(in.pitchModSemis,   bufs.pitch.data(),   n1x);
        upsampleArray2x(in.phaseMod,        bufs.phase.data(),   n1x);
        upsampleArray2x(in.phaseStretchMod, bufs.stretch.data(), n1x);
        upsampleArray2x(in.bendMod,         bufs.bend.data(),    n1x);
        upsampleArray2x(in.foldMod,         bufs.fold.data(),    n1x);
    }

    void renderAtRate(Sample rate,
                      OscillatorBlockInput& in1, const BaseShapeParams& osc1Shape, Sample osc1Slew, Sample osc1Pan,
                      OscillatorBlockInput& in2, const BaseShapeParams& osc2Shape, Sample osc2Slew, Sample osc2Pan,
                      OscillatorBlockInput& inSub, const BaseShapeParams& subShape, Sample subSlew, Sample subPan,
                      const OscModParams& mod,
                      const std::array<OscillatorFeedbackParams, 3>& feedback,
                      const std::array<Sample, 3>& feedbackDelaySamples,
                      Sample* outL, Sample* outR, std::size_t numSamples) noexcept {
        const Sample targetLevel1 = math::clamp(in1.level, 0.0f, 1.0f);
        const Sample targetLevel2 = math::clamp(in2.level, 0.0f, 1.0f);
        const Sample targetSubLevel = math::clamp(inSub.level, 0.0f, 1.0f);
        const bool hasFm   = std::abs(mod.fmDepth) > 1e-5f;
        const bool hasWarp = std::abs(mod.warpDepth) > 1e-5f;
        const bool hasAmp  = mod.ampMix > 1e-5f;
        const bool hasSync = (mod.syncMode != OscModSyncMode::Off);
        const bool isXMod  = hasFm && (mod.fmMode == OscModFmMode::CrossMod);

        if (isXMod || hasSync) {
            renderSampleCoupled(rate, osc1Shape, osc1Slew, in1, osc1Pan,
                                osc2Shape, osc2Slew, in2, osc2Pan,
                                subShape, subSlew, inSub, subPan,
                                mod, feedback, feedbackDelaySamples,
                                targetLevel1, targetLevel2, targetSubLevel,
                                outL, outR, numSamples);
            return;
        }

        const bool needModSignal = hasFm || hasWarp || hasAmp;
        const bool useSubAsMod = (mod.source == OscModSource::Sub);

        if (needsSource(targetLevel2, osc2GainL_, osc2GainR_)
            || (needModSignal && !useSubAsMod)) {
            OscillatorBlockInput in2Pre = in2; in2Pre.level = 1.0f;
            osc2_.processBlockStereo(osc2Shape, osc2Slew, in2Pre, osc2BufL_.data(), osc2BufR_.data(), numSamples);
        } else {
            clearBuf(osc2BufL_.data(), numSamples); clearBuf(osc2BufR_.data(), numSamples);
        }

        if (needsSource(targetSubLevel, subGainL_, subGainR_)
            || (needModSignal && useSubAsMod)) {
            OscillatorBlockInput inSubPre = inSub; inSubPre.level = 1.0f;
            subOsc_.processBlockStereo(subShape, subSlew, inSubPre, subBufL_.data(), subBufR_.data(), numSamples);
        } else {
            clearBuf(subBufL_.data(), numSamples); clearBuf(subBufR_.data(), numSamples);
        }

        const Sample* modL = useSubAsMod ? subBufL_.data() : osc2BufL_.data();
        const Sample* modR = useSubAsMod ? subBufR_.data() : osc2BufR_.data();

        if (hasFm) { prepareFmPhaseMod(rate, modL, modR, mod, in1, numSamples); in1.phaseMod = scratchPhaseMod_.data(); }
        if (hasWarp) { prepareWarpMod(modL, modR, mod, in1, numSamples); }

        OscillatorBlockInput in1Pre = in1;
        in1Pre.level = 1.0f;
        osc1_.processBlockStereo(
            osc1Shape, osc1Slew, in1Pre, outL, outR, numSamples);
        if (hasAmp) { applyAmpOrRingMod(outL, outR, modL, modR, mod, numSamples); }

        mixSmoothedSources(rate,
                           feedback, feedbackDelaySamples,
                           targetLevel1, osc1Pan,
                           targetLevel2, osc2Pan,
                           targetSubLevel, subPan,
                           outL, outR,
                           osc2BufL_.data(), osc2BufR_.data(),
                           subBufL_.data(), subBufR_.data(),
                           numSamples);
    }
    void renderSampleCoupled(Sample rate,
                             const BaseShapeParams& osc1Shape, Sample osc1Slew, OscillatorBlockInput& in1, Sample osc1Pan,
                             const BaseShapeParams& osc2Shape, Sample osc2Slew, OscillatorBlockInput& in2, Sample osc2Pan,
                             const BaseShapeParams& subShape,  Sample subSlew,  OscillatorBlockInput& inSub, Sample subPan,
                             const OscModParams& mod,
                             const std::array<OscillatorFeedbackParams, 3>& feedback,
                             const std::array<Sample, 3>& feedbackDelaySamples,
                             Sample targetLevel1, Sample targetLevel2, Sample targetSubLevel,
                             Sample* outL, Sample* outR, std::size_t numSamples) noexcept {
        if (needsSource(targetSubLevel, subGainL_, subGainR_)
            || mod.source == OscModSource::Sub) {
            OscillatorBlockInput inSubPre = inSub;
            inSubPre.level = 1.0f;
            subOsc_.processBlockStereo(subShape, subSlew, inSubPre, subBufL_.data(), subBufR_.data(), numSamples);
        } else {
            clearBuf(subBufL_.data(), numSamples);
            clearBuf(subBufR_.data(), numSamples);
        }

        const bool isXMod  = (mod.fmMode == OscModFmMode::CrossMod) && (std::abs(mod.fmDepth) > 1e-5f);
        const bool isPm    = (mod.fmMode == OscModFmMode::PhaseMod) && (std::abs(mod.fmDepth) > 1e-5f);
        const bool isLinFm = (mod.fmMode == OscModFmMode::LinearFm) && (std::abs(mod.fmDepth) > 1e-5f);
        const Sample xmodScale = mod.fmDepth * 0.45f;
        const Sample pmScale   = mod.fmDepth * 0.50f;
        const Sample linFmInc  = mod.fmDepth * 2500.0f / rate;
        in1.level = 1.0f;
        in2.level = 1.0f;

        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample extraPm2 = isXMod ? (xmodLp1_ * xmodScale) : 0.0f;
            Sample s2L = 0.0f, s2R = 0.0f;
            bool osc2Wrapped = false;
            osc2_.processSampleStereo(osc2Shape, osc2Slew, in2, i, extraPm2, false, false, s2L, s2R, osc2Wrapped);
            osc2BufL_[i] = s2L;
            osc2BufR_[i] = s2R;

            const Sample modMono = (mod.source == OscModSource::Sub)
                ? 0.5f * (subBufL_[i] + subBufR_[i])
                : 0.5f * (s2L + s2R);

            Sample extraPm1 = 0.0f;
            if (isXMod)      extraPm1 = xmodLp2_ * xmodScale;
            else if (isPm)   extraPm1 = modMono * pmScale;
            else if (isLinFm) {
                fmPhaseAcc_ = math::wrapPhase(fmPhaseAcc_ + modMono * linFmInc);
                extraPm1 = fmPhaseAcc_;
            }

            const bool doSync = (mod.source == OscModSource::Sub)
                ? (i > 0 && subBufL_[i - 1] < 0.0f && subBufL_[i] >= 0.0f)
                : osc2Wrapped;

            Sample s1L = 0.0f, s1R = 0.0f;
            bool osc1Wrapped = false;
            osc1_.processSampleStereo(osc1Shape, osc1Slew, in1, i, extraPm1,
                                      doSync && (mod.syncMode == OscModSyncMode::HardSync),
                                      doSync && (mod.syncMode == OscModSyncMode::SoftSync),
                                      s1L, s1R, osc1Wrapped);

            xmodLp1_ += 0.45f * (0.5f * (s1L + s1R) - xmodLp1_);
            xmodLp2_ += 0.45f * (0.5f * (s2L + s2R) - xmodLp2_);

            if (mod.ampMix > 1e-5f) {
                const Sample mL = (mod.source == OscModSource::Sub) ? subBufL_[i] : s2L;
                const Sample mR = (mod.source == OscModSource::Sub) ? subBufR_[i] : s2R;
                const Sample ringL = (mod.ampMode == OscModAmpMode::RingMod)
                    ? (s1L * mL) : (s1L * (0.5f + 0.5f * mL));
                const Sample ringR = (mod.ampMode == OscModAmpMode::RingMod)
                    ? (s1R * mR) : (s1R * (0.5f + 0.5f * mR));
                s1L += mod.ampMix * (ringL - s1L);
                s1R += mod.ampMix * (ringR - s1R);
            }
            outL[i] = s1L;
            outR[i] = s1R;
        }

        mixSmoothedSources(rate,
                           feedback, feedbackDelaySamples,
                           targetLevel1, osc1Pan,
                           targetLevel2, osc2Pan,
                           targetSubLevel, subPan,
                           outL, outR,
                           osc2BufL_.data(), osc2BufR_.data(),
                           subBufL_.data(), subBufR_.data(),
                           numSamples);
    }
    void mixSmoothedSources(
        Sample rate,
        const std::array<OscillatorFeedbackParams, 3>& feedback,
        const std::array<Sample, 3>& feedbackDelaySamples,
        Sample targetLevel1, Sample targetPan1,
        Sample targetLevel2, Sample targetPan2,
        Sample targetSubLevel, Sample targetSubPan,
        Sample* outL, Sample* outR,
        const Sample* osc2L, const Sample* osc2R,
        const Sample* subL, const Sample* subR,
        std::size_t numSamples) noexcept {
        const Sample coefficient =
            static_cast<Sample>(1.0) -
            std::exp(static_cast<Sample>(-1.0) /
                     (rate * static_cast<Sample>(0.005)));
        const Sample feedbackSmoothing = static_cast<Sample>(1.0) -
            std::exp(static_cast<Sample>(-1.0) / (rate * static_cast<Sample>(0.005)));

        Sample target1L = 0.0f, target1R = 0.0f;
        Sample target2L = 0.0f, target2R = 0.0f;
        Sample targetSubL = 0.0f, targetSubR = 0.0f;
        constantPowerGains(targetLevel1, targetPan1, target1L, target1R);
        constantPowerGains(targetLevel2, targetPan2, target2L, target2R);
        constantPowerGains(
            targetSubLevel, targetSubPan, targetSubL, targetSubR);

        initializeGain(osc1GainL_, target1L);
        initializeGain(osc1GainR_, target1R);
        initializeGain(osc2GainL_, target2L);
        initializeGain(osc2GainR_, target2R);
        initializeGain(subGainL_, targetSubL);
        initializeGain(subGainR_, targetSubR);

        for (std::size_t i = 0; i < numSamples; ++i) {
            advanceGain(osc1GainL_, target1L, coefficient);
            advanceGain(osc1GainR_, target1R, coefficient);
            advanceGain(osc2GainL_, target2L, coefficient);
            advanceGain(osc2GainR_, target2R, coefficient);
            advanceGain(subGainL_, targetSubL, coefficient);
            advanceGain(subGainR_, targetSubR, coefficient);

            const auto source1 = feedbackLoops_[0].process(
                outL[i] * osc1GainL_.current, outR[i] * osc1GainR_.current,
                feedback[0].feedbackAmount, feedbackDelaySamples[0], feedbackSmoothing);
            const auto source2 = feedbackLoops_[1].process(
                osc2L[i] * osc2GainL_.current, osc2R[i] * osc2GainR_.current,
                feedback[1].feedbackAmount, feedbackDelaySamples[1], feedbackSmoothing);
            const auto sourceSub = feedbackLoops_[2].process(
                subL[i] * subGainL_.current, subR[i] * subGainR_.current,
                feedback[2].feedbackAmount, feedbackDelaySamples[2], feedbackSmoothing);
            outL[i] = source1[0] + source2[0] + sourceSub[0];
            outR[i] = source1[1] + source2[1] + sourceSub[1];
        }
    }

    struct FeedbackLoop {
        static constexpr std::size_t kBufferSize = kMaxFeedbackDelaySamples * 2;

        void reset() noexcept {
            writePos = 0;
            validSamples = 0;
            initialized = false;
        }

        std::array<Sample, 2> process(Sample inputL, Sample inputR, Sample targetAmount,
                                     Sample targetDelay,
                                     Sample smoothing = 0.0f) noexcept {
            targetAmount = std::isfinite(targetAmount)
                ? math::clamp(targetAmount, -1.0f, 1.0f) : 0.0f;
            targetDelay = std::isfinite(targetDelay)
                ? math::clamp(targetDelay, 2.0f, static_cast<Sample>(kBufferSize - 2)) : 2.0f;
            if (!initialized) {
                amount = targetAmount;
                delaySamples = targetDelay;
                initialized = true;
            } else {
                amount += smoothing * (targetAmount - amount);
                delaySamples += smoothing * (targetDelay - delaySamples);
            }

            const auto integerDelay = static_cast<std::size_t>(delaySamples);
            const Sample fraction = delaySamples - static_cast<Sample>(integerDelay);
            const std::size_t index0 = (writePos + kBufferSize - integerDelay) % kBufferSize;
            const std::size_t index1 = (index0 + kBufferSize - 1) % kBufferSize;
            const Sample sampleL0 = (integerDelay <= validSamples) ? left[index0] : 0.0f;
            const Sample sampleL1 = (integerDelay + 1 <= validSamples) ? left[index1] : 0.0f;
            const Sample sampleR0 = (integerDelay <= validSamples) ? right[index0] : 0.0f;
            const Sample sampleR1 = (integerDelay + 1 <= validSamples) ? right[index1] : 0.0f;
            const Sample delayedL = sampleL0 + fraction * (sampleL1 - sampleL0);
            const Sample delayedR = sampleR0 + fraction * (sampleR1 - sampleR0);
            const Sample outputL = bounded(inputL + delayedL * amount);
            const Sample outputR = bounded(inputR + delayedR * amount);
            left[writePos] = outputL;
            right[writePos] = outputR;
            writePos = (writePos + 1) % kBufferSize;
            validSamples = std::min(validSamples + 1, kBufferSize);
            return { outputL, outputR };
        }

    private:
        static Sample bounded(Sample value) noexcept {
            return std::isfinite(value) ? std::clamp(value, -8.0f, 8.0f) : 0.0f;
        }

        std::array<Sample, kBufferSize> left{};
        std::array<Sample, kBufferSize> right{};
        std::size_t writePos{ 0 };
        std::size_t validSamples{ 0 };
        Sample amount{ 0.0f };
        Sample delaySamples{ 2.0f };
        bool initialized{ false };
    };

    struct SmoothedGain {
        Sample current{ 0.0f };
        bool initialized{ false };
    };

    static bool needsSource(
        Sample targetLevel,
        const SmoothedGain& gainL,
        const SmoothedGain& gainR) noexcept {
        return targetLevel > static_cast<Sample>(1e-5)
            || (std::abs(gainL.current) > static_cast<Sample>(1e-5)
                && gainL.initialized)
            || (std::abs(gainR.current) > static_cast<Sample>(1e-5)
                && gainR.initialized);
    }

    static void initializeGain(
        SmoothedGain& gain,
        Sample target) noexcept {
        if (!gain.initialized) {
            gain.current = target;
            gain.initialized = true;
        }
    }

    static void advanceGain(
        SmoothedGain& gain,
        Sample target,
        Sample coefficient) noexcept {
        gain.current += coefficient * (target - gain.current);
    }

    static void constantPowerGains(
        Sample level,
        Sample pan,
        Sample& gainL,
        Sample& gainR) noexcept {
        constexpr Sample kSqrt2 =
            static_cast<Sample>(1.41421356237309504880);
        const Sample safeLevel = std::isfinite(level)
            ? math::clamp(level, 0.0f, 1.0f)
            : 0.0f;
        const Sample safePan = std::isfinite(pan)
            ? math::clamp(pan, -1.0f, 1.0f)
            : 0.0f;
        const Sample angle =
            (safePan + static_cast<Sample>(1.0)) *
            static_cast<Sample>(0.78539816339744830962);
        gainL = safeLevel * std::cos(angle) * kSqrt2;
        gainR = safeLevel * std::sin(angle) * kSqrt2;
    }

    void prepareFmPhaseMod(Sample rate, const Sample* modL, const Sample* modR, const OscModParams& mod,
                           const OscillatorBlockInput& in1, std::size_t numSamples) noexcept {
        const Sample scale = (mod.fmMode == OscModFmMode::LinearFm) ? (mod.fmDepth * 2500.0f / rate) : (mod.fmDepth * 0.50f);
        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample m = 0.5f * (modL[i] + modR[i]);
            Sample pm = 0.0f;
            if (mod.fmMode == OscModFmMode::LinearFm) {
                fmPhaseAcc_ = math::wrapPhase(fmPhaseAcc_ + m * scale);
                pm = fmPhaseAcc_;
            } else {
                pm = m * scale;
            }
            const Sample basePm = (in1.phaseMod != nullptr) ? in1.phaseMod[i] : 0.0f;
            scratchPhaseMod_[i] = math::wrapPhase(basePm + pm);
        }
    }

    void prepareWarpMod(const Sample* modL, const Sample* modR, const OscModParams& mod,
                        OscillatorBlockInput& in1, std::size_t numSamples) noexcept {
        if (mod.warpMode == OscModWarpMode::BendMod) {
            for (std::size_t i = 0; i < numSamples; ++i) {
                const Sample base = (in1.bendMod != nullptr) ? in1.bendMod[i] : in1.bend;
                scratchWarpMod_[i] = std::clamp(base + 0.5f * (modL[i] + modR[i]) * mod.warpDepth, -1.0f, 1.0f);
            }
            in1.bendMod = scratchWarpMod_.data();
        } else {
            for (std::size_t i = 0; i < numSamples; ++i) {
                const Sample base = (in1.foldMod != nullptr) ? in1.foldMod[i] : in1.fold;
                scratchWarpMod_[i] = std::clamp(base + 0.5f * (modL[i] + modR[i]) * mod.warpDepth * 4.0f, 1.0f, 8.0f);
            }
            in1.foldMod = scratchWarpMod_.data();
        }
    }

    static void applyAmpOrRingMod(Sample* outL, Sample* outR, const Sample* modL, const Sample* modR,
                                  const OscModParams& mod, std::size_t numSamples) noexcept {
        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample rL = (mod.ampMode == OscModAmpMode::RingMod) ? (outL[i] * modL[i]) : (outL[i] * (0.5f + 0.5f * modL[i]));
            const Sample rR = (mod.ampMode == OscModAmpMode::RingMod) ? (outR[i] * modR[i]) : (outR[i] * (0.5f + 0.5f * modR[i]));
            outL[i] += mod.ampMix * (rL - outL[i]);
            outR[i] += mod.ampMix * (rR - outR[i]);
        }
    }

    static void clearBuf(Sample* dst, std::size_t n) noexcept { std::fill_n(dst, n, 0.0f); }

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324)
#endif
    alignas(simd::kAlignment) std::array<Sample, kMax2xBlockSize> osc2BufL_{};
    alignas(simd::kAlignment) std::array<Sample, kMax2xBlockSize> osc2BufR_{};
    alignas(simd::kAlignment) std::array<Sample, kMax2xBlockSize> subBufL_{};
    alignas(simd::kAlignment) std::array<Sample, kMax2xBlockSize> subBufR_{};
    alignas(simd::kAlignment) std::array<Sample, kMax2xBlockSize> scratchPhaseMod_{};
    alignas(simd::kAlignment) std::array<Sample, kMax2xBlockSize> scratchWarpMod_{};
    alignas(simd::kAlignment) std::array<Sample, kMax2xBlockSize> osOutL_{};
    alignas(simd::kAlignment) std::array<Sample, kMax2xBlockSize> osOutR_{};
    UpsampledModBuffers up1_{}, up2_{}, upSub_{};
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

    Sample sampleRate_{ 48000.0f };
    Oscillator osc1_{}, osc2_{}, subOsc_{};
    HalfBand2xDecimator decimatorL_{}, decimatorR_{};
    Sample xmodLp1_{ 0.0f }, xmodLp2_{ 0.0f }, fmPhaseAcc_{ 0.0f };
    SmoothedGain osc1GainL_{}, osc1GainR_{};
    SmoothedGain osc2GainL_{}, osc2GainR_{};
    SmoothedGain subGainL_{}, subGainR_{};
    std::array<FeedbackLoop, 3> feedbackLoops_{};
};

} // namespace shield::dsp
