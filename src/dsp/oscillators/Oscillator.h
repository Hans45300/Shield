#pragma once

#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"
#include "dsp/core/PhaseAccumulator.h"
#include "dsp/core/PitchUtils.h"
#include "dsp/shapes/ShapeEngine.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace shield::dsp {

inline constexpr std::size_t kMaxUnisonVoices = 8;

struct OscillatorBlockInput {
    Sample baseMidiNote{ static_cast<Sample>(60.0) };

    Sample pitchSemis{ static_cast<Sample>(0.0) };
    Sample pitchCents{ static_cast<Sample>(0.0) };
    Sample phaseOffset{ static_cast<Sample>(0.0) };
    Sample phaseStretch{ static_cast<Sample>(1.0) };
    Sample bend{ static_cast<Sample>(0.0) };
    Sample fold{ static_cast<Sample>(1.0) };
    Sample foldOffset{ static_cast<Sample>(0.0) };
    Sample level{ static_cast<Sample>(0.8) };
    Sample stereoPhaseOffset{ static_cast<Sample>(0.0) };
    Sample skew{ static_cast<Sample>(0.5) };
    Sample rectify{ static_cast<Sample>(0.0) };
    Sample syncDirection_{ static_cast<Sample>(1.0) };

    std::uint8_t unisonVoices{ 1 };
    Sample unisonDetune{ static_cast<Sample>(0.2) };
    Sample unisonHarmonize{ static_cast<Sample>(0.0) };
    Sample unisonSpread{ static_cast<Sample>(0.85) };
    const Sample* pitchModSemis{ nullptr };
    const Sample* phaseMod{ nullptr };
    const Sample* phaseStretchMod{ nullptr };
    const Sample* bendMod{ nullptr };
    const Sample* foldMod{ nullptr };
};

