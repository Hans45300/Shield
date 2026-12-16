#pragma once

#include "common/Simd.h"
#include "common/Types.h"
#include "dsp/core/StereoMixHelpers.h"
#include "dsp/filters/MultiModeFilter.h"
#include "dsp/oscillators/NoiseEngine.h"
#include "dsp/voices/OscillatorModBank.h"
#include "dsp/voices/SpatialProcessor.h"
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace shield::dsp {

struct VoiceBlockParams {
    BaseShapeParams oscShape{};
    Sample oscEdgeSlew{ static_cast<Sample>(0.0) };
    OscillatorBlockInput oscInput{};

    BaseShapeParams osc2Shape{};
    Sample osc2EdgeSlew{ static_cast<Sample>(0.0) };
    OscillatorBlockInput osc2Input{};
    Sample osc2Pan{ static_cast<Sample>(0.0) };

    BaseShapeParams subShape{};
    Sample subEdgeSlew{ static_cast<Sample>(0.0) };
    OscillatorBlockInput subInput{};
    Sample subPan{ static_cast<Sample>(0.0) };

    OscModParams oscMod{};
    NoiseBlockParams noise{};

    FilterType filterType{ FilterType::SvfMorph };
    Sample filterCutoffHz{ static_cast<Sample>(20000.0) };
    Sample filterResonance{ static_cast<Sample>(0.0) };
    Sample filterDrive{ static_cast<Sample>(1.0) };
    const Sample* filterCutoffModHz{ nullptr };
    const Sample* filterResonanceMod{ nullptr };
    FilterSlope filterSlope{ FilterSlope::Slope12dB };
    Sample filterKeyTrack{ static_cast<Sample>(0.0) };

    Sample pan{ static_cast<Sample>(0.0) };
    Sample width{ static_cast<Sample>(1.0) };
    Sample randomSpread{ static_cast<Sample>(0.0) };
    Sample filterMorph{ static_cast<Sample>(0.0) };
    const Sample* filterMorphMod{ nullptr };
    const Sample* ampEnvelopeBuffer{ nullptr };
};

class StereoVoice {
public:
    StereoVoice() noexcept = default;

    void prepare(Sample sampleRate, std::uint32_t voiceIndex) noexcept {
        voiceIndex_ = voiceIndex;
        oscBank_.prepare(sampleRate);
        noiseGen_.prepare(sampleRate, 0xB015E000ULL + static_cast<std::uint64_t>(voiceIndex) * 6151ULL);
        filterL_.prepare(sampleRate);
        filterR_.prepare(sampleRate);
        spatial_.initVoiceSeed(0x5A170000ULL + static_cast<std::uint64_t>(voiceIndex) * 7919ULL);
        reset();
    }

    void reset() noexcept {
        active_ = false;
        midiNote_ = static_cast<Sample>(60.0);
        perNotePitchOffsetSemis_ = static_cast<Sample>(0.0);
        velocity_ = static_cast<Sample>(1.0);
        oscBank_.reset();
        filterL_.reset();
        filterR_.reset();
    }

    void noteOn(Sample midiNote, Sample velocity, bool resetOscPhase = true) noexcept {
        const bool wasActive = active_;
        active_ = true;
        midiNote_ = midiNote;
        perNotePitchOffsetSemis_ = static_cast<Sample>(0.0);
        velocity_ = velocity;
        if (resetOscPhase && !wasActive) {
            oscBank_.reset();
            filterL_.reset();
            filterR_.reset();
        }
        spatial_.triggerNote();
    }
    void noteOff() noexcept {}
    void kill() noexcept { active_ = false; }

    void setPerNotePitchOffset(Sample semitones) noexcept { perNotePitchOffsetSemis_ = semitones; }
    bool isActive() const noexcept { return active_; }
    Sample midiNote() const noexcept { return midiNote_; }
    Sample effectivePan(Sample basePan, Sample randomSpread) const noexcept {
        return spatial_.computeEffectivePan(basePan, randomSpread);
    }
    void renderAndAccumulate(const VoiceBlockParams& params,
                             Sample* alignedMixOutL,
                             Sample* alignedMixOutR,
                             std::size_t numSamples) noexcept {
        if (!active_ || numSamples == 0) return;

        const Sample effectiveNote = midiNote_ + perNotePitchOffsetSemis_;

        // 1. Oscillateurs + 4 familles de modulation inter-oscillateurs
        oscBank_.render(effectiveNote,
                        params.oscShape,  params.oscEdgeSlew,  params.oscInput,  params.pan,
                        params.osc2Shape, params.osc2EdgeSlew, params.osc2Input, params.osc2Pan,
                        params.subShape,  params.subEdgeSlew,  params.subInput,  params.subPan,
                        params.oscMod, voiceBufL_.data(), voiceBufR_.data(), numSamples);

        // 2. Bruit
        if (params.noise.level > static_cast<Sample>(1e-5)) {
            noiseGen_.processBlock(params.noise, monoAuxBuf_.data(), numSamples);
            mix::mixMonoToStereoPanned(monoAuxBuf_.data(), voiceBufL_.data(), voiceBufR_.data(), numSamples, params.noise.level, params.noise.pan);
        }

        // 3. Key Tracking + Double Filtre Multi-Mode L/R
        const Sample effectiveResonance = (params.filterResonanceMod != nullptr) ? params.filterResonanceMod[0] : params.filterResonance;
        const Sample keyFactor = (std::abs(params.filterKeyTrack) > static_cast<Sample>(1e-5))
            ? std::exp2(params.filterKeyTrack * (effectiveNote - 60.0f) * (1.0f / 12.0f)) : 1.0f;

        const Sample effectiveCutoffHz = params.filterCutoffHz * keyFactor;
        const Sample* effectiveCutoffMod = params.filterCutoffModHz;
        if (params.filterCutoffModHz != nullptr && std::abs(keyFactor - 1.0f) > 1e-5f) {
            for (std::size_t k = 0; k < numSamples; ++k) voiceCutoffBuf_[k] = params.filterCutoffModHz[k] * keyFactor;
            effectiveCutoffMod = voiceCutoffBuf_.data();
        }

        filterL_.processBlock(params.filterType, effectiveCutoffHz, effectiveResonance, params.filterDrive,
                              effectiveCutoffMod, voiceBufL_.data(), numSamples, params.filterSlope, params.filterMorph, params.filterMorphMod);
        filterR_.processBlock(params.filterType, effectiveCutoffHz, effectiveResonance, params.filterDrive,
                              effectiveCutoffMod, voiceBufR_.data(), numSamples, params.filterSlope, params.filterMorph, params.filterMorphMod);

        // 4. Spatial Engine + Enveloppe d'amplitude
        spatial_.processBlock(voiceBufL_.data(), voiceBufR_.data(), numSamples, 0.0f, params.width, params.randomSpread);

        const simd::Batch<Sample> velBatch(velocity_);
        const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
        std::size_t i = 0;
        if (params.ampEnvelopeBuffer != nullptr) {
            for (; i < vecEnd; i += simd::kWidth) {
                const auto env = simd::load(&params.ampEnvelopeBuffer[i]) * velBatch;
                simd::store(&alignedMixOutL[i], simd::load(&alignedMixOutL[i]) + simd::load(&voiceBufL_[i]) * env);
                simd::store(&alignedMixOutR[i], simd::load(&alignedMixOutR[i]) + simd::load(&voiceBufR_[i]) * env);
            }
            for (; i < numSamples; ++i) {
                const Sample env = params.ampEnvelopeBuffer[i] * velocity_;
                alignedMixOutL[i] += voiceBufL_[i] * env;
                alignedMixOutR[i] += voiceBufR_[i] * env;
            }
        } else {
            for (; i < vecEnd; i += simd::kWidth) {
                simd::store(&alignedMixOutL[i], simd::load(&alignedMixOutL[i]) + simd::load(&voiceBufL_[i]) * velBatch);
                simd::store(&alignedMixOutR[i], simd::load(&alignedMixOutR[i]) + simd::load(&voiceBufR_[i]) * velBatch);
            }
            for (; i < numSamples; ++i) {
                alignedMixOutL[i] += voiceBufL_[i] * velocity_;
                alignedMixOutR[i] += voiceBufR_[i] * velocity_;
            }
        }
    }

private:
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324)
#endif
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> voiceBufL_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> voiceBufR_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> monoAuxBuf_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> voiceCutoffBuf_{};
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

    OscillatorModBank oscBank_{};
    NoiseEngine noiseGen_{};
    MultiModeFilter filterL_{}, filterR_{};
    SpatialProcessor spatial_{};

    std::uint32_t voiceIndex_{ 0 };
    Sample midiNote_{ 60.0f }, perNotePitchOffsetSemis_{ 0.0f }, velocity_{ 1.0f };
    bool active_{ false };
};

} // namespace shield::dsp
