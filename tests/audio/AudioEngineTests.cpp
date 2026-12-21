#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "audio/AudioEngine.h"
#include "common/Simd.h"
#include "midi/MidiProcessor.h"
#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

using namespace shield;
using namespace shield::audio;
using namespace shield::params;
using Catch::Approx;

TEST_CASE("MidiProcessor - Manual MPE state and RPN configuration stay synchronized", "[midi][mpe]") {
    ParameterStore store;
    midi::MidiCcMap midiMap;
    midi::MidiProcessor midiProcessor;
    auto engine = std::make_unique<AudioEngine>();
    engine->prepare(48000.0f);

    REQUIRE_FALSE(midiProcessor.isMpeEnabled());
    midiProcessor.setMpeEnabled(true);
    REQUIRE(midiProcessor.isMpeEnabled());
    midiProcessor.setMpeEnabled(false);
    REQUIRE_FALSE(midiProcessor.isMpeEnabled());

    const auto sendController = [&](int controller, int value) {
        midiProcessor.processMessage(juce::MidiMessage::controllerEvent(1, controller, value),
                                     midiMap, store, *engine);
    };
    sendController(101, 0);
    sendController(100, 6);
    sendController(6, 15);
    REQUIRE(midiProcessor.isMpeEnabled());

    midiProcessor.setMpeEnabled(false);
    REQUIRE_FALSE(midiProcessor.isMpeEnabled());
    sendController(6, 15);
    REQUIRE(midiProcessor.isMpeEnabled());
    sendController(6, 0);
    REQUIRE_FALSE(midiProcessor.isMpeEnabled());

    midiProcessor.setMpeEnabled(true);
    midiProcessor.processMessage(juce::MidiMessage::allSoundOff(1), midiMap, store, *engine);
    REQUIRE_FALSE(midiProcessor.isMpeEnabled());
}

TEST_CASE("MidiProcessor - MPE is available only in direct poly mode", "[midi][mpe]") {
    ParameterStore store;
    midi::MidiCcMap midiMap;
    midi::MidiProcessor midiProcessor;
    auto engine = std::make_unique<AudioEngine>();
    engine->prepare(48000.0f);

    const auto sendController = [&](int controller, int value) {
        midiProcessor.processMessage(juce::MidiMessage::controllerEvent(1, controller, value),
                                     midiMap, store, *engine);
    };
    sendController(101, 0);
    sendController(100, 6);
    sendController(6, 15);
    REQUIRE(midiProcessor.isMpeEnabled());

    SECTION("Mono") { store.setBaseValue(ParamId::VoiceMode, static_cast<Sample>(VoiceMode::Mono)); }
    SECTION("Legato") { store.setBaseValue(ParamId::VoiceMode, static_cast<Sample>(VoiceMode::Legato)); }
    SECTION("Arpeggiator in poly") { store.setBaseValue(ParamId::ArpEnabled, 1.0f); }

    REQUIRE_FALSE(midiProcessor.isMpeAvailable(store));
    REQUIRE_FALSE(midiProcessor.syncMpeMode(store));
    REQUIRE_FALSE(midiProcessor.isMpeEnabled());
    sendController(6, 15);
    REQUIRE_FALSE(midiProcessor.isMpeEnabled());

    store.setBaseValue(ParamId::VoiceMode, static_cast<Sample>(VoiceMode::Poly));
    store.setBaseValue(ParamId::ArpEnabled, 0.0f);
    REQUIRE(midiProcessor.isMpeAvailable(store));
    REQUIRE_FALSE(midiProcessor.syncMpeMode(store));
    sendController(6, 15);
    REQUIRE(midiProcessor.isMpeEnabled());
}

