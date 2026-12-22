#pragma once

#include "parameters/ParameterCurves.h"
#include <charconv>
#include <juce_core/juce_core.h>
#include <optional>

namespace shield::params::curves {

template <std::floating_point T>
[[nodiscard]] inline juce::NormalisableRange<T> makeGainDbRange(T maxGain) {
    return {
        T{0}, maxGain,
        [](T, T end, T norm) { return normToGain(end, norm); },
        [](T, T end, T gain) { return gainToNorm(end, gain); }
    };
}

[[nodiscard]] inline juce::String formatGainDb(float gain, int decimals = 1) {
    const float db = gainToDb(gain);
    return db <= kGainFloorDb ? juce::String("-inf") : juce::String(db, decimals);
}

[[nodiscard]] inline std::optional<float> parseGainDb(const juce::String& text, float maxGain) {
    auto number = text.trim();
    if (number.endsWithIgnoreCase("dB")) {
        number = number.dropLastCharacters(2).trimEnd();
    }
    if (number.equalsIgnoreCase("-inf")) {
        return 0.0f;
    }

    // String::getFloatValue would turn invalid text into 0 dB (unity gain).
    const char* begin = number.toRawUTF8();
    const char* end = begin + number.getNumBytesAsUTF8();
    if (number.startsWithChar('+')) {
        ++begin;
        if (begin == end || *begin == '-') {
            return std::nullopt;
        }
    }
    float db{};
    const auto result = std::from_chars(begin, end, db);
    if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(db)) {
        return std::nullopt;
    }
    return db >= gainToDb(maxGain) ? maxGain : dbToGain(db);
}

} // namespace shield::params::curves
