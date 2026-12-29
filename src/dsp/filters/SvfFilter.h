#pragma once

#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"
#include "dsp/filters/FilterTypes.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <span>

namespace shield::dsp {

class SvfFilter {
public:
    SvfFilter() noexcept = default;

    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > static_cast<Sample>(0.0)) ? sampleRate : static_cast<Sample>(48000.0);
        invSampleRate_ = static_cast<Sample>(1.0) / sampleRate_;
        reset();
    }

    void reset() noexcept {
        ic1eq_ = static_cast<Sample>(0.0);
        ic2eq_ = static_cast<Sample>(0.0);
        ic1eqStage2_ = static_cast<Sample>(0.0);
        ic2eqStage2_ = static_cast<Sample>(0.0);
        ic1eqStage3_ = static_cast<Sample>(0.0);
        ic2eqStage3_ = static_cast<Sample>(0.0);
        onePoleState_ = static_cast<Sample>(0.0);
    }

    static void computeMorphWeights(Sample morph, Sample& wLp, Sample& wBp, Sample& wHp) noexcept {
        const Sample m = math::clamp(morph, static_cast<Sample>(0.0), static_cast<Sample>(1.0));
        if (m <= static_cast<Sample>(0.5)) {
            const Sample t = m * static_cast<Sample>(2.0);
            wLp = static_cast<Sample>(1.0) - t;
            wBp = t;
            wHp = static_cast<Sample>(0.0);
        } else {
            const Sample t = (m - static_cast<Sample>(0.5)) * static_cast<Sample>(2.0);
            wLp = static_cast<Sample>(0.0);
            wBp = static_cast<Sample>(1.0) - t;
            wHp = t;
        }
    }

    void processBlock(FilterType type,
                      Sample baseCutoffHz,
                      Sample resonance,
                      Sample drive,
                      const Sample* cutoffModHz,
                      Sample* alignedBuffer,
                      std::size_t numSamples,
                      FilterSlope slope = FilterSlope::Slope12dB,
                      Sample baseMorph = static_cast<Sample>(0.0),
                      const Sample* morphMod = nullptr,
                      const Sample* resonanceMod = nullptr,
                      const Sample* driveMod = nullptr) noexcept {
        if (numSamples == 0) {
            return;
        }

        const Sample maxFreq = sampleRate_ * static_cast<Sample>(0.45);
        const Sample clampedRes = math::clamp(resonance, static_cast<Sample>(0.0), static_cast<Sample>(1.0));
        const Sample k = static_cast<Sample>(2.0) - static_cast<Sample>(1.96) * clampedRes;
        const Sample safeDrive = std::max(static_cast<Sample>(0.1), drive);

        const Sample staticCut = math::clamp(baseCutoffHz, static_cast<Sample>(20.0), maxFreq);
        Sample currentG = std::tan(static_cast<Sample>(3.14159265358979323846) * staticCut * invSampleRate_);
        constexpr std::size_t kControlInterval = 8;

        Sample staticWLp = static_cast<Sample>(1.0);
        Sample staticWBp = static_cast<Sample>(0.0);
        Sample staticWHp = static_cast<Sample>(0.0);
        computeMorphWeights(baseMorph, staticWLp, staticWBp, staticWHp);

        for (std::size_t i = 0; i < numSamples; ++i) {
            if (cutoffModHz != nullptr && (i & (kControlInterval - 1)) == 0) {
                const Sample cut = math::clamp(cutoffModHz[i], static_cast<Sample>(20.0), maxFreq);
                currentG = std::tan(static_cast<Sample>(3.14159265358979323846) * cut * invSampleRate_);
            }
            const Sample g = currentG;

            const Sample sampleRes = (resonanceMod != nullptr)
                ? math::clamp(resonanceMod[i], static_cast<Sample>(0.0), static_cast<Sample>(1.0))
                : clampedRes;
            const Sample sampleK = (resonanceMod != nullptr)
                ? static_cast<Sample>(2.0) - static_cast<Sample>(1.96) * sampleRes
                : k;
            const Sample sampleDrive = (driveMod != nullptr)
                ? std::max(static_cast<Sample>(0.1), driveMod[i])
                : safeDrive;

            Sample wLp = staticWLp;
            Sample wBp = staticWBp;
            Sample wHp = staticWHp;
            if (morphMod != nullptr && type == FilterType::SvfMorph) {
                computeMorphWeights(morphMod[i], wLp, wBp, wHp);
            }

            // --- ÉTAGE 1 : 2 pôles ZDF ---
            const Sample a1 = static_cast<Sample>(1.0) / (static_cast<Sample>(1.0) + g * (g + sampleK));
            const Sample a2 = g * a1;
            const Sample a3 = g * a2;

            Sample v0 = alignedBuffer[i];
            if (sampleDrive > static_cast<Sample>(1.001)) {
                v0 = math::fastTanh(v0 * sampleDrive);
            }

            const Sample v3 = v0 - ic2eq_;
            const Sample v1 = a1 * ic1eq_ + a2 * v3;
            const Sample v2 = ic2eq_ + a2 * ic1eq_ + a3 * v3;

            const Sample nextIc1 = static_cast<Sample>(2.0) * v1 - ic1eq_;
            const Sample nextIc2 = static_cast<Sample>(2.0) * v2 - ic2eq_;
            ic1eq_ = (std::abs(nextIc1) < static_cast<Sample>(1e-15)) ? static_cast<Sample>(0.0) : nextIc1;
            ic2eq_ = (std::abs(nextIc2) < static_cast<Sample>(1e-15)) ? static_cast<Sample>(0.0) : nextIc2;

            Sample out = selectOutput(type, v0, v1, v2, sampleK, wLp, wBp, wHp);

            // --- ÉTAGE 2 OPTIONNEL (18 dB ou 24 dB) ---
            if (slope == FilterSlope::Slope18dB) {
                const Sample g1 = g / (static_cast<Sample>(1.0) + g);
                const Sample v1p = (out - onePoleState_) * g1;
                const Sample lp1p = v1p + onePoleState_;
                onePoleState_ = lp1p + v1p;

                if (type == FilterType::SvfMorph) {
                    const Sample hp1p = out - lp1p;
                    out = (wLp + wBp * static_cast<Sample>(0.5)) * lp1p
                        + (wHp + wBp * static_cast<Sample>(0.5)) * hp1p;
                } else {
                    out = lp1p;
                }
            } else if (slope == FilterSlope::Slope24dB || slope == FilterSlope::Slope36dB) {
                out = tickButterworthStage(type, out, g, ic1eqStage2_, ic2eqStage2_, wLp, wBp, wHp);
                if (slope == FilterSlope::Slope36dB) {
                    out = tickButterworthStage(type, out, g, ic1eqStage3_, ic2eqStage3_, wLp, wBp, wHp);
                }
            }
            alignedBuffer[i] = out;
        }
    }

    static Sample magnitudeAt(FilterType type, FilterSlope slope, Sample cutoffHz,
                              Sample resonance, Sample morph, Sample freqHz, Sample sr) noexcept {
        const Sample clampedCut = math::clamp(cutoffHz, static_cast<Sample>(20.0), sr * static_cast<Sample>(0.45));
        const Sample g = std::tan(static_cast<Sample>(3.14159265358979323846) * clampedCut / sr);
        const Sample clampedRes = math::clamp(resonance, static_cast<Sample>(0.0), static_cast<Sample>(1.0));
        const Sample k = static_cast<Sample>(2.0) - static_cast<Sample>(1.96) * clampedRes;

        Sample wLp = static_cast<Sample>(1.0), wBp = static_cast<Sample>(0.0), wHp = static_cast<Sample>(0.0);
        computeMorphWeights(morph, wLp, wBp, wHp);

        const Sample w = static_cast<Sample>(2.0) * static_cast<Sample>(3.14159265358979323846) * freqHz / sr;
        const std::complex<Sample> zInv = std::polar(static_cast<Sample>(1.0), -w);
        const std::complex<Sample> s = (static_cast<Sample>(1.0) - zInv) / (static_cast<Sample>(1.0) + zInv);

        const std::complex<Sample> denom1 = (s * s) + (k * g) * s + (g * g);
        const std::complex<Sample> num1 = (type == FilterType::SvfNotch)
            ? ((s * s) + (g * g))
            : (wLp * (g * g) + wBp * (g * s) + wHp * (s * s));

        std::complex<Sample> H = num1 / denom1;

        if (slope == FilterSlope::Slope18dB) {
            const std::complex<Sample> num1p = (type == FilterType::SvfNotch)
                ? std::complex<Sample>(g, static_cast<Sample>(0.0))
                : ((wLp + wBp * static_cast<Sample>(0.5)) * g + (wHp + wBp * static_cast<Sample>(0.5)) * s);
            H *= num1p / (s + g);
        } else if (slope == FilterSlope::Slope24dB || slope == FilterSlope::Slope36dB) {
            constexpr Sample kButterworthK = static_cast<Sample>(1.41421356237309504880);
            const std::complex<Sample> denom2 = (s * s) + (kButterworthK * g) * s + (g * g);
            H *= (num1 / denom2);
            if (slope == FilterSlope::Slope36dB) {
                H *= (num1 / denom2);
            }
        }
        return std::abs(H);
    }

    static void evaluateMagnitudeResponse(FilterType type,
                                          Sample cutoffHz,
                                          Sample resonance,
                                          Sample sampleRate,
                                          std::span<Sample> outMagnitudes,
                                          FilterSlope slope = FilterSlope::Slope12dB,
                                          Sample morph = static_cast<Sample>(0.0)) noexcept {
        const std::size_t count = outMagnitudes.size();
        if (count == 0) return;

        const Sample sr = (sampleRate > static_cast<Sample>(0.0)) ? sampleRate : static_cast<Sample>(48000.0);
        constexpr Sample kMinFreq = static_cast<Sample>(20.0);
        constexpr Sample kMaxFreq = static_cast<Sample>(20000.0);
        const Sample logRatio = std::log2(kMaxFreq / kMinFreq);

        for (std::size_t i = 0; i < count; ++i) {
            const Sample norm = (count > 1) ? static_cast<Sample>(i) / static_cast<Sample>(count - 1) : static_cast<Sample>(0.0);
            const Sample freq = kMinFreq * std::exp2(norm * logRatio);
            outMagnitudes[i] = magnitudeAt(type, slope, cutoffHz, resonance, morph, freq, sr);
        }
    }

