#pragma once

#include "common/Random.h"
#include "common/Types.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace shield::midi {

enum class ArpPattern : std::uint8_t {
    Up = 0, Down, UpDown, DownUp, Converge, Diverge, Random, AsPlayed, Chord, Count
};

enum class ArpDivision : std::uint8_t {
    Bars4 = 0, Bars2, Whole, Half, Quarter, Eighth, Sixteenth, ThirtySecond, SixtyFourth, Count
};

enum class ArpModifier : std::uint8_t {
    Straight = 0, Dotted, Triplet, Count
};

enum class ArpVelocityMode : std::uint8_t {
    AsPlayed = 0, Accent, RampUp, RampDown, Count
};

struct ArpParams {
    bool enabled{ false };
    bool latch{ false };
    ArpPattern pattern{ ArpPattern::Up };
    ArpDivision division{ ArpDivision::Sixteenth };
    ArpModifier modifier{ ArpModifier::Straight };
    std::uint8_t octaves{ 1 };
    Sample gate{ static_cast<Sample>(0.5) };
    Sample swing{ static_cast<Sample>(0.0) };
    ArpVelocityMode velocityMode{ ArpVelocityMode::AsPlayed };
};

class ArpeggiatorEngine {
public:
    static constexpr std::size_t kMaxHeldNotes = 32;
    static constexpr std::size_t kMaxSeqNotes  = 128;

    struct HeldNote {
        std::uint8_t note{ 60 };
        Sample velocity{ static_cast<Sample>(1.0) };
        std::uint32_t order{ 0 };
        bool physicallyHeld{ false };
    };

    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > static_cast<Sample>(0.0)) ? sampleRate : static_cast<Sample>(48000.0);
        rng_.setSeed(0xA49E661AULL);
        reset();
    }

    void reset() noexcept {
        heldCount_ = 0;
        seqCount_ = 0;
        stepIndex_ = 0;
        noteCounter_ = 0;
        phaseSamples_ = 0.0;
        gateRemainingSamples_ = 0.0;
        activeVoiceCount_ = 0;
    }

    bool isActive() const noexcept { return seqCount_ > 0; }
    std::size_t activeSoundingCount() const noexcept { return activeVoiceCount_; }
    std::uint8_t activeSoundingNote(std::size_t idx) const noexcept { return soundingNotes_[idx]; }

    template <typename NoteOnFn, typename NoteOffFn>
    void noteOn(std::uint8_t note, Sample velocity, const ArpParams& params, NoteOnFn&& onFn, NoteOffFn&& offFn) noexcept {
        if (!params.enabled) {
            onFn(note, velocity);
            return;
        }
        // Si Latch est actif et aucune touche n'est physiquement enfoncée, un nouvel accord remplace l'ancien
        if (params.latch && physicallyHeldCount() == 0) {
            flushSoundingNotes(offFn);
            heldCount_ = 0;
        }
        for (std::size_t i = 0; i < heldCount_; ++i) {
            if (held_[i].note == note) {
                held_[i].velocity = velocity;
                held_[i].physicallyHeld = true;
                rebuildSequence(params);
                return;
            }
        }
        if (heldCount_ < kMaxHeldNotes) {
            const bool wasEmpty = (heldCount_ == 0);
            held_[heldCount_++] = HeldNote{ note, velocity, ++noteCounter_, true };
            rebuildSequence(params);
            if (wasEmpty) {
                stepIndex_ = 0;
                phaseSamples_ = 0.0;
            }
        }
    }
    template <typename NoteOnFn, typename NoteOffFn>
    void noteOff(std::uint8_t note, const ArpParams& params, NoteOnFn&& /*onFn*/, NoteOffFn&& offFn) noexcept {
        if (!params.enabled) {
            offFn(note);
            return;
        }
        for (std::size_t i = 0; i < heldCount_; ++i) {
            if (held_[i].note == note) {
                if (params.latch) {
                    held_[i].physicallyHeld = false;
                } else {
                    held_[i] = held_[--heldCount_];
                    rebuildSequence(params);
                    if (heldCount_ == 0) flushSoundingNotes(offFn);
                }
                return;
            }
        }
    }

    template <typename NoteOnFn, typename NoteOffFn>
    void processBlock(const ArpParams& params, double bpm, std::size_t numSamples,
                      NoteOnFn&& onFn, NoteOffFn&& offFn) noexcept {
        if (!params.enabled) {
            if (activeVoiceCount_ > 0 || heldCount_ > 0) {
                flushSoundingNotes(offFn);
                heldCount_ = 0;
                seqCount_ = 0;
            }
            return;
        }
        if (!params.latch && physicallyHeldCount() < heldCount_) {
            std::size_t write = 0;
            for (std::size_t i = 0; i < heldCount_; ++i) {
                if (held_[i].physicallyHeld) held_[write++] = held_[i];
            }
            heldCount_ = write;
            rebuildSequence(params);
            if (heldCount_ == 0) flushSoundingNotes(offFn);
        }
        if (seqCount_ == 0 || numSamples == 0) return;

        rebuildSequence(params);
        const double safeBpm = std::clamp(bpm, 20.0, 400.0);
        const double baseStepSamples = (60.0 / safeBpm) * beatMultiplier(params.division, params.modifier) * static_cast<double>(sampleRate_);

        std::size_t remaining = numSamples;
        while (remaining > 0) {
            const bool isOddStep = ((stepIndex_ & 1U) != 0U);
            const double swingOffset = isOddStep ? (static_cast<double>(params.swing) * 0.5 * baseStepSamples) : 0.0;
            const double stepLen = std::max(16.0, isOddStep ? (baseStepSamples - swingOffset) : (baseStepSamples + swingOffset));

            if (phaseSamples_ <= 0.0) {
                flushSoundingNotes(offFn);
                triggerCurrentStep(params, onFn);
                gateRemainingSamples_ = std::max(8.0, stepLen * static_cast<double>(params.gate));
                phaseSamples_ = stepLen;
            }

            double advance = std::min<double>(static_cast<double>(remaining), phaseSamples_);
            if (gateRemainingSamples_ > 0.0) advance = std::min(advance, gateRemainingSamples_);

            const std::size_t stepSamples = std::max<std::size_t>(1, static_cast<std::size_t>(std::round(advance)));
            const std::size_t actual = std::min(remaining, stepSamples);

            phaseSamples_ -= static_cast<double>(actual);
            if (gateRemainingSamples_ > 0.0) {
                gateRemainingSamples_ -= static_cast<double>(actual);
                if (gateRemainingSamples_ <= 0.5) {
                    flushSoundingNotes(offFn);
                    gateRemainingSamples_ = 0.0;
                }
            }
            if (phaseSamples_ <= 0.5) {
                phaseSamples_ = 0.0;
                ++stepIndex_;
            }
            remaining -= actual;
        }
    }
