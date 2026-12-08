// =============================================================================
//  Unit tests for tape modulation depths - Source/DSP/TapeModulationDepth.h.
// =============================================================================
#include "DSP/TapeModulationDepth.h"

#include <catch_amalgamated.hpp>

TEST_CASE("TapeModulationDepth: full controls at speed produce calibrated depths") {
    const auto depths = j37mod::makeModulationDepths(1.0f, 1.0f, 1.0f, 1.0f);

    CHECK(depths.wowDepth == Catch::Approx(0.13f));
    CHECK(depths.flutterDepth == Catch::Approx(0.17f));
    CHECK(depths.speedBias == Catch::Approx(1.14f));
}

TEST_CASE("TapeModulationDepth: closed controls remove modulation but preserve speed bias") {
    const auto depths = j37mod::makeModulationDepths(0.0f, 0.0f, 0.5f, 1.0f);

    CHECK(depths.wowDepth == 0.0f);
    CHECK(depths.flutterDepth == 0.0f);
    CHECK(depths.speedBias == Catch::Approx(0.99f));
}

TEST_CASE("TapeModulationDepth: instrument scale changes depths, not machine bias") {
    const auto normal = j37mod::makeModulationDepths(0.8f, 0.6f, 1.0f, 1.0f);
    const auto scaled = j37mod::makeModulationDepths(0.8f, 0.6f, 1.0f, 0.5f);

    CHECK(scaled.wowDepth == Catch::Approx(normal.wowDepth * 0.5f));
    CHECK(scaled.flutterDepth == Catch::Approx(normal.flutterDepth * 0.5f));
    CHECK(scaled.speedBias == normal.speedBias);
}

TEST_CASE("TapeModulationDepth: faster speed increases depth while speed bias follows speed") {
    const auto slow = j37mod::makeModulationDepths(1.0f, 1.0f, 0.0f, 1.0f);
    const auto fast = j37mod::makeModulationDepths(1.0f, 1.0f, 1.0f, 1.0f);

    CHECK(fast.wowDepth > slow.wowDepth);
    CHECK(fast.flutterDepth > slow.flutterDepth);
    CHECK(fast.speedBias > slow.speedBias);
    CHECK(slow.wowDepth == Catch::Approx(j37mod::kWowDepthFloor));
    CHECK(slow.flutterDepth == Catch::Approx(j37mod::kFlutterDepthFloor));
}
