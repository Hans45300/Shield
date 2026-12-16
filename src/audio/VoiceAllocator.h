#pragma once

#include "common/Types.h"
#include "dsp/voices/StereoVoice.h"
#include "modulation/DahdsrEnvelope.h"
#include <array>
#include <cstddef>
#include <cstdint>

namespace shield::audio {

enum class VoiceMode : std::uint8_t {
    Poly = 0,
    Mono,
    Legato
};

class VoiceAllocator {
public:
    void reset() noexcept {
        for (std::size_t i = 0; i < kMaxPolyphony; ++i) {
            ages_[i] = 0;
            midiNotes_[i] = -1;
            velocities_[i] = static_cast<Sample>(1.0);
        }
        ageCounter_ = 0;
        nextVoiceCursor_ = 0;
        activeMonoVoice_ = 0;
        heldNotesCount_ = 0;
    }

    void setMode(VoiceMode mode) noexcept { mode_ = mode; }
    VoiceMode mode() const noexcept { return mode_; }

    int midiNote(std::size_t v) const noexcept { return midiNotes_[v]; }
    Sample velocity(std::size_t v) const noexcept { return velocities_[v]; }
    std::uint64_t age(std::size_t v) const noexcept { return ages_[v]; }
    std::size_t activeMonoVoice() const noexcept { return activeMonoVoice_; }

    void clearVoice(std::size_t v) noexcept {
        midiNotes_[v] = -1;
    }

    struct NoteOnDecision {
        std::size_t voiceIndex{ 0 };
        bool retrigger{ true };
        std::size_t stealFadeVoice{ kMaxPolyphony }; // Voix précédente à éteindre en douceur (Mono retrigger)
    };

    NoteOnDecision allocateOnNoteOn(int midiNote,
                                    Sample velocity,
                                    const std::array<dsp::StereoVoice, kMaxPolyphony>& voices,
                                    const std::array<std::array<mod::DahdsrEnvelope, mod::kNumEnvelopes>, kMaxPolyphony>& envs) noexcept {
        if (mode_ == VoiceMode::Mono || mode_ == VoiceMode::Legato) {
            pushHeldNote(midiNote);
            const std::size_t prevVoice = activeMonoVoice_;
            const bool isLegato = (mode_ == VoiceMode::Legato) && voices[prevVoice].isActive() && (heldNotesCount_ > 1);

            if (!isLegato) {
                // Prend une voix libre en Round-Robin et met l'ancienne voix mono en extinction douce
                const std::size_t nextVoice = findRoundRobinVoice(voices, envs);
                const std::size_t fadeOut = (voices[prevVoice].isActive() && prevVoice != nextVoice) ? prevVoice : kMaxPolyphony;
                if (fadeOut < kMaxPolyphony) midiNotes_[fadeOut] = -1;
                activeMonoVoice_ = nextVoice;
                midiNotes_[nextVoice] = midiNote;
                velocities_[nextVoice] = velocity;
                ages_[nextVoice] = ++ageCounter_;
                return { nextVoice, true, fadeOut };
            }

            midiNotes_[prevVoice] = midiNote;
            velocities_[prevVoice] = velocity;
            ages_[prevVoice] = ++ageCounter_;
            return { prevVoice, false, kMaxPolyphony };
        }

        const std::size_t idx = findRoundRobinVoice(voices, envs);
        midiNotes_[idx] = midiNote;
        velocities_[idx] = velocity;
        ages_[idx] = ++ageCounter_;
        return { idx, true, kMaxPolyphony };
    }
    struct NoteOffAction {
        bool fallbackRetrigger{ false };
        bool retriggerOscAndEnv{ false };
        int fallbackNote{ 60 };
        std::size_t targetVoice{ 0 };
        std::size_t fadeOutVoice{ kMaxPolyphony };
    };

