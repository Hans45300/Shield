#pragma once

#include "common/Simd.h"
#include "common/Types.h"
#include "dsp/filters/SvfFilter.h"
#include "dsp/oscillators/Oscillator.h"
#include "dsp/voices/SpatialProcessor.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cmath>

namespace shield::dsp {

// Paramètres d'exécution d'un bloc pour une StereoVoice
struct VoiceBlockParams {
    BaseShapeParams oscShape{};
    Sample oscEdgeSlew{ static_cast<Sample>(0.0) };
    OscillatorBlockInput oscInput{};

    FilterType filterType{ FilterType::Morph };
    Sample filterCutoffHz{ static_cast<Sample>(20000.0) };
    Sample filterResonance{ static_cast<Sample>(0.0) };
    Sample filterDrive{ static_cast<Sample>(1.0) };
    const Sample* filterCutoffModHz{ nullptr }; // Audio-rate
    const Sample* filterResonanceMod{ nullptr };
    FilterSlope filterSlope{FilterSlope::Slope12dB};
    Sample filterKeyTrack{ static_cast<Sample>(0.0) };

    Sample pan{ static_cast<Sample>(0.0) };
    Sample width{ static_cast<Sample>(1.0) };
    Sample randomSpread{ static_cast<Sample>(0.0) };
    Sample filterMorph{ static_cast<Sample>(0.0) };
    const Sample* filterMorphMod{ nullptr };
    const Sample* ampEnvelopeBuffer{ nullptr }; // Enveloppe d'amplitude par échantillon [0, 1]
};

// Voix stéréo complète : Oscillateur Stéréo -> Double Filtre ZDF SVF (L/R) -> Spatial Engine.
class StereoVoice {
public:
    StereoVoice() noexcept = default;

    void prepare(Sample sampleRate, std::uint32_t voiceIndex) noexcept {
        voiceIndex_ = voiceIndex;
        osc_.prepare(sampleRate);
        filterL_.prepare(sampleRate);
        filterR_.prepare(sampleRate);
        // Seed unique et déterministe par voix
        spatial_.initVoiceSeed(0x5A170000ULL + static_cast<std::uint64_t>(voiceIndex) * 7919ULL);
        reset();
    }

    void reset() noexcept {
        active_ = false;
        midiNote_ = static_cast<Sample>(60.0);
        velocity_ = static_cast<Sample>(1.0);
        osc_.reset();
        filterL_.reset();
        filterR_.reset();
    }

    void noteOn(Sample midiNote, Sample velocity, bool resetOscPhase = true) noexcept {
        active_ = true;
        midiNote_ = midiNote;
        velocity_ = velocity;
        if (resetOscPhase) {
            osc_.reset();
            filterL_.reset();
            filterR_.reset();
        }
        spatial_.triggerNote();
    }

    void noteOff() noexcept {
        // La voix reste active jusqu'à ce que l'enveloppe d'amplitude termine sa phase Release
    }

    void kill() noexcept {
        active_ = false;
    }

    bool isActive() const noexcept { return active_; }
    Sample midiNote() const noexcept { return midiNote_; }
    Sample effectivePan(Sample basePan, Sample randomSpread) const noexcept {
        return spatial_.computeEffectivePan(basePan, randomSpread);
    }

