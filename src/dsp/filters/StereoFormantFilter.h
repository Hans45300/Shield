#pragma once

#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"
#include <array>
#include <cmath>
#include <cstddef>

namespace shield::dsp {

struct FormantBlockParams {
    bool enabled{ false };
    Sample x{ static_cast<Sample>(0.5) };
    Sample y{ static_cast<Sample>(0.5) };
    Sample shiftSemis{ static_cast<Sample>(0.0) };
    Sample resonance{ static_cast<Sample>(0.5) };
    Sample mix{ static_cast<Sample>(1.0) };
    Sample spread{ static_cast<Sample>(0.0) }; // [0, 1] -> jusqu'à ±2.5 st sur F2..F4
};

class StereoFormantFilter {
public:
    // garantit exactement 4 lanes float sur x86_64 (SSE2) ET ARM64 (NEON)
    using BandBatch = xsimd::make_sized_batch_t<Sample, 4>;

    struct VowelPreset {
        std::array<Sample, 4> freqs;
        std::array<Sample, 4> qs;
        std::array<Sample, 4> gains;
    };

    // [0] (0,0) AH | [1] (1,0) OO | [2] (0,1) EE | [3] (1,1) EH
    static constexpr std::array<VowelPreset, 4> kVowels = {{
        { { 730.0f, 1090.0f, 2440.0f, 3400.0f }, {  9.0f, 11.0f, 15.0f, 18.0f }, { 1.00f, 0.65f, 0.35f, 0.20f } },
        { { 320.0f,  800.0f, 2250.0f, 3200.0f }, { 10.0f, 12.0f, 16.0f, 18.0f }, { 1.00f, 0.55f, 0.25f, 0.15f } },
        { { 270.0f, 2290.0f, 3010.0f, 3600.0f }, { 10.0f, 13.0f, 16.0f, 19.0f }, { 1.00f, 0.70f, 0.40f, 0.22f } },
        { { 530.0f, 1840.0f, 2480.0f, 3500.0f }, {  9.0f, 11.0f, 15.0f, 18.0f }, { 1.00f, 0.68f, 0.35f, 0.20f } }
    }};

    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > static_cast<Sample>(0.0)) ? sampleRate : static_cast<Sample>(48000.0);
        invSampleRate_ = static_cast<Sample>(1.0) / sampleRate_;
        reset();
    }

    void reset() noexcept {
        ic1L_ = BandBatch(static_cast<Sample>(0.0));
        ic2L_ = BandBatch(static_cast<Sample>(0.0));
        ic1R_ = BandBatch(static_cast<Sample>(0.0));
        ic2R_ = BandBatch(static_cast<Sample>(0.0));
        initialized_ = false;
    }
    void processBlockStereo(const FormantBlockParams& params,
                            Sample* alignedL,
                            Sample* alignedR,
                            std::size_t numSamples) noexcept {
        if (!params.enabled || numSamples == 0 || params.mix <= static_cast<Sample>(1e-5)) {
            initialized_ = false;
            return;
        }

        const Sample x = math::clamp(params.x, static_cast<Sample>(0.0), static_cast<Sample>(1.0));
        const Sample y = math::clamp(params.y, static_cast<Sample>(0.0), static_cast<Sample>(1.0));
        const Sample spread = math::clamp(params.spread, static_cast<Sample>(0.0), static_cast<Sample>(1.0));
        const Sample shiftRatio = std::exp2(params.shiftSemis * static_cast<Sample>(1.0 / 12.0));
        const Sample qScale = static_cast<Sample>(0.5) + params.resonance * static_cast<Sample>(2.0);
        const Sample nyquist = sampleRate_ * static_cast<Sample>(0.45);

        // Pondération par bande : F1 reste centré (0.0), F2..F4 s'écartent symétriquement
        constexpr std::array<Sample, 4> kBandSpreadWeight = { 0.0f, 1.0f, 0.85f, 0.65f };
        const Sample maxSpreadSemis = spread * static_cast<Sample>(2.5);

        // alignement dynamique garanti compatible avec BandBatch
        alignas(BandBatch::arch_type::alignment()) std::array<Sample, 4> a1LArr{}, a2LArr{}, a3LArr{}, a1RArr{}, a2RArr{}, a3RArr{}, kArr{}, gArr{};
        for (std::size_t b = 0; b < 4; ++b) {
            const Sample fLog = bilinear(x, y,
                std::log2(kVowels[0].freqs[b]), std::log2(kVowels[1].freqs[b]),
                std::log2(kVowels[2].freqs[b]), std::log2(kVowels[3].freqs[b]));
            const Sample baseFreq = std::exp2(fLog) * shiftRatio;

            const Sample spreadRatio = std::exp2(maxSpreadSemis * kBandSpreadWeight[b] * static_cast<Sample>(1.0 / 12.0));
            const Sample freqL = std::clamp(baseFreq * spreadRatio, static_cast<Sample>(40.0), nyquist);
            const Sample freqR = std::clamp(baseFreq / spreadRatio, static_cast<Sample>(40.0), nyquist);

            const Sample q = std::max(static_cast<Sample>(1.0),
                bilinear(x, y, kVowels[0].qs[b], kVowels[1].qs[b], kVowels[2].qs[b], kVowels[3].qs[b]) * qScale);
            const Sample k = static_cast<Sample>(1.0) / q;

            const Sample gL = std::tan(static_cast<Sample>(3.14159265359) * freqL * invSampleRate_);
            a1LArr[b] = static_cast<Sample>(1.0) / (static_cast<Sample>(1.0) + gL * (gL + k));
            a2LArr[b] = gL * a1LArr[b];
            a3LArr[b] = gL * a2LArr[b];

            const Sample gR = std::tan(static_cast<Sample>(3.14159265359) * freqR * invSampleRate_);
            a1RArr[b] = static_cast<Sample>(1.0) / (static_cast<Sample>(1.0) + gR * (gR + k));
            a2RArr[b] = gR * a1RArr[b];
            a3RArr[b] = gR * a2RArr[b];

            kArr[b] = k;
            gArr[b] = bilinear(x, y, kVowels[0].gains[b], kVowels[1].gains[b], kVowels[2].gains[b], kVowels[3].gains[b]);
        }

        const BandBatch tA1L = BandBatch::load_aligned(a1LArr.data()), tA2L = BandBatch::load_aligned(a2LArr.data()), tA3L = BandBatch::load_aligned(a3LArr.data());
        const BandBatch tA1R = BandBatch::load_aligned(a1RArr.data()), tA2R = BandBatch::load_aligned(a2RArr.data()), tA3R = BandBatch::load_aligned(a3RArr.data());
        const BandBatch tK   = BandBatch::load_aligned(kArr.data()),   tG   = BandBatch::load_aligned(gArr.data());

        if (!initialized_) {
            curA1L_ = tA1L; curA2L_ = tA2L; curA3L_ = tA3L;
            curA1R_ = tA1R; curA2R_ = tA2R; curA3R_ = tA3R;
            curK_ = tK; curG_ = tG;
            initialized_ = true;
        }

        const Sample invN = static_cast<Sample>(1.0) / static_cast<Sample>(numSamples);
        const BandBatch sA1L = (tA1L - curA1L_) * invN, sA2L = (tA2L - curA2L_) * invN, sA3L = (tA3L - curA3L_) * invN;
        const BandBatch sA1R = (tA1R - curA1R_) * invN, sA2R = (tA2R - curA2R_) * invN, sA3R = (tA3R - curA3R_) * invN;
        const BandBatch sK   = (tK   - curK_)   * invN, sG   = (tG   - curG_)   * invN;
        const Sample wet = params.mix, dry = static_cast<Sample>(1.0) - wet;

        for (std::size_t i = 0; i < numSamples; ++i) {
            curA1L_ += sA1L; curA2L_ += sA2L; curA3L_ += sA3L;
            curA1R_ += sA1R; curA2R_ += sA2R; curA3R_ += sA3R;
            curK_   += sK;   curG_   += sG;
            const Sample inL = alignedL[i], inR = alignedR[i];
            alignedL[i] = dry * inL + wet * tickBandPass(inL, ic1L_, ic2L_, curA1L_, curA2L_, curA3L_);
            alignedR[i] = dry * inR + wet * tickBandPass(inR, ic1R_, ic2R_, curA1R_, curA2R_, curA3R_);
        }
    }