TEST_CASE("MidiProcessor - CC74 bypasses MIDI mappings only while MPE is enabled", "[midi][mpe]") {
    ParameterStore store;
    midi::MidiCcMap midiMap;
    midi::MidiProcessor midiProcessor;
    auto engine = std::make_unique<AudioEngine>();
    engine->prepare(48000.0f);

    midiMap.assign(1, 74, ParamId::Osc1Level);
    midiMap.assign(2, 74, ParamId::Osc2Level);
    const auto sendSlide = [&](int channel, int value) {
        midiProcessor.processMessage(juce::MidiMessage::controllerEvent(channel, 74, value),
                                     midiMap, store, *engine);
    };

    sendSlide(1, 127);
    sendSlide(2, 127);
    REQUIRE(store.getNormalizedValue(ParamId::Osc1Level) == Approx(1.0f));
    REQUIRE(store.getNormalizedValue(ParamId::Osc2Level) == Approx(1.0f));

    midiProcessor.setMpeEnabled(true);
    sendSlide(1, 0);
    sendSlide(2, 0);
    REQUIRE(store.getNormalizedValue(ParamId::Osc1Level) == Approx(1.0f));
    REQUIRE(store.getNormalizedValue(ParamId::Osc2Level) == Approx(1.0f));

    midiProcessor.setMpeEnabled(false);
    sendSlide(1, 0);
    sendSlide(2, 0);
    REQUIRE(store.getNormalizedValue(ParamId::Osc1Level) == Approx(0.0f));
    REQUIRE(store.getNormalizedValue(ParamId::Osc2Level) == Approx(0.0f));

    midiMap.startLearn(ParamId::SubLevel);
    midiProcessor.setMpeEnabled(true);
    sendSlide(2, 127);
    REQUIRE(midiMap.learningParam() == ParamId::SubLevel);
    REQUIRE_FALSE(midiMap.findBindingForParam(ParamId::SubLevel).has_value());

    midiProcessor.setMpeEnabled(false);
    sendSlide(2, 127);
    REQUIRE_FALSE(midiMap.learningParam().has_value());
    const auto binding = midiMap.findBindingForParam(ParamId::SubLevel);
    REQUIRE(binding.has_value());
    REQUIRE(binding->channel == 2);
    REQUIRE(binding->ccNumber == 74);
    REQUIRE(store.getNormalizedValue(ParamId::SubLevel) == Approx(1.0f));
}

TEST_CASE("AudioEngine - Standard pitch bend is independent per oscillator", "[audio][engine][pitchbend]") {
    constexpr std::size_t blockSize = 256;
    const auto countCrossings = [](int audibleOscillator, Sample range1, Sample range2,
                                   Sample wheel, bool standardEnabled, Sample perNoteBend = 0.0f,
                                   bool modulateRange = false, bool modulatePitch = false) {
        ParameterStore store;
        store.setBaseValue(ParamId::Osc1Shape, static_cast<Sample>(dsp::BaseShapeType::Sine));
        store.setBaseValue(ParamId::Osc2Shape, static_cast<Sample>(dsp::BaseShapeType::Sine));
        store.setBaseValue(ParamId::SubShape, static_cast<Sample>(dsp::BaseShapeType::Sine));
        store.setBaseValue(ParamId::Osc1Level, audibleOscillator == 1 ? 0.8f : 0.0f);
        store.setBaseValue(ParamId::Osc2Level, audibleOscillator == 2 ? 0.8f : 0.0f);
        store.setBaseValue(ParamId::SubLevel, audibleOscillator == 3 ? 0.8f : 0.0f);
        store.setBaseValue(ParamId::NoiseLevel, 0.0f);
        store.setBaseValue(ParamId::Osc1PitchBendRange, range1);
        store.setBaseValue(ParamId::Osc2PitchBendRange, range2);
        store.setBaseValue(ParamId::Env1Attack, 0.001f);
        store.setBaseValue(ParamId::Env1Decay, 0.01f);
        store.setBaseValue(ParamId::Env1Sustain, 1.0f);
        store.setBaseValue(ParamId::Filter1Cutoff, 20000.0f);

        auto engine = std::make_unique<AudioEngine>();
        engine->prepare(48000.0f);
        midi::MidiProcessor midiProcessor;
        midi::MidiCcMap midiMap;
        midiProcessor.setMpeEnabled(!standardEnabled);
        const int wheelValue = std::clamp(static_cast<int>(std::lround(8192.0f + wheel * 8192.0f)), 0, 16383);
        midiProcessor.processMessage(juce::MidiMessage::pitchWheel(1, wheelValue), midiMap, store, *engine);
        const int noteChannel = standardEnabled ? 1 : 2;
        midiProcessor.processMessage(juce::MidiMessage::noteOn(noteChannel, 69, 1.0f), midiMap, store, *engine);
        if (!standardEnabled && perNoteBend != 0.0f) {
            const int perNoteWheel = std::clamp(static_cast<int>(std::lround(8192.0f + perNoteBend * (8192.0f / 48.0f))), 0, 16383);
            midiProcessor.processMessage(juce::MidiMessage::pitchWheel(2, perNoteWheel), midiMap, store, *engine);
        }
        mod::ModulationRoutingTable routes;
        if (modulateRange) routes.setSlot(0, { mod::ModSource::Velocity, ParamId::Osc1PitchBendRange, 0.25f, true });
        if (modulatePitch) routes.setSlot(1, { mod::ModSource::Velocity, ParamId::Osc1PitchSemis, 0.125f, true });
        SnapshotChannel snapshots;
        alignas(simd::kAlignment) std::array<Sample, blockSize> outL{};
        alignas(simd::kAlignment) std::array<Sample, blockSize> outR{};
        int crossings = 0;
        Sample previous = 0.0f;
        for (int block = 0; block < 24; ++block) {
            engine->processBlock(store, routes, mod::TransportInfo{}, snapshots,
                                 outL.data(), outR.data(), blockSize, !midiProcessor.isMpeEnabled());
            if (block >= 8) {
                for (const Sample sample : outL) {
                    if (previous < 0.0f && sample >= 0.0f) ++crossings;
                    previous = sample;
                }
            }
        }
        return crossings;
    };

    const int osc1Base = countCrossings(1, 0.0f, 0.0f, 1.0f, true);
    const int osc2Base = countCrossings(2, 0.0f, 0.0f, 1.0f, true);
    REQUIRE(osc1Base >= 36);
    REQUIRE(osc1Base <= 39);
    REQUIRE(osc2Base >= 36);
    REQUIRE(osc2Base <= 39);
    REQUIRE(countCrossings(1, 12.0f, 0.0f, 1.0f, true) >= 73);
    REQUIRE(countCrossings(2, 0.0f, 12.0f, 1.0f, true) >= 73);
    REQUIRE(countCrossings(1, -12.0f, 0.0f, 1.0f, true) <= 20);
    REQUIRE(countCrossings(1, 12.0f, 0.0f, -1.0f, true) <= 20);
    REQUIRE(countCrossings(1, 24.0f, 0.0f, 0.0f, true) == osc1Base);
    REQUIRE(countCrossings(1, 0.0f, 24.0f, 1.0f, true) == osc1Base);
    REQUIRE(countCrossings(2, 24.0f, 0.0f, 1.0f, true) == osc2Base);
    REQUIRE(countCrossings(1, 24.0f, 0.0f, 1.0f, false) == osc1Base);
    REQUIRE(countCrossings(1, 24.0f, 0.0f, 1.0f, false, 12.0f) >= 73);
    REQUIRE(countCrossings(1, 0.0f, 0.0f, 1.0f, true, 0.0f, true) >= 73);
    REQUIRE(countCrossings(1, 12.0f, 0.0f, 1.0f, true, 0.0f, false, true) >= 147);
    REQUIRE(countCrossings(3, 24.0f, -24.0f, 1.0f, true) ==
            countCrossings(3, 0.0f, 0.0f, 1.0f, true));
}