    // Calcule la voix et ADDITIONNE le résultat dans mixOutL / mixOutR
    void renderAndAccumulate(const VoiceBlockParams& params,
                             Sample* alignedMixOutL,
                             Sample* alignedMixOutR,
                             std::size_t numSamples) noexcept {
        if (!active_ || numSamples == 0) {
            return;
        }

        const Sample effectiveResonance = (params.filterResonanceMod != nullptr)
            ? params.filterResonanceMod[0]
            : params.filterResonance;

            // 1. Génération stéréo dès l'oscillateur
        OscillatorBlockInput oscIn = params.oscInput;
        oscIn.baseMidiNote = midiNote_;
        osc_.processBlockStereo(params.oscShape,
                                params.oscEdgeSlew,
                                oscIn,
                                voiceBufL_.data(),
                                voiceBufR_.data(),
                                numSamples);

        // 2. Calcul du Key Tracking par voix (référence C4 = MIDI 60)
        const Sample keyFactor = (std::abs(params.filterKeyTrack) > static_cast<Sample>(1e-5))
            ? std::exp2(params.filterKeyTrack * (midiNote_ - static_cast<Sample>(60.0)) * static_cast<Sample>(1.0 / 12.0))
            : static_cast<Sample>(1.0);

        const Sample effectiveCutoffHz = params.filterCutoffHz * keyFactor;
        const Sample* effectiveCutoffMod = params.filterCutoffModHz;

        if (params.filterCutoffModHz != nullptr && std::abs(keyFactor - static_cast<Sample>(1.0)) > static_cast<Sample>(1e-5)) {
            const simd::Batch<Sample> keyBatch(keyFactor);
            std::size_t k = 0;
            const std::size_t vecEndK = numSamples - (numSamples % simd::kWidth);
            for (; k < vecEndK; k += simd::kWidth) {
                simd::store(&voiceCutoffBuf_[k], simd::load(&params.filterCutoffModHz[k]) * keyBatch);
            }
            for (; k < numSamples; ++k) {
                voiceCutoffBuf_[k] = params.filterCutoffModHz[k] * keyFactor;
            }
            effectiveCutoffMod = voiceCutoffBuf_.data();
        }

        // 3. Filtrage stéréo indépendant L & R
        filterL_.processBlock(params.filterType,
                              effectiveCutoffHz,
                              effectiveResonance,
                              params.filterDrive,
                              effectiveCutoffMod,
                              voiceBufL_.data(),
                              numSamples,
                              params.filterSlope,
                              params.filterMorph,
                              params.filterMorphMod);

        filterR_.processBlock(params.filterType,
                              effectiveCutoffHz,
                              effectiveResonance,
                              params.filterDrive,
                              effectiveCutoffMod,
                              voiceBufR_.data(),
                              numSamples,
                              params.filterSlope,
                              params.filterMorph,
                              params.filterMorphMod);
        // 4. Spatial Engine par voix (Width + Pan + Voice Random Position)
        spatial_.processBlock(voiceBufL_.data(),
                              voiceBufR_.data(),
                              numSamples,
                              params.pan,
                              params.width,
                              params.randomSpread);

        // 5. Application de l'enveloppe d'amplitude + vélocité et accumulation SIMD dans le bus maître
        const simd::Batch<Sample> velBatch(velocity_);
        std::size_t i = 0;
        const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);

        if (params.ampEnvelopeBuffer != nullptr) {
            for (; i < vecEnd; i += simd::kWidth) {
                const auto env = simd::load(&params.ampEnvelopeBuffer[i]) * velBatch;
                const auto l = simd::load(&voiceBufL_[i]) * env;
                const auto r = simd::load(&voiceBufR_[i]) * env;

                simd::store(&alignedMixOutL[i], simd::load(&alignedMixOutL[i]) + l);
                simd::store(&alignedMixOutR[i], simd::load(&alignedMixOutR[i]) + r);
            }
            for (; i < numSamples; ++i) {
                const Sample env = params.ampEnvelopeBuffer[i] * velocity_;
                alignedMixOutL[i] += voiceBufL_[i] * env;
                alignedMixOutR[i] += voiceBufR_[i] * env;
            }
        } else {
            for (; i < vecEnd; i += simd::kWidth) {
                const auto l = simd::load(&voiceBufL_[i]) * velBatch;
                const auto r = simd::load(&voiceBufR_[i]) * velBatch;

                simd::store(&alignedMixOutL[i], simd::load(&alignedMixOutL[i]) + l);
                simd::store(&alignedMixOutR[i], simd::load(&alignedMixOutR[i]) + r);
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
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> voiceCutoffBuf_{};
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

    Oscillator osc_{};
    SvfFilter filterL_{};
    SvfFilter filterR_{};
    SpatialProcessor spatial_{};

    std::uint32_t voiceIndex_{ 0 };
    Sample midiNote_{ static_cast<Sample>(60.0) };
    Sample velocity_{ static_cast<Sample>(1.0) };
    bool active_{ false };
};

} // namespace shield::dsp
