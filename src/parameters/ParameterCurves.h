#pragma once

#include <algorithm>
#include <cmath>
#include <concepts>

namespace shield::params::curves {

inline constexpr double kGainFloorDb = -60.0;

// The floor represents silence on the control, not a lower bound on DSP gain.
template <std::floating_point T>
[[nodiscard]] inline T gainToDb(T gain) noexcept {
    constexpr T floorDb = static_cast<T>(kGainFloorDb);
    if (!std::isfinite(gain) || gain <= T{0}) {
        return floorDb;
    }
    return std::max(floorDb, T{20} * std::log10(gain));
}

template <std::floating_point T>
[[nodiscard]] inline T dbToGain(T db) noexcept {
    return std::isfinite(db) && db > static_cast<T>(kGainFloorDb)
        ? std::pow(T{10}, db / T{20}) : T{0};
}

template <std::floating_point T>
[[nodiscard]] inline T gainToNorm(T maxGain, T gain) noexcept {
    constexpr T floorDb = static_cast<T>(kGainFloorDb);
    const T span = gainToDb(maxGain) - floorDb;
    if (span <= T{0}) {
        return T{0};
    }
    return std::clamp((gainToDb(gain) - floorDb) / span, T{0}, T{1});
}

template <std::floating_point T>
[[nodiscard]] inline T normToGain(T maxGain, T norm) noexcept {
    constexpr T floorDb = static_cast<T>(kGainFloorDb);
    const T maxDb = gainToDb(maxGain);
    if (!std::isfinite(norm) || norm <= T{0} || maxDb <= floorDb) {
        return T{0};
    }
    if (norm >= T{1}) {
        return maxGain;
    }
    return std::min(maxGain, dbToGain(floorDb + norm * (maxDb - floorDb)));
}

} // namespace shield::params::curves