class Oscillator {
public:
    Oscillator() noexcept = default;

    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = sampleRate;
        invSampleRate_ = (sampleRate > static_cast<Sample>(0.0))
            ? (static_cast<Sample>(1.0) / sampleRate)
            : static_cast<Sample>(0.0);
        for (std::size_t u = 0; u < kMaxUnisonVoices; ++u) {
            unisonEnginesL_[u].prepare(sampleRate);
            unisonEnginesR_[u].prepare(sampleRate);
        }
        reset();
    }

    void setSampleRate(Sample sampleRate) noexcept {
        if (std::abs(sampleRate_ - sampleRate) <= static_cast<Sample>(1e-3)) return;
        sampleRate_ = (sampleRate > static_cast<Sample>(0.0)) ? sampleRate : static_cast<Sample>(48000.0);
        invSampleRate_ = static_cast<Sample>(1.0) / sampleRate_;
        for (std::size_t u = 0; u < kMaxUnisonVoices; ++u) {
            unisonEnginesL_[u].prepare(sampleRate_);
            unisonEnginesR_[u].prepare(sampleRate_);
        }
    }

    void reset(Sample startPhase = static_cast<Sample>(0.0)) noexcept {
        for (std::size_t u = 0; u < kMaxUnisonVoices; ++u) {
            const Sample voiceSpreadPhase = (u == 0)
                ? startPhase
                : math::wrapPhase(startPhase + static_cast<Sample>(u) * static_cast<Sample>(0.6180339887));
            unisonPhases_[u].reset(voiceSpreadPhase);
            unisonEnginesL_[u].reset();
            unisonEnginesR_[u].reset();
            syncDirection_ = static_cast<Sample>(1.0);
        }
    }

    Sample currentPhase() const noexcept {
        return unisonPhases_[0].currentPhase();
    }
    void processBlock(const BaseShapeParams& baseShape,
                      Sample edgeSlewAmount,
                      const OscillatorBlockInput& in,
                      Sample* alignedOutput,
                      std::size_t numSamples) noexcept {
        if (numSamples == 0) {
            return;
        }

        computePhasesAndIncrements(unisonPhases_[0], in, static_cast<Sample>(0.0), numSamples);
        const ShapeChainConfig chain = buildChainConfig(baseShape, edgeSlewAmount, in);
        const ShapeAudioRateMod audioMod{ in.phaseStretchMod, in.bendMod, in.foldMod };

        unisonEnginesL_[0].processBlock(chain, phaseBuffer_.data(), dtBuffer_.data(), alignedOutput, numSamples, audioMod);
        applyGain(alignedOutput, in.level, numSamples);
    }

    void processBlockStereo(const BaseShapeParams& baseShape,
                            Sample edgeSlewAmount,
                            const OscillatorBlockInput& in,
                            Sample* alignedOutL,
                            Sample* alignedOutR,
                            std::size_t numSamples,
                            bool* outVoice0Wrapped = nullptr) noexcept {
        if (numSamples == 0) {
            return;
        }

        if (outVoice0Wrapped != nullptr) {
            Sample prevPhase = unisonPhases_[0].currentPhase();
            const Sample baseNote0 = in.baseMidiNote + in.pitchSemis + (in.pitchCents * static_cast<Sample>(0.01));
            const Sample maxDetuneSemis = (in.unisonVoices > 1) ? (in.unisonDetune * static_cast<Sample>(0.50)) : static_cast<Sample>(0.0);
            const Sample extraSemis0 = (in.unisonVoices > 1) ? -maxDetuneSemis : static_cast<Sample>(0.0);
            const Sample note0 = baseNote0 + extraSemis0;
            const Sample constDt0 = midiNoteToPhaseIncrement(note0, invSampleRate_);
            PhaseAccumulator probe = unisonPhases_[0];
            for (std::size_t i = 0; i < numSamples; ++i) {
                const Sample dt = (in.pitchModSemis != nullptr)
                    ? midiNoteToPhaseIncrement(note0 + in.pitchModSemis[i], invSampleRate_)
                    : constDt0;
                const Sample rawPhase = probe.tick(dt);
                outVoice0Wrapped[i] = (rawPhase < prevPhase);
                prevPhase = rawPhase;
            }
        }

        const std::size_t voices = static_cast<std::size_t>(
            std::clamp<int>(static_cast<int>(in.unisonVoices), 1, static_cast<int>(kMaxUnisonVoices)));

        const ShapeChainConfig chain = buildChainConfig(baseShape, edgeSlewAmount, in);
        const ShapeAudioRateMod audioMod{ in.phaseStretchMod, in.bendMod, in.foldMod };
        const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);

        if (voices == 1) {
            computePhasesAndIncrements(unisonPhases_[0], in, static_cast<Sample>(0.0), numSamples);
            unisonEnginesL_[0].processBlock(chain, phaseBuffer_.data(), dtBuffer_.data(), alignedOutL, numSamples, audioMod);
            applyGain(alignedOutL, in.level, numSamples);

            if (math::abs(in.stereoPhaseOffset) <= static_cast<Sample>(1e-5)) {
                for (std::size_t i = 0; i < vecEnd; i += simd::kWidth) {
                    simd::store(&alignedOutR[i], simd::load(&alignedOutL[i]));
                }
                for (std::size_t i = vecEnd; i < numSamples; ++i) {
                    alignedOutR[i] = alignedOutL[i];
                }
            } else {
                const simd::Batch<Sample> offsetBatch(in.stereoPhaseOffset);
                for (std::size_t i = 0; i < vecEnd; i += simd::kWidth) {
                    simd::store(&phaseBuffer_[i], math::wrapPhase(simd::load(&phaseBuffer_[i]) + offsetBatch));
                }
                for (std::size_t i = vecEnd; i < numSamples; ++i) {
                    phaseBuffer_[i] = math::wrapPhase(phaseBuffer_[i] + in.stereoPhaseOffset);
                }
                unisonEnginesR_[0].processBlock(chain, phaseBuffer_.data(), dtBuffer_.data(), alignedOutR, numSamples, audioMod);
                applyGain(alignedOutR, in.level, numSamples);
            }
            return;
        }
        const simd::Batch<Sample> zeroBatch(static_cast<Sample>(0.0));
        for (std::size_t i = 0; i < vecEnd; i += simd::kWidth) {
            simd::store(&alignedOutL[i], zeroBatch);
            simd::store(&alignedOutR[i], zeroBatch);
        }
        for (std::size_t i = vecEnd; i < numSamples; ++i) {
            alignedOutL[i] = static_cast<Sample>(0.0);
            alignedOutR[i] = static_cast<Sample>(0.0);
        }

        constexpr std::array<Sample, 4> kHarmonicIntervals = {
            static_cast<Sample>(0.0),
            static_cast<Sample>(12.0),
            static_cast<Sample>(7.0),
            static_cast<Sample>(24.0)
        };

        const Sample normGain = in.level / std::sqrt(static_cast<Sample>(voices));
        const Sample maxDetuneSemis = in.unisonDetune * static_cast<Sample>(0.50);
        const bool hasStereoOffset = math::abs(in.stereoPhaseOffset) > static_cast<Sample>(1e-5);

        for (std::size_t u = 0; u < voices; ++u) {
            const Sample normPos = (static_cast<Sample>(2.0 * u) / static_cast<Sample>(voices - 1)) - static_cast<Sample>(1.0);
            const std::size_t pairIdx = std::min<std::size_t>(3, (u + 1) / 2);
            const Sample sign = (normPos >= static_cast<Sample>(0.0)) ? static_cast<Sample>(1.0) : static_cast<Sample>(-1.0);

            const Sample detuneSemis = normPos * maxDetuneSemis;
            const Sample harmSemis   = sign * kHarmonicIntervals[pairIdx] * in.unisonHarmonize;

            computePhasesAndIncrements(unisonPhases_[u], in, detuneSemis + harmSemis, numSamples);
            unisonEnginesL_[u].processBlock(chain, phaseBuffer_.data(), dtBuffer_.data(), tempVoiceBuf_.data(), numSamples, audioMod);

            const Sample panAngle = (normPos * in.unisonSpread + static_cast<Sample>(1.0)) * static_cast<Sample>(0.78539816339);

            const Sample gainL = std::cos(panAngle) * normGain;
            const Sample gainR = std::sin(panAngle) * normGain;

            const simd::Batch<Sample> gLBatch(gainL);
            for (std::size_t i = 0; i < vecEnd; i += simd::kWidth) {
                simd::store(&alignedOutL[i], simd::load(&alignedOutL[i]) + simd::load(&tempVoiceBuf_[i]) * gLBatch);
            }
            for (std::size_t i = vecEnd; i < numSamples; ++i) {
                alignedOutL[i] += tempVoiceBuf_[i] * gainL;
            }

            if (hasStereoOffset) {
                const simd::Batch<Sample> offsetBatch(in.stereoPhaseOffset);
                for (std::size_t i = 0; i < vecEnd; i += simd::kWidth) {
                    simd::store(&phaseBuffer_[i], math::wrapPhase(simd::load(&phaseBuffer_[i]) + offsetBatch));
                }
                for (std::size_t i = vecEnd; i < numSamples; ++i) {
                    phaseBuffer_[i] = math::wrapPhase(phaseBuffer_[i] + in.stereoPhaseOffset);
                }
                unisonEnginesR_[u].processBlock(chain, phaseBuffer_.data(), dtBuffer_.data(), tempVoiceBuf_.data(), numSamples, audioMod);
            }

            const simd::Batch<Sample> gRBatch(gainR);
            for (std::size_t i = 0; i < vecEnd; i += simd::kWidth) {
                simd::store(&alignedOutR[i], simd::load(&alignedOutR[i]) + simd::load(&tempVoiceBuf_[i]) * gRBatch);
            }
            for (std::size_t i = vecEnd; i < numSamples; ++i) {
                alignedOutR[i] += tempVoiceBuf_[i] * gainR;
            }
        }
    }
    void processBlockStereoSynced(const BaseShapeParams& baseShape,
                                  Sample edgeSlewAmount,
                                  const OscillatorBlockInput& in,
                                  const Sample* extraPhaseMod,
                                  const bool* syncTriggers,
                                  bool isHardSync,
                                  bool isSoftSync,
                                  Sample* alignedOutL,
                                  Sample* alignedOutR,
                                  std::size_t numSamples) noexcept {
        if (numSamples == 0) return;

        const std::size_t voices = static_cast<std::size_t>(
            std::clamp<int>(static_cast<int>(in.unisonVoices), 1, static_cast<int>(kMaxUnisonVoices)));
        const ShapeChainConfig chain = buildChainConfig(baseShape, edgeSlewAmount, in);
        const ShapeAudioRateMod audioMod{ in.phaseStretchMod, in.bendMod, in.foldMod };
        const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
        const bool hasStereoOffset = math::abs(in.stereoPhaseOffset) > static_cast<Sample>(1e-5);

        if (voices == 1) {
            computeSyncedPhasesAndIncrements(0, in, static_cast<Sample>(0.0), extraPhaseMod,
                                             syncTriggers, isHardSync, isSoftSync, syncDirection_, numSamples);
            unisonEnginesL_[0].processBlock(chain, phaseBuffer_.data(), dtBuffer_.data(), alignedOutL, numSamples, audioMod);
            applyGain(alignedOutL, in.level, numSamples);

            if (!hasStereoOffset) {
                for (std::size_t i = 0; i < vecEnd; i += simd::kWidth) simd::store(&alignedOutR[i], simd::load(&alignedOutL[i]));
                for (std::size_t i = vecEnd; i < numSamples; ++i) alignedOutR[i] = alignedOutL[i];
            } else {
                const simd::Batch<Sample> offsetBatch(in.stereoPhaseOffset);
                for (std::size_t i = 0; i < vecEnd; i += simd::kWidth) {
                    simd::store(&phaseBuffer_[i], math::wrapPhase(simd::load(&phaseBuffer_[i]) + offsetBatch));
                }
                for (std::size_t i = vecEnd; i < numSamples; ++i) phaseBuffer_[i] = math::wrapPhase(phaseBuffer_[i] + in.stereoPhaseOffset);
                unisonEnginesR_[0].processBlock(chain, phaseBuffer_.data(), dtBuffer_.data(), alignedOutR, numSamples, audioMod);
                applyGain(alignedOutR, in.level, numSamples);
            }
            return;
        }

        const simd::Batch<Sample> zeroBatch(static_cast<Sample>(0.0));
        for (std::size_t i = 0; i < vecEnd; i += simd::kWidth) {
            simd::store(&alignedOutL[i], zeroBatch);
            simd::store(&alignedOutR[i], zeroBatch);
        }
        for (std::size_t i = vecEnd; i < numSamples; ++i) alignedOutL[i] = alignedOutR[i] = static_cast<Sample>(0.0);

        constexpr std::array<Sample, 4> kHarmonicIntervals = { 0.0f, 12.0f, 7.0f, 24.0f };
        const Sample normGain = in.level / std::sqrt(static_cast<Sample>(voices));
        const Sample maxDetuneSemis = in.unisonDetune * static_cast<Sample>(0.50);
        const Sample initialSyncDir = syncDirection_;
        Sample finalSyncDir = initialSyncDir;

        for (std::size_t u = 0; u < voices; ++u) {
            const Sample normPos = (static_cast<Sample>(2.0 * u) / static_cast<Sample>(voices - 1)) - static_cast<Sample>(1.0);
            const std::size_t pairIdx = std::min<std::size_t>(3, (u + 1) / 2);
            const Sample sign = (normPos >= static_cast<Sample>(0.0)) ? static_cast<Sample>(1.0) : static_cast<Sample>(-1.0);
            const Sample extraSemis = normPos * maxDetuneSemis + sign * kHarmonicIntervals[pairIdx] * in.unisonHarmonize;

            Sample voiceDir = initialSyncDir;
            computeSyncedPhasesAndIncrements(u, in, extraSemis, extraPhaseMod,
                                             syncTriggers, isHardSync, isSoftSync, voiceDir, numSamples);
            if (u == 0) finalSyncDir = voiceDir;
            unisonEnginesL_[u].processBlock(chain, phaseBuffer_.data(), dtBuffer_.data(), tempVoiceBuf_.data(), numSamples, audioMod);

            const Sample panAngle = (normPos * in.unisonSpread + static_cast<Sample>(1.0)) * static_cast<Sample>(0.78539816339);
            const Sample gainL = std::cos(panAngle) * normGain;
            const Sample gainR = std::sin(panAngle) * normGain;
            const simd::Batch<Sample> gLBatch(gainL);
            for (std::size_t i = 0; i < vecEnd; i += simd::kWidth) {
                simd::store(&alignedOutL[i], simd::load(&alignedOutL[i]) + simd::load(&tempVoiceBuf_[i]) * gLBatch);
            }
            for (std::size_t i = vecEnd; i < numSamples; ++i) alignedOutL[i] += tempVoiceBuf_[i] * gainL;

            if (hasStereoOffset) {
                const simd::Batch<Sample> offsetBatch(in.stereoPhaseOffset);
                for (std::size_t i = 0; i < vecEnd; i += simd::kWidth) {
                    simd::store(&phaseBuffer_[i], math::wrapPhase(simd::load(&phaseBuffer_[i]) + offsetBatch));
                }
                for (std::size_t i = vecEnd; i < numSamples; ++i) phaseBuffer_[i] = math::wrapPhase(phaseBuffer_[i] + in.stereoPhaseOffset);
                unisonEnginesR_[u].processBlock(chain, phaseBuffer_.data(), dtBuffer_.data(), tempVoiceBuf_.data(), numSamples, audioMod);
            }
            const simd::Batch<Sample> gRBatch(gainR);
            for (std::size_t i = 0; i < vecEnd; i += simd::kWidth) {
                simd::store(&alignedOutR[i], simd::load(&alignedOutR[i]) + simd::load(&tempVoiceBuf_[i]) * gRBatch);
            }
            for (std::size_t i = vecEnd; i < numSamples; ++i) alignedOutR[i] += tempVoiceBuf_[i] * gainR;
        }
        syncDirection_ = finalSyncDir;
    }
    struct SampleStereoPlan {
        ShapeChainConfig chain{};
        ShapeAudioRateMod audioMod{};
        std::size_t voices{ 1 };
        Sample baseNote{ static_cast<Sample>(60.0) };
        Sample stereoPhaseOffset{ static_cast<Sample>(0.0) };
        bool hasStereoOffset{ false };
        bool hasPitchMod{ false };
        const Sample* pitchModSemis{ nullptr };
        const Sample* phaseMod{ nullptr };
        std::array<Sample, kMaxUnisonVoices> voiceSemis{};
        std::array<Sample, kMaxUnisonVoices> constantDt{};
        std::array<Sample, kMaxUnisonVoices> gainL{};
        std::array<Sample, kMaxUnisonVoices> gainR{};
    };

    SampleStereoPlan prepareSampleStereoPlan(const BaseShapeParams& baseShape,
                                             Sample edgeSlewAmount,
                                             const OscillatorBlockInput& in) noexcept {
        SampleStereoPlan plan{};
        plan.chain = buildChainConfig(baseShape, edgeSlewAmount, in);
        plan.audioMod = ShapeAudioRateMod{ in.phaseStretchMod, in.bendMod, in.foldMod };
        plan.voices = static_cast<std::size_t>(std::clamp<int>(static_cast<int>(in.unisonVoices), 1, static_cast<int>(kMaxUnisonVoices)));
        plan.baseNote = in.baseMidiNote + in.pitchSemis + (in.pitchCents * static_cast<Sample>(0.01));
        plan.stereoPhaseOffset = in.stereoPhaseOffset;
        plan.hasStereoOffset = math::abs(in.stereoPhaseOffset) > static_cast<Sample>(1e-5);
        plan.hasPitchMod = (in.pitchModSemis != nullptr);
        plan.pitchModSemis = in.pitchModSemis;
        plan.phaseMod = in.phaseMod;

        for (std::size_t u = 0; u < plan.voices; ++u) {
            unisonEnginesL_[u].prepareSample(plan.chain);
            if (plan.hasStereoOffset) {
                unisonEnginesR_[u].prepareSample(plan.chain);
            }
        }

        if (plan.voices == 1) {
            plan.voiceSemis[0] = static_cast<Sample>(0.0);
            plan.constantDt[0] = midiNoteToPhaseIncrement(plan.baseNote, invSampleRate_);
            plan.gainL[0] = in.level;
            plan.gainR[0] = in.level;
            return plan;
        }

        constexpr std::array<Sample, 4> kHarmonicIntervals = {
            static_cast<Sample>(0.0), static_cast<Sample>(12.0), static_cast<Sample>(7.0), static_cast<Sample>(24.0)
        };
        const Sample normGain = in.level / std::sqrt(static_cast<Sample>(plan.voices));
        const Sample maxDetuneSemis = in.unisonDetune * static_cast<Sample>(0.50);

        for (std::size_t u = 0; u < plan.voices; ++u) {
            const Sample normPos = (static_cast<Sample>(2.0 * u) / static_cast<Sample>(plan.voices - 1)) - static_cast<Sample>(1.0);
            const std::size_t pairIdx = std::min<std::size_t>(3, (u + 1) / 2);
            const Sample sign = (normPos >= static_cast<Sample>(0.0)) ? static_cast<Sample>(1.0) : static_cast<Sample>(-1.0);
            plan.voiceSemis[u] = normPos * maxDetuneSemis + sign * kHarmonicIntervals[pairIdx] * in.unisonHarmonize;
            plan.constantDt[u] = midiNoteToPhaseIncrement(plan.baseNote + plan.voiceSemis[u], invSampleRate_);
            const Sample panAngle = (normPos * in.unisonSpread + static_cast<Sample>(1.0)) * static_cast<Sample>(0.78539816339);
            plan.gainL[u] = std::cos(panAngle) * normGain;
            plan.gainR[u] = std::sin(panAngle) * normGain;
        }
        return plan;
    }

    void processSampleStereo(const SampleStereoPlan& plan,
                             std::size_t sampleIdx,
                             Sample extraPhaseMod,
                             bool hardSyncTrigger,
                             bool softSyncInvert,
                             Sample& outL,
                             Sample& outR,
                             bool& outPhaseWrapped) noexcept {
        if (hardSyncTrigger) {
            for (std::size_t u = 0; u < kMaxUnisonVoices; ++u) {
                unisonPhases_[u].reset((u == 0) ? 0.0f : math::wrapPhase(static_cast<Sample>(u) * 0.6180339887f));
            }
        }
        if (softSyncInvert) {
            syncDirection_ = -syncDirection_;
        }
        const Sample modSemis = plan.hasPitchMod ? plan.pitchModSemis[sampleIdx] : static_cast<Sample>(0.0);
        const Sample matrixPhaseMod = (plan.phaseMod != nullptr) ? plan.phaseMod[sampleIdx] : static_cast<Sample>(0.0);
        outPhaseWrapped = false;
        outL = static_cast<Sample>(0.0);
        outR = static_cast<Sample>(0.0);

        for (std::size_t u = 0; u < plan.voices; ++u) {
            const Sample prevPhase = unisonPhases_[u].currentPhase();
            const Sample dt = plan.hasPitchMod
                ? midiNoteToPhaseIncrement(plan.baseNote + plan.voiceSemis[u] + modSemis, invSampleRate_)
                : plan.constantDt[u];
            const Sample rawPhase = unisonPhases_[u].tick(dt * syncDirection_);
            if (u == 0 && (syncDirection_ > 0.0f ? (rawPhase < prevPhase) : (rawPhase > prevPhase))) {
                outPhaseWrapped = true;
            }
            const Sample pL = math::wrapPhase(rawPhase + matrixPhaseMod + extraPhaseMod);
            const Sample vL = unisonEnginesL_[u].processSample(plan.chain, pL, dt, sampleIdx, plan.audioMod);
            const Sample vR = plan.hasStereoOffset
                ? unisonEnginesR_[u].processSample(plan.chain, math::wrapPhase(pL + plan.stereoPhaseOffset), dt, sampleIdx, plan.audioMod)
                : vL;
            outL += vL * plan.gainL[u];
            outR += vR * plan.gainR[u];
        }
    }

    void processSampleStereo(const BaseShapeParams& baseShape,
                             Sample edgeSlewAmount,
                             const OscillatorBlockInput& in,
                             std::size_t sampleIdx,
                             Sample extraPhaseMod,
                             bool hardSyncTrigger,
                             bool softSyncInvert,
                             Sample& outL,
                             Sample& outR,
                             bool& outPhaseWrapped) noexcept {
        const SampleStereoPlan plan = prepareSampleStereoPlan(baseShape, edgeSlewAmount, in);
        processSampleStereo(plan, sampleIdx, extraPhaseMod, hardSyncTrigger, softSyncInvert, outL, outR, outPhaseWrapped);
    }

