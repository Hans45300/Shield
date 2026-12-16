#pragma once

#include "common/Types.h"
#include <cstdint>

namespace shield::dsp {

enum class FilterType : std::uint8_t {
    SvfMorph = 0,  // ZDF SVF Morphing continu LP -> BP -> HP
    SvfNotch,      // ZDF SVF Notch
    Ladder,        // ZDF Transistor Ladder (12 / 18 / 24 / 36 dB)
    Diode,         // ZDF Diode Ladder Acid (303 / EMS)
    SteinerParker, // ZDF Steiner-Parker Sallen-Key (Brute, LP -> BP -> HP)
    Comb,          // Filtre en Peigne (Karplus / Flanger métallique)
    Count
};

enum class FilterSlope : std::uint8_t {
    Slope12dB = 0, // 2 pôles (12 dB/oct)
    Slope18dB,     // 3 pôles (18 dB/oct)
    Slope24dB,     // 4 pôles (24 dB/oct)
    Slope36dB,     // 6 pôles (36 dB/oct)
    Count
};

} // namespace shield::dsp
