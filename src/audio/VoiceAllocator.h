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
        heldNotesCount_ = 0;
    }

    void setMode(VoiceMode mode) noexcept { mode_ = mode; }
    VoiceMode mode() const noexcept { return mode_; }

    int midiNote(std::size_t v) const noexcept { return midiNotes_[v]; }
    Sample velocity(std::size_t v) const noexcept { return velocities_[v]; }
    std::uint64_t age(std::size_t v) const noexcept { return ages_[v]; }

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
            pushHeldNote(midiNote);
            const bool isLegato = (mode_ == VoiceMode::Legato) && voices[0].isActive() && (heldNotesCount_ > 1);
            midiNotes_[0] = midiNote;
            velocities_[0] = velocity;
            ages_[0] = ++ageCounter_;
            return { 0, !isLegato };
        }

        const std::size_t idx = findBestPolyVoice(midiNote, voices, envs);
        midiNotes_[idx] = midiNote;
        velocities_[idx] = velocity;
        ages_[idx] = ++ageCounter_;
        return { idx, true };
    }

    struct NoteOffAction {
        bool fallbackRetrigger{ false };
        bool retriggerOscAndEnv{ false };
        int fallbackNote{ 60 };
    };

    NoteOffAction handleMonoNoteOff(int midiNote) noexcept {
        removeHeldNote(midiNote);
        if (heldNotesCount_ > 0) {
            const int fallback = heldNotes_[heldNotesCount_ - 1];
            midiNotes_[0] = fallback;
            return { true, (mode_ == VoiceMode::Mono), fallback };
        }
        return { false, false, 60 };
    }

private:
    std::size_t findBestPolyVoice(int midiNote,
                                  const std::array<dsp::StereoVoice, kMaxPolyphony>& voices,
                                  const std::array<std::array<mod::DahdsrEnvelope, mod::kNumEnvelopes>, kMaxPolyphony>& envs) const noexcept {
        for (std::size_t i = 0; i < kMaxPolyphony; ++i) {
            if (voices[i].isActive() && midiNotes_[i] == midiNote) return i;
        }
        for (std::size_t i = 0; i < kMaxPolyphony; ++i) {
            if (!voices[i].isActive()) return i;
        }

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
        return (oldestReleaseIdx < kMaxPolyphony) ? oldestReleaseIdx : oldestAnyIdx;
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
    std::array<int, 32> heldNotes_{};
    std::size_t heldNotesCount_{ 0 };
};

} // namespace shield::audio
