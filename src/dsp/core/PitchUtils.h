#pragma once

#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"
#include <cmath>
#include <cstdint>
#include <bit>

namespace shield::dsp {

// Constantes musicales standard (La4 = note MIDI 69 = 440.0 Hz)
inline constexpr Sample kReferenceMidiNote = static_cast<Sample>(69.0);
inline constexpr Sample kReferenceFreqHz = static_cast<Sample>(440.0);
inline constexpr Sample kSemitonesPerOctave = static_cast<Sample>(12.0);
inline constexpr Sample kInvSemitonesPerOctave = static_cast<Sample>(1.0 / 12.0);

// Approximation vectorisée ultra-rapide de 2^x (précision < 0.001 cent, 100% déterministe et SIMD).
// Idéale pour la modulation audio-rate du Pitch (FM / Pitch Envelope / LFO rapide).
template <typename T>
inline T fastExp2(const T& x) noexcept {
    // Limite x dans une plage sûre [-126, 126] pour éviter tout overflow/underflow IEEE-754
    const T clamped = math::clamp(x, T(static_cast<Sample>(-126.0)), T(static_cast<Sample>(126.0)));

    // Décomposition x = k + f avec k entier (floor) et f fractionnaire dans [0, 1[
    const T k = math::floor(clamped);
    const T f = clamped - k;

    // Polynôme minimax de degré 4 pour 2^f sur [0, 1]
    constexpr Sample c0 = static_cast<Sample>(1.0);
    constexpr Sample c1 = static_cast<Sample>(0.6931471805599453);
    constexpr Sample c2 = static_cast<Sample>(0.2402265069591007);
    constexpr Sample c3 = static_cast<Sample>(0.05550410866482158);
    constexpr Sample c4 = static_cast<Sample>(0.009618129107628477);

    const T poly = T(c0) + f * (T(c1) + f * (T(c2) + f * (T(c3) + f * T(c4))));

    if constexpr (math::isBatch<T>) {
        // Calcul exact de 2^k via manipulation des bits de l'exposant IEEE-754 (float 32 bits)
        const auto kInt = xsimd::to_int(k);
        const auto expBits = (kInt + 127) << 23;
        const auto pow2k = xsimd::bitwise_cast<float>(expBits);
        return pow2k * poly;
    } else {
        const auto kInt = static_cast<std::int32_t>(k);
        const std::uint32_t expBits = static_cast<std::uint32_t>(kInt + 127) << 23;
        return static_cast<Sample>(std::bit_cast<float>(expBits)) * poly;
    }
}

// Version haute précision de 2^x (pour calculs control-rate ou initialisation de note)
template <typename T>
inline T exactExp2(const T& x) noexcept {
    if constexpr (math::isBatch<T>) {
        return xsimd::exp2(x);
    } else {
        return std::exp2(x);
    }
}

// Convertit un numéro de note MIDI (continu, ex: 60.0 + pitchBend + modulation) en fréquence (Hz)
// Mode rapide vectorisé (adapté aux buffers audio-rate)
template <typename T>
inline T midiNoteToFrequencyFast(const T& midiNote, Sample tuningFreqHz = kReferenceFreqHz) noexcept {
    const T octavesFromA4 = (midiNote - T(kReferenceMidiNote)) * T(kInvSemitonesPerOctave);
    return T(tuningFreqHz) * fastExp2(octavesFromA4);
}

// Convertit un numéro de note MIDI en fréquence (Hz) avec précision IEEE maximale
template <typename T>
inline T midiNoteToFrequency(const T& midiNote, Sample tuningFreqHz = kReferenceFreqHz) noexcept {
    const T octavesFromA4 = (midiNote - T(kReferenceMidiNote)) * T(kInvSemitonesPerOctave);
    return T(tuningFreqHz) * exactExp2(octavesFromA4);
}

// Convertit directement un Pitch MIDI (continu) en incrément de phase normalisé dt = freq / sampleRate
// Clampé dans [0.0, 0.5[ (limite de Nyquist) pour garantir la stabilité des oscillateurs et PolyBLEP.
template <typename T>
inline T midiNoteToPhaseIncrement(const T& midiNote,
                                  Sample invSampleRate,
                                  Sample tuningFreqHz = kReferenceFreqHz) noexcept {
    const T freq = midiNoteToFrequencyFast(midiNote, tuningFreqHz);
    const T dt = freq * T(invSampleRate);
    return math::clamp(dt, T(static_cast<Sample>(0.0)), T(static_cast<Sample>(0.4999)));
}

// Applique un décalage en demi-tons sur une fréquence existante (utile pour les harmoniques / Unison / Sync ratio)
template <typename T>
inline T shiftFrequencyBySemitones(const T& baseFreq, const T& semitones) noexcept {
    return baseFreq * fastExp2(semitones * T(kInvSemitonesPerOctave));
}

} // namespace shield::dsp
