#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "dsp/filters/DiodeFilter.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <iostream>
#include <numbers>
#include <span>
#include <vector>

using namespace shield;
using namespace shield::dsp;

namespace {

constexpr std::size_t kRate = 48000;
constexpr std::size_t kWindow = kRate / 20;

double rms(std::span<const Sample> samples) {
    double energy = 0.0;
    for (const double x : samples) {
        energy += x * x;
    }
    return std::sqrt(energy / static_cast<double>(samples.size()));
}

Sample peakOf(std::span<const Sample> samples) {
    Sample peak = 0.0f;
    for (std::size_t i = 0; i < samples.size(); ++i) {
        if (!std::isfinite(samples[i])) {
            FAIL("Non-finite Diode output at sample " << i);
        }
        peak = std::max(peak, std::abs(samples[i]));
    }
    return peak;
}

struct SelfOscillation {
    double hz = 0.0;
    double lateRms = 0.0;
    Sample peak = 0.0f;
};

// Res = 1 depuis une impulsion de 0,01 : le régime établi est atteint avant 3 s dès 220 Hz.
SelfOscillation measureSelfOscillation(DiodeFilter& filter, std::size_t sampleRate,
                                       Sample cutoff, Sample drive) {
    filter.prepare(static_cast<Sample>(sampleRate));
    std::vector<Sample> output(3 * sampleRate, 0.0f);
    output.front() = 0.01f;
    filter.processBlock(cutoff, 1.0f, drive, nullptr, output.data(), output.size());

    const auto lastHalfSecond = std::span<const Sample>{ output }.last(sampleRate / 2);
    std::size_t crossings = 0;
    for (std::size_t i = 1; i < lastHalfSecond.size(); ++i) {
        if ((lastHalfSecond[i] < 0.0f) != (lastHalfSecond[i - 1] < 0.0f)) {
            ++crossings;
        }
    }
    // Sur 0,5 s, le nombre de passages par zéro est égal à la fréquence en Hz.
    return { static_cast<double>(crossings), rms(lastHalfSecond.last(sampleRate / 20)), peakOf(output) };
}

} // namespace

TEST_CASE("DiodeFilter - Small-signal impulse response matches magnitudeAt",
          "[dsp][filters][diode][response]") {
    constexpr Sample rate = static_cast<Sample>(kRate);
    constexpr Sample amplitude = 0.001f;
    // Résonances sous le seuil d'auto-oscillation (res ≈ 0,968).
    for (const Sample cutoff : { 1000.0f, 6000.0f }) {
        for (const Sample resonance : { 0.0f, 0.34f, 0.68f, 0.9f }) {
            DiodeFilter filter;
            filter.prepare(rate);
            std::array<Sample, 4096> impulse{};
            impulse.front() = amplitude;
            filter.processBlock(cutoff, resonance, 1.0f, nullptr, impulse.data(), impulse.size());

            for (const Sample hz : { 0.0f, cutoff, 2.0f * cutoff }) {
                CAPTURE(cutoff, resonance, hz);
                const double phaseStep = -2.0 * std::numbers::pi * hz / rate;
                std::complex<double> response{};
                for (std::size_t i = 0; i < impulse.size(); ++i) {
                    response += std::polar(1.0, phaseStep * static_cast<double>(i))
                              * static_cast<double>(impulse[i]);
                }
                const double expected = DiodeFilter::magnitudeAt(cutoff, resonance, hz, rate);
                REQUIRE(std::abs(response) / amplitude == Catch::Approx(expected).epsilon(0.002));
            }
        }
    }
}

TEST_CASE("DiodeFilter - Impulse decays below the self-oscillation threshold",
          "[dsp][filters][diode][impulse]") {
    for (const Sample cutoff : { 220.0f, 1650.0f, 10000.0f }) {
        for (const Sample resonance : { 0.0f, 0.34f, 0.68f, 0.84f, 0.95f }) {
            CAPTURE(cutoff, resonance);
            DiodeFilter filter;
            filter.prepare(static_cast<Sample>(kRate));
            std::vector<Sample> impulse(1 + 2 * kRate, 0.0f);
            impulse.front() = 0.8f;
            filter.processBlock(cutoff, resonance, 1.35f, nullptr, impulse.data(), impulse.size());

            const std::span<const Sample> output{ impulse };
            REQUIRE(peakOf(output) < 1.0f);
            REQUIRE(rms(output.last(kWindow)) < 1.0e-6);
        }
    }
}

