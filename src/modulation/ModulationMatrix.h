#pragma once

#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"
#include "modulation/ModulationTypes.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace shield::mod {

inline constexpr std::size_t kModBufferPoolSize = 128;

struct VoiceModSources {
    std::array<const Sample*, kNumEnvelopes> envBuffers{};
    std::array<const Sample*, kTotalLfos> lfoBuffers{};
    Sample velocity{ static_cast<Sample>(0.0) };
    Sample modWheel{ static_cast<Sample>(0.0) };
    Sample pitchWheel{ static_cast<Sample>(0.0) };
    Sample channelAftertouch{ static_cast<Sample>(0.0) };
    Sample polyAftertouch{ static_cast<Sample>(0.0) };
    Sample note{ static_cast<Sample>(0.0) };
    std::array<Sample, kNumMacros> macros{};
};

class ModulationMatrix {
public:
    ModulationMatrix() { prepare(kMaxBlockSize); }

    void prepare(std::size_t maxBlockSize = kMaxBlockSize) {
        const std::size_t alignElems = simd::kAlignment / sizeof(Sample);
        stride_ = ((std::max<std::size_t>(maxBlockSize, kMaxBlockSize) + simd::kWidth - 1) / simd::kWidth) * simd::kWidth;
        rawStorage_.assign(kModBufferPoolSize * stride_ + alignElems, static_cast<Sample>(0.0));
        const auto rawAddr = reinterpret_cast<std::uintptr_t>(rawStorage_.data());
        const auto alignedAddr = (rawAddr + simd::kAlignment - 1) & ~(static_cast<std::uintptr_t>(simd::kAlignment) - 1);
        alignedBase_ = reinterpret_cast<Sample*>(alignedAddr);
    }

    void evaluateVoice(const ModulationRoutingTable& table, const params::ParameterStore& store,
                       const VoiceModSources& sources, std::size_t numSamples) noexcept {
        const ModulationRoutingTable::ReadScope read(table);
        evaluateVoice(table, store, sources, numSamples, read.token());
    }
    void evaluateVoice(const ModulationRoutingTable& table, const params::ParameterStore& store,
                       const VoiceModSources& sources, std::size_t numSamples,
                       ModulationRoutingTable::ReadToken token) noexcept {
        targetBuffers_.fill(nullptr);
        usedBufferCount_ = 0;
        if (numSamples == 0 || alignedBase_ == nullptr) return;

        const std::size_t limit = table.highWaterMark(token);
        const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);

        for (std::size_t s = 0; s < limit; ++s) {
            const ModSlotState slot = table.getSlot(s, token);
            if (!slot.enabled || slot.source == ModSource::None || math::abs(slot.depth) < static_cast<Sample>(1e-5)) continue;
            const auto dstIdx = static_cast<std::size_t>(slot.destination);
            if (dstIdx >= params::kNumParameters) continue;

            const auto& meta = store.getMeta(slot.destination);
            const bool isLogFreq = (meta.displayMode == params::DisplayMode::FrequencyHz && meta.minValue > static_cast<Sample>(0.0));

            Sample* destBuf = targetBuffers_[dstIdx];
            if (destBuf == nullptr) {
                if (usedBufferCount_ >= kModBufferPoolSize) continue;
                destBuf = getPoolBuffer(usedBufferCount_);
                usedDestinations_[usedBufferCount_] = slot.destination;
                ++usedBufferCount_;
                targetBuffers_[dstIdx] = destBuf;

                const Sample baseVal = store.getBaseValue(slot.destination);
                const Sample initVal = isLogFreq ? std::log2(math::clamp(baseVal, meta.minValue, meta.maxValue)) : baseVal;
                const simd::Batch<Sample> initBatch(initVal);
                std::size_t i = 0;
                for (; i < vecEnd; i += simd::kWidth) simd::store(&destBuf[i], initBatch);
                for (; i < numSamples; ++i) destBuf[i] = initVal;
            }

            const Sample scaledDepth = isLogFreq
                ? slot.depth * logFrequencyRangeInOctaves(slot.destination, slot.source, meta)
                : slot.depth * (meta.maxValue - meta.minValue);
            accumulateSource(slot.source, sources, scaledDepth, destBuf, numSamples);
        }