private:
    static ShapeChainConfig buildChainConfig(const BaseShapeParams& baseShape,
                                             Sample edgeSlewAmount,
                                             const OscillatorBlockInput& in) noexcept {
        ShapeChainConfig chain{};
        chain.base = baseShape;
        chain.base.bandLimited = true;
        chain.edgeSlewTimeSeconds = edgeSlewAmount * static_cast<Sample>(0.0004);

        chain.processors[0] = { ShapeProcessorType::PhaseOffset,  in.phaseOffset != 0.0f,                                     in.phaseOffset,  0.0f };
        chain.processors[1] = { ShapeProcessorType::PhaseStretch, in.phaseStretch != 1.0f || in.phaseStretchMod != nullptr, in.phaseStretch, 0.0f };
        chain.processors[2] = { ShapeProcessorType::Skew,         std::abs(in.skew - 0.5f) > 1e-4f,                         in.skew,         0.0f };
        chain.processors[3] = { ShapeProcessorType::Bend,         in.bend != 0.0f || in.bendMod != nullptr,                 in.bend,         0.0f };
        chain.processors[4] = { ShapeProcessorType::Fold,         in.fold > 1.001f || in.foldMod != nullptr || std::abs(in.foldOffset) > 1e-4f, in.fold, in.foldOffset };
        chain.processors[5] = { ShapeProcessorType::Rectify,      in.rectify > 1e-4f,                                       in.rectify,      0.0f };
        return chain;
    }

    void computePhasesAndIncrements(PhaseAccumulator& acc,
                                    const OscillatorBlockInput& in,
                                    Sample extraSemis,
                                    std::size_t numSamples) noexcept {
        const Sample baseNote = in.baseMidiNote + in.pitchSemis + extraSemis + (in.pitchCents * static_cast<Sample>(0.01));
        const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);

        if (in.pitchModSemis == nullptr) {
            const Sample dt = midiNoteToPhaseIncrement(baseNote, invSampleRate_);
            const simd::Batch<Sample> dtBatch(dt);

            for (std::size_t i = 0; i < vecEnd; i += simd::kWidth) {
                simd::store(&phaseBuffer_[i], acc.tickBatchConstant(dt));
                simd::store(&dtBuffer_[i], dtBatch);
            }
            for (std::size_t i = vecEnd; i < numSamples; ++i) {
                phaseBuffer_[i] = acc.tick(dt);
                dtBuffer_[i] = dt;
            }
        } else {
            const simd::Batch<Sample> baseNoteBatch(baseNote);
            for (std::size_t i = 0; i < vecEnd; i += simd::kWidth) {
                const auto modBatch = simd::load(&in.pitchModSemis[i]);
                const auto dtBatch = midiNoteToPhaseIncrement(baseNoteBatch + modBatch, invSampleRate_);
                simd::store(&phaseBuffer_[i], acc.tickBatchAudioRate(dtBatch));
                simd::store(&dtBuffer_[i], dtBatch);
            }
            for (std::size_t i = vecEnd; i < numSamples; ++i) {
                const Sample dt = midiNoteToPhaseIncrement(baseNote + in.pitchModSemis[i], invSampleRate_);
                phaseBuffer_[i] = acc.tick(dt);
                dtBuffer_[i] = dt;
            }
        }

        if (in.phaseMod != nullptr) {
            for (std::size_t i = 0; i < vecEnd; i += simd::kWidth) {
                simd::store(&phaseBuffer_[i], math::wrapPhase(simd::load(&phaseBuffer_[i]) + simd::load(&in.phaseMod[i])));
            }
            for (std::size_t i = vecEnd; i < numSamples; ++i) {
                phaseBuffer_[i] = math::wrapPhase(phaseBuffer_[i] + in.phaseMod[i]);
            }
        }
    }

    static void applyGain(Sample* alignedBuffer, Sample gain, std::size_t numSamples) noexcept {
        const simd::Batch<Sample> gainBatch(gain);
        const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);

        for (std::size_t i = 0; i < vecEnd; i += simd::kWidth) {
            simd::store(&alignedBuffer[i], simd::load(&alignedBuffer[i]) * gainBatch);
        }
        for (std::size_t i = vecEnd; i < numSamples; ++i) {
            alignedBuffer[i] *= gain;
        }
    }

    void computeSyncedPhasesAndIncrements(std::size_t voiceIdx,
                                          const OscillatorBlockInput& in,
                                          Sample extraSemis,
                                          const Sample* extraPhaseMod,
                                          const bool* syncTriggers,
                                          bool isHardSync,
                                          bool isSoftSync,
                                          Sample& dir,
                                          std::size_t numSamples) noexcept {
        const Sample baseNote = in.baseMidiNote + in.pitchSemis + extraSemis + (in.pitchCents * static_cast<Sample>(0.01));
        const Sample constDt = midiNoteToPhaseIncrement(baseNote, invSampleRate_);
        const Sample resetPhase = (voiceIdx == 0) ? 0.0f : math::wrapPhase(static_cast<Sample>(voiceIdx) * 0.6180339887f);

        for (std::size_t i = 0; i < numSamples; ++i) {
            if (syncTriggers != nullptr && syncTriggers[i]) {
                if (isHardSync) unisonPhases_[voiceIdx].reset(resetPhase);
                if (isSoftSync) dir = -dir;
            }
            const Sample dt = (in.pitchModSemis != nullptr)
                ? midiNoteToPhaseIncrement(baseNote + in.pitchModSemis[i], invSampleRate_)
                : constDt;
            const Sample rawPhase = unisonPhases_[voiceIdx].tick(dt * dir);
            const Sample matrixPm = (in.phaseMod != nullptr) ? in.phaseMod[i] : 0.0f;
            const Sample extraPm  = (extraPhaseMod != nullptr) ? extraPhaseMod[i] : 0.0f;
            phaseBuffer_[i] = math::wrapPhase(rawPhase + matrixPm + extraPm);
            dtBuffer_[i] = dt;
        }
    }

    Sample sampleRate_{ static_cast<Sample>(48000.0) };
    Sample invSampleRate_{ static_cast<Sample>(1.0 / 48000.0) };
    Sample syncDirection_{ static_cast<Sample>(1.0) };

    std::array<PhaseAccumulator, kMaxUnisonVoices> unisonPhases_{};
    std::array<ShapeEngine, kMaxUnisonVoices> unisonEnginesL_{};
    std::array<ShapeEngine, kMaxUnisonVoices> unisonEnginesR_{};

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324)
#endif
    static constexpr std::size_t kMaxInternalBlockSize = kMaxBlockSize * 2;
    alignas(simd::kAlignment) std::array<Sample, kMaxInternalBlockSize> phaseBuffer_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxInternalBlockSize> dtBuffer_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxInternalBlockSize> tempVoiceBuf_{};
#if defined(_MSC_VER)
#pragma warning(pop)
#endif
};

} // namespace shield::dsp
