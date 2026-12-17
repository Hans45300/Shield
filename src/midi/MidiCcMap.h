#pragma once

#include "parameters/ParameterIds.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <optional>
#include <vector>

namespace shield::midi {

struct MidiCcBinding {
    std::uint8_t channel{ 1 };  // 1 .. 16
    std::uint8_t ccNumber{ 0 }; // 0 .. 127
    params::ParamId paramId{};
};

// Table lock-free O(1) indexée par (canal 0..15, CC 0..127) -> ParamId
class MidiCcMap {
public:
    static constexpr std::size_t kNumChannels = 16;
    static constexpr std::size_t kNumCcs      = 128;
    static constexpr std::size_t kTableSize   = kNumChannels * kNumCcs;
    static constexpr std::uint16_t kUnassigned = 0xFFFFu;

    MidiCcMap() noexcept { clearAll(); }

    void clearAll() noexcept {
        cancelLearn();
        for (auto& cell : table_) {
            cell.store(kUnassigned, std::memory_order_relaxed);
        }
    }

    // --- MIDI Learn (Thread UI <-> Thread Audio lock-free) ---
    void startLearn(params::ParamId targetParam) noexcept {
        learningParam_.store(static_cast<std::uint16_t>(targetParam), std::memory_order_release);
    }

    void cancelLearn() noexcept {
        learningParam_.store(kUnassigned, std::memory_order_release);
    }

    std::optional<params::ParamId> learningParam() const noexcept {
        const auto raw = learningParam_.load(std::memory_order_acquire);
        if (raw == kUnassigned || raw >= params::kNumParameters) return std::nullopt;
        return static_cast<params::ParamId>(raw);
    }

    // --- Assignation / Suppression ---
    void assign(int channel1To16, int ccNumber, params::ParamId paramId) noexcept {
        if (channel1To16 < 1 || channel1To16 > 16 || ccNumber < 0 || ccNumber > 127) return;
        const std::size_t idx = static_cast<std::size_t>(channel1To16 - 1) * kNumCcs + static_cast<std::size_t>(ccNumber);
        table_[idx].store(static_cast<std::uint16_t>(paramId), std::memory_order_release);
    }

    void clearParam(params::ParamId paramId) noexcept {
        const auto target = static_cast<std::uint16_t>(paramId);
        for (auto& cell : table_) {
            std::uint16_t expected = target;
            cell.compare_exchange_strong(expected, kUnassigned, std::memory_order_acq_rel);
        }
    }
    // Appelé sur le thread audio : gère le MIDI Learn et renvoie le ParamId cible s'il existe
    std::optional<params::ParamId> processIncomingCc(int channel1To16, int ccNumber) noexcept {
        if (channel1To16 < 1 || channel1To16 > 16 || ccNumber < 0 || ccNumber > 127) return std::nullopt;
        const std::size_t idx = static_cast<std::size_t>(channel1To16 - 1) * kNumCcs + static_cast<std::size_t>(ccNumber);

        // 1. Si MIDI Learn est armé, capture (channel, cc) de façon atomique
        std::uint16_t learnTarget = learningParam_.load(std::memory_order_acquire);
        if (learnTarget != kUnassigned && learnTarget < params::kNumParameters) {
            if (learningParam_.compare_exchange_strong(learnTarget, kUnassigned, std::memory_order_acq_rel)) {
                table_[idx].store(learnTarget, std::memory_order_release);
                revision_.fetch_add(1, std::memory_order_release);
                return static_cast<params::ParamId>(learnTarget);
            }
        }

        // 2. Lecture O(1) directe du paramètre associé à (channel, cc)
        const std::uint16_t mapped = table_[idx].load(std::memory_order_acquire);
        if (mapped == kUnassigned || mapped >= params::kNumParameters) return std::nullopt;
        revision_.fetch_add(1, std::memory_order_release);
        return static_cast<params::ParamId>(mapped);
    }

    // Recherche pour l'affichage UI ("Clear MIDI (Ch 1 / CC 20)")
    std::optional<MidiCcBinding> findBindingForParam(params::ParamId paramId) const noexcept {
        const auto target = static_cast<std::uint16_t>(paramId);
        for (std::size_t i = 0; i < kTableSize; ++i) {
            if (table_[i].load(std::memory_order_acquire) == target) {
                return MidiCcBinding{
                    .channel  = static_cast<std::uint8_t>((i / kNumCcs) + 1),
                    .ccNumber = static_cast<std::uint8_t>(i % kNumCcs),
                    .paramId  = paramId
                };
            }
        }
        return std::nullopt;
    }

    std::uint32_t revision() const noexcept {
        return revision_.load(std::memory_order_acquire);
    }

    std::vector<MidiCcBinding> exportAllBindings() const {
        std::vector<MidiCcBinding> result;
        for (std::size_t i = 0; i < kTableSize; ++i) {
            const std::uint16_t raw = table_[i].load(std::memory_order_acquire);
            if (raw != kUnassigned && raw < params::kNumParameters) {
                result.push_back(MidiCcBinding{
                    .channel  = static_cast<std::uint8_t>((i / kNumCcs) + 1),
                    .ccNumber = static_cast<std::uint8_t>(i % kNumCcs),
                    .paramId  = static_cast<params::ParamId>(raw)
                });
            }
        }
        return result;
    }

private:
    std::array<std::atomic<std::uint16_t>, kTableSize> table_{};
    std::atomic<std::uint16_t> learningParam_{ kUnassigned };
    std::atomic<std::uint32_t> revision_{ 0 };
};

} // namespace shield::midi
