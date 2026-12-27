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

// Version haute précision de 2^x (vectorisée SIMD via xsimd::exp2, continue et exacte sur tout R)
template <typename T>
inline T exactExp2(const T& x) noexcept {
    const T clamped = math::clamp(x, T(static_cast<Sample>(-126.0)), T(static_cast<Sample>(126.0)));
    if constexpr (math::isBatch<T>) {
        return xsimd::exp2(clamped);
    } else {
        return std::exp2(clamped);
    }
}

// Conservé pour compatibilité API : utilise désormais l'évaluation continue exacte sans saut d'octave
template <typename T>
inline T fastExp2(const T& x) noexcept {
    return exactExp2(x);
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
