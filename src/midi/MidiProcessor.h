#pragma once

#include "audio/AudioEngine.h"
#include "midi/MidiCcMap.h"
#include "parameters/ParameterStore.h"
#include <array>
#include <atomic>
#include <bitset>
#include <cstdint>
#include <juce_audio_basics/juce_audio_basics.h>

namespace shield::midi {

class MidiProcessor {
public:
    void reset(audio::AudioEngine& engine) noexcept {
        sustainDown_ = false;
        sustainedNotes_.fill(false);
        heldMpeNotes_.fill({});
        sustainedMpeNotes_.fill({});
        channelLastNote_.fill({});
        rpnMsb_.fill(0x7F);
        rpnLsb_.fill(0x7F);
        setMpeEnabled(false);
        engine.reset();
    }

    static_assert(std::atomic<bool>::is_always_lock_free);
    void setMpeEnabled(bool enabled) noexcept { mpeEnabled_.store(enabled, std::memory_order_relaxed); }
    bool isMpeEnabled() const noexcept { return mpeEnabled_.load(std::memory_order_relaxed); }

    static bool isMpeAvailable(const params::ParameterStore& store) noexcept {
        return store.getBaseValue(params::ParamId::VoiceMode) < 0.5f
            && store.getBaseValue(params::ParamId::ArpEnabled) < 0.5f;
    }

    bool syncMpeMode(const params::ParameterStore& store) noexcept {
        if (!isMpeAvailable(store)) {
            setMpeEnabled(false);
            return false;
        }
        return isMpeEnabled();
    }

    void processMessage(const juce::MidiMessage& msg,
                        MidiCcMap& ccMap,
                        params::ParameterStore& store,
                        audio::AudioEngine& engine) noexcept {
                const bool mpeEnabled = syncMpeMode(store);
        const int ch = msg.getChannel(); // 1 .. 16

        if (msg.isNoteOn()) {
            const int note = msg.getNoteNumber() & 0x7F;
            const float vel = msg.getFloatVelocity();
            if (vel <= 0.0f) {
                handleNoteOff(ch, note, store, engine);
                return;
            }
            const bool directMpe = engine.noteOn(note, vel, store, mpeEnabled ? ch : 0);
            const auto noteIndex = static_cast<std::size_t>(note);
            if (ch >= 1 && ch <= 16) {
                const auto channelIndex = static_cast<std::size_t>(ch - 1);
                channelLastNote_[channelIndex] = { note, directMpe };
                if (directMpe) {
                    heldMpeNotes_[channelIndex][noteIndex] = true;
                    sustainedMpeNotes_[channelIndex][noteIndex] = false;
                }
            }
            if (!directMpe) sustainedNotes_[noteIndex] = false;
            return;
        }

        if (msg.isNoteOff()) {
            handleNoteOff(ch, msg.getNoteNumber() & 0x7F, store, engine);
            return;
        }

        if (msg.isAllSoundOff()) {
            reset(engine);
            return;
        }

        if (msg.isAllNotesOff()) {
            sustainDown_ = false;
            sustainedNotes_.fill(false);
            heldMpeNotes_.fill({});
            sustainedMpeNotes_.fill({});
            engine.allMpeNotesOff();
            for (int n = 0; n < 128; ++n) engine.noteOff(n, store);
            return;
        }
        if (msg.isController()) {
            const int cc = msg.getControllerNumber();
            const int val = msg.getControllerValue();
            const float norm = static_cast<float>(val) / 127.0f;

            // Suivi RPN (détection automatique MPE Configuration Message RPN 0x0006)
            if (ch >= 1 && ch <= 16) {
                const auto cIdx = static_cast<std::size_t>(ch - 1);
                if (cc == 101) { rpnMsb_[cIdx] = static_cast<std::uint8_t>(val); return; }
                if (cc == 100) { rpnLsb_[cIdx] = static_cast<std::uint8_t>(val); return; }
                if (cc == 6 && rpnMsb_[cIdx] == 0 && rpnLsb_[cIdx] == 6) {
                    setMpeEnabled(val > 0 && isMpeAvailable(store));
                    return;
                }
            }

            if (cc == 74 && mpeEnabled) {
                if (ch >= 2 && ch <= 16) {
                    const auto& last = channelLastNote_[static_cast<std::size_t>(ch - 1)];
                    if (last.note >= 0) engine.setPolyAftertouch(last.note, norm, last.directMpe ? ch : 0);
                }
                return;
            }

            // MIDI Learn / Mapping CC multi-canal (Ch 1/CC 20 != Ch 2/CC 20)
            if (const auto targetParam = ccMap.processIncomingCc(ch, cc); targetParam.has_value()) {
                store.setNormalizedValue(*targetParam, norm);
                return;
            }

            // Contrôleurs standard
            if (cc == 1) {
                engine.setModWheel(norm);
            } else if (cc == 64) {
                handleSustainPedal(val >= 64, store, engine);
            }
            return;
        }

        if (msg.isPitchWheel()) {
            const float bipolar = (static_cast<float>(msg.getPitchWheelValue()) - 8192.0f) / 8192.0f;
            if (mpeEnabled && ch >= 2 && ch <= 16) {
                const auto& last = channelLastNote_[static_cast<std::size_t>(ch - 1)];
                if (last.note >= 0) engine.setPerNotePitchBend(last.note, bipolar * 48.0f, last.directMpe ? ch : 0);
            } else {
                engine.setPitchWheel(bipolar);
            }
            return;
        }

        if (msg.isChannelPressure()) {
            const float norm = static_cast<float>(msg.getChannelPressureValue()) / 127.0f;
            if (mpeEnabled && ch >= 2 && ch <= 16) {
                const auto& last = channelLastNote_[static_cast<std::size_t>(ch - 1)];
                if (last.note >= 0) engine.setPolyAftertouch(last.note, norm, last.directMpe ? ch : 0);
            } else {
                engine.setChannelAftertouch(norm);
            }
            return;
        }

        if (msg.isAftertouch()) {
            const int note = msg.getNoteNumber() & 0x7F;
            const float pressure = static_cast<float>(msg.getAfterTouchValue()) / 127.0f;
            engine.setPolyAftertouch(note, pressure);
            if (mpeEnabled && ch >= 1 && ch <= 16) engine.setPolyAftertouch(note, pressure, ch);
        }
    }

private:
    struct ChannelNote {
        int note{ -1 };
        bool directMpe{ false };
    };

