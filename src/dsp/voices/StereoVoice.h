#pragma once

#include "common/Simd.h"
#include "common/Types.h"
#include "dsp/core/StereoMixHelpers.h"
#include "dsp/filters/StereoFilterStage.h"
#include "dsp/filters/StereoFormantFilter.h"
#include "dsp/oscillators/NoiseEngine.h"
#include "dsp/voices/OscillatorModBank.h"
#include "dsp/voices/SpatialProcessor.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace shield::dsp {

struct VoiceBlockParams {
    BaseShapeParams oscShape{};
    Sample oscEdgeSlew{ static_cast<Sample>(0.0) };
    OscillatorBlockInput oscInput{};
    const Sample* oscPitchCentsMod{ nullptr };
    Sample osc1Drift{ 0.0f };

    BaseShapeParams osc2Shape{};
    Sample osc2EdgeSlew{ static_cast<Sample>(0.0) };
    OscillatorBlockInput osc2Input{};
    const Sample* osc2PitchCentsMod{ nullptr };
    Sample osc2Pan{ static_cast<Sample>(0.0) };
    Sample osc2Drift{ 0.0f };

    BaseShapeParams subShape{};
    Sample subEdgeSlew{ static_cast<Sample>(0.0) };
    OscillatorBlockInput subInput{};
    Sample subPan{ static_cast<Sample>(0.0) };
    Sample subDrift{ 0.0f };

    OscModParams oscMod{};
    std::array<OscillatorFeedbackParams, 3> oscillatorFeedback{};
    NoiseBlockParams noise{};

    FilterRouting filterRouting{ FilterRouting::Serial };
    FilterStageParams filter1{};
    FilterStageParams filter2{};
    FormantBlockParams formant{};

    Sample pan{ static_cast<Sample>(0.0) };
    Sample width{ static_cast<Sample>(1.0) };
    Sample randomSpread{ static_cast<Sample>(0.0) };
    const Sample* ampEnvelopeBuffer{ nullptr };
};

class StereoVoice {
public:
    StereoVoice() noexcept = default;

    void prepare(Sample sampleRate, std::uint32_t voiceIndex) noexcept {
        sampleRate_ = (sampleRate > 0.0f) ? sampleRate : 48000.0f;
        voiceIndex_ = voiceIndex;
        velocitySlewCoeff_ = 1.0f - std::exp(-1.0f / (sampleRate_ * 0.005f));
        oscBank_.prepare(sampleRate_, voiceIndex);
        noiseGen_.prepare(sampleRate_, 0xB015E000ULL + static_cast<std::uint64_t>(voiceIndex) * 6151ULL);
        filter1_.prepare(sampleRate_);
        filter2_.prepare(sampleRate_);
        formantFilter_.prepare(sampleRate_);
        spatial_.prepare(sampleRate_);
        spatial_.initVoiceSeed(0x5A170000ULL + static_cast<std::uint64_t>(voiceIndex) * 7919ULL);
        reset();
    }

    void reset() noexcept {
        active_ = false;
        midiNote_ = 60.0f;
        perNotePitchOffsetSemis_ = 0.0f;
        velocity_ = 1.0f;
        oscBank_.reset();
        filter1_.reset();
        filter2_.reset();
        formantFilter_.reset();
        spatial_.reset();
        smoothedVelocity_ = 1.0f;
        velocityInitialized_ = false;
    }

