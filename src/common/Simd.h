#pragma once

#include "common/Types.h"
#include <xsimd/xsimd.hpp>
#include <cstddef>
#include <type_traits>

namespace shield::simd {

// Architecture SIMD sélectionnée automatiquement par le compilateur (SSE2, AVX2, NEON...)
using Arch = xsimd::default_arch;

// Registre vectoriel générique
template <typename T = Sample>
using Batch = xsimd::batch<T, Arch>;

// Registre booléen (masque de comparaison vectorielle)
template <typename T = Sample>
using Mask = typename Batch<T>::batch_bool_type;

// Nombre d'éléments par registre (4 sur SSE2/NEON, 8 sur AVX2)
inline constexpr std::size_t kWidth = Batch<Sample>::size;

// Alignement mémoire requis en octets (16 sur SSE2/NEON, 32 sur AVX2)
inline constexpr std::size_t kAlignment = Arch::alignment();

// Vérifie à la compilation qu'une taille de buffer est un multiple de la largeur SIMD
constexpr bool isSimdMultiple(std::size_t count) noexcept {
    return (count % kWidth) == 0;
}

// Arrondit une taille au multiple supérieur de kWidth (utile pour les buffers internes)
constexpr std::size_t alignCountUp(std::size_t count) noexcept {
    return ((count + kWidth - 1) / kWidth) * kWidth;
}

// Helper de chargement/écriture sécurisé (gère automatiquement aligné vs non-aligné)
template <typename T>
inline Batch<T> load(const T* ptr) noexcept {
    if (xsimd::is_aligned(ptr)) {
        return Batch<T>::load_aligned(ptr);
    }
    return Batch<T>::load_unaligned(ptr);
}

template <typename T>
inline void store(T* ptr, const Batch<T>& val) noexcept {
    if (xsimd::is_aligned(ptr)) {
        val.store_aligned(ptr);
    } else {
        val.store_unaligned(ptr);
    }
}

} // namespace shield::simd
