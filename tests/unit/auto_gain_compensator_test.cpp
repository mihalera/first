// =============================================================================
//  Unit tests for programme-level gain compensation -
//  Source/DSP/AutoGainCompensator.h.
// =============================================================================
#include "DSP/AutoGainCompensator.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <initializer_list>

TEST_CASE("AutoGainCompensator: reset and lossless input remain exactly at unity") {
    j37dsp::AutoGainCompensator compensator;

    CHECK(compensator.getGain() == 1.0f);
    CHECK(compensator.process(0.25f, 0.25f, 1.0f) == 1.0f);
    CHECK(compensator.getSmoothedDb() == 0.0f);

    (void)compensator.process(1.0f, 0.25f, 1.0f);
    REQUIRE(compensator.getGain() > 1.0f);
    compensator.reset();

    CHECK(compensator.getSmoothedDb() == 0.0f);
    CHECK(compensator.getGain() == 1.0f);
}

TEST_CASE("AutoGainCompensator: louder output is never attenuated") {
    j37dsp::AutoGainCompensator compensator;

    CHECK(compensator.process(0.25f, 1.0f, 1.0f) == 1.0f);
    CHECK(compensator.process(1.0f, 1.0f, 1.0f) == 1.0f);
    CHECK(compensator.getSmoothedDb() == 0.0f);
}

TEST_CASE("AutoGainCompensator: restoration is capped at twelve decibels") {
    j37dsp::AutoGainCompensator compensator;

    const auto gain = compensator.process(1.0f, 0.001f, 1.0f);

    CHECK(compensator.getSmoothedDb() == Catch::Approx(12.0f));
    CHECK(gain == Catch::Approx(std::pow(10.0f, 12.0f / 20.0f)));
    CHECK(gain <= std::pow(10.0f, j37dsp::AutoGainCompensator::maximumRestorationDb / 20.0f));
}

TEST_CASE("AutoGainCompensator: correction follows the one-pole coefficient") {
    j37dsp::AutoGainCompensator compensator;
    const auto gain = compensator.process(1.0f, 0.25f, 0.5f);

    CHECK(compensator.getSmoothedDb() == Catch::Approx(6.0206f * 0.5f).margin(1.0e-3f));
    CHECK(gain == Catch::Approx(std::pow(10.0f, compensator.getSmoothedDb() / 20.0f)));
}

TEST_CASE("AutoGainCompensator: silence and invalid powers return unity without changing state") {
    j37dsp::AutoGainCompensator compensator;
    (void)compensator.process(1.0f, 0.25f, 0.5f);
    const auto previousDb = compensator.getSmoothedDb();

    const auto nan = std::numeric_limits<float>::quiet_NaN();
    const auto infinity = std::numeric_limits<float>::infinity();
    for (const auto badPower :
         {0.0f, -1.0f, nan, infinity, -infinity, j37dsp::AutoGainCompensator::minimumOutputPower}) {
        CHECK(compensator.process(1.0f, badPower, 1.0f) == 1.0f);
        CHECK(compensator.getSmoothedDb() == previousDb);
    }

    CHECK(compensator.process(0.0f, 0.25f, 1.0f) == 1.0f);
    CHECK(compensator.process(nan, 0.25f, 1.0f) == 1.0f);
    CHECK(compensator.process(infinity, 0.25f, 1.0f) == 1.0f);
    CHECK(compensator.getSmoothedDb() == previousDb);
}
