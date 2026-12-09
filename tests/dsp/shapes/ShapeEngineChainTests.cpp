#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "common/Simd.h"
#include "dsp/shapes/ShapeEngine.h"
#include <array>
#include <cmath>
#include <vector>

using namespace shield;
using namespace shield::dsp;
using Catch::Approx;

TEST_CASE("ShapeEngine - processBlock matches evaluatePreview on complex chain", "[dsp][shapes][engine]") {
    constexpr std::size_t numPoints = 256;

    ShapeChainConfig config{};
    config.base.type = BaseShapeType::Triangle;
    config.base.shapeParam = 0.5f;
    config.base.bandLimited = false; // Mode pur pour comparaison exacte avec le preview UI

    // Chaîne : PhaseOffset -> Skew -> Bend -> Fold
    config.processors[0] = { ShapeProcessorType::PhaseOffset, true, 0.15f, 0.0f };
    config.processors[1] = { ShapeProcessorType::Skew, true, 0.35f, 0.0f };
    config.processors[2] = { ShapeProcessorType::Bend, true, 0.4f, 0.0f };
    config.processors[3] = { ShapeProcessorType::Fold, true, 2.2f, 0.0f };

    // 1. Calcul statique pour l'UI
    std::array<Sample, numPoints> previewCurve{};
    ShapeEngine::evaluatePreview(config, previewCurve);

    // 2. Calcul temps réel par bloc via ShapeEngine
    alignas(simd::kAlignment) std::array<Sample, numPoints> phases{};
    alignas(simd::kAlignment) std::array<Sample, numPoints> dts{};
    alignas(simd::kAlignment) std::array<Sample, numPoints> blockOut{};

    for (std::size_t i = 0; i < numPoints; ++i) {
        phases[i] = static_cast<Sample>(i) / static_cast<Sample>(numPoints);
        dts[i] = 0.0f;
    }

    ShapeEngine engine;
    engine.prepare(48000.0f);
    engine.processBlock(config, phases.data(), dts.data(), blockOut.data(), numPoints);

    for (std::size_t i = 0; i < numPoints; ++i) {
        REQUIRE(blockOut[i] >= -1.0001f);
        REQUIRE(blockOut[i] <= 1.0001f);
        REQUIRE(blockOut[i] == Approx(previewCurve[i]).margin(1e-5f));
    }
}

TEST_CASE("ShapeEngine - Audio-rate modulation and odd block sizes", "[dsp][shapes][engine][audiorate]") {
    // Taille volontairement non multiple de simd::kWidth (4 ou 8) pour tester le reliquat scalaire
    constexpr std::size_t oddBlockSize = 137;

    ShapeChainConfig config{};
    config.base.type = BaseShapeType::Sine;
    config.base.bandLimited = true;
    config.processors[0] = { ShapeProcessorType::PhaseStretch, true, 1.0f, 0.0f };
    config.processors[1] = { ShapeProcessorType::Fold, true, 1.0f, 0.0f };

    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> phases{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> dts{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> foldModBuffer{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> stretchModBuffer{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> output{};

    for (std::size_t i = 0; i < oddBlockSize; ++i) {
        const Sample norm = static_cast<Sample>(i) / static_cast<Sample>(oddBlockSize);
        phases[i] = norm;
        dts[i] = 1.0f / static_cast<Sample>(oddBlockSize);
        // Modulation audio-rate croissante sur le bloc
        foldModBuffer[i] = 1.0f + norm * 3.0f;
        stretchModBuffer[i] = 1.0f + norm * 1.5f;
    }

    ShapeAudioRateMod audioMod{};
    audioMod.fold = foldModBuffer.data();
    audioMod.phaseStretch = stretchModBuffer.data();

    ShapeEngine engine;
    engine.prepare(48000.0f);
    engine.processBlock(config, phases.data(), dts.data(), output.data(), oddBlockSize, audioMod);

    for (std::size_t i = 0; i < oddBlockSize; ++i) {
        REQUIRE(std::isfinite(output[i]));
        REQUIRE(output[i] >= -1.0001f);
        REQUIRE(output[i] <= 1.0001f);
    }
}

TEST_CASE("ShapeEngine - Processor ordering changes output deterministically", "[dsp][shapes][engine]") {
    constexpr std::size_t numPoints = 128;

    ShapeChainConfig foldThenClip{};
    foldThenClip.base.type = BaseShapeType::Sine;
    foldThenClip.base.bandLimited = false;
    foldThenClip.processors[0] = { ShapeProcessorType::Fold, true, 3.0f, 0.0f };
    foldThenClip.processors[1] = { ShapeProcessorType::Clip, true, 2.0f, 0.0f }; // Hard clip à 2x après fold

    ShapeChainConfig clipThenFold = foldThenClip;
    std::swap(clipThenFold.processors[0], clipThenFold.processors[1]);

    std::array<Sample, numPoints> curveA{};
    std::array<Sample, numPoints> curveB{};

    ShapeEngine::evaluatePreview(foldThenClip, curveA);
    ShapeEngine::evaluatePreview(clipThenFold, curveB);

    bool hasDifference = false;
    for (std::size_t i = 0; i < numPoints; ++i) {
        if (std::abs(curveA[i] - curveB[i]) > 1e-3f) {
            hasDifference = true;
            break;
        }
    }
    REQUIRE(hasDifference);
}
