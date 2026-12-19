#pragma once

#include "common/Types.h"
#include "dsp/core/ParameterSmoother.h"
#include "dsp/effects/BusCompressorEffect.h"
#include "dsp/effects/ChorusEffect.h"
#include "dsp/effects/DistortionEffect.h"
#include "dsp/effects/LimiterEffect.h"
#include "dsp/effects/ReverbEffect.h"
#include "dsp/effects/StereoDelayEffect.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace shield::dsp {

enum class ReorderableFx : std::uint8_t {
    Distortion = 0,
    Chorus = 1,
    Delay = 2,
    Reverb = 3,
    Compressor = 4,
    Count = 5
};

inline constexpr std::size_t kNumReorderableFx = static_cast<std::size_t>(ReorderableFx::Count);
inline constexpr std::uint8_t kMaxFxOrderIndex = 119; // 5! - 1

inline constexpr std::array<ReorderableFx, kNumReorderableFx> decodeFxOrder(std::uint8_t code) noexcept {
    std::array<ReorderableFx, kNumReorderableFx> pool = {
        ReorderableFx::Distortion, ReorderableFx::Chorus, ReorderableFx::Delay,
        ReorderableFx::Reverb, ReorderableFx::Compressor
    };
    std::array<ReorderableFx, kNumReorderableFx> result{};
    constexpr std::array<std::uint8_t, 5> kFact = { 24, 6, 2, 1, 1 };
    std::uint8_t rem = (code <= kMaxFxOrderIndex) ? code : 0;
    for (std::size_t i = 0; i < kNumReorderableFx; ++i) {
        const std::size_t idx = rem / kFact[i];
        rem %= kFact[i];
        result[i] = pool[idx];
        for (std::size_t j = idx; j + 1 < kNumReorderableFx - i; ++j) pool[j] = pool[j + 1];
    }
    return result;
}

inline constexpr std::uint8_t encodeFxOrder(const std::array<ReorderableFx, kNumReorderableFx>& order) noexcept {
    constexpr std::array<std::uint8_t, 5> kFact = { 24, 6, 2, 1, 1 };
    std::array<bool, kNumReorderableFx> used{};
    std::uint8_t code = 0;
    for (std::size_t i = 0; i < kNumReorderableFx; ++i) {
        const auto target = static_cast<std::size_t>(order[i]);
        if (target >= kNumReorderableFx || used[target]) return 0;
        std::uint8_t smallerUnused = 0;
        for (std::size_t j = 0; j < target; ++j) if (!used[j]) ++smallerUnused;
        used[target] = true;
        code = static_cast<std::uint8_t>(code + smallerUnused * kFact[i]);
    }
    return code;
}
struct MasterEffectsParams {
    std::uint8_t routingOrder{ 0 };
    DistortionParams distortion{};
    ChorusParams chorus{};
    DelayParams delay{};
    ReverbParams reverb{};
    CompressorParams compressor{};
    LimiterParams limiter{};
};

class MasterEffectsRack {
public:
    void prepare(Sample sampleRate) noexcept {
        dist_.prepare(sampleRate);
        chorus_.prepare(sampleRate);
        delay_.prepare(sampleRate);
        reverb_.prepare(sampleRate);
        comp_.prepare(sampleRate);
        limiter_.prepare(sampleRate);
        orderFade_.prepare(sampleRate, static_cast<Sample>(5.0));
        activeOrder_ = 0;
        pendingOrder_ = 0;
        orderFade_.reset(1.0f);
    }

    void reset() noexcept {
        dist_.reset();
        chorus_.reset();
        delay_.reset();
        reverb_.reset();
        comp_.reset();
        limiter_.reset();
        activeOrder_ = 0;
        pendingOrder_ = 0;
        orderFade_.reset(1.0f);
    }

    void processBlock(const MasterEffectsParams& p, Sample* outL, Sample* outR, std::size_t numSamples) noexcept {
        if (numSamples == 0) return;
        pendingOrder_ = (p.routingOrder <= kMaxFxOrderIndex) ? p.routingOrder : 0;
        orderFade_.setTarget(activeOrder_ == pendingOrder_ ? static_cast<Sample>(1.0) : static_cast<Sample>(0.0));

        const auto sequence = decodeFxOrder(activeOrder_);
        for (auto slot : sequence) {
            switch (slot) {
                case ReorderableFx::Distortion: dist_.processBlock(p.distortion, outL, outR, numSamples); break;
                case ReorderableFx::Chorus:     chorus_.processBlock(p.chorus, outL, outR, numSamples); break;
                case ReorderableFx::Delay:      delay_.processBlock(p.delay, outL, outR, numSamples); break;
                case ReorderableFx::Reverb:     reverb_.processBlock(p.reverb, outL, outR, numSamples); break;
                case ReorderableFx::Compressor: comp_.processBlock(p.compressor, outL, outR, numSamples); break;
                default: break;
            }
        }

        if (orderFade_.isSmoothing() || orderFade_.getCurrent() < 0.9999f) {
            for (std::size_t i = 0; i < numSamples; ++i) {
                const Sample g = orderFade_.next();
                outL[i] *= g;
                outR[i] *= g;
            }
        }
        if (activeOrder_ != pendingOrder_ && orderFade_.getCurrent() <= 1e-4f) {
            activeOrder_ = pendingOrder_;
            orderFade_.reset(0.0f);
        }

        limiter_.processBlock(p.limiter, outL, outR, numSamples);
    }

    Sample compGainReductionDb() const noexcept { return comp_.gainReductionDb(); }
    Sample limiterGainReductionDb() const noexcept { return limiter_.gainReductionDb(); }
    int latencySamples() const noexcept { return limiter_.latencySamples(); }

private:
    DistortionEffect dist_{};
    ChorusEffect chorus_{};
    StereoDelayEffect delay_{};
    ReverbEffect reverb_{};
    BusCompressorEffect comp_{};
    LimiterEffect limiter_{};
    ParameterSmoother orderFade_{};
    std::uint8_t activeOrder_{ 0 };
    std::uint8_t pendingOrder_{ 0 };
};

} // namespace shield::dsp
