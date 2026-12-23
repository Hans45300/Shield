#pragma once

#include "common/Math.h"
#include "common/Types.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>

namespace shield::dsp {

// Filtre ZDF Diode Ladder 4 pôles couplés (caractère TB-303 / EMS VCS3).
// Modèle linéaire (p = 1 + s/wc) : p·y1 − y2 = u ; −y(n−1)/2 + p·yn − y(n+1)/2 = 0 (n = 2, 3) ;
// −y3/2 + p·y4 = 0 ; u = x − k·y4. Gain continu unitaire, auto-oscillation à k = 17 vers wc/√2.
// La coupure désigne la fréquence de résonance : g = √2·tan(π·fc/fs) (prédéformation à fc).
// Au-delà du seuil (res > 0,968) seulement, la saturation des états passe progressivement à la
// cadence du filtre et la coupure est abaissée pour compenser le désaccord : l'auto-oscillation
// reste sur la coupure, à niveau constant sur le clavier et quelle que soit la fréquence d'échantillonnage.
class DiodeFilter {
public:
    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > 0.0f) ? sampleRate : 48000.0f;
        invSampleRate_ = 1.0f / sampleRate_;
        gSlewCoeff_ = 1.0f - std::exp(-1.0f / (sampleRate_ * 0.0015f));
        reset();
    }

    void reset() noexcept {
        s_.fill(0.0f);
        smoothedG_ = -1.0f;
    }

    void processBlock(Sample baseCutoffHz, Sample resonance, Sample drive,
                      const Sample* cutoffModHz, Sample* buf, std::size_t numSamples,
                      const Sample* resonanceMod = nullptr,
                      const Sample* driveMod = nullptr) noexcept {
        const Sample maxFreq = sampleRate_ * 0.45f;
        const Sample res = math::clamp(resonance, 0.0f, 1.0f);
        const Sample k = std::pow(res, 1.75f) * kMaxFeedback;
        const Sample safeDrive = std::max(0.1f, drive);
        const Sample stageScale = 0.30f + 0.12f * std::max(0.0f, safeDrive - 1.0f);
        const Sample invStageScale = 1.0f / stageScale;
        const Sample oscAmount = oscillationAmount(k);
        const Sample tuning = tuningRatio(oscAmount);

        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample sampleRes = (resonanceMod != nullptr)
                ? math::clamp(resonanceMod[i], 0.0f, 1.0f)
                : res;
            const Sample sampleK = (resonanceMod != nullptr)
                ? std::pow(sampleRes, 1.75f) * kMaxFeedback
                : k;
            const Sample sampleOscAmount = (resonanceMod != nullptr) ? oscillationAmount(sampleK) : oscAmount;
            const Sample sampleTuning = (resonanceMod != nullptr) ? tuningRatio(sampleOscAmount) : tuning;

            const Sample rawCut = (cutoffModHz != nullptr) ? cutoffModHz[i] : baseCutoffHz;
            const Sample cut = math::clamp(rawCut * sampleTuning, 20.0f, maxFreq);
            const Sample targetG = std::numbers::sqrt2_v<Sample>
                                 * std::tan(3.14159265358979323846f * cut * invSampleRate_);
            if (smoothedG_ < 0.0f) smoothedG_ = targetG;
            else smoothedG_ += gSlewCoeff_ * (targetG - smoothedG_);

            const Sample sampleDrive = (driveMod != nullptr)
                ? std::max(0.1f, driveMod[i])
                : safeDrive;
            const Sample sampleStageScale = (driveMod != nullptr)
                ? 0.30f + 0.12f * std::max(0.0f, sampleDrive - 1.0f)
                : stageScale;
            const Sample sampleInvStageScale = (driveMod != nullptr)
                ? 1.0f / sampleStageScale
                : invStageScale;

            // Intégrateurs TPT couplés (matrice tridiagonale), éliminés depuis le dernier étage :
            // yn = cn·y(n−1) + bn avec y0 = u.
            const Sample g = smoothedG_;
            const Sample h = 0.5f * g;
            const Sample d4 = 1.0f + g;
            const Sample c4 = h / d4;
            const Sample b4 = s_[3] / d4;
            const Sample d3 = 1.0f + g - h * c4;
            const Sample c3 = h / d3;
            const Sample b3 = (s_[2] + h * b4) / d3;
            const Sample d2 = 1.0f + g - h * c3;
            const Sample c2 = h / d2;
            const Sample b2 = (s_[1] + h * b3) / d2;
            const Sample d1 = 1.0f + g - g * c2;
            const Sample c1 = g / d1;
            const Sample b1 = (s_[0] + g * b2) / d1;

            // y4 = G·u + S : la boucle sans délai est résolue avant le calcul des étages.
            const Sample G = c1 * c2 * c3 * c4;
            const Sample S = c4 * (c3 * (c2 * b1 + b2) + b3) + b4;

            Sample x = buf[i];
            if (sampleDrive > 1.001f) {
                const Sample d = 1.0f + (sampleDrive - 1.0f) * 0.45f;
                x = math::fastTanh(x * d * 0.65f) * (1.538f / std::sqrt(d));
            }

            const Sample fbScale = 0.45f + sampleRes * 0.35f;
            const Sample fb = math::fastTanh(S * fbScale) / fbScale;
            const Sample u = (x - sampleK * fb) / (1.0f + sampleK * G);

            const Sample y1 = c1 * u + b1;
            const Sample y2 = c2 * y1 + b2;
            const Sample y3 = c3 * y2 + b3;
            const Sample y4 = c4 * y3 + b4;

            // Saturée à chaque échantillon, la compression s'accumule fs/fc fois par période :
            // au-delà du seuil, elle est ramenée à la cadence du filtre (∝ g).
            const Sample satAmount = (sampleOscAmount > 0.0f)
                ? 1.0f - sampleOscAmount + sampleOscAmount * std::min(1.0f, kRateSaturationGain * g)
                : 1.0f;
            s_[0] = saturateState(2.0f * y1 - s_[0], sampleStageScale, sampleInvStageScale, satAmount);
            s_[1] = saturateState(2.0f * y2 - s_[1], sampleStageScale, sampleInvStageScale, satAmount);
            s_[2] = saturateState(2.0f * y3 - s_[2], sampleStageScale, sampleInvStageScale, satAmount);
            s_[3] = saturateState(2.0f * y4 - s_[3], sampleStageScale, sampleInvStageScale, satAmount);

            buf[i] = y4 * (1.55f + sampleRes * 0.65f);
        }
    }

    static Sample magnitudeAt(Sample cutoffHz, Sample resonance, Sample freqHz, Sample sr) noexcept {
        const Sample res = math::clamp(resonance, 0.0f, 1.0f);
        const Sample k = std::pow(res, 1.75f) * kMaxFeedback;
        const Sample cut = math::clamp(cutoffHz * tuningRatio(oscillationAmount(k)), 20.0f, sr * 0.45f);
        const Sample g = std::numbers::sqrt2_v<Sample> * std::tan(3.14159265358979323846f * cut / sr);
        const Sample w = 2.0f * 3.14159265358979323846f * freqHz / sr;
        const std::complex<Sample> zInv = std::polar(1.0f, -w);
        const std::complex<Sample> s = (1.0f - zInv) / (1.0f + zInv);
        // H0 = 1/8 / (p⁴ − p² + 1/8) avec p = 1 + q ; p⁴ − p² = (1 + q)²·q·(2 + q) évite
        // l'annulation numérique près du continu.
        const std::complex<Sample> q = s / g;
        const std::complex<Sample> p = 1.0f + q;
        const std::complex<Sample> H0 = 0.125f / (p * p * q * (2.0f + q) + 0.125f);
        return std::abs(H0 / (1.0f + k * H0)) * (1.55f + res * 0.65f);
    }

