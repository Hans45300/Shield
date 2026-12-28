#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "common/Simd.h"
#include "dsp/core/ParameterSmoother.h"
#include "dsp/core/PhaseAccumulator.h"
#include "dsp/core/PitchUtils.h"
#include "dsp/shapes/BaseShapes.h"
#include "dsp/shapes/EdgeConditioner.h"
#include "dsp/shapes/ShapeProcessors.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

using namespace shield;
using namespace shield::dsp;
using Catch::Approx;

TEST_CASE("DSP Core - PhaseAccumulator scalar vs SIMD", "[dsp][core]") {
    constexpr Sample dt = 0.0137f;
    constexpr std::size_t numSamples = simd::kWidth * 16;

    PhaseAccumulator accScalar;
    PhaseAccumulator accSimd;

    std::vector<Sample> scalarPhases(numSamples);
    for (std::size_t i = 0; i < numSamples; ++i) {
        scalarPhases[i] = accScalar.tick(dt);
    }

    alignas(simd::kAlignment) std::array<Sample, simd::kWidth> batchOut{};
    for (std::size_t i = 0; i < numSamples; i += simd::kWidth) {
        const auto batch = accSimd.tickBatchConstant(dt);
        simd::store(batchOut.data(), batch);
        for (std::size_t k = 0; k < simd::kWidth; ++k) {
            REQUIRE(batchOut[k] == Approx(scalarPhases[i + k]).margin(1e-5f));
        }
    }
}

TEST_CASE("DSP Core - PitchUtils fastExp2 accuracy and Nyquist clamp", "[dsp][core]") {
    // Vérifie la précision musicale autour de A4 (MIDI 69 = 440 Hz, MIDI 81 = 880 Hz)
    REQUIRE(midiNoteToFrequencyFast(69.0f) == Approx(440.0f).margin(0.01f));
    REQUIRE(midiNoteToFrequencyFast(81.0f) == Approx(880.0f).margin(0.02f));
    REQUIRE(midiNoteToFrequencyFast(57.0f) == Approx(220.0f).margin(0.01f));

    // Vérifie le clamp de sécurité sous Nyquist même avec une note MIDI extrême
    const Sample invSr = 1.0f / 48000.0f;
    const Sample dtExtreme = midiNoteToPhaseIncrement(200.0f, invSr);
    REQUIRE(dtExtreme < 0.5f);
}

TEST_CASE("DSP Core - ParameterSmoother convergence and buffer fill", "[dsp][core]") {
    ParameterSmoother smoother;
    smoother.prepare(48000.0f, 5.0f);
    smoother.reset(0.0f);
    smoother.setTarget(1.0f);

    alignas(simd::kAlignment) std::array<Sample, 1024> buffer{};
    smoother.fillBuffer(buffer.data(), buffer.size());

    REQUIRE(buffer.front() < 0.1f);
    REQUIRE(buffer.back() > 0.98f);
}

TEST_CASE("Shape Engine - All 11 BaseShapes stay within [-1, 1] and match SIMD", "[dsp][shapes]") {
    constexpr std::size_t numPoints = 256;
    constexpr Sample dt = 1.0f / static_cast<Sample>(numPoints);

    for (std::uint8_t s = 0; s < static_cast<std::uint8_t>(BaseShapeType::Count); ++s) {
        const auto type = static_cast<BaseShapeType>(s);

        for (std::size_t i = 0; i < numPoints; i += simd::kWidth) {
            alignas(simd::kAlignment) std::array<Sample, simd::kWidth> phases{};
            alignas(simd::kAlignment) std::array<Sample, simd::kWidth> simdVals{};

            for (std::size_t k = 0; k < simd::kWidth; ++k) {
                phases[k] = static_cast<Sample>(i + k) * dt;
            }

            const auto phaseBatch = simd::load(phases.data());
            const auto outBatch = BaseShapes::evaluate(type, phaseBatch, simd::Batch<Sample>(0.5f), simd::Batch<Sample>(dt), false);
            simd::store(simdVals.data(), outBatch);

            for (std::size_t k = 0; k < simd::kWidth; ++k) {
                const Sample scalarVal = BaseShapes::evaluate(type, phases[k], 0.5f, dt, false);
                REQUIRE(scalarVal >= -1.0001f);
                REQUIRE(scalarVal <= 1.0001f);
                REQUIRE(simdVals[k] == Approx(scalarVal).margin(1e-5f));
            }
        }
    }
}

TEST_CASE("Shape Engine - Sharkfin BLAMP scales with dt and corrects both slope corners", "[dsp][shapes][sharkfin]") {
    constexpr Sample dt = 0.008f;
    constexpr Sample halfDt = dt * 0.5f;
    constexpr std::array<Sample, 3> skews{ 0.05f, 0.5f, 0.99f };

    for (const Sample skew : skews) {
        const Sample rawPeak = BaseShapes::evalSharkfin(skew, skew, dt, false);
        const Sample correctedPeak = BaseShapes::evalSharkfin(skew, skew, dt, true);
        const Sample correctedPeakHalfDt = BaseShapes::evalSharkfin(skew, skew, halfDt, true);
        const Sample rawWrap = BaseShapes::evalSharkfin(0.0f, skew, dt, false);
        const Sample correctedWrap = BaseShapes::evalSharkfin(0.0f, skew, dt, true);
        const Sample correctedWrapHalfDt = BaseShapes::evalSharkfin(0.0f, skew, halfDt, true);

        REQUIRE(std::isfinite(correctedPeak));
        REQUIRE(std::isfinite(correctedWrap));
        REQUIRE(correctedPeak < rawPeak);
        REQUIRE(correctedWrap > rawWrap);

        // Correction BLAMP exacte au coin : -(dS / 2) * dt * polyBlamp(0), avec polyBlamp(0) = -1/3
        const Sample expectedPeakDelta = -dt / (3.0f * (1.0f - skew));
        const Sample expectedWrapDelta = dt / 3.0f * (2.0f / skew + 1.0f / (1.0f - skew));
        REQUIRE((correctedPeak - rawPeak) == Approx(expectedPeakDelta).margin(1e-4f));
        REQUIRE((correctedWrap - rawWrap) == Approx(expectedWrapDelta).margin(1e-4f));
        REQUIRE((correctedPeak - rawPeak) == Approx(2.0f * (correctedPeakHalfDt - rawPeak)).margin(1e-5f));
        REQUIRE((correctedWrap - rawWrap) == Approx(2.0f * (correctedWrapHalfDt - rawWrap)).margin(1e-5f));
    }
}

