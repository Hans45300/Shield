#pragma once

#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"
#include "dsp/core/StereoMixHelpers.h"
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
        xmodLp1_ = 0.0f;
        xmodLp2_ = 0.0f;
        fmPhaseAcc_ = 0.0f;
    }
    void render(Sample midiNote,
                const BaseShapeParams& osc1Shape, Sample osc1Slew, const OscillatorBlockInput& osc1InBase, Sample osc1Pan,
                const BaseShapeParams& osc2Shape, Sample osc2Slew, const OscillatorBlockInput& osc2InBase, Sample osc2Pan,
                const BaseShapeParams& subShape,  Sample subSlew,  const OscillatorBlockInput& subInBase,  Sample subPan,
                const OscModParams& mod,
                Sample* alignedOutL, Sample* alignedOutR,
                std::size_t numSamples) noexcept {
        OscillatorBlockInput in1 = osc1InBase; in1.baseMidiNote = midiNote;
        OscillatorBlockInput in2 = osc2InBase; in2.baseMidiNote = midiNote;
        OscillatorBlockInput inSub = subInBase; inSub.baseMidiNote = midiNote;

        const bool hasFm   = std::abs(mod.fmDepth) > 1e-5f;
        const bool hasWarp = std::abs(mod.warpDepth) > 1e-5f;
        const bool hasAmp  = mod.ampMix > 1e-5f;
        const bool hasSync = (mod.syncMode != OscModSyncMode::Off);
        const bool isXMod  = hasFm && (mod.fmMode == OscModFmMode::CrossMod);

        if (isXMod || hasSync) {
            renderSampleCoupled(osc1Shape, osc1Slew, in1, osc1Pan,
                                osc2Shape, osc2Slew, in2, osc2Pan,
                                subShape, subSlew, inSub, subPan,
                                mod, alignedOutL, alignedOutR, numSamples);
            return;
        }

        const bool needModSignal = hasFm || hasWarp || hasAmp;
        const bool useSubAsMod = (mod.source == OscModSource::Sub);

        // Calculer d'abord OSC 2 et SUB (pre-fader pour servir de modulateur)
        if (in2.level > 1e-5f || (needModSignal && !useSubAsMod)) {
            OscillatorBlockInput in2Pre = in2;
            in2Pre.level = 1.0f;
            osc2_.processBlockStereo(osc2Shape, osc2Slew, in2Pre, osc2BufL_.data(), osc2BufR_.data(), numSamples);
        } else {
            clearBuf(osc2BufL_.data(), numSamples);
            clearBuf(osc2BufR_.data(), numSamples);
        }

        if (inSub.level > 1e-5f || (needModSignal && useSubAsMod)) {
            OscillatorBlockInput inSubPre = inSub;
            inSubPre.level = 1.0f;
            subOsc_.processBlockStereo(subShape, subSlew, inSubPre, subBufL_.data(), subBufR_.data(), numSamples);
        } else {
            clearBuf(subBufL_.data(), numSamples);
            clearBuf(subBufR_.data(), numSamples);
        }

        const Sample* modL = useSubAsMod ? subBufL_.data() : osc2BufL_.data();
        const Sample* modR = useSubAsMod ? subBufR_.data() : osc2BufR_.data();

        if (hasFm) {
            prepareFmPhaseMod(modL, modR, mod, in1, numSamples);
            in1.phaseMod = scratchPhaseMod_.data();
        }
        if (hasWarp) {
            prepareWarpMod(modL, modR, mod, in1, numSamples);
        }

        osc1_.processBlockStereo(osc1Shape, osc1Slew, in1, alignedOutL, alignedOutR, numSamples);

        if (hasAmp) {
            applyAmpOrRingMod(alignedOutL, alignedOutR, modL, modR, mod, numSamples);
        }

        mix::applyConstantPowerPan(alignedOutL, alignedOutR, numSamples, osc1Pan);

        if (in2.level > 1e-5f) {
            applyGain(osc2BufL_.data(), in2.level, numSamples);
            applyGain(osc2BufR_.data(), in2.level, numSamples);
            mix::applyConstantPowerPan(osc2BufL_.data(), osc2BufR_.data(), numSamples, osc2Pan);
            mix::accumulateStereo(osc2BufL_.data(), osc2BufR_.data(), alignedOutL, alignedOutR, numSamples);
        }
        if (inSub.level > 1e-5f) {
            applyGain(subBufL_.data(), inSub.level, numSamples);
            applyGain(subBufR_.data(), inSub.level, numSamples);
            mix::applyConstantPowerPan(subBufL_.data(), subBufR_.data(), numSamples, subPan);
            mix::accumulateStereo(subBufL_.data(), subBufR_.data(), alignedOutL, alignedOutR, numSamples);
        }
    }