private:
    // Seuil linéaire d'auto-oscillation à k = 17 : avec 18, il est atteint vers res ≈ 0,968.
    static constexpr Sample kMaxFeedback = 18.0f;
    static constexpr Sample kOscillationThreshold = 17.0f;
    // Cadence de la saturation des états au-delà du seuil (part appliquée = min(1, gain·g)) ;
    // fixe le niveau d'auto-oscillation vers 0,12–0,13 RMS au drive 1.
    static constexpr Sample kRateSaturationGain = 2.5f;
    // La saturation des états agit comme une fuite qui élève l'auto-oscillation d'environ
    // 35,5 cents par unité de k au-delà du seuil (mesuré) : la coupure est abaissée d'autant.
    static constexpr Sample kDetuneCentsPerFeedback = 35.5f;

    // Part du régime d'auto-oscillation : 0 jusqu'au seuil, 1 à res = 1.
    static Sample oscillationAmount(Sample k) noexcept {
        return math::clamp((k - kOscillationThreshold) / (kMaxFeedback - kOscillationThreshold), 0.0f, 1.0f);
    }

    static Sample tuningRatio(Sample oscAmount) noexcept {
        if (oscAmount <= 0.0f) return 1.0f;
        const Sample cents = kDetuneCentsPerFeedback * (kMaxFeedback - kOscillationThreshold) * oscAmount;
        return std::exp2(-cents / 1200.0f);
    }

    // amount = 1 : saturation complète de l'état (comportement sous le seuil).
    static Sample saturateState(Sample next, Sample scale, Sample invScale, Sample amount) noexcept {
        const Sample saturated = math::fastTanh(next * scale) * invScale;
        return (amount >= 1.0f) ? saturated : next + amount * (saturated - next);
    }

    Sample sampleRate_{ 48000.0f }, invSampleRate_{ 1.0f / 48000.0f };
    Sample gSlewCoeff_{ 0.014f }, smoothedG_{ -1.0f };
    std::array<Sample, 4> s_{};
};

} // namespace shield::dsp
