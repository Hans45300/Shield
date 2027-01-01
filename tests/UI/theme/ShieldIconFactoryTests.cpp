// Fichier : tests/UI/theme/ShieldIconFactoryTests.cpp (nouveau fichier, 61 lignes)
#include <catch2/catch_test_macros.hpp>

#include "UI/svg/IconNames.h"
#include "UI/svg/SvgIconLibrary.h"
#include "UI/theme/ShieldIconFactory.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>

using namespace shield::ui;

TEST_CASE("SvgIconLibrary - Parses all embedded SVG assets without errors", "[ui][svg]") {
    const juce::ScopedJuceInitialiser_GUI juceGui;

    const auto& lib = svg::SvgIconLibrary::instance();

    INFO("Failed SVGs: " << lib.failures().joinIntoString(", ").toStdString());
    REQUIRE(lib.failures().isEmpty());
    REQUIRE(lib.icons().size() == static_cast<std::size_t>(SvgData::namedResourceListSize));
    REQUIRE(lib.icons().size() == 86);

    for (const auto& [name, icon] : lib.icons()) {
        INFO("SVG asset: " << name.toStdString());
        REQUIRE_FALSE(icon.path.isEmpty());
        REQUIRE(icon.viewBox.getWidth() > 0.0f);
        REQUIRE(icon.viewBox.getHeight() > 0.0f);

        const bool isMappedInIconNames = std::any_of(
            svg::kIconNames.begin(), svg::kIconNames.end(),
            [&](const char* mappedName) { return name == mappedName; });
        REQUIRE(isMappedInIconNames);
    }
}

TEST_CASE("ShieldIconFactory - Resolves non-empty paths for all KnobIconType entries", "[ui][icons]") {
    const juce::ScopedJuceInitialiser_GUI juceGui;

    constexpr auto kCount = static_cast<std::size_t>(KnobIconType::Unipolar) + 1;
    static_assert(svg::kIconNames.size() == kCount);

    for (std::size_t i = 0; i < kCount; ++i) {
        const auto type = static_cast<KnobIconType>(i);
        const auto path = ShieldIconFactory::createIconPath(type);

        INFO("KnobIconType index: " << i << " (" << svg::kIconNames[i] << ")");
        REQUIRE_FALSE(path.isEmpty());

        const auto bounds = path.getBounds();
        REQUIRE(bounds.getWidth() > 0.0f);
        REQUIRE(bounds.getHeight() > 0.0f);
    }
}
