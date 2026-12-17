#pragma once

#include "common/Math.h"
#include "common/Types.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>

namespace shield::dsp {

// Filtre en peigne stéréo accordé sur Cutoff (Morph = polarité +/-, Resonance = feedback)
class CombFilter {
public:
    static constexpr std::size_t kMaxDelaySamples = 8192;

    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > 0.0f) ? sampleRate : 48000.0f;
        reset();
    }

    void reset() noexcept {
        delayLine_.fill(0.0f);
        writePos_ = 0;
        lpState_ = 0.0f;
    }

    void processBlock(Sample baseCutoffHz, Sample resonance, Sample drive,
                      const Sample* cutoffModHz, Sample* buf, std::size_t numSamples,
                      Sample baseMorph = 0.0f, const Sample* morphMod = nullptr,
                      const Sample* resonanceMod = nullptr,
                      const Sample* driveMod = nullptr) noexcept {
        const Sample res = math::clamp(resonance, 0.0f, 1.0f);
        const Sample fbMag = std::pow(res, 0.45f) * 0.985f;
        const Sample safeDrive = std::max(0.1f, drive);

        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample freq = math::clamp((cutoffModHz != nullptr) ? cutoffModHz[i] : baseCutoffHz, 20.0f, sampleRate_ * 0.45f);
            const Sample sampleRes = (resonanceMod != nullptr)
                ? math::clamp(resonanceMod[i], 0.0f, 1.0f)
                : res;
            const Sample sampleFbMag = (resonanceMod != nullptr)
                ? std::pow(sampleRes, 0.45f) * 0.985f
                : fbMag;
            const Sample sampleDrive = (driveMod != nullptr)
                ? std::max(0.1f, driveMod[i])
                : safeDrive;
            const Sample morph = math::clamp(
                (morphMod != nullptr) ? morphMod[i] : baseMorph,
                0.0f,
                1.0f);
            const Sample polarity = 1.0f - 2.0f * morph;
            const Sample fb = sampleFbMag * polarity;

            const Sample delaySamples = std::clamp(sampleRate_ / freq, 2.0f, static_cast<Sample>(kMaxDelaySamples - 2));
            const auto intDelay = static_cast<std::size_t>(delaySamples);
            const Sample frac = delaySamples - static_cast<Sample>(intDelay);

            const std::size_t idx0 = (writePos_ + kMaxDelaySamples - intDelay) % kMaxDelaySamples;
            const std::size_t idx1 = (idx0 + kMaxDelaySamples - 1) % kMaxDelaySamples;
            const Sample delayed = delayLine_[idx0] + frac * (delayLine_[idx1] - delayLine_[idx0]);

            // Amortissement haute fréquence léger dans la boucle (Karplus-Strong naturel)
            lpState_ += 0.65f * (delayed - lpState_);

            Sample x = buf[i];
            if (sampleDrive > 1.001f) x = math::fastTanh(x * sampleDrive);

            const Sample out = math::fastTanh((x + fb * lpState_) * (1.0f - sampleRes * 0.35f));
            delayLine_[writePos_] = out;
            writePos_ = (writePos_ + 1) % kMaxDelaySamples;
            buf[i] = out;
        }
    }

    static Sample magnitudeAt(Sample cutoffHz, Sample resonance, Sample morph, Sample freqHz, Sample sr) noexcept {
        const Sample freq = math::clamp(cutoffHz, 20.0f, sr * 0.45f);
        const Sample polarity = 1.0f - 2.0f * math::clamp(morph, 0.0f, 1.0f);
        const Sample fb = std::pow(math::clamp(resonance, 0.0f, 1.0f), 0.45f) * 0.96f * polarity;
        const Sample delay = sr / freq;
        const Sample w = 2.0f * 3.14159265358979323846f * freqHz / sr;
        const std::complex<Sample> zDel = std::polar(1.0f, -w * delay);
        return std::abs(1.0f / (1.0f - fb * zDel)) * (1.0f - resonance * 0.35f);
    }

private:
    Sample sampleRate_{ 48000.0f };
    std::array<Sample, kMaxDelaySamples> delayLine_{};
    std::size_t writePos_{ 0 };
    Sample lpState_{ 0.0f };
};

} // namespace shield::dsp
