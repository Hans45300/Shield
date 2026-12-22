#pragma once

#include <catch2/catch_test_macros.hpp>

#include "common/Types.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <span>
#include <sstream>
#include <string_view>

namespace shield::tests::ladder {

inline constexpr std::size_t kRate = 48000;
inline constexpr std::size_t kWindow = kRate / 20;

inline double rms(std::span<const Sample> samples, double offset = 0.0) {
    double energy = 0.0;
    for (const double x : samples) {
        energy += (x - offset) * (x - offset);
    }
    return std::sqrt(energy / static_cast<double>(samples.size()));
}

// Offline only. Times are relative to the start of uninterrupted input silence.
inline void report(std::string_view label, std::span<const Sample> output,
                   std::size_t silenceStart) {
    INFO(label);
    REQUIRE(silenceStart > 0);
    REQUIRE(output.size() >= silenceStart + 3 * kRate);
    output = output.first(silenceStart + 3 * kRate);
    Sample peak = 0.0f;
    std::size_t peakIndex = 0;
    for (std::size_t i = 0; i < output.size(); ++i) {
        if (!std::isfinite(output[i])) {
            FAIL("Non-finite Ladder output at sample " << i);
        }
        if (std::abs(output[i]) > peak) {
            peak = std::abs(output[i]);
            peakIndex = i;
        }
    }

    const auto before = output.first(silenceStart).last(std::min(silenceStart, kWindow));
    const auto tail = output.subspan(silenceStart);
    const auto late = tail.last(kWindow);
    double mean = 0.0;
    std::size_t crossings = 0;
    for (std::size_t i = 0; i < late.size(); ++i) {
        mean += late[i];
        if (i > 0 && (late[i] < 0.0f) != (late[i - 1] < 0.0f)) {
            ++crossings;
        }
    }
    mean /= static_cast<double>(late.size());
    const double peakMs = (static_cast<double>(peakIndex) - static_cast<double>(silenceStart))
                        * 1000.0 / kRate;
    std::ostringstream line;
    line << "[ladder] " << label << " peak=" << peak << " peak_ms=" << peakMs
         << " rms_pre=" << rms(before) << " rms_0_50=" << rms(tail.first(kWindow))
         << " rms_200_250=" << rms(tail.subspan(4 * kWindow, kWindow))
         << " rms_450_500=" << rms(tail.subspan(9 * kWindow, kWindow))
         << " rms_2950_3000=" << rms(late)
         << " late_dc=" << mean << " late_ac_rms=" << rms(late, mean)
         << " late_zero_crossings=" << crossings;
    std::cout << line.str() << '\n';
    REQUIRE(peak > 0.0f);
    REQUIRE(peak < 100.0f);
}

} // namespace shield::tests::ladder
