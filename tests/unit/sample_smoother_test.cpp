// =============================================================================
//  Unit tests for the shared sample clock and smoother adapter -
//  Source/DSP/SampleSmoother.h.
// =============================================================================
#include "juce_smoothed_value_shim.h"

#include "DSP/SampleSmoother.h"

#include <catch_amalgamated.hpp>

TEST_CASE("SampleSmoother: starting smoother advances the shared sample clock") {
    SampleClock clock;
    SampleSmoother first{clock, true, false, 0.25f};
    SampleSmoother second{clock, false, false, 0.75f};
    first.reset(48000.0, 0.01);
    second.reset(48000.0, 0.01);
    first.setCurrentAndTargetValue(0.25f);
    second.setCurrentAndTargetValue(0.75f);

    CHECK(first.getNextValue() == 0.25f);
    CHECK(clock.sample == 1);
    CHECK(second.getCurrentValue() == 0.75f);
    CHECK(clock.sample == 1);
    CHECK(second.getNextValue() == 0.75f);
    CHECK(clock.sample == 1);
    CHECK(first.getNextValue() == 0.25f);
    CHECK(clock.sample == 2);
}

TEST_CASE("SampleSmoother: a target after reset snaps immediately, later targets ramp") {
    SampleClock clock;
    SampleSmoother smoother{clock, true, false, 0.0f};
    smoother.reset(100.0, 1.0);
    smoother.setTargetValue(1.0f);

    CHECK(smoother.getNextValue() == 1.0f);
    CHECK_FALSE(smoother.isSmoothing());

    smoother.setTargetValue(0.0f);
    CHECK(smoother.isSmoothing());
    CHECK(smoother.getNextValue() < 1.0f);
    CHECK(smoother.getNextValue() > 0.0f);
}

TEST_CASE("SampleSmoother: getCurrentValue catches up lazily to elapsed shared samples") {
    SampleClock clock;
    SampleSmoother starting{clock, true, false, 0.0f};
    SampleSmoother following{clock, false, false, 0.0f};
    starting.reset(100.0, 1.0);
    following.reset(100.0, 1.0);
    starting.setCurrentAndTargetValue(0.0f);
    following.setCurrentAndTargetValue(0.0f);
    following.setTargetValue(1.0f);

    (void)starting.getNextValue();
    const auto afterOne = following.getCurrentValue();
    CHECK(afterOne == 0.01f);
    (void)starting.getNextValue();
    const auto afterTwo = following.getCurrentValue();
    CHECK(afterTwo == 0.02f);
    CHECK(following.getCurrentValue() == afterTwo);
}

TEST_CASE("SampleSmoother: inversion is applied consistently to current and next values") {
    SampleClock clock;
    SampleSmoother smoother{clock, true, true, 0.2f};
    smoother.reset(48000.0, 0.1);
    smoother.setCurrentAndTargetValue(0.2f);

    CHECK(smoother.getCurrentValue() == 0.8f);
    CHECK(smoother.getNextValue() == 0.8f);
}

TEST_CASE("SampleSmoother: skip does not advance an already sample-clocked ramp") {
    SampleClock clock;
    SampleSmoother smoother{clock, true, false, 0.0f};
    smoother.reset(100.0, 1.0);
    smoother.setCurrentAndTargetValue(0.0f);
    smoother.setTargetValue(1.0f);

    (void)smoother.getNextValue();
    const auto beforeSkip = smoother.getCurrentValue();
    smoother.skip(10);
    CHECK(smoother.getCurrentValue() == beforeSkip);
    CHECK(clock.sample == 1);
}
