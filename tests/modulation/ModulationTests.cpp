#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "common/Simd.h"
#include "modulation/DahdsrEnvelope.h"
#include "modulation/ShapeLfo.h"
#include <array>
#include <cmath>
#include <limits>

using namespace shield;
using namespace shield::mod;
using Catch::Approx;

TEST_CASE("Modulation - DahdsrEnvelope traverses all 6 stages accurately", "[modulation][envelope]") {
    constexpr Sample sampleRate = 1000.0f; // 1 échantillon = 1 ms pour une vérification exacte
    DahdsrEnvelope env;
    env.prepare(sampleRate);

    DahdsrParams p{};
    p.delaySec = 0.010f;   // 10 ms
    p.attackSec = 0.020f;  // 20 ms
    p.holdSec = 0.015f;    // 15 ms
    p.decaySec = 0.025f;   // 25 ms
    p.sustainLevel = 0.6f;
    p.releaseSec = 0.030f; // 30 ms
    p.curve = 0.0f;        // Linéaire

    REQUIRE_FALSE(env.isActive());
    REQUIRE(env.stage() == EnvelopeStage::Idle);

    env.noteOn(p, true);
    REQUIRE(env.isActive());
    REQUIRE(env.stage() == EnvelopeStage::Delay);

    // 1. Pendant Delay (10 échantillons), la valeur doit rester à 0
    for (int i = 0; i < 9; ++i) {
        REQUIRE(env.tick(p) == Approx(0.0f));
    }
    env.tick(p); // 10ème tick -> bascule vers Attack
    REQUIRE(env.stage() == EnvelopeStage::Attack);

    // 2. Attack (20 échantillons) -> atteint 1.0 et bascule vers Hold
    for (int i = 0; i < 20; ++i) {
        env.tick(p);
    }
    REQUIRE(env.currentValue() == Approx(1.0f));
    REQUIRE(env.stage() == EnvelopeStage::Hold);

    // 3. Hold (15 échantillons) -> reste à 1.0 et bascule vers Decay
    for (int i = 0; i < 15; ++i) {
        REQUIRE(env.tick(p) == Approx(1.0f));
    }
    REQUIRE(env.stage() == EnvelopeStage::Decay);

    // 4. Decay (25 échantillons) -> descend jusqu'au Sustain (0.6)
    for (int i = 0; i < 25; ++i) {
        env.tick(p);
    }
    REQUIRE(env.currentValue() == Approx(0.6f));
    REQUIRE(env.stage() == EnvelopeStage::Sustain);

    // 5. NoteOff -> bascule vers Release et revient à 0.0 après 30 échantillons -> Idle
    env.noteOff();
    REQUIRE(env.stage() == EnvelopeStage::Release);

    for (int i = 0; i < 30; ++i) {
        env.tick(p);
    }
    REQUIRE(env.currentValue() == Approx(0.0f));
    REQUIRE(env.stage() == EnvelopeStage::Idle);
    REQUIRE_FALSE(env.isActive());
}

TEST_CASE("Modulation - DahdsrEnvelope starts at zero and retriggers continuously", "[modulation][envelope]") {
    constexpr Sample sampleRate = 1000.0f;
    DahdsrEnvelope env;
    env.prepare(sampleRate);

    DahdsrParams p{};
    p.delaySec = 0.0f;
    p.attackSec = 0.010f;
    p.decaySec = 0.010f;
    p.sustainLevel = 0.5f;
    p.releaseSec = 0.010f;

    env.noteOn(p, true);
    REQUIRE(env.tick(p) == Approx(0.0f));

    for (int i = 0; i < 5; ++i) {
        env.tick(p);
    }
    const Sample valueBeforeRetrigger = env.currentValue();
    REQUIRE(valueBeforeRetrigger > 0.0f);
    REQUIRE(valueBeforeRetrigger < 1.0f);

    env.noteOn(p, true);
    REQUIRE(env.tick(p) == Approx(valueBeforeRetrigger).margin(1e-6f));
    REQUIRE(env.tick(p) > valueBeforeRetrigger);

    env.noteOff();
    const Sample releaseStart = env.currentValue();
    REQUIRE(env.tick(p) == Approx(releaseStart).margin(1e-6f));
    REQUIRE(env.tick(p) < releaseStart);
}

TEST_CASE("Modulation - DahdsrEnvelope keeps invalid public inputs finite", "[modulation][envelope][edge]") {
    constexpr Sample nan = std::numeric_limits<Sample>::quiet_NaN();
    DahdsrEnvelope env;
    env.prepare(48000.0f);

    DahdsrParams p{};
    p.delaySec = nan;
    p.attackSec = 0.01f;
    p.sustainLevel = nan;
    p.curve = nan;
    env.noteOn(p, true);

    for (int i = 0; i < 2048; ++i) {
        REQUIRE(std::isfinite(env.tick(p)));
    }
}

TEST_CASE("Modulation - ShapeLfo shares ShapeEngine and supports Bipolar/Unipolar/OneShot", "[modulation][lfo]") {
    constexpr Sample sampleRate = 1000.0f;
    constexpr std::size_t oddBlockSize = 137;

    ShapeLfo lfo;
    lfo.prepare(sampleRate);

    ShapeLfoParams params{};
    params.shapeChain.base.type = dsp::BaseShapeType::Triangle;
    // Ajout d'un Fold sur le LFO pour valider l'unification avec le ShapeEngine
    params.shapeChain.processors[0] = { dsp::ShapeProcessorType::Fold, true, 2.0f, 0.0f };
    params.rateHz = 5.0f; // 200 échantillons par cycle à 1 kHz
    params.retrigger = true;

    alignas(simd::kAlignment) std::array<Sample, 256> buffer{};

    SECTION("Bipolar output stays in [-1, 1] and Unipolar stays in [0, 1]") {
        params.bipolar = true;
        lfo.noteOn(params);
        lfo.fillBuffer(params, buffer.data(), oddBlockSize);

        bool hasNegative = false;
        for (std::size_t i = 0; i < oddBlockSize; ++i) {
            REQUIRE(buffer[i] >= -1.0001f);
            REQUIRE(buffer[i] <= 1.0001f);
            if (buffer[i] < -0.1f) hasNegative = true;
        }
        REQUIRE(hasNegative);

        params.bipolar = false;
        lfo.noteOn(params);
        lfo.fillBuffer(params, buffer.data(), oddBlockSize);

        for (std::size_t i = 0; i < oddBlockSize; ++i) {
            REQUIRE(buffer[i] >= -0.0001f);
            REQUIRE(buffer[i] <= 1.0001f);
        }
    }

    SECTION("OneShot stops at the end of a single cycle") {
        params.shapeChain.processors[0].enabled = false;
        params.shapeChain.base.type = dsp::BaseShapeType::Saw;
        params.bipolar = false;
        params.oneShot = true;
        params.rateHz = 10.0f; // 100 échantillons = 1 cycle complet à 1 kHz

        lfo.noteOn(params);
        lfo.fillBuffer(params, buffer.data(), 150);

        // À partir de l'échantillon 105, le cycle est terminé et bloqué en fin de course (~1.0)
        for (std::size_t i = 105; i < 150; ++i) {
            REQUIRE(buffer[i] == Approx(1.0f).margin(0.01f));
        }
    }
}
