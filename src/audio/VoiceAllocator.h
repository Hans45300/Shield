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

    void setMaxPolyphony(std::size_t maxVoices) noexcept {
        const std::size_t clamped = (maxVoices < 1) ? 1 : (maxVoices > kMaxPolyphony ? kMaxPolyphony : maxVoices);
        maxPolyphony_ = clamped;
        if (nextVoiceCursor_ >= maxPolyphony_) nextVoiceCursor_ = 0;
    }
    std::size_t maxPolyphony() const noexcept { return maxPolyphony_; }

    void setMode(VoiceMode mode) noexcept {
        if (mode_ != mode) {
            heldNotesCount_ = 0;
            activeMonoVoice_ = 0;
        }
        mode_ = mode;
    }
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
    };

    NoteOnDecision allocateOnNoteOn(int midiNote,
                                    Sample velocity,
                                    const std::array<dsp::StereoVoice, kMaxPolyphony>& voices,
                                    const std::array<std::array<mod::DahdsrEnvelope, mod::kNumEnvelopes>, kMaxPolyphony>& envs) noexcept {
        if (mode_ == VoiceMode::Mono || mode_ == VoiceMode::Legato) {
            return allocateMono(midiNote, velocity, voices);
        }
        return allocatePoly(midiNote, velocity, voices, envs);
    }
    struct NoteOffAction {
        bool handled{ false };
        bool fallbackRetrigger{ false };
        bool retriggerOscAndEnv{ false };
        int fallbackNote{ 60 };
        Sample fallbackVelocity{ 1.0f };
        std::size_t targetVoice{ 0 };
    };

    NoteOffAction handleMonoNoteOff(int midiNote) noexcept {
        if (!removeHeldNote(midiNote)) {
            return {};
        }

        if (heldNotesCount_ > 0) {
            const int fallback = heldNotes_[heldNotesCount_ - 1];
            const Sample fallbackVelocity = heldVelocities_[heldNotesCount_ - 1];
            const std::size_t voice = activeMonoVoice_;
            midiNotes_[voice] = fallback;
            velocities_[voice] = fallbackVelocity;
            ages_[voice] = ++ageCounter_;
            const bool retrigger = (mode_ == VoiceMode::Mono);
            return { true, true, retrigger, fallback, fallbackVelocity, voice };
        }
        return { true, false, false, 60, 1.0f, activeMonoVoice_ };
    }

private:
    NoteOnDecision allocateMono(int midiNote,
                                Sample velocity,
                                const std::array<dsp::StereoVoice, kMaxPolyphony>& voices) noexcept {
        const std::size_t voice = activeMonoVoice_;
        const bool isLegato = (mode_ == VoiceMode::Legato)
            && voices[voice].isActive()
            && heldNotesCount_ > 0;
        pushHeldNote(midiNote, velocity);
        midiNotes_[voice] = midiNote;
        velocities_[voice] = velocity;
        ages_[voice] = ++ageCounter_;
        return { voice, !isLegato };
    }

    NoteOnDecision allocatePoly(
        int midiNote,
        Sample velocity,
        const std::array<dsp::StereoVoice, kMaxPolyphony>& voices,
        const std::array<std::array<mod::DahdsrEnvelope, mod::kNumEnvelopes>, kMaxPolyphony>& envs) noexcept {
        const std::size_t voice = findRoundRobinVoice(voices, envs);
        midiNotes_[voice] = midiNote;
        velocities_[voice] = velocity;
        ages_[voice] = ++ageCounter_;
        return { voice, true };
    }

    std::size_t findRoundRobinVoice(const std::array<dsp::StereoVoice, kMaxPolyphony>& voices,
                                    const std::array<std::array<mod::DahdsrEnvelope, mod::kNumEnvelopes>, kMaxPolyphony>& envs) noexcept {
        const std::size_t limit = maxPolyphony_;
        // 1. Toujours choisir une voix libre en Round-Robin dans [0, limit)
        for (std::size_t step = 0; step < limit; ++step) {
            const std::size_t idx = (nextVoiceCursor_ + step) % limit;
            if (!voices[idx].isActive()) {
                nextVoiceCursor_ = (idx + 1) % limit;
                return idx;
            }
        }

        // 2. Si toutes les voix autorisées sont actives, voler la plus ancienne en Release, sinon la plus ancienne globale
        std::size_t oldestReleaseIdx = limit;
        std::uint64_t oldestReleaseAge = UINT64_MAX;
        std::size_t oldestAnyIdx = 0;
        std::uint64_t oldestAnyAge = UINT64_MAX;

        for (std::size_t i = 0; i < limit; ++i) {
            if (ages_[i] < oldestAnyAge) {
                oldestAnyAge = ages_[i];
                oldestAnyIdx = i;
            }
            if (envs[i][0].stage() == mod::EnvelopeStage::Release && ages_[i] < oldestReleaseAge) {
                oldestReleaseAge = ages_[i];
                oldestReleaseIdx = i;
            }
        }
        const std::size_t chosen = (oldestReleaseIdx < limit) ? oldestReleaseIdx : oldestAnyIdx;
        nextVoiceCursor_ = (chosen + 1) % limit;
        return chosen;
    }

    void pushHeldNote(int midiNote, Sample velocity) noexcept {
        removeHeldNote(midiNote);
        if (heldNotesCount_ < heldNotes_.size()) {
            heldNotes_[heldNotesCount_] = midiNote;
            heldVelocities_[heldNotesCount_] = velocity;
            ++heldNotesCount_;
        }
    }

    bool removeHeldNote(int midiNote) noexcept {
        for (std::size_t i = 0; i < heldNotesCount_; ++i) {
            if (heldNotes_[i] == midiNote) {
                for (std::size_t j = i; j + 1 < heldNotesCount_; ++j) {
                    heldNotes_[j] = heldNotes_[j + 1];
                    heldVelocities_[j] = heldVelocities_[j + 1];
                }
                --heldNotesCount_;
                return true;
            }
        }
        return false;
    }

    VoiceMode mode_{ VoiceMode::Poly };
    std::size_t maxPolyphony_{ kMaxPolyphony };
    std::array<int, kMaxPolyphony> midiNotes_{};
    std::array<Sample, kMaxPolyphony> velocities_{};
    std::array<std::uint64_t, kMaxPolyphony> ages_{};
    std::uint64_t ageCounter_{ 0 };
    std::size_t nextVoiceCursor_{ 0 };
    std::size_t activeMonoVoice_{ 0 };
    std::array<int, 128> heldNotes_{};
    std::array<Sample, 128> heldVelocities_{};
    std::size_t heldNotesCount_{ 0 };
};

} // namespace shield::audio