    void handleNoteOff(int ch,
                       int note,
                       const params::ParameterStore& store,
                       audio::AudioEngine& engine) noexcept {
        const auto noteIndex = static_cast<std::size_t>(note);
        if (ch >= 1 && ch <= 16) {
            const auto channelIndex = static_cast<std::size_t>(ch - 1);
            if (heldMpeNotes_[channelIndex][noteIndex]) {
                heldMpeNotes_[channelIndex][noteIndex] = false;
                if (sustainDown_) sustainedMpeNotes_[channelIndex][noteIndex] = true;
                else engine.noteOffMpe(note, ch);
                return;
            }
        }
        if (sustainDown_) {
            sustainedNotes_[noteIndex] = true;
        } else {
            engine.noteOff(note, store);
        }
    }

    void handleSustainPedal(bool down,
                            const params::ParameterStore& store,
                            audio::AudioEngine& engine) noexcept {
        if (sustainDown_ && !down) {
            for (int n = 0; n < 128; ++n) {
                if (sustainedNotes_[static_cast<std::size_t>(n)]) {
                    sustainedNotes_[static_cast<std::size_t>(n)] = false;
                    engine.noteOff(n, store);
                }
            }
            for (std::size_t channel = 0; channel < sustainedMpeNotes_.size(); ++channel) {
                auto& notes = sustainedMpeNotes_[channel];
                if (notes.none()) continue;
                for (std::size_t note = 0; note < notes.size(); ++note) {
                    if (notes[note]) engine.noteOffMpe(static_cast<int>(note), static_cast<int>(channel) + 1);
                }
                notes.reset();
            }
        }
        sustainDown_ = down;
    }

    bool sustainDown_{ false };
    std::atomic<bool> mpeEnabled_{ false };
    std::array<bool, 128> sustainedNotes_{};
    std::array<std::bitset<128>, 16> heldMpeNotes_{};
    std::array<std::bitset<128>, 16> sustainedMpeNotes_{};
    std::array<ChannelNote, 16> channelLastNote_{};
    std::array<std::uint8_t, 16> rpnMsb_{};
    std::array<std::uint8_t, 16> rpnLsb_{};
};

} // namespace shield::midi
