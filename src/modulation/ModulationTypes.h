#pragma once

#include "common/Types.h"
#include "parameters/ParameterIds.h"
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <thread>

namespace shield::mod {

inline constexpr std::size_t kMaxModulationSlots = 256;
inline constexpr std::size_t kNumEnvelopes       = 6;
inline constexpr std::size_t kNumMonoLfos        = 6;
inline constexpr std::size_t kNumPolyLfos        = 2;
inline constexpr std::size_t kTotalLfos          = kNumMonoLfos + kNumPolyLfos; // 8
inline constexpr Sample kFilterEnvelopeOctaves   = static_cast<Sample>(5.5);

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
    Macro1,
    Macro2,
    Macro3,
    Macro4,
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

inline constexpr std::size_t kNumMacros = 4;

constexpr bool isMacroSource(ModSource src) noexcept {
    const auto v = static_cast<std::uint8_t>(src);
    return v >= static_cast<std::uint8_t>(ModSource::Macro1)
        && v <= static_cast<std::uint8_t>(ModSource::Macro4);
}

constexpr std::size_t macroIndexFromSource(ModSource src) noexcept {
    return static_cast<std::size_t>(src) - static_cast<std::uint8_t>(ModSource::Macro1);
}

constexpr ModSource macroSourceFromIndex(std::size_t idx) noexcept {
    return (idx < kNumMacros)
        ? static_cast<ModSource>(static_cast<std::uint8_t>(ModSource::Macro1) + static_cast<std::uint8_t>(idx))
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
    using SlotArray = std::array<ModSlotState, kMaxModulationSlots>;
    using ReadToken = std::uint8_t;

    static_assert(std::atomic<ReadToken>::is_always_lock_free);
    static_assert(std::atomic<std::uint32_t>::is_always_lock_free);
    static_assert(std::atomic<std::size_t>::is_always_lock_free);
    static_assert(std::atomic<Sample>::is_always_lock_free);
    static_assert(std::atomic<bool>::is_always_lock_free);

    class ReadScope {
    public:
        explicit ReadScope(const ModulationRoutingTable& table) noexcept
            : table_(table),
              token_(table_.acquireReadToken()) {
        }

        ~ReadScope() noexcept {
            table_.releaseReadToken(token_);
        }

        ReadScope(const ReadScope&) = delete;
        ReadScope& operator=(const ReadScope&) = delete;

        ReadToken token() const noexcept { return token_; }

    private:
        const ModulationRoutingTable& table_;
        ReadToken token_;
    };

    ModulationRoutingTable() noexcept = default;

    bool isSourceActive(ModSource src) const noexcept {
        const ReadScope read(*this);
        return isSourceActive(src, read.token());
    }

    bool isSourceActive(ModSource src, ReadToken token) const noexcept {
        const std::size_t limit = highWaterMark(token);
        for (std::size_t s = 0; s < limit; ++s) {
            const ModSlotState slot = getSlot(s, token);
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
        const ReadToken bank =
            activeBank_.load(std::memory_order_acquire);
        auto& s = slots_[bank][index];
        s.source.store(static_cast<std::uint8_t>(state.source), std::memory_order_relaxed);
        s.destination.store(static_cast<std::uint16_t>(state.destination), std::memory_order_relaxed);
        s.depth.store(state.depth, std::memory_order_relaxed);
        s.enabled.store(state.enabled, std::memory_order_release);

        if (state.enabled && state.source != ModSource::None) {
            const std::size_t currentMax =
                activeHighWaterMark_[bank].load(std::memory_order_relaxed);
            if (index + 1 > currentMax) {
                activeHighWaterMark_[bank].store(
                    index + 1, std::memory_order_release);
            }
        }
    }

    ModSlotState getSlot(std::size_t index, ReadToken token) const noexcept {
        if (index >= kMaxModulationSlots) {
            return {};
        }
        const auto& s = slots_[token][index];
        ModSlotState out{};
        out.enabled = s.enabled.load(std::memory_order_acquire);
        out.source = static_cast<ModSource>(s.source.load(std::memory_order_relaxed));
        out.destination = static_cast<params::ParamId>(s.destination.load(std::memory_order_relaxed));
        out.depth = s.depth.load(std::memory_order_relaxed);
        return out;
    }

    ModSlotState getSlot(std::size_t index) const noexcept {
        const ReadScope read(*this);
        return getSlot(index, read.token());
    }

    // Borne haute des slots utilisés pour éviter de parcourir les slots vierges en fin de table
    std::size_t highWaterMark(ReadToken token) const noexcept {
        return activeHighWaterMark_[token].load(std::memory_order_acquire);
    }

    std::size_t highWaterMark() const noexcept {
        const ReadScope read(*this);
        return highWaterMark(read.token());
    }

    template <std::size_t N>
    bool isAnyTargetModulated(const std::array<params::ParamId, N>& targets) const noexcept {
        const ReadScope read(*this);
        return isAnyTargetModulated(targets, read.token());
    }

    template <std::size_t N>
    bool isAnyTargetModulated(
        const std::array<params::ParamId, N>& targets,
        ReadToken token) const noexcept {
        const std::size_t limit = highWaterMark(token);
        for (std::size_t s = 0; s < limit; ++s) {
            const ModSlotState slot = getSlot(s, token);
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
        SlotArray empty{};
        commitSlots(empty);
    }

    void commitSlots(const SlotArray& slots) noexcept {
        const ReadToken current =
            activeBank_.load(std::memory_order_acquire);
        const ReadToken next = static_cast<ReadToken>(1 - current);

        while (activeReaders_[next].load(std::memory_order_acquire) != 0) {
            std::this_thread::yield();
        }

        std::size_t nextHighWaterMark = 0;
        for (std::size_t i = 0; i < kMaxModulationSlots; ++i) {
            auto& dst = slots_[next][i];
            const auto& src = slots[i];
            dst.source.store(
                static_cast<std::uint8_t>(src.source),
                std::memory_order_relaxed);
            dst.destination.store(
                static_cast<std::uint16_t>(src.destination),
                std::memory_order_relaxed);
            dst.depth.store(src.depth, std::memory_order_relaxed);
            dst.enabled.store(src.enabled, std::memory_order_relaxed);

            if (src.enabled && src.source != ModSource::None) {
                nextHighWaterMark = i + 1;
            }
        }

        activeHighWaterMark_[next].store(
            nextHighWaterMark, std::memory_order_release);
        activeBank_.store(next, std::memory_order_release);
    }

private:
    struct AtomicSlot {
        std::atomic<std::uint8_t> source{ 0 };
        std::atomic<std::uint16_t> destination{ 0 };
        std::atomic<Sample> depth{ static_cast<Sample>(0.0) };
        std::atomic<bool> enabled{ false };
    };

    ReadToken acquireReadToken() const noexcept {
        for (;;) {
            const ReadToken token =
                activeBank_.load(std::memory_order_acquire);
            activeReaders_[token].fetch_add(1, std::memory_order_acquire);
            if (token == activeBank_.load(std::memory_order_acquire)) {
                return token;
            }
            activeReaders_[token].fetch_sub(1, std::memory_order_release);
        }
    }

    void releaseReadToken(ReadToken token) const noexcept {
        activeReaders_[token].fetch_sub(1, std::memory_order_release);
    }

    std::array<std::array<AtomicSlot, kMaxModulationSlots>, 2> slots_{};
    std::array<std::atomic<std::size_t>, 2> activeHighWaterMark_{};
    mutable std::array<std::atomic<std::uint32_t>, 2> activeReaders_{};
    std::atomic<ReadToken> activeBank_{ 0 };
};

} // namespace shield::mod