    NoteOffAction handleMonoNoteOff(int midiNote,
                                    const std::array<dsp::StereoVoice, kMaxPolyphony>& voices,
                                    const std::array<std::array<mod::DahdsrEnvelope, mod::kNumEnvelopes>, kMaxPolyphony>& envs) noexcept {
        removeHeldNote(midiNote);
        if (heldNotesCount_ > 0) {
            const int fallback = heldNotes_[heldNotesCount_ - 1];
            const std::size_t prevVoice = activeMonoVoice_;
            if (mode_ == VoiceMode::Mono) {
                const std::size_t nextVoice = findRoundRobinVoice(voices, envs);
                const std::size_t fadeOut = (voices[prevVoice].isActive() && prevVoice != nextVoice) ? prevVoice : kMaxPolyphony;
                if (fadeOut < kMaxPolyphony) midiNotes_[fadeOut] = -1;
                activeMonoVoice_ = nextVoice;
                midiNotes_[nextVoice] = fallback;
                return { true, true, fallback, nextVoice, fadeOut };
            }
            midiNotes_[prevVoice] = fallback;
            return { true, false, fallback, prevVoice, kMaxPolyphony };
        }
        return { false, false, 60, activeMonoVoice_, kMaxPolyphony };
    }

private:
    std::size_t findRoundRobinVoice(const std::array<dsp::StereoVoice, kMaxPolyphony>& voices,
                                    const std::array<std::array<mod::DahdsrEnvelope, mod::kNumEnvelopes>, kMaxPolyphony>& envs) noexcept {
        // 1. Toujours choisir une voix libre en Round-Robin (jamais une voix encore en Release)
        for (std::size_t step = 0; step < kMaxPolyphony; ++step) {
            const std::size_t idx = (nextVoiceCursor_ + step) % kMaxPolyphony;
            if (!voices[idx].isActive()) {
                nextVoiceCursor_ = (idx + 1) % kMaxPolyphony;
                return idx;
            }
        }

        // 2. Si toutes les voix sont actives, voler la plus ancienne en Release, sinon la plus ancienne globale
        std::size_t oldestReleaseIdx = kMaxPolyphony;
        std::uint64_t oldestReleaseAge = UINT64_MAX;
        std::size_t oldestAnyIdx = 0;
        std::uint64_t oldestAnyAge = UINT64_MAX;

        for (std::size_t i = 0; i < kMaxPolyphony; ++i) {
            if (ages_[i] < oldestAnyAge) {
                oldestAnyAge = ages_[i];
                oldestAnyIdx = i;
            }
            if (envs[i][0].stage() == mod::EnvelopeStage::Release && ages_[i] < oldestReleaseAge) {
                oldestReleaseAge = ages_[i];
                oldestReleaseIdx = i;
            }
        }
        const std::size_t chosen = (oldestReleaseIdx < kMaxPolyphony) ? oldestReleaseIdx : oldestAnyIdx;
        nextVoiceCursor_ = (chosen + 1) % kMaxPolyphony;
        return chosen;
    }

    void pushHeldNote(int midiNote) noexcept {
        removeHeldNote(midiNote);
        if (heldNotesCount_ < heldNotes_.size()) {
            heldNotes_[heldNotesCount_++] = midiNote;
        }
    }

    void removeHeldNote(int midiNote) noexcept {
        for (std::size_t i = 0; i < heldNotesCount_; ++i) {
            if (heldNotes_[i] == midiNote) {
                for (std::size_t j = i; j + 1 < heldNotesCount_; ++j) {
                    heldNotes_[j] = heldNotes_[j + 1];
                }
                --heldNotesCount_;
                return;
            }
        }
    }

    VoiceMode mode_{ VoiceMode::Poly };
    std::array<int, kMaxPolyphony> midiNotes_{};
    std::array<Sample, kMaxPolyphony> velocities_{};
    std::array<std::uint64_t, kMaxPolyphony> ages_{};
    std::uint64_t ageCounter_{ 0 };
    std::size_t nextVoiceCursor_{ 0 };
    std::size_t activeMonoVoice_{ 0 };
    std::array<int, 32> heldNotes_{};
    std::size_t heldNotesCount_{ 0 };
};

} // namespace shield::audio