TEST_CASE("AudioEngine - Disabling MPE immediately clears bend on a held note", "[audio][engine][mpe][pitchbend]") {
    constexpr std::size_t blockSize = 256;
    ParameterStore store;
    store.setBaseValue(ParamId::Osc1Shape, static_cast<Sample>(dsp::BaseShapeType::Sine));
    store.setBaseValue(ParamId::Osc1Level, 0.8f);
    store.setBaseValue(ParamId::Osc2Level, 0.0f);
    store.setBaseValue(ParamId::SubLevel, 0.0f);
    store.setBaseValue(ParamId::NoiseLevel, 0.0f);
    store.setBaseValue(ParamId::Env1Attack, 0.001f);
    store.setBaseValue(ParamId::Env1Decay, 0.01f);
    store.setBaseValue(ParamId::Env1Sustain, 1.0f);
    store.setBaseValue(ParamId::Filter1Cutoff, 20000.0f);

    auto engine = std::make_unique<AudioEngine>();
    engine->prepare(48000.0f);
    midi::MidiProcessor midiProcessor;
    midi::MidiCcMap midiMap;
    bool useRpn = false;
    SECTION("Manual toggle") {}
    SECTION("RPN between rendered segments") { useRpn = true; }
    const auto sendController = [&](int controller, int value) {
        midiProcessor.processMessage(juce::MidiMessage::controllerEvent(1, controller, value),
                                     midiMap, store, *engine);
    };
    if (useRpn) {
        sendController(101, 0);
        sendController(100, 6);
    }
    const auto setMpe = [&](bool enabled) {
        if (useRpn) sendController(6, enabled ? 15 : 0);
        else midiProcessor.setMpeEnabled(enabled);
        REQUIRE(midiProcessor.isMpeEnabled() == enabled);
    };
    setMpe(true);
    midiProcessor.processMessage(juce::MidiMessage::noteOn(2, 69, 1.0f), midiMap, store, *engine);
    midiProcessor.processMessage(juce::MidiMessage::pitchWheel(2, 10240), midiMap, store, *engine);

    mod::ModulationRoutingTable routes;
    SnapshotChannel snapshots;
    alignas(simd::kAlignment) std::array<Sample, blockSize> outL{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> outR{};
    const auto renderAndCountCrossings = [&] {
        engine->processBlock(store, routes, mod::TransportInfo{}, snapshots,
                             outL.data(), outR.data(), blockSize, !midiProcessor.isMpeEnabled());
        int crossings = 0;
        for (std::size_t sample = 1; sample < outL.size(); ++sample) {
            if (outL[sample - 1] < 0.0f && outL[sample] >= 0.0f) ++crossings;
        }
        return crossings;
    };

    for (int block = 0; block < 8; ++block) renderAndCountCrossings();
    REQUIRE(renderAndCountCrossings() >= 4);

    setMpe(false);
    const int disabledCrossings = renderAndCountCrossings();
    REQUIRE(disabledCrossings >= 2);
    REQUIRE(disabledCrossings <= 3);

    setMpe(true);
    const int reenabledCrossings = renderAndCountCrossings();
    REQUIRE(reenabledCrossings >= 2);
    REQUIRE(reenabledCrossings <= 3);
}

TEST_CASE("AudioEngine - Direct poly MPE isolates equal notes on different channels", "[audio][engine][mpe]") {
    constexpr Sample sampleRate = 48000.0f;
    constexpr std::size_t blockSize = 256;
    ParameterStore store;
    store.setBaseValue(ParamId::VoiceMode, static_cast<Sample>(VoiceMode::Poly));
    store.setBaseValue(ParamId::ArpEnabled, 0.0f);
    store.setBaseValue(ParamId::Osc1Shape, static_cast<Sample>(dsp::BaseShapeType::Sine));
    store.setBaseValue(ParamId::Osc1Level, 0.8f);
    store.setBaseValue(ParamId::Osc2Level, 0.0f);
    store.setBaseValue(ParamId::SubLevel, 0.0f);
    store.setBaseValue(ParamId::NoiseLevel, 0.0f);
    store.setBaseValue(ParamId::Env1Attack, 0.001f);
    store.setBaseValue(ParamId::Env1Decay, 0.01f);
    store.setBaseValue(ParamId::Env1Sustain, 1.0f);
    store.setBaseValue(ParamId::Env1Release, 0.005f);
    store.setBaseValue(ParamId::Filter1Cutoff, 20000.0f);

    auto engine = std::make_unique<AudioEngine>();
    engine->prepare(sampleRate);
    midi::MidiProcessor midiProcessor;
    midi::MidiCcMap midiMap;
    const auto send = [&](const juce::MidiMessage& message) {
        midiProcessor.processMessage(message, midiMap, store, *engine);
    };
    midiProcessor.setMpeEnabled(true);
    send(juce::MidiMessage::noteOn(2, 69, 1.0f));
    send(juce::MidiMessage::noteOn(3, 69, 1.0f));

    mod::ModulationRoutingTable routes;
    routes.setSlot(0, { mod::ModSource::PolyAftertouch, ParamId::Osc1PitchSemis, 0.125f, true });
    SECTION("Pitch bend") { send(juce::MidiMessage::pitchWheel(2, 10240)); }
    SECTION("Channel pressure") { send(juce::MidiMessage::channelPressureChange(2, 127)); }
    SECTION("Slide") { send(juce::MidiMessage::controllerEvent(2, 74, 127)); }

    SnapshotChannel snapshots;
    alignas(simd::kAlignment) std::array<Sample, blockSize> outL{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> outR{};
    const auto render = [&] {
        engine->processBlock(store, routes, mod::TransportInfo{}, snapshots,
                             outL.data(), outR.data(), blockSize, !midiProcessor.isMpeEnabled());
    };
    for (int block = 0; block < 8; ++block) render();

    constexpr std::array<double, 2> frequencies{ 440.0, 880.0 };
    constexpr double twoPi = 6.283185307179586;
    std::array<double, 2> real{}, imaginary{};
    std::size_t sampleIndex = 0;
    for (int block = 0; block < 16; ++block) {
        render();
        for (const auto sample : outL) {
            for (std::size_t tone = 0; tone < frequencies.size(); ++tone) {
                const double phase = twoPi * frequencies[tone] * static_cast<double>(sampleIndex) / sampleRate;
                real[tone] += sample * std::cos(phase);
                imaginary[tone] += sample * std::sin(phase);
            }
            ++sampleIndex;
        }
    }
    const double base = std::hypot(real[0], imaginary[0]);
    const double octave = std::hypot(real[1], imaginary[1]);
    REQUIRE(base > octave * 0.25);
    REQUIRE(octave > base * 0.25);

    send(juce::MidiMessage::controllerEvent(1, 64, 127));
    send(juce::MidiMessage::noteOff(2, 69));
    render();
    REQUIRE(snapshots.consume());
    REQUIRE(snapshots.readBuffer().voices.activeVoiceCount == 2);

    midiProcessor.setMpeEnabled(false);
    send(juce::MidiMessage::controllerEvent(1, 64, 0));
    render();
    render();
    REQUIRE(snapshots.consume());
    REQUIRE(snapshots.readBuffer().voices.activeVoiceCount == 1);

    send(juce::MidiMessage::noteOff(3, 69));
    render();
    render();
    REQUIRE(snapshots.consume());
    REQUIRE(snapshots.readBuffer().voices.activeVoiceCount == 0);
}

TEST_CASE("AudioEngine - Direct poly MPE preserves note ownership through voice cleanup", "[audio][engine][mpe]") {
    constexpr std::size_t blockSize = 256;
    constexpr int testNote = 69;
    ParameterStore store;
    store.setBaseValue(ParamId::Osc1Shape, static_cast<Sample>(dsp::BaseShapeType::Sine));
    store.setBaseValue(ParamId::Osc1Level, 0.8f);
    store.setBaseValue(ParamId::Osc2Level, 0.0f);
    store.setBaseValue(ParamId::SubLevel, 0.0f);
    store.setBaseValue(ParamId::NoiseLevel, 0.0f);
    store.setBaseValue(ParamId::Env1Attack, 0.001f);
    store.setBaseValue(ParamId::Env1Sustain, 1.0f);
    store.setBaseValue(ParamId::Env1Release, 0.005f);
    store.setBaseValue(ParamId::Filter1Cutoff, 20000.0f);

    auto engine = std::make_unique<AudioEngine>();
    engine->prepare(48000.0f);
    midi::MidiProcessor midiProcessor;
    midi::MidiCcMap midiMap;
    midiProcessor.setMpeEnabled(true);
    const auto send = [&](const juce::MidiMessage& message) {
        midiProcessor.processMessage(message, midiMap, store, *engine);
    };

    mod::ModulationRoutingTable routes;
    routes.setSlot(0, { mod::ModSource::PolyAftertouch, ParamId::Osc1PitchSemis, 0.125f, true });
    SnapshotChannel snapshots;
    alignas(simd::kAlignment) std::array<Sample, blockSize> outL{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> outR{};
    const auto render = [&](int blockCount) {
        for (int block = 0; block < blockCount; ++block) {
            engine->processBlock(store, routes, mod::TransportInfo{}, snapshots,
                                 outL.data(), outR.data(), blockSize, !midiProcessor.isMpeEnabled());
        }
        REQUIRE(snapshots.consume());
        return snapshots.readBuffer().voices.activeVoiceCount;
    };
    const auto countCrossings = [&] {
        int crossings = 0;
        for (std::size_t sample = 1; sample < outL.size(); ++sample) {
            if (outL[sample - 1] < 0.0f && outL[sample] >= 0.0f) ++crossings;
        }
        return crossings;
    };

    SECTION("A stolen note cannot change or release its replacement") {
        send(juce::MidiMessage::noteOn(2, testNote, 1.0f));
        send(juce::MidiMessage::pitchWheel(2, 10240));
        send(juce::MidiMessage::channelPressureChange(2, 127));
        for (std::size_t voice = 1; voice < kMaxPolyphony; ++voice) {
            send(juce::MidiMessage::noteOn(3, 35 + static_cast<int>(voice), 1.0f));
        }
        REQUIRE(render(1) == kMaxPolyphony);

        send(juce::MidiMessage::noteOn(4, testNote, 1.0f));
        send(juce::MidiMessage::pitchWheel(2, 12288));
        send(juce::MidiMessage::controllerEvent(2, 74, 127));
        send(juce::MidiMessage::noteOff(2, testNote));
        REQUIRE(render(2) == kMaxPolyphony);

        for (std::size_t voice = 1; voice < kMaxPolyphony; ++voice) {
            send(juce::MidiMessage::noteOff(3, 35 + static_cast<int>(voice)));
        }
        REQUIRE(render(8) == 1);
        REQUIRE(countCrossings() >= 2);
        REQUIRE(countCrossings() <= 3);

        send(juce::MidiMessage::noteOn(2, testNote, 1.0f));
        send(juce::MidiMessage::noteOff(4, testNote));
        REQUIRE(render(8) == 1);
        REQUIRE(countCrossings() >= 2);
        REQUIRE(countCrossings() <= 3);
        send(juce::MidiMessage::noteOff(2, testNote));
        REQUIRE(render(2) == 0);
    }

    SECTION("All Notes Off releases both held and sustained voices") {
        send(juce::MidiMessage::noteOn(2, testNote, 1.0f));
        send(juce::MidiMessage::noteOn(3, testNote, 1.0f));
        send(juce::MidiMessage::noteOn(4, testNote + 1, 1.0f));
        send(juce::MidiMessage::controllerEvent(1, 64, 127));
        send(juce::MidiMessage::noteOff(2, testNote));
        send(juce::MidiMessage::noteOff(4, testNote + 1));
        REQUIRE(render(2) == 3);

        send(juce::MidiMessage::allNotesOff(1));
        REQUIRE(render(2) == 0);
        REQUIRE(midiProcessor.isMpeEnabled());

        send(juce::MidiMessage::noteOn(2, testNote, 1.0f));
        REQUIRE(render(1) == 1);
        send(juce::MidiMessage::noteOff(2, testNote));
        REQUIRE(render(2) == 0);
    }
}

TEST_CASE("AudioEngine - Polyphony, voice stealing, and automatic release cleanup", "[audio][engine]") {
    constexpr Sample sampleRate = 48000.0f;
    constexpr std::size_t blockSize = 256;

    ParameterStore store;
    store.setBaseValue(ParamId::Env1Attack, 0.002f);
    store.setBaseValue(ParamId::Env1Decay, 0.01f);
    store.setBaseValue(ParamId::Env1Sustain, 0.8f);
    store.setBaseValue(ParamId::Env1Release, 0.005f); // 5 ms = 240 échantillons à 48 kHz

    SnapshotChannel snapshots;
    auto engine = std::make_unique<AudioEngine>();
    engine->prepare(sampleRate);

    alignas(simd::kAlignment) std::array<Sample, blockSize> outL{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> outR{};

    // 1. Déclenche 20 notes en mode Poly (capacité max = 16 voix)
    for (int n = 0; n < 20; ++n) {
        engine->noteOn(48 + n, 0.8f, store);
    }

    engine->processBlock(store, snapshots, outL.data(), outR.data(), blockSize);

    REQUIRE(snapshots.consume());
    const auto& snap1 = snapshots.readBuffer();
    // Le voice stealing doit plafonner exactement à kMaxPolyphony (16)
    REQUIRE(snap1.voices.activeVoiceCount == kMaxPolyphony);

    // Vérifie qu'un signal audio est bien produit
    Sample peak = 0.0f;
    for (std::size_t i = 0; i < blockSize; ++i) {
        REQUIRE(std::isfinite(outL[i]));
        REQUIRE(std::isfinite(outR[i]));
        peak = std::max(peak, std::abs(outL[i]));
    }
    REQUIRE(peak > 0.05f);

    // 2. Relâche toutes les notes et laisse passer 2 blocs (> 5 ms de Release)
    for (int n = 0; n < 20; ++n) {
        engine->noteOff(48 + n);
    }

    engine->processBlock(store, snapshots, outL.data(), outR.data(), blockSize);
    engine->processBlock(store, snapshots, outL.data(), outR.data(), blockSize);

    REQUIRE(snapshots.consume());
    // Toutes les voix doivent s'être éteintes automatiquement
    REQUIRE(snapshots.readBuffer().voices.activeVoiceCount == 0);

    // Le bloc suivant doit être totalement silencieux
    engine->processBlock(store, snapshots, outL.data(), outR.data(), blockSize);
    for (std::size_t i = 0; i < blockSize; ++i) {
        REQUIRE(outL[i] == 0.0f);
        REQUIRE(outR[i] == 0.0f);
    }
}

TEST_CASE("AudioEngine - Mono and Legato voice modes with last-note priority", "[audio][engine]") {
    constexpr Sample sampleRate = 48000.0f;
    constexpr std::size_t blockSize = 128;

    ParameterStore store;
    store.setBaseValue(ParamId::VoiceMode, static_cast<Sample>(VoiceMode::Legato));
    SnapshotChannel snapshots;
    auto engine = std::make_unique<AudioEngine>();
    engine->prepare(sampleRate);
    engine->setVoiceMode(VoiceMode::Legato);

    alignas(simd::kAlignment) std::array<Sample, blockSize> outL{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> outR{};

    // Joue C4 (60), puis E4 (64) sans relâcher C4
    engine->noteOn(60, 0.9f, store);
    engine->noteOn(64, 0.9f, store);
    engine->processBlock(store, snapshots, outL.data(), outR.data(), blockSize);

    REQUIRE(snapshots.consume());
    REQUIRE(snapshots.readBuffer().voices.activeVoiceCount == 1);
    REQUIRE(snapshots.readBuffer().voices.midiNote[0] == Approx(64.0f));

    // Relâche E4 (64) : la voix doit revenir automatiquement sur C4 (60)
    engine->noteOff(64);
    engine->processBlock(store, snapshots, outL.data(), outR.data(), blockSize);

    REQUIRE(snapshots.consume());
    REQUIRE(snapshots.readBuffer().voices.activeVoiceCount == 1);
    REQUIRE(snapshots.readBuffer().voices.midiNote[0] == Approx(60.0f));
}

TEST_CASE("AudioEngine - Mono uses one voice and retriggers the held-note fallback", "[audio][engine][mono]") {
    constexpr Sample sampleRate = 48000.0f;
    constexpr std::size_t blockSize = 128;

    ParameterStore store;
    store.setBaseValue(ParamId::VoiceMode, static_cast<Sample>(VoiceMode::Mono));
    store.setBaseValue(ParamId::Env1Attack, 0.02f);

    SnapshotChannel snapshots;
    auto engine = std::make_unique<AudioEngine>();
    engine->prepare(sampleRate);

    alignas(simd::kAlignment) std::array<Sample, blockSize> outL{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> outR{};

    engine->noteOn(60, 0.45f, store);
    engine->noteOn(64, 0.85f, store);
    engine->processBlock(store, snapshots, outL.data(), outR.data(), blockSize);

    REQUIRE(snapshots.consume());
    REQUIRE(snapshots.readBuffer().voices.activeVoiceCount == 1);
    REQUIRE(snapshots.readBuffer().voices.midiNote[0] == Approx(64.0f));

    engine->noteOff(64, store);
    engine->processBlock(store, snapshots, outL.data(), outR.data(), blockSize);

    REQUIRE(snapshots.consume());
    REQUIRE(snapshots.readBuffer().voices.activeVoiceCount == 1);
    REQUIRE(snapshots.readBuffer().voices.midiNote[0] == Approx(60.0f));

    engine->noteOff(72, store);
    engine->processBlock(store, snapshots, outL.data(), outR.data(), blockSize);
    REQUIRE(snapshots.consume());
    REQUIRE(snapshots.readBuffer().voices.activeVoiceCount == 1);
}

TEST_CASE("AudioEngine - A fresh note starts at zero before a square-wave attack", "[audio][engine][click]") {
    constexpr Sample sampleRate = 48000.0f;
    constexpr std::size_t blockSize = 64;

    ParameterStore store;
    store.setBaseValue(ParamId::Osc1Shape, static_cast<Sample>(dsp::BaseShapeType::Square));
    store.setBaseValue(ParamId::Osc1EdgeSlew, 0.0f);
    store.setBaseValue(ParamId::Env1Attack, 1.0f);
    store.setBaseValue(ParamId::Env1Sustain, 1.0f);

    SnapshotChannel snapshots;
    auto engine = std::make_unique<AudioEngine>();
    engine->prepare(sampleRate);

    alignas(simd::kAlignment) std::array<Sample, blockSize> outL{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> outR{};

    engine->noteOn(69, 1.0f, store);
    engine->processBlock(store, snapshots, outL.data(), outR.data(), blockSize);

    REQUIRE(outL[0] == Approx(0.0f).margin(1e-7f));
    REQUIRE(outR[0] == Approx(0.0f).margin(1e-7f));
    for (std::size_t i = 0; i < blockSize; ++i) {
        REQUIRE(std::isfinite(outL[i]));
        REQUIRE(std::isfinite(outR[i]));
    }
}

TEST_CASE("AudioEngine - Publishes all 5 Snapshots coherently", "[audio][snapshots]") {
    constexpr Sample sampleRate = 48000.0f;
    constexpr std::size_t blockSize = 512;

    ParameterStore store;
    store.setBaseValue(ParamId::Filter1Cutoff, 1500.0f);
    store.setBaseValue(ParamId::Osc1Pan, -0.5f);

    SnapshotChannel snapshots;
    auto engine = std::make_unique<AudioEngine>();
    engine->prepare(sampleRate);

    alignas(simd::kAlignment) std::array<Sample, blockSize> outL{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> outR{};

    engine->noteOn(69, 1.0f, store);
    engine->processBlock(store, snapshots, outL.data(), outR.data(), blockSize);

    REQUIRE(snapshots.consume());
    const auto& snap = snapshots.readBuffer();

    // Filter Snapshot
    REQUIRE(snap.filter.modulatedCutoffHz == Approx(1500.0f));
    REQUIRE(snap.filter.magnitudeResponse.front() > 0.5f);

    // Spatial Snapshot
    REQUIRE(snap.spatial.voicePan[0] == Approx(-0.5f));

    // Modulation Snapshot
    REQUIRE(snap.modulation.modulatedValues[static_cast<std::size_t>(ParamId::Filter1Cutoff)] == Approx(1500.0f));

    // Waveform Snapshot
    bool hasWaveformEnergy = false;
    for (Sample s : snap.waveform.samples) {
        if (std::abs(s) > 0.01f) {
            hasWaveformEnergy = true;
            break;
        }
    }
    REQUIRE(hasWaveformEnergy);
}

TEST_CASE("AudioEngine - Snapshots report filter envelope overflow and clear it", "[audio][snapshots][limits]") {
    constexpr std::size_t blockSize = 512;
    ParameterStore store;
    store.setBaseValue(ParamId::Env2Delay, 0.0f);
    store.setBaseValue(ParamId::Env2Attack, 0.001f);
    store.setBaseValue(ParamId::Env2Hold, 0.0f);
    store.setBaseValue(ParamId::Env2Decay, 0.001f);
    store.setBaseValue(ParamId::Env2Sustain, 1.0f);

    const auto id = ParamId::Filter1Cutoff;
    const auto index = static_cast<std::size_t>(id);
    const auto& meta = store.getMeta(id);
    Sample cutoff = meta.maxValue;
    Sample amount = 1.0f;
    bool below = false;
    bool above = true;
    SECTION("Upper boundary") {}
    SECTION("Lower boundary") {
        cutoff = meta.minValue;
        amount = -1.0f;
        below = true;
        above = false;
    }
    store.setBaseValue(id, cutoff);
    store.setBaseValue(ParamId::Filter1EnvAmount, amount);

    SnapshotChannel snapshots;
    auto engine = std::make_unique<AudioEngine>();
    engine->prepare(48000.0f);
    alignas(simd::kAlignment) std::array<Sample, blockSize> outL{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> outR{};
    engine->noteOn(60, 1.0f, store);
    engine->processBlock(store, snapshots, outL.data(), outR.data(), blockSize);

    REQUIRE(snapshots.consume());
    const auto& modulated = snapshots.readBuffer().modulation;
    REQUIRE(modulated.envValue[1] > 0.0f);
    REQUIRE(modulated.modulatedValues[index] == Approx(cutoff));
    REQUIRE(modulated.limits[index].belowMinimum == below);
    REQUIRE(modulated.limits[index].aboveMaximum == above);

    store.setBaseValue(ParamId::Filter1EnvAmount, 0.0f);
    // Reuse every producer buffer so no older overflow flags can survive.
    for (int block = 0; block < 3; ++block) {
        engine->processBlock(store, snapshots, outL.data(), outR.data(), blockSize);
        REQUIRE(snapshots.consume());
        const auto& cleared = snapshots.readBuffer().modulation;
        REQUIRE_FALSE(cleared.limits[index].belowMinimum);
        REQUIRE_FALSE(cleared.limits[index].aboveMaximum);
    }
}

TEST_CASE("AudioEngine - Dynamic ModulationMatrix modulates audio-rate targets and updates Snapshots", "[audio][matrix][audiorate]") {
    constexpr Sample sampleRate = 48000.0f;
    constexpr std::size_t blockSize = 512;

    ParameterStore store;
    store.setBaseValue(ParamId::Osc1Shape, static_cast<float>(dsp::BaseShapeType::Saw));
    store.setBaseValue(ParamId::Osc1Fold, 1.0f);
    store.setBaseValue(ParamId::Filter1Cutoff, 400.0f);
    store.setBaseValue(ParamId::Lfo1Shape, static_cast<float>(dsp::BaseShapeType::Square));
    store.setBaseValue(ParamId::Lfo1Rate, 5.0f);

    mod::ModulationRoutingTable modTable;
    // Slot 0 : Lfo1 -> Filter1Cutoff (+50% de la plage ~ +10 000 Hz)
    modTable.setSlot(0, mod::ModSlotState{ mod::ModSource::Lfo1, ParamId::Filter1Cutoff, 0.5f, true });
    // Slot 1 : ModWheel -> Osc1Fold (+25% de la plage)
    modTable.setSlot(1, mod::ModSlotState{ mod::ModSource::ModWheel, ParamId::Osc1Fold, 0.25f, true });

    SnapshotChannel snapshots;
    auto engine = std::make_unique<AudioEngine>();
    engine->prepare(sampleRate);
    engine->setModWheel(1.0f);

    alignas(simd::kAlignment) std::array<Sample, blockSize> outL{};
    alignas(simd::kAlignment) std::array<Sample, blockSize> outR{};

    engine->noteOn(48, 1.0f, store);
    engine->processBlock(store, modTable, mod::TransportInfo{}, snapshots, outL.data(), outR.data(), blockSize);

    REQUIRE(snapshots.consume());
    const auto& snap = snapshots.readBuffer();

    // Le LFO carré démarre à +1.0 -> le Cutoff modulé doit dépasser largement les 400 Hz de base
    REQUIRE(snap.filter.modulatedCutoffHz > 5000.0f);

    // La ModWheel à 1.0 avec depth 0.25 sur Fold [1..12] doit donner 1.0 + 0.25 * 11.0 = 3.75
    REQUIRE(snap.modulation.modulatedValues[static_cast<std::size_t>(ParamId::Osc1Fold)] == Approx(3.75f).margin(1e-4f));

    // Vérifie que le signal audio reste borné et valide
    for (std::size_t i = 0; i < blockSize; ++i) {
        REQUIRE(std::isfinite(outL[i]));
        REQUIRE(std::isfinite(outR[i]));
    }
}
