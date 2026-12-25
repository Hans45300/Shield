#pragma once

#include "common/Simd.h"
#include "common/Types.h"
#include "dsp/core/StereoMixHelpers.h"
#include "dsp/filters/MultiModeFilter.h"
#include "dsp/filters/StereoFormantFilter.h"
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

    FilterType filterType{ FilterType::SvfMorph };
    Sample filterCutoffHz{ static_cast<Sample>(20000.0) };
    Sample filterResonance{ static_cast<Sample>(0.0) };
    Sample filterDrive{ static_cast<Sample>(1.0) };
    const Sample* filterCutoffModHz{ nullptr };
    const Sample* filterResonanceMod{ nullptr };
    const Sample* filterDriveMod{ nullptr };
    FilterSlope filterSlope{ FilterSlope::Slope12dB };
    Sample filterKeyTrack{ static_cast<Sample>(0.0) };
    Sample filterCutoffSpreadSemis{ static_cast<Sample>(0.0) };

    FormantBlockParams formant{};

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
        sampleRate_ = (sampleRate > static_cast<Sample>(0.0))
            ? sampleRate
            : static_cast<Sample>(48000.0);
        voiceIndex_ = voiceIndex;
        cutoffSlewCoeff_ = static_cast<Sample>(1.0) -
                           std::exp(static_cast<Sample>(-1.0) /
                                    (sampleRate_ * static_cast<Sample>(0.003)));
        controlSlewCoeff_ = static_cast<Sample>(1.0) -
                            std::exp(static_cast<Sample>(-1.0) /
                                     (sampleRate_ * static_cast<Sample>(0.005)));
        velocitySlewCoeff_ = static_cast<Sample>(1.0) -
                             std::exp(static_cast<Sample>(-1.0) /
                                      (sampleRate_ * static_cast<Sample>(0.005)));
        oscBank_.prepare(sampleRate_, voiceIndex);
        noiseGen_.prepare(sampleRate_, 0xB015E000ULL + static_cast<std::uint64_t>(voiceIndex) * 6151ULL);
        filterL_.prepare(sampleRate_);
        filterR_.prepare(sampleRate_);
        formantFilter_.prepare(sampleRate_);
        spatial_.prepare(sampleRate_);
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
        formantFilter_.reset();
        spatial_.reset();
        smoothedCutoffHz_ = static_cast<Sample>(0.0);
        smoothedResonance_ = static_cast<Sample>(0.0);
        smoothedDrive_ = static_cast<Sample>(1.0);
        smoothedVelocity_ = static_cast<Sample>(1.0);
        cutoffInitialized_ = false;
        resonanceInitialized_ = false;
        driveInitialized_ = false;
        velocityInitialized_ = false;
    }

    void noteOn(Sample midiNote, Sample velocity, bool resetOscPhase = true) noexcept {
        const bool wasActive = active_;
        active_ = true;
        midiNote_ = midiNote;
        perNotePitchOffsetSemis_ = static_cast<Sample>(0.0);
        velocity_ = velocity;
        if (!wasActive) {
            velocityInitialized_ = false;
        }
        if (resetOscPhase && !wasActive) {
            oscBank_.reset();
            filterL_.reset();
            filterR_.reset();
            formantFilter_.reset();
            resetFilterControls();
        }
        if (retriggerWasRequested(resetOscPhase, wasActive)) {
            spatial_.triggerNote(!wasActive);
        }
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
        OscillatorBlockInput oscInput = params.oscInput;
        OscillatorBlockInput osc2Input = params.osc2Input;
        combinePitchModulation(oscInput, params.oscPitchCentsMod,
                               pitch1Scratch_.data(), numSamples);
        combinePitchModulation(osc2Input, params.osc2PitchCentsMod,
                               pitch2Scratch_.data(), numSamples);
        oscBank_.render(effectiveNote,
                        params.oscShape,  params.oscEdgeSlew,  oscInput,  params.pan,
                        params.osc2Shape, params.osc2EdgeSlew, osc2Input, params.osc2Pan,
                        params.subShape,  params.subEdgeSlew,  params.subInput,  params.subPan,
                        params.oscMod, params.oscillatorFeedback,
                        { params.osc1Drift, params.osc2Drift, params.subDrift },
                        voiceBufL_.data(), voiceBufR_.data(), numSamples);

        // 2. Bruit
        if (params.noise.level > static_cast<Sample>(1e-5)) {
            noiseGen_.processBlock(params.noise, monoAuxBuf_.data(), numSamples);
            mix::mixMonoToStereoPanned(monoAuxBuf_.data(), voiceBufL_.data(), voiceBufR_.data(), numSamples, params.noise.level, params.noise.pan);
        }

        // 3. Key Tracking + Double Filtre Multi-Mode L/R
        const Sample keyFactor = (std::abs(params.filterKeyTrack) > static_cast<Sample>(1e-5))
            ? std::exp2(params.filterKeyTrack * (effectiveNote - static_cast<Sample>(60.0)) *
                       (static_cast<Sample>(1.0) / static_cast<Sample>(12.0)))
            : static_cast<Sample>(1.0);

        const Sample effectiveCutoffHz = params.filterCutoffHz * keyFactor;
        const Sample smoothCutoffHz = sanitizeControl(effectiveCutoffHz, static_cast<Sample>(20.0),
                                                       static_cast<Sample>(20.0), static_cast<Sample>(20000.0));
        const bool usesCutoffBuffer = smoothControlBuffer(
            smoothCutoffHz, params.filterCutoffModHz, keyFactor,
            static_cast<Sample>(20.0), static_cast<Sample>(20000.0),
            cutoffSlewCoeff_, smoothedCutoffHz_, cutoffInitialized_,
            voiceCutoffBuf_.data(), numSamples);

        const Sample smoothResonance = sanitizeControl(params.filterResonance, static_cast<Sample>(0.0),
                                                        static_cast<Sample>(0.0), static_cast<Sample>(1.0));
        const bool usesResonanceBuffer = smoothControlBuffer(
            smoothResonance, params.filterResonanceMod, static_cast<Sample>(1.0),
            static_cast<Sample>(0.0), static_cast<Sample>(1.0),
            controlSlewCoeff_, smoothedResonance_, resonanceInitialized_,
            voiceResonanceBuf_.data(), numSamples);

        const Sample smoothDrive = sanitizeControl(params.filterDrive, static_cast<Sample>(1.0),
                                                    static_cast<Sample>(0.1), static_cast<Sample>(10.0));
        const bool usesDriveBuffer = smoothControlBuffer(
            smoothDrive, params.filterDriveMod, static_cast<Sample>(1.0),
            static_cast<Sample>(0.1), static_cast<Sample>(10.0),
            controlSlewCoeff_, smoothedDrive_, driveInitialized_,
            voiceDriveBuf_.data(), numSamples);

        const Sample clampedSpread = math::clamp(params.filterCutoffSpreadSemis, static_cast<Sample>(-12.0), static_cast<Sample>(12.0));
        const bool hasSpread = std::abs(clampedSpread) > static_cast<Sample>(1e-5);
        const Sample spreadFactorR = hasSpread ? std::exp2(clampedSpread * (static_cast<Sample>(0.5) / static_cast<Sample>(12.0))) : static_cast<Sample>(1.0);
        const Sample spreadFactorL = hasSpread ? (static_cast<Sample>(1.0) / spreadFactorR) : static_cast<Sample>(1.0);

        const Sample cutoffL = math::clamp(smoothedCutoffHz_ * spreadFactorL, static_cast<Sample>(20.0), static_cast<Sample>(20000.0));
        const Sample cutoffR = math::clamp(smoothedCutoffHz_ * spreadFactorR, static_cast<Sample>(20.0), static_cast<Sample>(20000.0));

        const Sample* modBufL = nullptr;
        const Sample* modBufR = nullptr;
        if (usesCutoffBuffer) {
            if (hasSpread) {
                for (std::size_t i = 0; i < numSamples; ++i) {
                    const Sample base = voiceCutoffBuf_[i];
                    voiceCutoffBufL_[i] = math::clamp(base * spreadFactorL, static_cast<Sample>(20.0), static_cast<Sample>(20000.0));
                    voiceCutoffBufR_[i] = math::clamp(base * spreadFactorR, static_cast<Sample>(20.0), static_cast<Sample>(20000.0));
                }
                modBufL = voiceCutoffBufL_.data();
                modBufR = voiceCutoffBufR_.data();
            } else {
                modBufL = voiceCutoffBuf_.data();
                modBufR = voiceCutoffBuf_.data();
            }
        }

        filterL_.processBlock(params.filterType, cutoffL, smoothedResonance_, smoothedDrive_,
                            modBufL, voiceBufL_.data(), numSamples, params.filterSlope,
                            params.filterMorph, params.filterMorphMod,
                            usesResonanceBuffer ? voiceResonanceBuf_.data() : nullptr,
                            usesDriveBuffer ? voiceDriveBuf_.data() : nullptr);
        filterR_.processBlock(params.filterType, cutoffR, smoothedResonance_, smoothedDrive_,
                            modBufR, voiceBufR_.data(), numSamples, params.filterSlope,
                            params.filterMorph, params.filterMorphMod,
                            usesResonanceBuffer ? voiceResonanceBuf_.data() : nullptr,
                            usesDriveBuffer ? voiceDriveBuf_.data() : nullptr);

        // 3b. Filtre Formant Stéréo (X/Y)
        formantFilter_.processBlockStereo(params.formant, voiceBufL_.data(), voiceBufR_.data(), numSamples);

        // 4. Spatial Engine + Enveloppe d'amplitude
        spatial_.processBlock(voiceBufL_.data(), voiceBufR_.data(), numSamples, 0.0f, params.width, params.randomSpread);

        const Sample targetVelocity = sanitizeControl(
            velocity_, static_cast<Sample>(1.0),
            static_cast<Sample>(0.0), static_cast<Sample>(1.0));
        smoothControlBuffer(targetVelocity, nullptr, static_cast<Sample>(1.0),
                            static_cast<Sample>(0.0), static_cast<Sample>(1.0),
                            velocitySlewCoeff_, smoothedVelocity_, velocityInitialized_,
                            voiceVelocityBuf_.data(), numSamples);

        const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);
        std::size_t i = 0;
        if (params.ampEnvelopeBuffer != nullptr) {
            for (; i < vecEnd; i += simd::kWidth) {
                const auto env = simd::load(&params.ampEnvelopeBuffer[i]) *
                                 simd::load(&voiceVelocityBuf_[i]);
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
                const auto velocity = simd::load(&voiceVelocityBuf_[i]);
                simd::store(&alignedMixOutL[i], simd::load(&alignedMixOutL[i]) + simd::load(&voiceBufL_[i]) * velocity);
                simd::store(&alignedMixOutR[i], simd::load(&alignedMixOutR[i]) + simd::load(&voiceBufR_[i]) * velocity);
            }
            for (; i < numSamples; ++i) {
                alignedMixOutL[i] += voiceBufL_[i] * voiceVelocityBuf_[i];
                alignedMixOutR[i] += voiceBufR_[i] * voiceVelocityBuf_[i];
            }
        }
    }