TEST_CASE("DiodeFilter - Maximum resonance self-oscillates at the cutoff with a bounded level",
          "[dsp][filters][diode][self-oscillation]") {
    for (const Sample cutoff : { 220.0f, 1650.0f, 10000.0f }) {
        for (const Sample drive : { 1.0f, 1.35f, 2.9f }) {
            CAPTURE(cutoff, drive);
            DiodeFilter filter;
            const SelfOscillation osc = measureSelfOscillation(filter, kRate, cutoff, drive);
            std::cout << "[diode] self-oscillation cutoff_hz=" << cutoff << " drive=" << drive
                      << " late_rms=" << osc.lateRms << " osc_hz=" << osc.hz << '\n';
            REQUIRE(osc.peak < 1.0f);
            REQUIRE(osc.lateRms > 0.05);
            REQUIRE(osc.hz == Catch::Approx(cutoff).epsilon(0.01));

            filter.reset();
            std::array<Sample, 256> silence{};
            filter.processBlock(cutoff, 1.0f, drive, nullptr, silence.data(), silence.size());
            REQUIRE(std::all_of(silence.begin(), silence.end(), [](Sample x) { return x == 0.0f; }));
        }
    }
}

TEST_CASE("DiodeFilter - Self-oscillation level and tuning hold across the keyboard and sample rates",
          "[dsp][filters][diode][self-oscillation]") {
    double minRms = 1.0e9;
    double maxRms = 0.0;
    for (const std::size_t sampleRate : { std::size_t{ 44100 }, std::size_t{ 48000 }, std::size_t{ 96000 } }) {
        for (const Sample cutoff : { 220.0f, 880.0f, 3520.0f }) {
            CAPTURE(sampleRate, cutoff);
            DiodeFilter filter;
            const SelfOscillation osc = measureSelfOscillation(filter, sampleRate, cutoff, 1.0f);
            std::cout << "[diode] self-oscillation sample_rate=" << sampleRate << " cutoff_hz=" << cutoff
                      << " late_rms=" << osc.lateRms << " osc_hz=" << osc.hz << '\n';
            REQUIRE(osc.hz == Catch::Approx(cutoff).epsilon(0.01));
            minRms = std::min(minRms, osc.lateRms);
            maxRms = std::max(maxRms, osc.lateRms);
        }
    }
    // Écart total inférieur à 1 dB ; une saturation à la cadence des échantillons
    // (niveau ∝ √(fc/fs)) donnait environ 15 dB sur cette grille.
    REQUIRE(maxRms / minRms < 1.122);
}

TEST_CASE("DiodeFilter - Full-keyboard cutoff sweep stays bounded",
          "[dsp][filters][diode][keyboard]") {
    constexpr std::size_t numSamples = 4096;
    for (const Sample resonance : { 0.68f, 0.84f, 1.0f }) {
        CAPTURE(resonance);
        DiodeFilter filter;
        filter.prepare(static_cast<Sample>(kRate));
        std::array<Sample, numSamples> signal{};
        std::array<Sample, numSamples> cutoff{};
        for (std::size_t i = 0; i < numSamples; ++i) {
            const Sample midiNote = 24.0f
                + 84.0f * static_cast<Sample>(i) / static_cast<Sample>(numSamples - 1);
            cutoff[i] = std::clamp(220.0f * std::pow(2.0f, (midiNote - 60.0f) / 12.0f), 20.0f, 20000.0f);
            signal[i] = (i % 64 == 0) ? 0.5f : 0.0f;
        }
        filter.processBlock(220.0f, resonance, 1.35f, cutoff.data(), signal.data(), numSamples);
        REQUIRE(peakOf(signal) < 2.0f);
    }
}