        for (std::size_t b = 0; b < usedBufferCount_; ++b) {
            const auto id = usedDestinations_[b];
            const auto& meta = store.getMeta(id);
            Sample* buf = getPoolBuffer(b);

            if (meta.displayMode == params::DisplayMode::FrequencyHz && meta.minValue > static_cast<Sample>(0.0)) {
                const Sample logMin = std::log2(meta.minValue), logMax = std::log2(meta.maxValue);
                for (std::size_t i = 0; i < numSamples; ++i) {
                    buf[i] = math::clamp(std::exp2(math::clamp(buf[i], logMin, logMax)), meta.minValue, meta.maxValue);
                }
            } else if (meta.displayMode == params::DisplayMode::Choice || meta.displayMode == params::DisplayMode::Toggle) {
                for (std::size_t i = 0; i < numSamples; ++i) buf[i] = std::round(math::clamp(buf[i], meta.minValue, meta.maxValue));
            } else {
                const simd::Batch<Sample> minBatch(meta.minValue), maxBatch(meta.maxValue);
                std::size_t i = 0;
                for (; i < vecEnd; i += simd::kWidth) simd::store(&buf[i], math::clamp(simd::load(&buf[i]), minBatch, maxBatch));
                for (; i < numSamples; ++i) buf[i] = math::clamp(buf[i], meta.minValue, meta.maxValue);
            }
        }
    }

    const Sample* getBuffer(params::ParamId id) const noexcept { return targetBuffers_[static_cast<std::size_t>(id)]; }
    Sample getBlockValue(params::ParamId id, Sample baseValue) const noexcept {
        const Sample* buf = targetBuffers_[static_cast<std::size_t>(id)];
        return (buf != nullptr) ? buf[0] : baseValue;
    }
    void computeSnapshotValues(const ModulationRoutingTable& table, const params::ParameterStore& store,
                               const VoiceModSources& sources, std::size_t sampleIndex,
                               std::array<Sample, params::kNumParameters>& outModulated,
                               std::array<params::ModulationLimits, params::kNumParameters>* outLimits = nullptr) const noexcept {
        const ModulationRoutingTable::ReadScope read(table);
        computeSnapshotValues(table, store, sources, sampleIndex, outModulated, read.token(), outLimits);
    }

    void computeSnapshotValues(const ModulationRoutingTable& table, const params::ParameterStore& store,
                               const VoiceModSources& sources, std::size_t sampleIndex,
                               std::array<Sample, params::kNumParameters>& outModulated,
                               ModulationRoutingTable::ReadToken token,
                               std::array<params::ModulationLimits, params::kNumParameters>* outLimits = nullptr) const noexcept {
        for (std::size_t p = 0; p < params::kNumParameters; ++p) {
            const auto id = static_cast<params::ParamId>(p);
            const auto& meta = store.getMeta(id);
            const Sample base = store.getBaseValue(id);
            outModulated[p] = (meta.displayMode == params::DisplayMode::FrequencyHz && meta.minValue > 0.0f)
                ? std::log2(math::clamp(base, meta.minValue, meta.maxValue)) : base;
        }

        const std::size_t limit = table.highWaterMark(token);
        for (std::size_t s = 0; s < limit; ++s) {
            const ModSlotState slot = table.getSlot(s, token);
            if (!slot.enabled || slot.source == ModSource::None) continue;
            const auto dstIdx = static_cast<std::size_t>(slot.destination);
            if (dstIdx >= params::kNumParameters) continue;

            const auto& meta = store.getMeta(slot.destination);
            const Sample srcVal = readScalarSource(slot.source, sources, sampleIndex);
            if (meta.displayMode == params::DisplayMode::FrequencyHz && meta.minValue > 0.0f) {
                outModulated[dstIdx] += srcVal * slot.depth * logFrequencyRangeInOctaves(slot.destination, slot.source, meta);
            } else {
                outModulated[dstIdx] += srcVal * slot.depth * (meta.maxValue - meta.minValue);
            }
        }

        for (std::size_t p = 0; p < params::kNumParameters; ++p) {
            const auto id = static_cast<params::ParamId>(p);
            const auto& meta = store.getMeta(id);
            if (meta.displayMode == params::DisplayMode::FrequencyHz && meta.minValue > 0.0f) {
                const Sample minOct = std::log2(meta.minValue), maxOct = std::log2(meta.maxValue);
                if (outLimits != nullptr) (*outLimits)[p] = { outModulated[p] < minOct, outModulated[p] > maxOct };
                outModulated[p] = math::clamp(std::exp2(math::clamp(outModulated[p], minOct, maxOct)), meta.minValue, meta.maxValue);
            } else {
                if (outLimits != nullptr) (*outLimits)[p] = { outModulated[p] < meta.minValue, outModulated[p] > meta.maxValue };
                const Sample clamped = math::clamp(outModulated[p], meta.minValue, meta.maxValue);
                outModulated[p] = (meta.displayMode == params::DisplayMode::Choice || meta.displayMode == params::DisplayMode::Toggle)
                    ? std::round(clamped) : clamped;
            }
        }
    }