    void noteOn(Sample midiNote, Sample velocity, bool resetOscPhase = true) noexcept {
        const bool wasActive = active_;
        active_ = true;
        midiNote_ = midiNote;
        perNotePitchOffsetSemis_ = 0.0f;
        velocity_ = velocity;
        if (!wasActive) velocityInitialized_ = false;
        if (resetOscPhase && !wasActive) {
            oscBank_.reset();
            filter1_.reset();
            filter2_.reset();
            formantFilter_.reset();
        }
        if (resetOscPhase || !wasActive) spatial_.triggerNote(!wasActive);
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
                             Sample* alignedMixOutL, Sample* alignedMixOutR,
                             std::size_t numSamples) noexcept {
        if (!active_ || numSamples == 0) return;

        const Sample effectiveNote = midiNote_ + perNotePitchOffsetSemis_;
        OscillatorBlockInput oscInput = params.oscInput;
        OscillatorBlockInput osc2Input = params.osc2Input;
        combinePitchModulation(oscInput, params.oscPitchCentsMod, pitch1Scratch_.data(), numSamples);
        combinePitchModulation(osc2Input, params.osc2PitchCentsMod, pitch2Scratch_.data(), numSamples);

        const std::array<Sample, 3> drifts = { params.osc1Drift, params.osc2Drift, params.subDrift };

        if (params.filterRouting == FilterRouting::Split) {
            OscillatorBlockInput osc2Muted = osc2Input; osc2Muted.level = 0.0f;
            OscillatorBlockInput subMuted = params.subInput; subMuted.level = 0.0f;
            oscBank_.render(effectiveNote, params.oscShape, params.oscEdgeSlew, oscInput, params.pan,
                            params.osc2Shape, params.osc2EdgeSlew, osc2Muted, params.osc2Pan,
                            params.subShape, params.subEdgeSlew, subMuted, params.subPan,
                            params.oscMod, params.oscillatorFeedback, drifts, voiceBufL_.data(), voiceBufR_.data(), numSamples);

            OscillatorBlockInput osc1Muted = oscInput; osc1Muted.level = 0.0f;
            oscBank_.render(effectiveNote, params.oscShape, params.oscEdgeSlew, osc1Muted, params.pan,
                            params.osc2Shape, params.osc2EdgeSlew, osc2Input, params.osc2Pan,
                            params.subShape, params.subEdgeSlew, params.subInput, params.subPan,
                            params.oscMod, params.oscillatorFeedback, drifts, auxBufL_.data(), auxBufR_.data(), numSamples);
            if (params.noise.level > 1e-5f) {
                noiseGen_.processBlock(params.noise, monoAuxBuf_.data(), numSamples);
                mix::mixMonoToStereoPanned(monoAuxBuf_.data(), auxBufL_.data(), auxBufR_.data(), numSamples, params.noise.level, params.noise.pan);
            }
            filter1_.processBlock(params.filter1, effectiveNote, voiceBufL_.data(), voiceBufR_.data(), numSamples);
            filter2_.processBlock(params.filter2, effectiveNote, auxBufL_.data(), auxBufR_.data(), numSamples);
            for (std::size_t i = 0; i < numSamples; ++i) {
                voiceBufL_[i] += auxBufL_[i];
                voiceBufR_[i] += auxBufR_[i];
            }
        } else {
            oscBank_.render(effectiveNote, params.oscShape, params.oscEdgeSlew, oscInput, params.pan,
                            params.osc2Shape, params.osc2EdgeSlew, osc2Input, params.osc2Pan,
                            params.subShape, params.subEdgeSlew, params.subInput, params.subPan,
                            params.oscMod, params.oscillatorFeedback, drifts, voiceBufL_.data(), voiceBufR_.data(), numSamples);
            if (params.noise.level > 1e-5f) {
                noiseGen_.processBlock(params.noise, monoAuxBuf_.data(), numSamples);
                mix::mixMonoToStereoPanned(monoAuxBuf_.data(), voiceBufL_.data(), voiceBufR_.data(), numSamples, params.noise.level, params.noise.pan);
            }

            if (params.filterRouting == FilterRouting::Parallel && params.filter1.enabled && params.filter2.enabled) {
                std::copy_n(voiceBufL_.data(), numSamples, auxBufL_.data());
                std::copy_n(voiceBufR_.data(), numSamples, auxBufR_.data());
                filter1_.processBlock(params.filter1, effectiveNote, voiceBufL_.data(), voiceBufR_.data(), numSamples);
                filter2_.processBlock(params.filter2, effectiveNote, auxBufL_.data(), auxBufR_.data(), numSamples);
                constexpr Sample kParallelNorm = 0.70710678f;
                for (std::size_t i = 0; i < numSamples; ++i) {
                    voiceBufL_[i] = (voiceBufL_[i] + auxBufL_[i]) * kParallelNorm;
                    voiceBufR_[i] = (voiceBufR_[i] + auxBufR_[i]) * kParallelNorm;
                }
            } else {
                filter1_.processBlock(params.filter1, effectiveNote, voiceBufL_.data(), voiceBufR_.data(), numSamples);
                filter2_.processBlock(params.filter2, effectiveNote, voiceBufL_.data(), voiceBufR_.data(), numSamples);
            }
        }

        formantFilter_.processBlockStereo(params.formant, voiceBufL_.data(), voiceBufR_.data(), numSamples);
        spatial_.processBlock(voiceBufL_.data(), voiceBufR_.data(), numSamples, 0.0f, params.width, params.randomSpread);

        const Sample targetVel = math::clamp(std::isfinite(velocity_) ? velocity_ : 1.0f, 0.0f, 1.0f);
        if (!velocityInitialized_) { smoothedVelocity_ = targetVel; velocityInitialized_ = true; }
        for (std::size_t i = 0; i < numSamples; ++i) {
            smoothedVelocity_ += velocitySlewCoeff_ * (targetVel - smoothedVelocity_);
            voiceVelocityBuf_[i] = smoothedVelocity_;
        }

        const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
        std::size_t i = 0;
        if (params.ampEnvelopeBuffer != nullptr) {
            for (; i < vecEnd; i += simd::kWidth) {
                const auto env = simd::load(&params.ampEnvelopeBuffer[i]) * simd::load(&voiceVelocityBuf_[i]);
                simd::store(&alignedMixOutL[i], simd::load(&alignedMixOutL[i]) + simd::load(&voiceBufL_[i]) * env);
                simd::store(&alignedMixOutR[i], simd::load(&alignedMixOutR[i]) + simd::load(&voiceBufR_[i]) * env);
            }
            for (; i < numSamples; ++i) {
                const Sample env = params.ampEnvelopeBuffer[i] * voiceVelocityBuf_[i];
                alignedMixOutL[i] += voiceBufL_[i] * env;
                alignedMixOutR[i] += voiceBufR_[i] * env;
            }
        } else {
            for (; i < vecEnd; i += simd::kWidth) {
                const auto vel = simd::load(&voiceVelocityBuf_[i]);
                simd::store(&alignedMixOutL[i], simd::load(&alignedMixOutL[i]) + simd::load(&voiceBufL_[i]) * vel);
                simd::store(&alignedMixOutR[i], simd::load(&alignedMixOutR[i]) + simd::load(&voiceBufR_[i]) * vel);
            }
            for (; i < numSamples; ++i) {
                alignedMixOutL[i] += voiceBufL_[i] * voiceVelocityBuf_[i];
                alignedMixOutR[i] += voiceBufR_[i] * voiceVelocityBuf_[i];
            }
        }
    }

private:
    static void combinePitchModulation(OscillatorBlockInput& input, const Sample* pitchCentsMod,
                                       Sample* alignedScratch, std::size_t numSamples) noexcept {
        if (input.pitchModSemis == nullptr && pitchCentsMod == nullptr) return;
        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample semis = (input.pitchModSemis != nullptr) ? input.pitchModSemis[i] : input.pitchSemis;
            const Sample cents = (pitchCentsMod != nullptr) ? pitchCentsMod[i] : input.pitchCents;
            alignedScratch[i] = semis + cents * 0.01f;
        }
        input.pitchSemis = 0.0f;
        input.pitchCents = 0.0f;
        input.pitchModSemis = alignedScratch;
    }

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324)
#endif
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> voiceBufL_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> voiceBufR_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> auxBufL_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> auxBufR_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> monoAuxBuf_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> voiceVelocityBuf_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> pitch1Scratch_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> pitch2Scratch_{};
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

    OscillatorModBank oscBank_{};
    NoiseEngine noiseGen_{};
    StereoFilterStage filter1_{}, filter2_{};
    StereoFormantFilter formantFilter_{};
    SpatialProcessor spatial_{};

    std::uint32_t voiceIndex_{ 0 };
    Sample sampleRate_{ 48000.0f };
    Sample midiNote_{ 60.0f }, perNotePitchOffsetSemis_{ 0.0f }, velocity_{ 1.0f };
    Sample velocitySlewCoeff_{ 0.004158f }, smoothedVelocity_{ 1.0f };
    bool velocityInitialized_{ false }, active_{ false };
};

} // namespace shield::dsp

