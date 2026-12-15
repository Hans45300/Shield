#pragma once

#include "common/Types.h"
#include "parameters/ParameterIds.h"
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace shield::mod {

inline constexpr std::size_t kMaxModulationSlots = 256;
inline constexpr std::size_t kNumEnvelopes       = 6;
inline constexpr std::size_t kNumMonoLfos        = 6;
inline constexpr std::size_t kNumPolyLfos        = 2;
inline constexpr std::size_t kTotalLfos          = kNumMonoLfos + kNumPolyLfos; // 8

enum class ModSource : std::uint8_t {
    None = 0,
    Env1,
    Env2,
    Env3,
    Env4,
    Env5,
    Env6,
    Lfo1,
    Lfo2,
    Lfo3,
    Lfo4,
    Lfo5,
    Lfo6,
    PolyLfo1,
    PolyLfo2,
    Velocity,
    ModWheel,
    PitchWheel,
    ChannelAftertouch,
    PolyAftertouch,
    Note,
    Count
};

constexpr bool isEnvSource(ModSource src) noexcept {
    const auto v = static_cast<std::uint8_t>(src);
    return v >= static_cast<std::uint8_t>(ModSource::Env1)
        && v <= static_cast<std::uint8_t>(ModSource::Env6);
}

constexpr std::size_t envIndexFromSource(ModSource src) noexcept {
    return static_cast<std::size_t>(src) - static_cast<std::size_t>(ModSource::Env1);
}

constexpr ModSource envSourceFromIndex(std::size_t idx) noexcept {
    return (idx < kNumEnvelopes)
        ? static_cast<ModSource>(static_cast<std::uint8_t>(ModSource::Env1) + static_cast<std::uint8_t>(idx))
        : ModSource::None;
}

constexpr bool isLfoSource(ModSource src) noexcept {
    const auto v = static_cast<std::uint8_t>(src);
    return v >= static_cast<std::uint8_t>(ModSource::Lfo1)
        && v <= static_cast<std::uint8_t>(ModSource::PolyLfo2);
}

constexpr std::size_t lfoIndexFromSource(ModSource src) noexcept {
    return static_cast<std::size_t>(src) - static_cast<std::size_t>(ModSource::Lfo1);
}

constexpr ModSource lfoSourceFromIndex(std::size_t idx) noexcept {
    return (idx < kTotalLfos)
        ? static_cast<ModSource>(static_cast<std::uint8_t>(ModSource::Lfo1) + static_cast<std::uint8_t>(idx))
        : ModSource::None;
}

struct ModSlotState {
    ModSource source{ ModSource::None };
    params::ParamId destination{ params::ParamId::Filter1Cutoff };
    Sample depth{ static_cast<Sample>(0.0) }; // [-1.0, +1.0]
    bool enabled{ false };
};

// Stockage lock-free partagé entre UI/Presets et AudioEngine (256 connexions)
class ModulationRoutingTable {
public:
    ModulationRoutingTable() noexcept = default;

    bool isSourceActive(ModSource src) const noexcept {
        const std::size_t limit = highWaterMark();
        for (std::size_t s = 0; s < limit; ++s) {
            const ModSlotState slot = getSlot(s);
            if (slot.enabled && slot.source == src && std::abs(slot.depth) > static_cast<Sample>(1e-5)) {
                return true;
            }
        }
        return false;
    }

    void setSlot(std::size_t index, const ModSlotState& state) noexcept {
        if (index >= kMaxModulationSlots) {
            return;
        }
        auto& s = slots_[index];
        s.source.store(static_cast<std::uint8_t>(state.source), std::memory_order_relaxed);
        s.destination.store(static_cast<std::uint16_t>(state.destination), std::memory_order_relaxed);
        s.depth.store(state.depth, std::memory_order_relaxed);
        s.enabled.store(state.enabled, std::memory_order_release);

        if (state.enabled && state.source != ModSource::None) {
            const std::size_t currentMax = activeHighWaterMark_.load(std::memory_order_relaxed);
            if (index + 1 > currentMax) {
                activeHighWaterMark_.store(index + 1, std::memory_order_release);
            }
        }
    }

    ModSlotState getSlot(std::size_t index) const noexcept {
        if (index >= kMaxModulationSlots) {
            return {};
        }
        const auto& s = slots_[index];
        ModSlotState out{};
        out.enabled = s.enabled.load(std::memory_order_acquire);
        out.source = static_cast<ModSource>(s.source.load(std::memory_order_relaxed));
        out.destination = static_cast<params::ParamId>(s.destination.load(std::memory_order_relaxed));
        out.depth = s.depth.load(std::memory_order_relaxed);
        return out;
    }

    // Borne haute des slots utilisés pour éviter de parcourir les slots vierges en fin de table
    std::size_t highWaterMark() const noexcept {
        return activeHighWaterMark_.load(std::memory_order_acquire);
    }

    template <std::size_t N>
    bool isAnyTargetModulated(const std::array<params::ParamId, N>& targets) const noexcept {
        const std::size_t limit = highWaterMark();
        for (std::size_t s = 0; s < limit; ++s) {
            const ModSlotState slot = getSlot(s);
            if (!slot.enabled || slot.source == ModSource::None) {
                continue;
            }
            for (const auto target : targets) {
                if (slot.destination == target) {
                    return true;
                }
            }
        }
        return false;
    }

    void clearAll() noexcept {
        for (std::size_t i = 0; i < kMaxModulationSlots; ++i) {
            setSlot(i, ModSlotState{});
        }
        activeHighWaterMark_.store(0, std::memory_order_release);
    }

private:
    struct AtomicSlot {
        std::atomic<std::uint8_t> source{ 0 };
        std::atomic<std::uint16_t> destination{ 0 };
        std::atomic<Sample> depth{ static_cast<Sample>(0.0) };
        std::atomic<bool> enabled{ false };
    };

    std::array<AtomicSlot, kMaxModulationSlots> slots_{};
    std::atomic<std::size_t> activeHighWaterMark_{ 0 };
};

} // namespace shield::mod
