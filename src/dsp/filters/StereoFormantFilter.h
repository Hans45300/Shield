#pragma once

#include "common/Math.h"
#include "common/Simd.h"
#include "common/Types.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace shield::dsp {

enum class FormantMode : std::uint8_t {
    Vocal = 0,
    Bass = 1,
    Choir = 2,
    Robot = 3
};

struct FormantBlockParams {
    bool enabled{ false };
    FormantMode mode{ FormantMode::Vocal };
    Sample x{ static_cast<Sample>(0.5) };
    Sample y{ static_cast<Sample>(0.5) };
    Sample shiftSemis{ static_cast<Sample>(0.0) };
    Sample resonance{ static_cast<Sample>(0.5) };
    Sample drive{ static_cast<Sample>(1.0) };
    Sample mix{ static_cast<Sample>(1.0) };
    Sample spread{ static_cast<Sample>(0.0) };
};

class StereoFormantFilter {
public:
    using BandBatch = xsimd::make_sized_batch_t<Sample, 4>;

    struct VowelPreset {
        std::array<Sample, 4> freqs;
        std::array<Sample, 4> qs;
        std::array<Sample, 4> gains;
    };

    // 4 banques × 4 coins : [0](0,0) bas-gauche | [1](1,0) bas-droite | [2](0,1) haut-gauche | [3](1,1) haut-droite
    static constexpr std::array<std::array<VowelPreset, 4>, 4> kBanks = {{
        // 0: Vocal (AH / OO / EE / EH)
        {{
            { { 730.0f, 1090.0f, 2440.0f, 3400.0f }, {  9.0f, 11.0f, 15.0f, 18.0f }, { 1.00f, 0.65f, 0.35f, 0.20f } },
            { { 320.0f,  800.0f, 2250.0f, 3200.0f }, { 10.0f, 12.0f, 16.0f, 18.0f }, { 1.00f, 0.55f, 0.25f, 0.15f } },
            { { 270.0f, 2290.0f, 3010.0f, 3600.0f }, { 10.0f, 13.0f, 16.0f, 19.0f }, { 1.00f, 0.70f, 0.40f, 0.22f } },
            { { 530.0f, 1840.0f, 2480.0f, 3500.0f }, {  9.0f, 11.0f, 15.0f, 18.0f }, { 1.00f, 0.68f, 0.35f, 0.20f } }
        }},
        // 1: Bass / Throat (AW / UH / ER / OH)
        {{
            { { 480.0f,  760.0f, 1850.0f, 2650.0f }, { 10.0f, 13.0f, 16.0f, 19.0f }, { 1.00f, 0.78f, 0.42f, 0.22f } },
            { { 240.0f,  580.0f, 1720.0f, 2500.0f }, { 11.0f, 14.0f, 17.0f, 20.0f }, { 1.00f, 0.70f, 0.35f, 0.18f } },
            { { 340.0f, 1320.0f, 1790.0f, 2750.0f }, { 11.0f, 14.0f, 18.0f, 20.0f }, { 1.00f, 0.80f, 0.48f, 0.25f } },
            { { 410.0f,  980.0f, 1960.0f, 2800.0f }, { 10.0f, 13.0f, 16.0f, 19.0f }, { 1.00f, 0.75f, 0.40f, 0.20f } }
        }},
        // 2: Choir / Air (AA / OU / II / AE)
        {{
            { { 820.0f, 1280.0f, 2780.0f, 3850.0f }, {  7.5f,  9.5f, 12.5f, 15.0f }, { 0.92f, 0.72f, 0.52f, 0.34f } },
            { { 360.0f,  920.0f, 2560.0f, 3650.0f }, {  8.0f, 10.0f, 13.0f, 15.5f }, { 0.95f, 0.65f, 0.45f, 0.30f } },
            { { 310.0f, 2520.0f, 3320.0f, 4150.0f }, {  8.5f, 10.5f, 13.5f, 16.0f }, { 0.90f, 0.78f, 0.58f, 0.38f } },
            { { 640.0f, 2040.0f, 2850.0f, 3950.0f }, {  8.0f, 10.0f, 13.0f, 15.5f }, { 0.92f, 0.75f, 0.50f, 0.35f } }
        }},
        // 3: Robot / Metal (R1 / R2 / R3 / R4)
        {{
            { { 440.0f,  880.0f, 1760.0f, 2640.0f }, { 14.0f, 17.0f, 20.0f, 22.0f }, { 1.00f, 0.85f, 0.65f, 0.45f } },
            { { 330.0f,  660.0f, 1320.0f, 1980.0f }, { 15.0f, 18.0f, 21.0f, 23.0f }, { 1.00f, 0.82f, 0.60f, 0.40f } },
            { { 550.0f, 1375.0f, 2475.0f, 3575.0f }, { 14.0f, 17.0f, 20.0f, 22.0f }, { 1.00f, 0.88f, 0.70f, 0.50f } },
            { { 660.0f, 1155.0f, 2145.0f, 3135.0f }, { 14.5f, 17.5f, 20.5f, 22.5f }, { 1.00f, 0.85f, 0.65f, 0.45f } }
        }}
    }};