private:
    static Sample logFrequencyRangeInOctaves(params::ParamId destination, ModSource source, const params::ParameterMeta& meta) noexcept {
        if ((destination == params::ParamId::Filter1Cutoff || destination == params::ParamId::Filter2Cutoff) && isEnvSource(source)) {
            return kFilterEnvelopeOctaves;
        }
        return std::log2(meta.maxValue) - std::log2(meta.minValue);
    }

    Sample* getPoolBuffer(std::size_t poolIdx) noexcept { return alignedBase_ + (poolIdx * stride_); }

    static Sample readScalarSource(ModSource src, const VoiceModSources& sources, std::size_t idx) noexcept {
        if (isEnvSource(src)) { const auto* b = sources.envBuffers[envIndexFromSource(src)]; return (b != nullptr) ? b[idx] : 0.0f; }
        if (isLfoSource(src)) { const auto* b = sources.lfoBuffers[lfoIndexFromSource(src)]; return (b != nullptr) ? b[idx] : 0.0f; }
        if (isMacroSource(src)) return sources.macros[macroIndexFromSource(src)];
        switch (src) {
            case ModSource::Velocity: return sources.velocity; case ModSource::ModWheel: return sources.modWheel;
            case ModSource::PitchWheel: return sources.pitchWheel; case ModSource::ChannelAftertouch: return sources.channelAftertouch;
            case ModSource::PolyAftertouch: return sources.polyAftertouch; case ModSource::Note: return sources.note;
            default: return 0.0f;
        }
    }

    static void accumulateSource(ModSource src, const VoiceModSources& sources, Sample scaledDepth, Sample* alignedDest, std::size_t numSamples) noexcept {
        const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
        const simd::Batch<Sample> depthBatch(scaledDepth);
        const Sample* srcBuf = nullptr;
        Sample scalarVal = 0.0f;
        if (isEnvSource(src)) srcBuf = sources.envBuffers[envIndexFromSource(src)];
        else if (isLfoSource(src)) srcBuf = sources.lfoBuffers[lfoIndexFromSource(src)];
        else if (isMacroSource(src)) scalarVal = sources.macros[macroIndexFromSource(src)];
        else {
            switch (src) {
                case ModSource::Velocity: scalarVal = sources.velocity; break; case ModSource::ModWheel: scalarVal = sources.modWheel; break;
                case ModSource::PitchWheel: scalarVal = sources.pitchWheel; break; case ModSource::ChannelAftertouch: scalarVal = sources.channelAftertouch; break;
                case ModSource::PolyAftertouch: scalarVal = sources.polyAftertouch; break; case ModSource::Note: scalarVal = sources.note; break;
                default: break;
            }
        }
        if (srcBuf != nullptr) {
            std::size_t i = 0;
            for (; i < vecEnd; i += simd::kWidth) simd::store(&alignedDest[i], simd::load(&alignedDest[i]) + simd::load(&srcBuf[i]) * depthBatch);
            for (; i < numSamples; ++i) alignedDest[i] += srcBuf[i] * scaledDepth;
        } else if (math::abs(scalarVal) > static_cast<Sample>(1e-6)) {
            const simd::Batch<Sample> addBatch(scalarVal * scaledDepth);
            std::size_t i = 0;
            for (; i < vecEnd; i += simd::kWidth) simd::store(&alignedDest[i], simd::load(&alignedDest[i]) + addBatch);
            for (; i < numSamples; ++i) alignedDest[i] += scalarVal * scaledDepth;
        }
    }

    std::size_t stride_{ kMaxBlockSize };
    std::vector<Sample> rawStorage_{};
    Sample* alignedBase_{ nullptr };
    std::array<Sample*, params::kNumParameters> targetBuffers_{};
    std::array<params::ParamId, kModBufferPoolSize> usedDestinations_{};
    std::size_t usedBufferCount_{ 0 };
};

} // namespace shield::mod