TEST_CASE("Shape Engine - Stepped maps normalized parameter to 2 through 32 levels", "[dsp][shapes][stepped]") {
    constexpr std::size_t numPoints = 256;
    auto countLevels = [](Sample normalizedParam) {
        std::vector<Sample> levels;
        for (std::size_t i = 0; i < numPoints; ++i) {
            const Sample phase =
                static_cast<Sample>(i) / static_cast<Sample>(numPoints);
            const Sample value = BaseShapes::evalStepped(phase, normalizedParam);
            if (std::none_of(levels.begin(), levels.end(),
                             [value](Sample candidate) {
                                 return std::abs(candidate - value) < 1e-5f;
                             })) {
                levels.push_back(value);
            }
        }
        return levels.size();
    };

    REQUIRE(countLevels(0.0f) == 2);
    REQUIRE(countLevels(0.5f) == 17);
    REQUIRE(countLevels(1.0f) == 32);
}

TEST_CASE("Shape Engine - EdgeConditioner + Fold produces rich folding on Square wave", "[dsp][shapes]") {
    constexpr std::size_t numPoints = 256;
    std::array<Sample, numPoints> squareTable{};

    // Génère une onde carrée mathématique pure (-1 et +1)
    for (std::size_t i = 0; i < numPoints; ++i) {
        const Sample phase = static_cast<Sample>(i) / static_cast<Sample>(numPoints);
        squareTable[i] = BaseShapes::evalSquare(phase, 0.0f, false);
    }

    // 1. Sans EdgeConditioner, un Fold (drive = 3.5) sur ±1 ne produit que deux valeurs constantes
    std::vector<Sample> rawFolded;
    for (Sample v : squareTable) {
        rawFolded.push_back(ShapeProcessors::processFold(v, 3.5f));
    }
    const Sample firstVal = rawFolded[0];
    const Sample secondVal = rawFolded[numPoints / 2];
    for (std::size_t i = 0; i < numPoints; ++i) {
        const bool isBinary = (std::abs(rawFolded[i] - firstVal) < 1e-5f) ||
                              (std::abs(rawFolded[i] - secondVal) < 1e-5f);
        REQUIRE(isBinary);
    }

    // 2. Avec EdgeConditioner (micro-slew), le Fold traverse les seuils et crée des passages par zéro
    EdgeConditioner::processPeriodicPreview(squareTable.data(), numPoints, 0.35f);

    int zeroCrossings = 0;
    Sample prev = ShapeProcessors::processFold(squareTable[0], 3.5f);
    for (std::size_t i = 1; i < numPoints; ++i) {
        const Sample cur = ShapeProcessors::processFold(squareTable[i], 3.5f);
        REQUIRE(cur >= -1.0001f);
        REQUIRE(cur <= 1.0001f);
        if ((prev < 0.0f && cur >= 0.0f) || (prev >= 0.0f && cur < 0.0f)) {
            ++zeroCrossings;
        }
        prev = cur;
    }

    // On doit observer plusieurs repliements (plus de 2 passages par zéro sur la période)
    REQUIRE(zeroCrossings >= 4);
}
// À ajouter à la fin de tests/dsp/ShapeEngineTests.cpp :
TEST_CASE("Shape Engine - HarmonicOrgan blends fundamental, octave, and fifth within [-1, 1]", "[dsp][shapes][organ]") {
    constexpr std::size_t numPoints = 256;
    const Sample invN = 1.0f / static_cast<Sample>(numPoints);

    // À shapeParam = 0.5 : wOct = 0.75, wFifth = 0.5 -> présence mesurable des harmoniques 1, 2 et 3
    Sample h1Sin = 0.0f, h2Sin = 0.0f, h3Sin = 0.0f;
    for (std::size_t i = 0; i < numPoints; ++i) {
        const Sample phase = static_cast<Sample>(i) * invN;
        const Sample v = BaseShapes::evalHarmonicOrgan(phase, 0.5f);
        REQUIRE(v >= -1.0001f);
        REQUIRE(v <= 1.0001f);
        h1Sin += v * std::sin(phase * math::kTwoPi);
        h2Sin += v * std::sin(phase * 2.0f * math::kTwoPi);
        h3Sin += v * std::sin(phase * 3.0f * math::kTwoPi);
    }

    REQUIRE(h1Sin * 2.0f * invN == Approx(1.0f / 2.25f).margin(1e-3f));
    REQUIRE(h2Sin * 2.0f * invN == Approx(0.75f / 2.25f).margin(1e-3f));
    REQUIRE(h3Sin * 2.0f * invN == Approx(0.5f / 2.25f).margin(1e-3f));
}
