#include <catch2/catch_test_macros.hpp>
#include <xsimd/xsimd.hpp>

TEST_CASE ("Toolchain and SIMD sanity check", "[core]")
{
    using batch_type = xsimd::batch<float>;
    constexpr std::size_t simdWidth = batch_type::size;

    REQUIRE (simdWidth >= 4);

    batch_type a (2.0f);
    batch_type b (3.0f);
    batch_type result = a + b;

    REQUIRE (result.get (0) == 5.0f);
}
