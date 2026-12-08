// =============================================================================
//  Unit tests for the scalar math bridge - Source/DSP/J37Math.h.
// =============================================================================
#include "DSP/J37Math.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <limits>

TEST_CASE("J37Math: fallback scalar operations match the standard library") {
    for (const auto value : {-10.0f, -1.0f, 0.0f, 0.5f, 3.0f}) {
        CHECK(j37math::exp(value) == Catch::Approx(std::exp(value)));
        CHECK(j37math::sqrt(std::abs(value)) == Catch::Approx(std::sqrt(std::abs(value))));
    }

    for (const auto value : {0.01f, 0.1f, 1.0f, 10.0f, 100.0f})
        CHECK(j37math::log10(value) == Catch::Approx(std::log10(value)));
}

TEST_CASE("J37Math: square root handles zero and non-finite input consistently") {
    CHECK(j37math::sqrt(0.0f) == 0.0f);
    CHECK(std::isinf(j37math::sqrt(std::numeric_limits<float>::infinity())));
    CHECK(std::isnan(j37math::sqrt(-1.0f)));
}

TEST_CASE("J37Math: logarithm preserves its domain behavior") {
    CHECK(std::isinf(j37math::log10(0.0f)));
    CHECK(j37math::log10(0.0f) < 0.0f);
    CHECK(std::isnan(j37math::log10(-1.0f)));
    CHECK(std::isinf(j37math::log10(std::numeric_limits<float>::infinity())));
}

TEST_CASE("J37Math: exponential remains finite over the DSP operating range") {
    for (const auto value : {-80.0f, -20.0f, -1.0f, 0.0f, 1.0f, 20.0f, 80.0f}) {
        const auto result = j37math::exp(value);
        REQUIRE(std::isfinite(result));
        CHECK(result == Catch::Approx(std::exp(value)));
    }

    CHECK(j37math::exp(-std::numeric_limits<float>::infinity()) == 0.0f);
    CHECK(std::isinf(j37math::exp(std::numeric_limits<float>::infinity())));
}
