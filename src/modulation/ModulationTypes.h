#pragma once

#include "common/Types.h"
#include "parameters/ParameterIds.h"
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace shield::mod {

inline constexpr std::size_t kMaxModulationSlots = 16;

enum class ModSource : std::uint8_t {
    None = 0,
    Env1,
    Lfo1,
    Velocity,
    ModWheel,
    Count
};

// Représentation POD d'une connexion (utilisée pour les snapshots, presets et tests)
struct ModSlotState {
    ModSource source{ ModSource::None };
    params::ParamId destination{ params::ParamId::Filter1Cutoff };
    Sample depth{ static_cast<Sample>(0.0) }; // [-1.0, +1.0] proportionnel à la plage du paramètre cible
    bool enabled{ false };
};

// Stockage lock-free partagé entre UI/Presets et AudioEngine
class ModulationRoutingTable {
public:
    ModulationRoutingTable() noexcept = default;

    void setSlot(std::size_t index, const ModSlotState& state) noexcept {
        if (index >= kMaxModulationSlots) {
            return;
        }
        auto& s = slots_[index];
        s.source.store(static_cast<std::uint8_t>(state.source), std::memory_order_relaxed);
        s.destination.store(static_cast<std::uint16_t>(state.destination), std::memory_order_relaxed);
        s.depth.store(state.depth, std::memory_order_relaxed);
        s.enabled.store(state.enabled, std::memory_order_release);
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

    void clearAll() noexcept {
        for (std::size_t i = 0; i < kMaxModulationSlots; ++i) {
            setSlot(i, ModSlotState{});
        }
    }

private:
    struct AtomicSlot {
        std::atomic<std::uint8_t> source{ 0 };
        std::atomic<std::uint16_t> destination{ 0 };
        std::atomic<Sample> depth{ static_cast<Sample>(0.0) };
        std::atomic<bool> enabled{ false };
    };

    std::array<AtomicSlot, kMaxModulationSlots> slots_{};
};

} // namespace shield::mod
