#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace shield {

// Triple Buffer Lock-Free (Single-Producer / Single-Consumer)
// Idéal pour publier des Snapshots du thread audio vers le thread UI sans allocation ni mutex.
template <typename SnapshotType>
class TripleBuffer {
public:
    TripleBuffer() noexcept = default;

    // --- API Thread Producteur (Audio Thread) ---

    // Retourne une référence vers le buffer de travail exclusif du thread audio
    SnapshotType& writeBuffer() noexcept {
        return buffers_[writeIndex_];
    }

    // Publie le buffer écrit de manière atomique et récupère un nouveau buffer libre
    void publish() noexcept {
        // Bit 2 (0x4) = indicateur "nouvelle donnée disponible"
        const std::uint8_t newState = static_cast<std::uint8_t>(writeIndex_ | kDirtyFlag);
        const std::uint8_t prevState = sharedState_.exchange(newState, std::memory_order_acq_rel);
        writeIndex_ = static_cast<std::uint8_t>(prevState & kIndexMask);
    }

    // --- API Thread Consommateur (UI Thread) ---

    // Vérifie si un nouveau snapshot a été publié depuis la dernière lecture
    bool hasNewData() const noexcept {
        return (sharedState_.load(std::memory_order_acquire) & kDirtyFlag) != 0;
    }

    // Récupère le dernier snapshot publié s'il existe. Retourne true si une mise à jour a eu lieu.
    bool consume() noexcept {
        const std::uint8_t currentState = sharedState_.load(std::memory_order_acquire);
        if ((currentState & kDirtyFlag) == 0) {
            return false; // Rien de nouveau depuis le dernier rafraîchissement UI
        }

        // Échange le buffer de lecture courant avec le buffer fraîchement publié (et efface le flag dirty)
        const std::uint8_t prevState = sharedState_.exchange(readIndex_, std::memory_order_acq_rel);
        readIndex_ = static_cast<std::uint8_t>(prevState & kIndexMask);
        return true;
    }

    // Accès en lecture seule au dernier snapshot consommé par l'UI
    const SnapshotType& readBuffer() const noexcept {
        return buffers_[readIndex_];
    }

private:
    static constexpr std::uint8_t kIndexMask = 0x03;
    static constexpr std::uint8_t kDirtyFlag = 0x04;

    // Alignement sur cache line (64 octets) pour éviter le false sharing entre cœurs CPU
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324) // Padding intentionnel pour l'isolation des cache lines (64 octets)
#endif

    alignas(64) std::array<SnapshotType, 3> buffers_{};
    alignas(64) std::atomic<std::uint8_t> sharedState_{ 1 };
    alignas(64) std::uint8_t writeIndex_{ 0 };
    alignas(64) std::uint8_t readIndex_{ 2 };

#if defined(_MSC_VER)
#pragma warning(pop)
#endif
};

} // namespace shield
