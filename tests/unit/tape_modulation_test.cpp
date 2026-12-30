// =============================================================================
//  Unit tests for tape controls, speed mapping and LFO rates - Source/DSP/TapeModulation.h.
// =============================================================================
#include "shim.h"

#include "DSP/TapeModulation.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <initializer_list>
#include <limits>

TEST_CASE("TapeModulation: character controls produce nonlinear shaping curves") {
    const auto full = j37mod::makeTapeModulation(1.0f, 1.0f, 1.0f, 1.0f, 1, 1.0f, 120.0);
    const auto half = j37mod::makeTapeModulation(0.5f, 0.5f, 0.5f, 0.5f, 1, 1.0f, 120.0);

    CHECK(full.driveCurve == 1.0f);
    CHECK(full.biasCurve == 1.0f);
    CHECK(full.wowCurve == 1.0f);
    CHECK(full.flutterCurve == 1.0f);
    CHECK(half.driveCurve == Catch::Approx(std::pow(0.5f, 1.45f)));
    CHECK(half.biasCurve == Catch::Approx(std::pow(0.5f, 1.30f)));
    CHECK(half.wowCurve == Catch::Approx(std::pow(0.5f, 1.55f)));
    CHECK(half.flutterCurve == Catch::Approx(std::pow(0.5f, 1.45f)));
    CHECK(half.driveCurve < 0.5f);
}

TEST_CASE("TapeModulation: speed choices and platter position map to machine speed") {
    const auto slow = j37mod::makeTapeModulation(0.0f, 0.0f, 0.0f, 0.0f, 0, 1.0f, 120.0);
    const auto normal = j37mod::makeTapeModulation(0.0f, 0.0f, 0.0f, 0.0f, 1, 1.0f, 120.0);
    const auto fast = j37mod::makeTapeModulation(0.0f, 0.0f, 0.0f, 0.0f, 2, 1.0f, 120.0);
    const auto stopped = j37mod::makeTapeModulation(0.0f, 0.0f, 0.0f, 0.0f, 1, 0.0f, 120.0);
    const auto clampedHigh = j37mod::makeTapeModulation(0.0f, 0.0f, 0.0f, 0.0f, 9, 1.0f, 120.0);

    CHECK(slow.speedScale == Catch::Approx(0.76f));
    CHECK(normal.speedScale == Catch::Approx(1.0f));
    CHECK(fast.speedScale == Catch::Approx(1.34f));
    CHECK(stopped.speedScale == Catch::Approx(0.76f));
    CHECK(clampedHigh.speedScale == Catch::Approx(1.34f));
    CHECK(clampedHigh.wowFreq > 0.0f);
}

TEST_CASE("TapeModulation: wow follows tempo and clamps its anchor") {
    const auto at60 = j37mod::makeTapeModulation(0.0f, 0.0f, 0.5f, 0.0f, 1, 1.0f, 60.0);
    const auto at120 = j37mod::makeTapeModulation(0.0f, 0.0f, 0.5f, 0.0f, 1, 1.0f, 120.0);
    const auto at240 = j37mod::makeTapeModulation(0.0f, 0.0f, 0.5f, 0.0f, 1, 1.0f, 240.0);
    const auto lowTempo = j37mod::makeTapeModulation(0.0f, 0.0f, 0.5f, 0.0f, 1, 1.0f, 1.0);
    const auto highTempo = j37mod::makeTapeModulation(0.0f, 0.0f, 0.5f, 0.0f, 1, 1.0f, 5000.0);

    CHECK(at60.wowFreq == Catch::Approx(at120.wowFreq * 0.5f));
    CHECK(at240.wowFreq == Catch::Approx(at120.wowFreq * 2.0f));
    CHECK(lowTempo.wowFreq == Catch::Approx(0.10f * (0.30f + lowTempo.wowCurve * 1.40f)));
    CHECK(highTempo.wowFreq == Catch::Approx(3.0f * (0.30f + highTempo.wowCurve * 1.40f)));
    CHECK(lowTempo.flutterFreq == highTempo.flutterFreq);
}

TEST_CASE("TapeModulation: flutter rate is mechanical rather than tempo-locked") {
    const auto slowSpeed = j37mod::makeTapeModulation(0.0f, 0.0f, 0.5f, 0.5f, 0, 0.5f, 60.0);
    const auto fastSpeed = j37mod::makeTapeModulation(0.0f, 0.0f, 0.5f, 0.5f, 2, 1.0f, 240.0);

    CHECK(fastSpeed.flutterFreq > slowSpeed.flutterFreq);
    CHECK(fastSpeed.wowFreq > slowSpeed.wowFreq);
    CHECK(std::isfinite(fastSpeed.flutterFreq));
    CHECK(std::isfinite(fastSpeed.wowFreq));
}
