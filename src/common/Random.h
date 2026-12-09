#pragma once

#include "common/Types.h"
#include <array>
#include <bit>
#include <cstdint>

namespace shield {

// PRNG déterministe ultra-léger (Xoshiro128+)
// Aucun état global, déterministe par voix ou par instance de générateur.
class DeterministicRandom {
public:
    explicit constexpr DeterministicRandom(std::uint64_t seed = 0x5EED123456789ABCULL) noexcept {
        setSeed(seed);
    }

    // Initialise l'état interne via SplitMix64 pour garantir une bonne distribution même sur une seed simple (ex: index de voix 0..15)
    constexpr void setSeed(std::uint64_t seed) noexcept {
        auto nextSplitMix = [&seed]() constexpr noexcept -> std::uint64_t {
            std::uint64_t z = (seed += 0x9E3779B97F4A7C15ULL);
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
            return z ^ (z >> 31);
        };

        const std::uint64_t s0 = nextSplitMix();
        const std::uint64_t s1 = nextSplitMix();

        state_[0] = static_cast<std::uint32_t>(s0);
        state_[1] = static_cast<std::uint32_t>(s0 >> 32);
        state_[2] = static_cast<std::uint32_t>(s1);
        state_[3] = static_cast<std::uint32_t>(s1 >> 32);
    }

    // Entier 32 bits uniforme
    constexpr std::uint32_t nextUInt32() noexcept {
        const std::uint32_t result = state_[0] + state_[3];
        const std::uint32_t t = state_[1] << 9;

        state_[2] ^= state_[0];
        state_[3] ^= state_[1];
        state_[1] ^= state_[2];
        state_[0] ^= state_[3];

        state_[2] ^= t;
        state_[3] = std::rotl(state_[3], 11);

        return result;
    }

    // Flottant uniforme dans [0.0, 1.0[
    constexpr Sample nextUnipolar() noexcept {
        // Utilise les 24 bits supérieurs pour une conversion exacte et rapide en float
        constexpr Sample scale = static_cast<Sample>(1.0 / 16777216.0); // 2^-24
        return static_cast<Sample>(nextUInt32() >> 8) * scale;
    }

    // Flottant uniforme dans [-1.0, 1.0[
    constexpr Sample nextBipolar() noexcept {
        return nextUnipolar() * static_cast<Sample>(2.0) - static_cast<Sample>(1.0);
    }

private:
    std::array<std::uint32_t, 4> state_{};
};

} // namespace shield
