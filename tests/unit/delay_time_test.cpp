// =============================================================================
//  Unit tests for the delay head's time conversion - Source/DSP/DelayTime.h.
//
//  The larger DSP harness pins the common quarter-note and dotted-note values. These
//  unit tests cover the complete note table, both sync modes, tempo boundaries, and
//  invalid note indices directly against the shipping function.
// =============================================================================
#include "shim.h"

#include "DSP/DelayTime.h"

#include <catch_amalgamated.hpp>

#include <array>
#include <cmath>
#include <initializer_list>
#include <limits>

TEST_CASE("DelayTime: free-running mode returns the control unchanged") {
    for (const auto freeMs : {0.0f, 137.25f, -25.0f, std::numeric_limits<float>::infinity(),
                              -std::numeric_limits<float>::infinity()}) {
        CHECK(j37delay::effectiveDelayMs(freeMs, false, 3, 120.0) == freeMs);
    }

    const auto nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(std::isnan(j37delay::effectiveDelayMs(nan, false, 0, 120.0)));
}

TEST_CASE("DelayTime: free-running mode ignores sync-only inputs") {
    constexpr float freeMs = 321.5f;

    for (const auto index :
         {std::numeric_limits<int>::min(), -1, 0, 7, 8, std::numeric_limits<int>::max()}) {
        for (const auto tempo : {std::numeric_limits<double>::quiet_NaN(), -120.0, 0.0, 1.0, 120.0,
                                 std::numeric_limits<double>::infinity()}) {
            CHECK(j37delay::effectiveDelayMs(freeMs, false, index, tempo) == freeMs);
        }
    }
}

TEST_CASE("DelayTime: every synchronized note choice maps to its musical duration") {
    constexpr std::array<float, 8> expectedMs{2000.0f, 1000.0f,        500.0f,        250.0f,
                                              125.0f,  1000.0f / 3.0f, 500.0f / 3.0f, 750.0f};

    for (std::size_t index = 0; index < expectedMs.size(); ++index) {
        const auto actual = j37delay::effectiveDelayMs(0.0f, true, static_cast<int>(index), 120.0);
        CHECK(actual == Catch::Approx(expectedMs[index]).margin(1.0e-4));
    }
}

TEST_CASE("DelayTime: synchronized duration scales inversely with host tempo") {
    CHECK(j37delay::effectiveDelayMs(42.0f, true, 2, 60.0) == Catch::Approx(1000.0f));
    CHECK(j37delay::effectiveDelayMs(42.0f, true, 2, 120.0) == Catch::Approx(500.0f));
    CHECK(j37delay::effectiveDelayMs(42.0f, true, 2, 240.0) == Catch::Approx(250.0f));
    CHECK(j37delay::effectiveDelayMs(std::numeric_limits<float>::quiet_NaN(), true, 2, 120.0) ==
          Catch::Approx(500.0f));

    // At a constant tempo the dotted quarter remains exactly 1.5 times a quarter.
    const auto quarter = j37delay::effectiveDelayMs(0.0f, true, 2, 90.0);
    const auto dottedQuarter = j37delay::effectiveDelayMs(0.0f, true, 7, 90.0);
    CHECK(dottedQuarter == Catch::Approx(quarter * 1.5f));
}

TEST_CASE("DelayTime: every note has the same inverse tempo scaling") {
    for (int index = 0; index < 8; ++index) {
        const auto at60Bpm = j37delay::effectiveDelayMs(0.0f, true, index, 60.0);
        const auto at120Bpm = j37delay::effectiveDelayMs(0.0f, true, index, 120.0);
        const auto at240Bpm = j37delay::effectiveDelayMs(0.0f, true, index, 240.0);

        CHECK(at60Bpm == Catch::Approx(at120Bpm * 2.0f));
        CHECK(at120Bpm == Catch::Approx(at240Bpm * 2.0f));
    }
}

TEST_CASE("DelayTime: every note duration remains positive and finite at ordinary tempos") {
    for (const auto tempo : {20.0, 60.0, 137.0, 300.0}) {
        for (int index = 0; index < 8; ++index) {
            const auto duration = j37delay::effectiveDelayMs(0.0f, true, index, tempo);
            REQUIRE(std::isfinite(duration));
            CHECK(duration > 0.0f);
        }
    }
}

TEST_CASE("DelayTime: note indices outside the table clamp to its nearest endpoint") {
    const auto wholeNote = j37delay::effectiveDelayMs(0.0f, true, 0, 120.0);
    const auto dottedQuarter = j37delay::effectiveDelayMs(0.0f, true, 7, 120.0);

    for (const auto index : {std::numeric_limits<int>::min(), -1})
        CHECK(j37delay::effectiveDelayMs(0.0f, true, index, 120.0) == wholeNote);

    for (const auto index : {8, std::numeric_limits<int>::max()})
        CHECK(j37delay::effectiveDelayMs(0.0f, true, index, 120.0) == dottedQuarter);
}

TEST_CASE("DelayTime: synchronized mode floors non-positive and sub-1 BPM values") {
    const auto atOneBpm = j37delay::effectiveDelayMs(0.0f, true, 2, 1.0);
    CHECK(atOneBpm == Catch::Approx(240000.0f));

    for (const auto tempo : {0.0, -1.0, 0.5})
        CHECK(j37delay::effectiveDelayMs(0.0f, true, 2, tempo) == atOneBpm);
}

TEST_CASE("DelayTime: an infinite tempo produces a finite zero synchronized delay") {
    const auto delay =
        j37delay::effectiveDelayMs(0.0f, true, 2, std::numeric_limits<double>::infinity());
    REQUIRE(std::isfinite(delay));
    CHECK(delay == 0.0f);
}

TEST_CASE("DelayTime: a NaN synchronized tempo follows the one-BPM floor") {
    const auto atOneBpm = j37delay::effectiveDelayMs(0.0f, true, 2, 1.0);
    const auto withNanTempo =
        j37delay::effectiveDelayMs(0.0f, true, 2, std::numeric_limits<double>::quiet_NaN());
    CHECK(withNanTempo == atOneBpm);
}