private:
    static constexpr Sample bilinear(Sample x, Sample y, Sample v00, Sample v10, Sample v01, Sample v11) noexcept {
        const Sample bottom = v00 + x * (v10 - v00);
        const Sample top    = v01 + x * (v11 - v01);
        return bottom + y * (top - bottom);
    }

    inline Sample tickBandPass(Sample input, BandBatch& ic1, BandBatch& ic2,
                               const BandBatch& a1, const BandBatch& a2, const BandBatch& a3) const noexcept {
        const BandBatch v0(input);
        const BandBatch v3 = v0 - ic2;
        const BandBatch v1 = a1 * ic1 + a2 * v3;
        const BandBatch v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = static_cast<Sample>(2.0) * v1 - ic1;
        ic2 = static_cast<Sample>(2.0) * v2 - ic2;
        return xsimd::reduce_add(v1 * curK_ * curG_);
    }

    Sample sampleRate_{ static_cast<Sample>(48000.0) }, invSampleRate_{ static_cast<Sample>(1.0 / 48000.0) };
    bool initialized_{ false };
    BandBatch ic1L_{ BandBatch(0.0f) }, ic2L_{ BandBatch(0.0f) }, ic1R_{ BandBatch(0.0f) }, ic2R_{ BandBatch(0.0f) };
    BandBatch curA1L_{ BandBatch(0.0f) }, curA2L_{ BandBatch(0.0f) }, curA3L_{ BandBatch(0.0f) };
    BandBatch curA1R_{ BandBatch(0.0f) }, curA2R_{ BandBatch(0.0f) }, curA3R_{ BandBatch(0.0f) };
    BandBatch curK_{ BandBatch(0.1f) }, curG_{ BandBatch(0.0f) };
};

} // namespace shield::dsp
