#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "common/Math.h"
#include "common/Random.h"
#include "common/Simd.h"
#include "common/TripleBuffer.h"
#include <array>

using namespace shield;
using Catch::Approx;

TEST_CASE("Common - Math SIMD vs Scalar consistency", "[common][simd]") {
    alignas(simd::kAlignment) std::array<Sample, simd::kWidth> input{};
    alignas(simd::kAlignment) std::array<Sample, simd::kWidth> simdOut{};

    for (std::size_t i = 0; i < simd::kWidth; ++i) {
        input[i] = -1.75f + static_cast<Sample>(i) * 0.65f;
    }

    const auto batchIn = simd::load(input.data());

    SECTION("wrapPhase wraps negative and positive phases into [0, 1[") {
        simd::store(simdOut.data(), math::wrapPhase(batchIn));
        for (std::size_t i = 0; i < simd::kWidth; ++i) {
            const Sample scalar = math::wrapPhase(input[i]);
            REQUIRE(simdOut[i] >= 0.0f);
            REQUIRE(simdOut[i] < 1.0f);
            REQUIRE(simdOut[i] == Approx(scalar).margin(1e-6f));
        }
    }

    SECTION("fastTanh stays bounded in [-1, 1] and matches scalar") {
        simd::store(simdOut.data(), math::fastTanh(batchIn * 3.0f));
        for (std::size_t i = 0; i < simd::kWidth; ++i) {
            const Sample scalar = math::fastTanh(input[i] * 3.0f);
            REQUIRE(simdOut[i] >= -1.0f);
            REQUIRE(simdOut[i] <= 1.0f);
            REQUIRE(simdOut[i] == Approx(scalar).margin(1e-6f));
        }
    }
}

TEST_CASE("Common - DeterministicRandom reproducibility", "[common][random]") {
    DeterministicRandom rngA(42);
    DeterministicRandom rngB(42);
    DeterministicRandom rngDifferent(99);

    for (int i = 0; i < 1000; ++i) {
        const Sample a = rngA.nextBipolar();
        const Sample b = rngB.nextBipolar();
        REQUIRE(a == b);
        REQUIRE(a >= -1.0f);
        REQUIRE(a < 1.0f);
    }

    rngA.setSeed(42);
    REQUIRE(rngA.nextUInt32() != rngDifferent.nextUInt32());
}

TEST_CASE("Common - TripleBuffer lock-free snapshot delivery", "[common][triplebuffer]") {
    struct DummySnapshot {
        int frame{ 0 };
        Sample peak{ 0.0f };
    };

    TripleBuffer<DummySnapshot> tb;
    REQUIRE_FALSE(tb.hasNewData());
    REQUIRE_FALSE(tb.consume());

    // Producteur publie plusieurs états consécutifs avant lecture UI
    tb.writeBuffer() = { 1, 0.25f };
    tb.publish();

    tb.writeBuffer() = { 2, 0.85f };
    tb.publish();

    REQUIRE(tb.hasNewData());
    REQUIRE(tb.consume());
    // L'UI doit récupérer directement le dernier snapshot publié (frame 2)
    REQUIRE(tb.readBuffer().frame == 2);
    REQUIRE(tb.readBuffer().peak == Approx(0.85f));

    // Aucune nouvelle donnée tant que l'audio n'a pas republié
    REQUIRE_FALSE(tb.consume());
}