private:
    static bool retriggerWasRequested(bool resetOscPhase, bool wasActive) noexcept {
        return resetOscPhase || !wasActive;
    }

    void resetFilterControls() noexcept {
        cutoffInitialized_ = false;
        resonanceInitialized_ = false;
        driveInitialized_ = false;
    }

    static Sample sanitizeControl(Sample value, Sample fallback, Sample minValue, Sample maxValue) noexcept {
        const Sample safeValue = std::isfinite(value) ? value : fallback;
        return math::clamp(safeValue, minValue, maxValue);
    }

    static bool smoothControlBuffer(Sample baseTarget,
                                    const Sample* targetBuffer,
                                    Sample targetScale,
                                    Sample minValue,
                                    Sample maxValue,
                                    Sample coefficient,
                                    Sample& current,
                                    bool& initialized,
                                    Sample* alignedDest,
                                    std::size_t numSamples) noexcept {
        if (numSamples == 0) {
            return false;
        }

        const Sample firstTarget = (targetBuffer != nullptr)
            ? sanitizeControl(targetBuffer[0] * targetScale, baseTarget, minValue, maxValue)
            : baseTarget;
        if (!initialized) {
            current = firstTarget;
            initialized = true;
        }

        if (targetBuffer == nullptr &&
            std::abs(baseTarget - current) <= static_cast<Sample>(1e-6)) {
            current = baseTarget;
            for (std::size_t i = 0; i < numSamples; ++i) {
                alignedDest[i] = current;
            }
            return false;
        }

        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample rawTarget = (targetBuffer != nullptr)
                ? targetBuffer[i] * targetScale
                : baseTarget;
            const Sample target = sanitizeControl(rawTarget, baseTarget, minValue, maxValue);
            current += coefficient * (target - current);
            alignedDest[i] = current;
        }
        return true;
    }

    static void combinePitchModulation(
        OscillatorBlockInput& input,
        const Sample* pitchCentsMod,
        Sample* alignedScratch,
        std::size_t numSamples) noexcept {
        if (input.pitchModSemis == nullptr && pitchCentsMod == nullptr) {
            return;
        }

        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample semitones = (input.pitchModSemis != nullptr)
                ? input.pitchModSemis[i]
                : input.pitchSemis;
            const Sample cents = (pitchCentsMod != nullptr)
                ? pitchCentsMod[i]
                : input.pitchCents;
            alignedScratch[i] = semitones +
                cents * static_cast<Sample>(0.01);
        }

        input.pitchSemis = static_cast<Sample>(0.0);
        input.pitchCents = static_cast<Sample>(0.0);
        input.pitchModSemis = alignedScratch;
    }

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324)
#endif
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> voiceBufL_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> voiceBufR_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> monoAuxBuf_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> voiceCutoffBuf_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> voiceCutoffBufL_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> voiceCutoffBufR_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> voiceResonanceBuf_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> voiceDriveBuf_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> voiceVelocityBuf_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> pitch1Scratch_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> pitch2Scratch_{};
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

    OscillatorModBank oscBank_{};
    NoiseEngine noiseGen_{};
    MultiModeFilter filterL_{}, filterR_{};
    StereoFormantFilter formantFilter_{};
    SpatialProcessor spatial_{};

    std::uint32_t voiceIndex_{ 0 };
    Sample sampleRate_{ static_cast<Sample>(48000.0) };
    Sample midiNote_{ 60.0f }, perNotePitchOffsetSemis_{ 0.0f }, velocity_{ 1.0f };
    Sample cutoffSlewCoeff_{ static_cast<Sample>(0.00692) };
    Sample controlSlewCoeff_{ static_cast<Sample>(0.004158) };
    Sample velocitySlewCoeff_{ static_cast<Sample>(0.004158) };
    Sample smoothedCutoffHz_{ static_cast<Sample>(0.0) };
    Sample smoothedResonance_{ static_cast<Sample>(0.0) };
    Sample smoothedDrive_{ static_cast<Sample>(1.0) };
    Sample smoothedVelocity_{ static_cast<Sample>(1.0) };
    bool cutoffInitialized_{ false };
    bool resonanceInitialized_{ false };
    bool driveInitialized_{ false };
    bool velocityInitialized_{ false };
    bool active_{ false };
};

} // namespace shield::dsp
