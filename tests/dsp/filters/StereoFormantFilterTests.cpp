#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "common/Simd.h"
#include "dsp/filters/StereoFormantFilter.h"
#include <array>
#include <cmath>
#include <cstddef>

using namespace shield;
using namespace shield::dsp;
using Catch::Approx;

namespace {

Sample computeRms(const Sample* buf, std::size_t n) noexcept {
    double sum = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        sum += static_cast<double>(buf[i]) * static_cast<double>(buf[i]);
    }
    return static_cast<Sample>(std::sqrt(sum / static_cast<double>(n)));
}

void fillSine(Sample* buf, std::size_t n, Sample freqHz, Sample sampleRate) noexcept {
    constexpr double kTwoPi = 6.28318530717958647692;
    for (std::size_t i = 0; i < n; ++i) {
        buf[i] = static_cast<Sample>(std::sin(kTwoPi * static_cast<double>(freqHz) * static_cast<double>(i) / static_cast<double>(sampleRate)));
    }
}

} // namespace

TEST_CASE("StereoFormantFilter - Bypass and silence stability", "[dsp][formant]") {
    constexpr Sample kSr = 48000.0f;
    constexpr std::size_t kN = 256;
    alignas(simd::kAlignment) std::array<Sample, kN> bufL{}, bufR{};

    StereoFormantFilter filter;
    filter.prepare(kSr);

    FormantBlockParams params{};
    params.enabled = true;
    params.x = 0.3f;
    params.y = 0.7f;
    params.resonance = 0.9f;
    params.mix = 1.0f;

    filter.processBlockStereo(params, bufL.data(), bufR.data(), kN);
    for (std::size_t i = 0; i < kN; ++i) {
        REQUIRE(std::isfinite(bufL[i]));
        REQUIRE(bufL[i] == Approx(0.0f));
        REQUIRE(bufR[i] == Approx(0.0f));
    }
}

TEST_CASE("StereoFormantFilter - Emphasizes formant peak over off-formant frequency", "[dsp][formant]") {
    constexpr Sample kSr = 48000.0f;
    constexpr std::size_t kN = 1024;
    alignas(simd::kAlignment) std::array<Sample, kN> onPeakL{}, onPeakR{}, offPeakL{}, offPeakR{};

    // Voyelle AH (0, 0) : F1 = 730 Hz
    FormantBlockParams params{};
    params.enabled = true;
    params.x = 0.0f;
    params.y = 0.0f;
    params.resonance = 0.7f;
    params.mix = 1.0f;

    fillSine(onPeakL.data(), kN, 730.0f, kSr);
    onPeakR = onPeakL;
    StereoFormantFilter filterOn;
    filterOn.prepare(kSr);
    filterOn.processBlockStereo(params, onPeakL.data(), onPeakR.data(), kN);

    fillSine(offPeakL.data(), kN, 120.0f, kSr);
    offPeakR = offPeakL;
    StereoFormantFilter filterOff;
    filterOff.prepare(kSr);
    filterOff.processBlockStereo(params, offPeakL.data(), offPeakR.data(), kN);

    const Sample rmsOn  = computeRms(onPeakL.data() + 256, kN - 256);
    const Sample rmsOff = computeRms(offPeakL.data() + 256, kN - 256);
    REQUIRE(rmsOn > rmsOff * 4.0f);
}

TEST_CASE("StereoFormantFilter - Stereo spread creates L/R divergence on upper formants", "[dsp][formant]") {
    constexpr Sample kSr = 48000.0f;
    constexpr std::size_t kN = 512;
    alignas(simd::kAlignment) std::array<Sample, kN> bufL{}, bufR{};

    // Signal à 1090 Hz (proche de F2 de AH, sensible au spread)
    fillSine(bufL.data(), kN, 1090.0f, kSr);
    bufR = bufL;

    FormantBlockParams params{};
    params.enabled = true;
    params.x = 0.0f;
    params.y = 0.0f;
    params.resonance = 0.75f;
    params.mix = 1.0f;
    params.spread = 0.0f;

    StereoFormantFilter filter;
    filter.prepare(kSr);
    filter.processBlockStereo(params, bufL.data(), bufR.data(), kN);

    // Avec spread = 0, L et R doivent être strictement identiques
    for (std::size_t i = 0; i < kN; ++i) {
        REQUIRE(bufL[i] == Approx(bufR[i]).margin(1e-6f));
    }

    // Avec spread = 1.0, L et R doivent diverger
    fillSine(bufL.data(), kN, 1090.0f, kSr);
    bufR = bufL;
    params.spread = 1.0f;
    filter.processBlockStereo(params, bufL.data(), bufR.data(), kN);

    double diffEnergy = 0.0;
    for (std::size_t i = 128; i < kN; ++i) {
        const double d = static_cast<double>(bufL[i] - bufR[i]);
        diffEnergy += d * d;
    }
    REQUIRE(diffEnergy > 0.01);
}
TEST_CASE("StereoFormantFilter - All 4 character banks and pre-drive stay bounded and distinct", "[dsp][formant]") {
    constexpr Sample kSr = 48000.0f;
    constexpr std::size_t kN = 1024;
    alignas(simd::kAlignment) std::array<Sample, kN> bufL{}, bufR{};

    StereoFormantFilter filter;
    filter.prepare(kSr);

    FormantBlockParams params{};
    params.enabled = true;
    params.x = 0.25f;
    params.y = 0.75f;
    params.resonance = 0.8f;
    params.drive = 4.5f;
    params.mix = 1.0f;
    params.spread = 0.5f;

    std::array<Sample, 4> bankRms{};
    const std::array<FormantMode, 4> modes = {
        FormantMode::Vocal, FormantMode::Bass, FormantMode::Choir, FormantMode::Robot
    };

    for (std::size_t m = 0; m < modes.size(); ++m) {
        filter.reset();
        params.mode = modes[m];
        fillSine(bufL.data(), kN, 350.0f, kSr);
        bufR = bufL;

        filter.processBlockStereo(params, bufL.data(), bufR.data(), kN);
        for (std::size_t i = 0; i < kN; ++i) {
            REQUIRE(std::isfinite(bufL[i]));
            REQUIRE(std::isfinite(bufR[i]));
            REQUIRE(std::abs(bufL[i]) < 1.5f);
        }
        bankRms[m] = computeRms(bufL.data() + 256, kN - 256);
    }

    REQUIRE(bankRms[0] != Approx(bankRms[1]).margin(1e-3f));
    REQUIRE(bankRms[2] != Approx(bankRms[3]).margin(1e-3f));
}
