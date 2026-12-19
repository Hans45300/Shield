#pragma once

#include "common/Types.h"
#include "dsp/effects/BusCompressorEffect.h"
#include "dsp/effects/ChorusEffect.h"
#include "dsp/effects/DistortionEffect.h"
#include "dsp/effects/LimiterEffect.h"
#include "dsp/effects/ReverbEffect.h"
#include "dsp/effects/StereoDelayEffect.h"
#include <cstddef>

namespace shield::dsp {

struct MasterEffectsParams {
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
    }

    void reset() noexcept {
        dist_.reset();
        chorus_.reset();
        delay_.reset();
        reverb_.reset();
        comp_.reset();
        limiter_.reset();
    }

    void processBlock(const MasterEffectsParams& p, Sample* outL, Sample* outR, std::size_t numSamples) noexcept {
        dist_.processBlock(p.distortion, outL, outR, numSamples);
        chorus_.processBlock(p.chorus, outL, outR, numSamples);
        delay_.processBlock(p.delay, outL, outR, numSamples);
        reverb_.processBlock(p.reverb, outL, outR, numSamples);
        comp_.processBlock(p.compressor, outL, outR, numSamples);
        limiter_.processBlock(p.limiter, outL, outR, numSamples);
    }

    Sample compGainReductionDb() const noexcept {
        return comp_.gainReductionDb();
    }

    Sample limiterGainReductionDb() const noexcept {
        return limiter_.gainReductionDb();
    }

    int latencySamples() const noexcept {
        return limiter_.latencySamples();
    }

private:
    DistortionEffect dist_{};
    ChorusEffect chorus_{};
    StereoDelayEffect delay_{};
    ReverbEffect reverb_{};
    BusCompressorEffect comp_{};
    LimiterEffect limiter_{};
};

} // namespace shield::dsp
