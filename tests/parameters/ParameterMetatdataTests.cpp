#include "parameters/ParameterStore.h"
#include <catch2/catch_test_macros.hpp>

TEST_CASE("Every ParamId has registered metadata", "[parameters]") {
    using namespace shield::params;
    const ParameterStore store;
    for (std::size_t i = 0; i < kNumParameters; ++i) {
        const auto id = static_cast<ParamId>(i);
        CAPTURE(i, getStableKey(id));
        REQUIRE(store.getMeta(id).stableKey == getStableKey(id));
    }
}