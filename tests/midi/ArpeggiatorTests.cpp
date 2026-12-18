#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "midi/ArpeggiatorEngine.h"
#include <vector>

using namespace shield;
using namespace shield::midi;
using Catch::Approx;

namespace {

struct MidiEventRecord {
    bool isNoteOn{ false };
    std::uint8_t note{ 0 };
    Sample velocity{ 0.0f };
};

} // namespace

TEST_CASE("ArpeggiatorEngine - Up and Down patterns across octaves", "[midi][arp]") {
    constexpr Sample kSr = 48000.0f;
    // À 120 BPM, 1/16 = 0.25 temps = 0.125 s = 6000 échantillons
    constexpr double kBpm = 120.0;
    constexpr std::size_t kStepSamples = 6000;

    ArpeggiatorEngine arp;
    arp.prepare(kSr);

    ArpParams params{};
    params.enabled = true;
    params.pattern = ArpPattern::Up;
    params.division = ArpDivision::Sixteenth;
    params.octaves = 2;
    params.gate = 0.5f;

    std::vector<MidiEventRecord> events;
    auto onFn  = [&](std::uint8_t n, Sample v) { events.push_back({ true, n, v }); };
    auto offFn = [&](std::uint8_t n)           { events.push_back({ false, n, 0.0f }); };

    // Accord Do Majeur (C4 = 60, E4 = 64, G4 = 67)
    arp.noteOn(60, 0.8f, params, onFn, offFn);
    arp.noteOn(67, 0.8f, params, onFn, offFn);
    arp.noteOn(64, 0.8f, params, onFn, offFn);

    // Avancer de 6 pas (3 notes x 2 octaves)
    for (int step = 0; step < 6; ++step) {
        arp.processBlock(params, kBpm, kStepSamples, onFn, offFn);
    }

    std::vector<std::uint8_t> triggeredNotes;
    for (const auto& ev : events) {
        if (ev.isNoteOn) triggeredNotes.push_back(ev.note);
    }

    REQUIRE(triggeredNotes == std::vector<std::uint8_t>{ 60, 64, 67, 72, 76, 79 });
}

TEST_CASE("ArpeggiatorEngine - Gate cuts note before next step and Latch holds notes", "[midi][arp]") {
    constexpr Sample kSr = 48000.0f;
    constexpr double kBpm = 120.0; // 1/16 = 6000 échantillons

    ArpeggiatorEngine arp;
    arp.prepare(kSr);

    ArpParams params{};
    params.enabled = true;
    params.latch = true;
    params.pattern = ArpPattern::Down;
    params.division = ArpDivision::Sixteenth;
    params.octaves = 1;
    params.gate = 0.5f; // NoteOff attendu à 3000 échantillons

    std::vector<MidiEventRecord> events;
    auto onFn  = [&](std::uint8_t n, Sample v) { events.push_back({ true, n, v }); };
    auto offFn = [&](std::uint8_t n)           { events.push_back({ false, n, 0.0f }); };

    arp.noteOn(60, 0.9f, params, onFn, offFn);
    arp.noteOn(64, 0.9f, params, onFn, offFn);

    // Relâchement physique immédiat : Latch doit maintenir l'arpège actif
    arp.noteOff(60, params, onFn, offFn);
    arp.noteOff(64, params, onFn, offFn);
    REQUIRE(arp.isActive());

    // Demi-pas (3000 échantillons) : NoteOn(64) puis NoteOff(64) déclenché par le Gate
    arp.processBlock(params, kBpm, 3000, onFn, offFn);
    REQUIRE(events.size() == 2);
    REQUIRE(events[0].isNoteOn == true);
    REQUIRE(events[0].note == 64);
    REQUIRE(events[1].isNoteOn == false);
    REQUIRE(events[1].note == 64);

    // Deuxième demi-pas : silence jusqu'au pas suivant, puis NoteOn(60)
    arp.processBlock(params, kBpm, 3005, onFn, offFn);
    REQUIRE(events.size() == 3);
    REQUIRE(events[2].isNoteOn == true);
    REQUIRE(events[2].note == 60);
}

TEST_CASE("ArpeggiatorEngine - Chord pattern triggers all held notes simultaneously", "[midi][arp]") {
    ArpeggiatorEngine arp;
    arp.prepare(48000.0f);

    ArpParams params{};
    params.enabled = true;
    params.pattern = ArpPattern::Chord;
    params.division = ArpDivision::Eighth;
    params.gate = 0.8f;

    std::vector<std::uint8_t> notesOn;
    auto onFn  = [&](std::uint8_t n, Sample) { notesOn.push_back(n); };
    auto offFn = [&](std::uint8_t) {};

    arp.noteOn(60, 1.0f, params, onFn, offFn);
    arp.noteOn(64, 1.0f, params, onFn, offFn);
    arp.noteOn(67, 1.0f, params, onFn, offFn);

    arp.processBlock(params, 120.0, 256, onFn, offFn);
    REQUIRE(notesOn == std::vector<std::uint8_t>{ 60, 64, 67 });
}