    static constexpr std::array<Sample, 4> kBandSpreadWeight = { 0.0f, 1.0f, 0.85f, 0.65f };

    struct BandSnapshot {
        std::array<Sample, 4> freqsL{};
        std::array<Sample, 4> freqsR{};
        std::array<Sample, 4> qs{};
        std::array<Sample, 4> gains{};
    };

    static BandSnapshot evaluateBandSnapshot(FormantMode mode, Sample x, Sample y, Sample shiftSemis, Sample resonance, Sample spread) noexcept {
        const auto bankIdx = std::min<std::size_t>(static_cast<std::size_t>(mode), kBanks.size() - 1);
        const auto& bank = kBanks[bankIdx];
        const Sample cx = math::clamp(x, 0.0f, 1.0f);
        const Sample cy = math::clamp(y, 0.0f, 1.0f);
        const Sample shiftRatio = std::exp2(shiftSemis * (1.0f / 12.0f));
        const Sample qScale = 0.5f + math::clamp(resonance, 0.0f, 1.0f) * 2.0f;
        const Sample maxSpreadSemis = math::clamp(spread, 0.0f, 1.0f) * 2.5f;

        BandSnapshot out{};
        for (std::size_t b = 0; b < 4; ++b) {
            const Sample fLog = bilinear(cx, cy,
                std::log2(bank[0].freqs[b]), std::log2(bank[1].freqs[b]),
                std::log2(bank[2].freqs[b]), std::log2(bank[3].freqs[b]));
            const Sample baseFreq = std::exp2(fLog) * shiftRatio;
            const Sample spreadRatio = std::exp2(maxSpreadSemis * kBandSpreadWeight[b] * (1.0f / 12.0f));
            out.freqsL[b] = baseFreq * spreadRatio;
            out.freqsR[b] = baseFreq / spreadRatio;
            out.qs[b]     = std::max(1.0f, bilinear(cx, cy, bank[0].qs[b], bank[1].qs[b], bank[2].qs[b], bank[3].qs[b]) * qScale);
            out.gains[b]  = bilinear(cx, cy, bank[0].gains[b], bank[1].gains[b], bank[2].gains[b], bank[3].gains[b]);
        }
        return out;
    }
    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > static_cast<Sample>(0.0)) ? sampleRate : static_cast<Sample>(48000.0);
        invSampleRate_ = static_cast<Sample>(1.0) / sampleRate_;
        reset();
    }

    void reset() noexcept {
        ic1L_ = ic2L_ = ic1R_ = ic2R_ = BandBatch(static_cast<Sample>(0.0));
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

        const auto bankIdx = std::min<std::size_t>(static_cast<std::size_t>(params.mode), kBanks.size() - 1);
        const auto& bank = kBanks[bankIdx];
        const Sample x = math::clamp(params.x, 0.0f, 1.0f);
        const Sample y = math::clamp(params.y, 0.0f, 1.0f);
        const Sample spread = math::clamp(params.spread, 0.0f, 1.0f);
        const Sample drive = std::clamp(params.drive, 1.0f, 6.0f);
        const Sample driveNorm = 1.0f / math::fastTanh(drive);
        const Sample shiftRatio = std::exp2(params.shiftSemis * (1.0f / 12.0f));
        const Sample qScale = 0.5f + math::clamp(params.resonance, 0.0f, 1.0f) * 2.0f;
        const Sample nyquist = sampleRate_ * 0.45f;
        const Sample maxSpreadSemis = spread * 2.5f;

        alignas(BandBatch::arch_type::alignment()) std::array<Sample, 4> a1LArr{}, a2LArr{}, a3LArr{}, a1RArr{}, a2RArr{}, a3RArr{}, kArr{}, gArr{};
        for (std::size_t b = 0; b < 4; ++b) {
            const Sample fLog = bilinear(x, y,
                std::log2(bank[0].freqs[b]), std::log2(bank[1].freqs[b]),
                std::log2(bank[2].freqs[b]), std::log2(bank[3].freqs[b]));
            const Sample baseFreq = std::exp2(fLog) * shiftRatio;

            const Sample spreadRatio = std::exp2(maxSpreadSemis * kBandSpreadWeight[b] * (1.0f / 12.0f));
            const Sample freqL = std::clamp(baseFreq * spreadRatio, 40.0f, nyquist);
            const Sample freqR = std::clamp(baseFreq / spreadRatio, 40.0f, nyquist);

            const Sample q = std::max(1.0f, bilinear(x, y, bank[0].qs[b], bank[1].qs[b], bank[2].qs[b], bank[3].qs[b]) * qScale);
            const Sample k = 1.0f / q;

            const Sample gL = std::tan(3.14159265359f * freqL * invSampleRate_);
            a1LArr[b] = 1.0f / (1.0f + gL * (gL + k));
            a2LArr[b] = gL * a1LArr[b];
            a3LArr[b] = gL * a2LArr[b];

            const Sample gR = std::tan(3.14159265359f * freqR * invSampleRate_);
            a1RArr[b] = 1.0f / (1.0f + gR * (gR + k));
            a2RArr[b] = gR * a1RArr[b];
            a3RArr[b] = gR * a2RArr[b];

            kArr[b] = k;
            gArr[b] = bilinear(x, y, bank[0].gains[b], bank[1].gains[b], bank[2].gains[b], bank[3].gains[b]);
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

        const Sample invN = 1.0f / static_cast<Sample>(numSamples);
        const BandBatch sA1L = (tA1L - curA1L_) * invN, sA2L = (tA2L - curA2L_) * invN, sA3L = (tA3L - curA3L_) * invN;
        const BandBatch sA1R = (tA1R - curA1R_) * invN, sA2R = (tA2R - curA2R_) * invN, sA3R = (tA3R - curA3R_) * invN;
        const BandBatch sK   = (tK   - curK_)   * invN, sG   = (tG   - curG_)   * invN;
        const Sample wet = params.mix, dry = 1.0f - wet;
        const bool hasDrive = (drive > 1.001f);

        for (std::size_t i = 0; i < numSamples; ++i) {
            curA1L_ += sA1L; curA2L_ += sA2L; curA3L_ += sA3L;
            curA1R_ += sA1R; curA2R_ += sA2R; curA3R_ += sA3R;
            curK_   += sK;   curG_   += sG;

            const Sample inL = alignedL[i], inR = alignedR[i];
            const Sample excL = hasDrive ? (math::fastTanh(inL * drive) * driveNorm) : inL;
            const Sample excR = hasDrive ? (math::fastTanh(inR * drive) * driveNorm) : inR;
            const Sample resL = math::fastTanh(tickBandPass(excL, ic1L_, ic2L_, curA1L_, curA2L_, curA3L_) * 0.85f) * (1.0f / 0.85f);
            const Sample resR = math::fastTanh(tickBandPass(excR, ic1R_, ic2R_, curA1R_, curA2R_, curA3R_) * 0.85f) * (1.0f / 0.85f);
            alignedL[i] = dry * inL + wet * resL;
            alignedR[i] = dry * inR + wet * resR;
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
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return xsimd::reduce_add(v1 * curK_ * curG_);
    }

    Sample sampleRate_{ 48000.0f }, invSampleRate_{ 1.0f / 48000.0f };
    bool initialized_{ false };
    BandBatch ic1L_{ BandBatch(0.0f) }, ic2L_{ BandBatch(0.0f) }, ic1R_{ BandBatch(0.0f) }, ic2R_{ BandBatch(0.0f) };
    BandBatch curA1L_{ BandBatch(0.0f) }, curA2L_{ BandBatch(0.0f) }, curA3L_{ BandBatch(0.0f) };
    BandBatch curA1R_{ BandBatch(0.0f) }, curA2R_{ BandBatch(0.0f) }, curA3R_{ BandBatch(0.0f) };
    BandBatch curK_{ BandBatch(0.1f) }, curG_{ BandBatch(0.0f) };
};

} // namespace shield::dsp
