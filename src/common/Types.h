#pragma once

#include <cstddef>
#include <cstdint>

namespace shield {

// Type audio principal (modifiable vers double à l'avenir)
using Sample = float;

// Constantes globales du moteur
inline constexpr std::size_t kMaxPolyphony = 16;
inline constexpr std::size_t kMaxBlockSize = 2048;

} // namespace shield
