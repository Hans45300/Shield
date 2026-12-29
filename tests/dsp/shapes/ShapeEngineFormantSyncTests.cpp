#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "common/Simd.h"
#include "dsp/shapes/ShapeEngine.h"
#include <array>
#include <cmath>
#include <cstddef>

using namespace shield;
using namespace shield::dsp;
using Catch::Approx;

TEST_CASE("ShapeEngine - FormantSync audio-rate shapeParam modulation is continuous and matches scalar", "[dsp][shapes][formantsync]") {
    constexpr Sample kSr = 48000.0f;
    constexpr std::size_t kBlock = 513; // Taille impaire pour tester le reliquat SIMD

    alignas(simd::kAlignment) std::array<Sample, kBlock> phases{};
    alignas(simd::kAlignment) std::array<Sample, kBlock> dts{};
    alignas(simd::kAlignment) std::array<Sample, kBlock> shapeMod{};
    alignas(simd::kAlignment) std::array<Sample, kBlock> blockOut{};

    const Sample dt = 220.0f / kSr;
    Sample p = 0.0f;
    for (std::size_t i = 0; i < kBlock; ++i) {
        phases[i] = p;
        dts[i] = dt;
        p += dt;
        if (p >= 1.0f) p -= 1.0f;

        // Balayage complet [0.06, 0.70] passant par l'origine 0.38 (h = 3.97 -> 4.0)
        const Sample lfo = std::sin(2.0f * 3.14159265f * static_cast<Sample>(i) / static_cast<Sample>(kBlock));
        shapeMod[i] = 0.38f + 0.32f * lfo;
    }

    ShapeChainConfig cfg{};
    cfg.base.type = BaseShapeType::FormantSync;
    cfg.base.shapeParam = 0.38f;
    cfg.base.shapeParamMod = shapeMod.data();
    cfg.base.bandLimited = true;
    cfg.edgeSlewTimeSeconds = 0.00008f;

    ShapeEngine blockEngine;
    blockEngine.prepare(kSr);
    blockEngine.processBlock(cfg, phases.data(), dts.data(), blockOut.data(), kBlock);

    ShapeEngine sampleEngine;
    sampleEngine.prepare(kSr);
    sampleEngine.prepareSample(cfg);
    
    for (std::size_t i = 0; i < kBlock; ++i) {
        REQUIRE(std::isfinite(blockOut[i]));
        REQUIRE(std::abs(blockOut[i]) <= 1.5f);

        const Sample scalarSample = sampleEngine.processSample(cfg, phases[i], dts[i], i);
        REQUIRE(blockOut[i] == Approx(scalarSample).margin(1e-5f));

        if (i > 0) {
            // Aucune discontinuité brusque même au franchissement d'harmoniques entières
            REQUIRE(std::abs(blockOut[i] - blockOut[i - 1]) < 0.25f);
        }
    }
}