private:
    std::size_t physicallyHeldCount() const noexcept {
        std::size_t count = 0;
        for (std::size_t i = 0; i < heldCount_; ++i) if (held_[i].physicallyHeld) ++count;
        return count;
    }

    template <typename NoteOffFn>
    void flushSoundingNotes(NoteOffFn&& offFn) noexcept {
        for (std::size_t i = 0; i < activeVoiceCount_; ++i) offFn(soundingNotes_[i]);
        activeVoiceCount_ = 0;
    }

    template <typename NoteOnFn>
    void triggerCurrentStep(const ArpParams& params, NoteOnFn&& onFn) noexcept {
        if (seqCount_ == 0) return;
        if (params.pattern == ArpPattern::Chord) {
            for (std::size_t i = 0; i < seqCount_ && activeVoiceCount_ < kMaxHeldNotes; ++i) {
                const Sample vel = computeVelocity(params, i, seqCount_, seq_[i].velocity);
                onFn(seq_[i].note, vel);
                soundingNotes_[activeVoiceCount_++] = seq_[i].note;
            }
            return;
        }
        const std::size_t idx = (params.pattern == ArpPattern::Random)
            ? static_cast<std::size_t>(rng_.nextUnipolar() * static_cast<float>(seqCount_)) % seqCount_
            : (stepIndex_ % seqCount_);
        const Sample vel = computeVelocity(params, idx, seqCount_, seq_[idx].velocity);
        onFn(seq_[idx].note, vel);
        soundingNotes_[activeVoiceCount_++] = seq_[idx].note;
    }

    static Sample computeVelocity(const ArpParams& params, std::size_t idx, std::size_t total, Sample baseVel) noexcept {
        switch (params.velocityMode) {
            case ArpVelocityMode::Accent:   return (idx == 0) ? static_cast<Sample>(1.0) : baseVel * static_cast<Sample>(0.68);
            case ArpVelocityMode::RampUp:   return static_cast<Sample>(0.35) + static_cast<Sample>(0.65) * (static_cast<Sample>(idx) / static_cast<Sample>(std::max<std::size_t>(1, total - 1)));
            case ArpVelocityMode::RampDown: return static_cast<Sample>(1.0) - static_cast<Sample>(0.65) * (static_cast<Sample>(idx) / static_cast<Sample>(std::max<std::size_t>(1, total - 1)));
            default:                        return baseVel;
        }
    }

    void rebuildSequence(const ArpParams& params) noexcept {
        seqCount_ = 0;
        if (heldCount_ == 0) return;
        std::array<HeldNote, kMaxHeldNotes> sorted{};
        for (std::size_t i = 0; i < heldCount_; ++i) sorted[i] = held_[i];

        if (params.pattern == ArpPattern::AsPlayed) {
            std::sort(sorted.begin(), sorted.begin() + heldCount_, [](const HeldNote& a, const HeldNote& b) { return a.order < b.order; });
        } else {
            std::sort(sorted.begin(), sorted.begin() + heldCount_, [](const HeldNote& a, const HeldNote& b) { return a.note < b.note; });
        }

        std::array<HeldNote, kMaxSeqNotes> base{};
        std::size_t baseCount = 0;
        const std::uint8_t octs = std::clamp<std::uint8_t>(params.octaves, 1, 4);
        for (std::uint8_t oct = 0; oct < octs; ++oct) {
            for (std::size_t i = 0; i < heldCount_ && baseCount < kMaxSeqNotes; ++i) {
                const int shifted = static_cast<int>(sorted[i].note) + static_cast<int>(oct) * 12;
                if (shifted <= 127) base[baseCount++] = HeldNote{ static_cast<std::uint8_t>(shifted), sorted[i].velocity, sorted[i].order, true };
            }
        }
        if (baseCount == 0) return;

        auto push = [&](std::size_t i) { if (seqCount_ < kMaxSeqNotes) seq_[seqCount_++] = base[i]; };
        switch (params.pattern) {
            case ArpPattern::Down:
                for (std::size_t i = baseCount; i > 0; --i) push(i - 1);
                break;
            case ArpPattern::UpDown:
                for (std::size_t i = 0; i < baseCount; ++i) push(i);
                for (std::size_t i = baseCount > 1 ? baseCount - 1 : 0; i > 1; --i) push(i - 1);
                break;
            case ArpPattern::DownUp:
                for (std::size_t i = baseCount; i > 0; --i) push(i - 1);
                for (std::size_t i = 1; i + 1 < baseCount; ++i) push(i);
                break;
            case ArpPattern::Converge:
                for (std::size_t l = 0, r = baseCount - 1; l <= r; ++l, r = (r > 0 ? r - 1 : 0)) {
                    push(l); if (l < r) push(r); if (r == 0) break;
                }
                break;
            case ArpPattern::Diverge: {
                const std::size_t mid = baseCount / 2;
                push(mid);
                for (std::size_t d = 1; d <= mid; ++d) {
                    if (mid >= d) push(mid - d);
                    if (mid + d < baseCount) push(mid + d);
                }
                break;
            }
            default:
                for (std::size_t i = 0; i < baseCount; ++i) push(i);
                break;
        }
    }

    static constexpr double beatMultiplier(ArpDivision div, ArpModifier mod) noexcept {
        constexpr std::array<double, 9> kDivBeats = {
            16.0, 8.0, 4.0, 2.0, 1.0, 0.5, 0.25, 0.125, 0.0625
        };
        const double b = kDivBeats[std::min<std::size_t>(static_cast<std::size_t>(div), kDivBeats.size() - 1)];
        if (mod == ArpModifier::Dotted)  return b * 1.5;
        if (mod == ArpModifier::Triplet) return b * (2.0 / 3.0);
        return b;
    }

    Sample sampleRate_{ static_cast<Sample>(48000.0) };
    std::array<HeldNote, kMaxHeldNotes> held_{};
    std::size_t heldCount_{ 0 };
    std::array<HeldNote, kMaxSeqNotes> seq_{};
    std::size_t seqCount_{ 0 };
    std::array<std::uint8_t, kMaxHeldNotes> soundingNotes_{};
    std::size_t activeVoiceCount_{ 0 };
    std::size_t stepIndex_{ 0 };
    std::uint32_t noteCounter_{ 0 };
    double phaseSamples_{ 0.0 };
    double gateRemainingSamples_{ 0.0 };
    DeterministicRandom rng_{};
};

} // namespace shield::midi
