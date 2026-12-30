#include "UI/svg/IconNames.h"
#include "UI/svg/SvgIconLibrary.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <algorithm>

using namespace shield::ui::svg;
using Catch::Approx;

TEST_CASE("SVG parsing keeps path geometry and viewBox", "[ui][svg]") {
    const auto icon = parseSvgIcon(R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">
        <path d="M2 20 L22 4" fill="none" stroke="black"/></svg>)");
    REQUIRE(icon.has_value());
    const auto bounds = icon->path.getBounds();
    CHECK(bounds.getX() == Approx(2.0f));
    CHECK(bounds.getY() == Approx(4.0f));
    CHECK(bounds.getRight() == Approx(22.0f));
    CHECK(bounds.getBottom() == Approx(20.0f));
    CHECK(icon->viewBox.getWidth() == Approx(24.0f));
}

TEST_CASE("Every embedded SVG parses and matches a known icon", "[ui][svg]") {
    const auto& library = SvgIconLibrary::instance();
    CHECK(library.failures().isEmpty());
    REQUIRE_FALSE(library.icons().empty());
    for (const auto& [name, icon] : library.icons()) {
        CAPTURE(name.toStdString());
        CHECK(std::any_of(kIconNames.begin(), kIconNames.end(),
                          [&](const char* known) { return name == known; }));
    }
}
TEST_CASE("Every effect mode icon is embedded", "[ui][svg]") {
    const auto first = std::find_if(kIconNames.begin(), kIconNames.end(),
        [](const char* n) { return juce::String(n) == "chorus_two_voice"; });
    REQUIRE(first != kIconNames.end());
    for (auto it = first; it != kIconNames.end(); ++it) {
        CAPTURE(*it);
        CHECK(SvgIconLibrary::instance().find(*it) != nullptr);
    }
}