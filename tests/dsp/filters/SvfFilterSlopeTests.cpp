#include "dsp/filters/SvfFilter.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <cmath>
#include <numbers>
#include <vector>

using namespace shield;
using namespace shield::dsp;

static Sample measureGain(FilterType type, FilterSlope slope, Sample morph, Sample freq) {
    SvfFilter filter;
    filter.prepare(48000.0f);
    std::vector<Sample> buf(19200);
    for (std::size_t i = 0; i < buf.size(); ++i)
        buf[i] = 0.5f * std::sin(2.0f * std::numbers::pi_v<Sample> * freq * static_cast<Sample>(i) / 48000.0f);
    filter.processBlock(type, 1000.0f, 0.0f, 1.0f, nullptr, buf.data(), buf.size(), slope, morph);
    double energy = 0.0;
    for (std::size_t i = 9600; i < buf.size(); ++i) energy += static_cast<double>(buf[i]) * buf[i];
    return static_cast<Sample>(std::sqrt(energy / 9600.0) / (0.5 / std::sqrt(2.0)));
}

TEST_CASE("SVF processing matches its response curve for every slope", "[dsp][filters]") {
    struct Case { FilterType type; Sample morph; Sample freq; };
    for (const auto c : { Case{ FilterType::SvfMorph, 0.0f, 4000.0f },
                          Case{ FilterType::SvfMorph, 1.0f, 250.0f },
                          Case{ FilterType::SvfNotch, 0.0f, 2000.0f } }) {
        for (int s = 0; s < static_cast<int>(FilterSlope::Count); ++s) {
            const auto slope = static_cast<FilterSlope>(s);
            const Sample expected = SvfFilter::magnitudeAt(c.type, slope, 1000.0f, 0.0f, c.morph, c.freq, 48000.0f);
            CAPTURE(static_cast<int>(c.type), c.morph, s);
            REQUIRE_THAT(measureGain(c.type, slope, c.morph, c.freq), Catch::Matchers::WithinRel(expected, 0.03f));
        }
    }
}