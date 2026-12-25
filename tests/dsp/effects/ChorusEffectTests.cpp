#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "dsp/effects/ChorusEffect.h"
#include <algorithm>
#include <array>
#include <cmath>

using namespace shield;
using namespace shield::dsp;
using Catch::Approx;

TEST_CASE("ChorusEffect - All 6 modes remain bounded and Dimension preserves mono compatibility", "[dsp][effects][chorus]") {
    constexpr Sample kSr = 48000.0f;
    constexpr std::size_t kBlock = 512;

    ChorusEffect chorus;
    chorus.prepare(kSr);

    ChorusParams p{};
    p.enabled = true;
    p.rateHz = 1.8f;
    p.depth = 0.7f;
    p.feedback = 0.35f;
    p.mix = 1.0f;

    const std::array<ChorusMode, 7> modes = {
        ChorusMode::Classic2Voice, ChorusMode::Ensemble4Voice, ChorusMode::Flanger,
        ChorusMode::Phaser6Stage, ChorusMode::Dimension, ChorusMode::Vibrato,
        ChorusMode::BbdVintage
    };

    for (auto mode : modes) {
        chorus.reset();
        p.mode = mode;

        std::array<Sample, kBlock> bufL{}, bufR{};
        for (std::size_t i = 0; i < kBlock; ++i) {
            const Sample s = 0.5f * std::sin(2.0f * 3.14159265f * 330.0f * static_cast<Sample>(i) / kSr);
            bufL[i] = s;
            bufR[i] = s;
        }

        chorus.processBlock(p, bufL.data(), bufR.data(), kBlock);
        for (std::size_t i = 0; i < kBlock; ++i) {
            REQUIRE(std::isfinite(bufL[i]));
            REQUIRE(std::isfinite(bufR[i]));
            REQUIRE(std::abs(bufL[i]) <= 2.0f);
        }
    }

    // Mode Dimension sur signal mono : L + R doit rester égal à 2 * dry (annulation parfaite en mono)
    chorus.reset();
    p.mode = ChorusMode::Dimension;
    constexpr std::size_t kDimBlock = 4096;
    std::array<Sample, kDimBlock> monoL{}, monoR{}, orig{};
    for (std::size_t i = 0; i < kDimBlock; ++i) {
        orig[i] = 0.4f * std::sin(2.0f * 3.14159265f * 440.0f * static_cast<Sample>(i) / kSr);
        monoL[i] = orig[i];
        monoR[i] = orig[i];
    }
    chorus.processBlock(p, monoL.data(), monoR.data(), kDimBlock);
    monoL = orig;
    monoR = orig;
    chorus.processBlock(p, monoL.data(), monoR.data(), kDimBlock);
    for (std::size_t i = 0; i < kDimBlock; ++i) {
        REQUIRE((monoL[i] + monoR[i]) == Approx(2.0f * orig[i]).margin(1e-4f));
    }
}

TEST_CASE("ChorusEffect - Ensemble4Voice stays continuous across LFO phase wrap", "[dsp][effects][chorus][click]") {
    // Régression : les voix 3/4 de l'Ensemble dérivaient leur phase de phase_ * 1.37,
    // provoquant un saut du temps de retard (~4.6 ms ici) à chaque rebouclage du LFO principal.
    constexpr Sample kSr = 48000.0f;
    constexpr std::size_t kBlock = 512;
    constexpr std::size_t kWarmupBlocks = 32;  // bascule de mode (fondu 5 ms) + lissages stabilisés
    constexpr std::size_t kMeasureBlocks = 60; // ~5 rebouclages à 8 Hz (un toutes les 6000 samples)
    constexpr double kToneInc = 110.0 / 48000.0;
    constexpr Sample kAmp = 0.5f;

    ChorusEffect chorus;
    chorus.prepare(kSr);

    ChorusParams p{};
    p.enabled = true;
    p.mode = ChorusMode::Ensemble4Voice;
    p.rateHz = 8.0f;
    p.depth = 1.0f;
    p.feedback = 0.0f;
    p.mix = 1.0f;

    std::array<Sample, kBlock> bufL{}, bufR{};
    double tonePhase = 0.0;
    auto renderBlock = [&]() {
        for (std::size_t i = 0; i < kBlock; ++i) {
            const auto s = static_cast<Sample>(kAmp * std::sin(2.0 * 3.14159265358979 * tonePhase));
            bufL[i] = s;
            bufR[i] = s;
            tonePhase += kToneInc;
            if (tonePhase >= 1.0) tonePhase -= 1.0;
        }
        chorus.processBlock(p, bufL.data(), bufR.data(), kBlock);
    };

    for (std::size_t b = 0; b < kWarmupBlocks; ++b) renderBlock();

    Sample prevL = bufL[kBlock - 1], prevR = bufR[kBlock - 1];
    Sample maxStep = 0.0f;
    for (std::size_t b = 0; b < kMeasureBlocks; ++b) {
        renderBlock();
        for (std::size_t i = 0; i < kBlock; ++i) {
            REQUIRE(std::isfinite(bufL[i]));
            REQUIRE(std::isfinite(bufR[i]));
            maxStep = std::max(maxStep, std::max(std::abs(bufL[i] - prevL), std::abs(bufR[i] - prevR)));
            prevL = bufL[i];
            prevR = bufR[i];
        }
    }

    // Pente nominale max ~ A * 2pi * f / sr * (1 + Doppler) ~ 0.009 ; un rebouclage discontinu produit > 0.3.
    REQUIRE(maxStep < 0.03f);
}
TEST_CASE("ChorusEffect - Stereo spread controls L/R phase divergence from mono to wide", "[dsp][effects][chorus]") {
    constexpr Sample kSr = 48000.0f;
    constexpr std::size_t kBlock = 1024;

    ChorusEffect chorus;
    chorus.prepare(kSr);

    ChorusParams p{};
    p.enabled = true;
    p.mode = ChorusMode::Classic2Voice;
    p.rateHz = 2.5f;
    p.depth = 0.8f;
    p.feedback = 0.0f;
    p.mix = 1.0f;

    auto measureSideEnergy = [&](Sample spreadVal) {
        chorus.reset();
        p.spread = spreadVal;
        std::array<Sample, kBlock> bufL{}, bufR{};
        double sideSq = 0.0;
        for (int b = 0; b < 4; ++b) {
            for (std::size_t i = 0; i < kBlock; ++i) {
                const Sample s = 0.5f * std::sin(2.0f * 3.14159265f * 330.0f * static_cast<Sample>(b * kBlock + i) / kSr);
                bufL[i] = s;
                bufR[i] = s;
            }
            chorus.processBlock(p, bufL.data(), bufR.data(), kBlock);
        }
        for (std::size_t i = 0; i < kBlock; ++i) {
            const double diff = static_cast<double>(bufL[i] - bufR[i]);
            sideSq += diff * diff;
        }
        return sideSq;
    };

    const double monoSide = measureSideEnergy(0.0f);
    const double wideSide = measureSideEnergy(1.0f);

    REQUIRE(monoSide < 1e-6);
    REQUIRE(wideSide > 1.0);
}
