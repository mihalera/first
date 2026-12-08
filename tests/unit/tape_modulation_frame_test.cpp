// =============================================================================
//  Unit tests for per-frame tape modulation - Source/DSP/TapeModulationFrame.h.
// =============================================================================
#include "DSP/TapeModulationFrame.h"

#include <catch_amalgamated.hpp>

TEST_CASE("TapeModulationFrame: mechanics, wear and coupling add to wow depth") {
    CHECK(j37mod::irregularDepth(0.1f, 0.0f, 0.0f, 0.0f) == Catch::Approx(0.1f));
    CHECK(j37mod::irregularDepth(0.1f, 1.0f, 1.0f, 0.02f) == Catch::Approx(0.129f));
    CHECK(j37mod::irregularDepth(0.0f, 0.0f, 1.0f, 0.0f) == Catch::Approx(0.003f));
}

TEST_CASE("TapeModulationFrame: mechanical offset vanishes when mechanics is off") {
    CHECK(j37mod::irregularOffset(0.5f, 1.0f) == Catch::Approx(0.005f));
    CHECK(j37mod::irregularOffset(0.5f, 0.0f) == 0.0f);
    CHECK(j37mod::irregularOffset(-0.5f, 1.0f) == Catch::Approx(-0.005f));
}

TEST_CASE("TapeModulationFrame: wow and flutter multipliers combine their masks") {
    CHECK(j37mod::wowModulation(0.0f, 0.1f, 0.0f, 1.0f, 1.0f) == Catch::Approx(1.0f));
    CHECK(j37mod::wowModulation(0.5f, 0.1f, 0.0f, 0.5f, 0.5f) == Catch::Approx(0.2625f));
    CHECK(j37mod::flutterModulation(0.5f, 0.2f, 0.5f, 1.0f, 1.0f) == Catch::Approx(1.05f));
    CHECK(j37mod::flutterModulation(0.0f, 0.2f, 0.5f, 1.0f, 1.0f) == 1.0f);
}

TEST_CASE("TapeModulationFrame: grain modulation is neutral when transport is stopped") {
    CHECK(j37mod::grainModulation(0.1f, 1.0f, 1.0f) == Catch::Approx(1.01f));
    CHECK(j37mod::grainModulation(0.1f, 0.0f, 1.0f) == 1.0f);
    CHECK(j37mod::grainModulation(0.5f, 1.0f, -1.0f) == Catch::Approx(0.95f));
}