private:
    static Sample tickButterworthStage(FilterType type, Sample in, Sample g, Sample& ic1, Sample& ic2,
                                       Sample wLp, Sample wBp, Sample wHp) noexcept {
        constexpr Sample kButterworthK = static_cast<Sample>(1.41421356237309504880);
        const Sample b1 = static_cast<Sample>(1.0) / (static_cast<Sample>(1.0) + g * (g + kButterworthK));
        const Sample b2 = g * b1;
        const Sample b3 = g * b2;

        const Sample v3 = in - ic2;
        const Sample v1 = b1 * ic1 + b2 * v3;
        const Sample v2 = ic2 + b2 * ic1 + b3 * v3;

        const Sample next1 = static_cast<Sample>(2.0) * v1 - ic1;
        const Sample next2 = static_cast<Sample>(2.0) * v2 - ic2;
        ic1 = (std::abs(next1) < static_cast<Sample>(1e-15)) ? static_cast<Sample>(0.0) : next1;
        ic2 = (std::abs(next2) < static_cast<Sample>(1e-15)) ? static_cast<Sample>(0.0) : next2;

        return selectOutput(type, in, v1, v2, kButterworthK, wLp, wBp, wHp);
    }

static Sample selectOutput(FilterType type, Sample v0, Sample v1, Sample v2, Sample k,
                               Sample wLp, Sample wBp, Sample wHp) noexcept {
        if (type == FilterType::SvfNotch) {
            return v0 - k * v1;
        }
        const Sample hp = v0 - k * v1 - v2;
        return wLp * v2 + wBp * v1 + wHp * hp;
    }

    Sample sampleRate_{ static_cast<Sample>(48000.0) };
    Sample invSampleRate_{ static_cast<Sample>(1.0 / 48000.0) };

    Sample ic1eq_{ static_cast<Sample>(0.0) };
    Sample ic2eq_{ static_cast<Sample>(0.0) };
    Sample ic1eqStage2_{ static_cast<Sample>(0.0) };
    Sample ic2eqStage2_{ static_cast<Sample>(0.0) };
    Sample ic1eqStage3_{ static_cast<Sample>(0.0) };
    Sample ic2eqStage3_{ static_cast<Sample>(0.0) };
    Sample onePoleState_{ static_cast<Sample>(0.0) };
};

} // namespace shield::dsp
