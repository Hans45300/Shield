#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "dsp/effects/StereoDelayEffect.h"
#include <array>
#include <cmath>
#include <memory>

using namespace shield;
using namespace shield::dsp;
using Catch::Approx;

TEST_CASE("StereoDelayEffect - All 5 modes produce clean delayed echoes with polyrhythmic L/R timing", "[dsp][effects][delay]") {
    constexpr Sample kSr = 48000.0f;
    constexpr std::size_t kBlock = 512;

    auto delayPtr = std::make_unique<StereoDelayEffect>();
    auto& delay = *delayPtr;
    delay.prepare(kSr);

    DelayParams p{};
    p.enabled = true;
    p.tempoSync = false;
    p.timeMs = 40.0f; // 1920 samples à 48 kHz
    p.feedback = 0.5f;
    p.toneHz = 8000.0f;
    p.mix = 1.0f;

    const std::array<DelayMode, 6> modes = {
        DelayMode::Stereo, DelayMode::PingPong, DelayMode::Tape,
        DelayMode::DualPoly34, DelayMode::GoldenRatio, DelayMode::Diffusion
    };

    for (auto mode : modes) {
        delay.reset();
        p.mode = mode;

        std::array<Sample, kBlock> bufL{}, bufR{};
        bufL[0] = 0.8f;
        bufR[0] = 0.8f;

        for (int b = 0; b < 8; ++b) {
            if (b > 0) { bufL.fill(0.0f); bufR.fill(0.0f); }
            delay.processBlock(p, bufL.data(), bufR.data(), kBlock);
            for (std::size_t i = 0; i < kBlock; ++i) {
                REQUIRE(std::isfinite(bufL[i]));
                REQUIRE(std::isfinite(bufR[i]));
                REQUIRE(std::abs(bufL[i]) <= 2.0f);
            }
        }
    }

    // Vérification du ratio 3:4 en mode DualPoly34 : l'écho droit arrive avant l'écho gauche
    delay.reset();
    p.mode = DelayMode::DualPoly34;
    p.timeMs = 40.0f; // L = 1920 samples (bloc 3), R = 1440 samples (bloc 2)
    std::array<Sample, kBlock> polyL{}, polyR{};

    // Chauffe de modeFade_ et mixSmoother_ sur 6 blocs silencieux (~64 ms)
    for (int w = 0; w < 6; ++w) {
        polyL.fill(0.0f); polyR.fill(0.0f);
        delay.processBlock(p, polyL.data(), polyR.data(), kBlock);
    }

    polyL.fill(0.0f); polyR.fill(0.0f);
    polyL[0] = 0.9f; polyR[0] = 0.9f;

    double energyR_at_30ms = 0.0;
    double energyL_at_30ms = 0.0;
    for (int b = 0; b < 3; ++b) {
        if (b > 0) { polyL.fill(0.0f); polyR.fill(0.0f); }
        delay.processBlock(p, polyL.data(), polyR.data(), kBlock);
        if (b == 2) { // samples 1024..1535 (contient 1440 = 30ms, avant 1920 = 40ms)
            for (std::size_t i = 256; i < kBlock; ++i) {
                energyR_at_30ms += polyR[i] * polyR[i];
                energyL_at_30ms += polyL[i] * polyL[i];
            }
        }
    }
    REQUIRE(energyR_at_30ms > 0.05);
    REQUIRE(energyL_at_30ms < 1e-4);
}
TEST_CASE("StereoDelayEffect - Modulation depth introduces pitch drift on standard delay modes", "[dsp][effects][delay]") {
    constexpr Sample kSr = 48000.0f;
    constexpr std::size_t kBlock = 512;

    auto delayPtr = std::make_unique<StereoDelayEffect>();
    auto& delay = *delayPtr;
    delay.prepare(kSr);

    DelayParams p{};
    p.enabled = true;
    p.mode = DelayMode::Stereo;
    p.tempoSync = false;
    p.timeMs = 20.0f;
    p.feedback = 0.0f;
    p.toneHz = 12000.0f;
    p.mix = 1.0f;

    auto renderWithMod = [&](Sample modVal) {
        delay.reset();
        p.modDepth = modVal;
        std::array<Sample, kBlock> bufL{}, bufR{};
        for (int b = 0; b < 6; ++b) {
            for (std::size_t i = 0; i < kBlock; ++i) {
                const Sample s = 0.6f * std::sin(2.0f * 3.14159265f * 880.0f * static_cast<Sample>(b * kBlock + i) / kSr);
                bufL[i] = s;
                bufR[i] = s;
            }
            delay.processBlock(p, bufL.data(), bufR.data(), kBlock);
        }
        return bufL;
    };

    const auto clean = renderWithMod(0.0f);
    const auto modulated = renderWithMod(1.0f);

    double diffSq = 0.0;
    for (std::size_t i = 0; i < kBlock; ++i) {
        REQUIRE(std::isfinite(modulated[i]));
        const double d = static_cast<double>(modulated[i] - clean[i]);
        diffSq += d * d;
    }
    REQUIRE(diffSq > 0.5);
}