private:
    void renderSampleCoupled(const BaseShapeParams& osc1Shape, Sample osc1Slew, OscillatorBlockInput& in1, Sample osc1Pan,
                             const BaseShapeParams& osc2Shape, Sample osc2Slew, OscillatorBlockInput& in2, Sample osc2Pan,
                             const BaseShapeParams& subShape,  Sample subSlew,  OscillatorBlockInput& inSub, Sample subPan,
                             const OscModParams& mod,
                             Sample* outL, Sample* outR, std::size_t numSamples) noexcept {
        if (inSub.level > 1e-5f || mod.source == OscModSource::Sub) {
            OscillatorBlockInput inSubPre = inSub;
            inSubPre.level = 1.0f;
            subOsc_.processBlockStereo(subShape, subSlew, inSubPre, subBufL_.data(), subBufR_.data(), numSamples);
        } else {
            clearBuf(subBufL_.data(), numSamples);
            clearBuf(subBufR_.data(), numSamples);
        }

        const bool isXMod = (mod.fmMode == OscModFmMode::CrossMod) && (std::abs(mod.fmDepth) > 1e-5f);
        const bool isPm   = (mod.fmMode == OscModFmMode::PhaseMod) && (std::abs(mod.fmDepth) > 1e-5f);
        const bool isLinFm = (mod.fmMode == OscModFmMode::LinearFm) && (std::abs(mod.fmDepth) > 1e-5f);
        const Sample xmodScale = mod.fmDepth * 0.45f;
        const Sample pmScale   = mod.fmDepth * 0.50f;
        const Sample linFmInc  = mod.fmDepth * 2500.0f / sampleRate_;
        const Sample gain1 = in1.level;
        const Sample gain2 = in2.level;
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

            // Amortissement passe-bas 1-pôle léger anti-emballement sur la boucle X-Mod
            xmodLp1_ += 0.45f * (0.5f * (s1L + s1R) - xmodLp1_);
            xmodLp2_ += 0.45f * (0.5f * (s2L + s2R) - xmodLp2_);

            if (mod.ampMix > 1e-5f) {
                const Sample mL = (mod.source == OscModSource::Sub) ? subBufL_[i] : s2L;
                const Sample mR = (mod.source == OscModSource::Sub) ? subBufR_[i] : s2R;
                const Sample ringL = (mod.ampMode == OscModAmpMode::RingMod) ? (s1L * mL) : (s1L * (0.5f + 0.5f * mL));
                const Sample ringR = (mod.ampMode == OscModAmpMode::RingMod) ? (s1R * mR) : (s1R * (0.5f + 0.5f * mR));
                s1L += mod.ampMix * (ringL - s1L);
                s1R += mod.ampMix * (ringR - s1R);
            }

            outL[i] = s1L * gain1;
            outR[i] = s1R * gain1;
        }

        mix::applyConstantPowerPan(outL, outR, numSamples, osc1Pan);
        if (gain2 > 1e-5f) {
            applyGain(osc2BufL_.data(), gain2, numSamples);
            applyGain(osc2BufR_.data(), gain2, numSamples);
            mix::applyConstantPowerPan(osc2BufL_.data(), osc2BufR_.data(), numSamples, osc2Pan);
            mix::accumulateStereo(osc2BufL_.data(), osc2BufR_.data(), outL, outR, numSamples);
        }
        if (inSub.level > 1e-5f) {
            applyGain(subBufL_.data(), inSub.level, numSamples);
            applyGain(subBufR_.data(), inSub.level, numSamples);
            mix::applyConstantPowerPan(subBufL_.data(), subBufR_.data(), numSamples, subPan);
            mix::accumulateStereo(subBufL_.data(), subBufR_.data(), outL, outR, numSamples);
        }
    }

    void prepareFmPhaseMod(const Sample* modL, const Sample* modR, const OscModParams& mod,
                           const OscillatorBlockInput& in1, std::size_t numSamples) noexcept {
        const Sample scale = (mod.fmMode == OscModFmMode::LinearFm) ? (mod.fmDepth * 2500.0f / sampleRate_) : (mod.fmDepth * 0.50f);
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
    static void applyGain(Sample* dst, Sample g, std::size_t n) noexcept { for (std::size_t i = 0; i < n; ++i) dst[i] *= g; }

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324)
#endif
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> osc2BufL_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> osc2BufR_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> subBufL_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> subBufR_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> scratchPhaseMod_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> scratchWarpMod_{};
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

    Sample sampleRate_{ 48000.0f };
    Oscillator osc1_{}, osc2_{}, subOsc_{};
    Sample xmodLp1_{ 0.0f }, xmodLp2_{ 0.0f }, fmPhaseAcc_{ 0.0f };
};

} // namespace shield::dsp
