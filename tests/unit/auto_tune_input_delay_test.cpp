// =============================================================================
//  Unit tests for the detector-aligned audio delay -
//  Source/DSP/AutoTuneInputDelay.h.
// =============================================================================
#include "../dsp/shim.h"

#include "DSP/AutoTuneInputDelay.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <limits>

TEST_CASE("AutoTuneInputDelay: detector latency follows analysis-rate time") {
    const auto at12k = AutoTuneInputDelay::detectorDelaySeconds(12000.0f);
    const auto at11025 = AutoTuneInputDelay::detectorDelaySeconds(11025.0f);
    const auto at24k = AutoTuneInputDelay::detectorDelaySeconds(24000.0f);

    CHECK(at12k == Catch::Approx(42.6667e-3).margin(1.0e-5));
    CHECK(at11025 == Catch::Approx(42.6304e-3).margin(1.0e-5));
    CHECK(at24k == Catch::Approx(32.0e-3).margin(1.0e-5));
    CHECK(AutoTuneInputDelay::detectorDelaySeconds(0.0f) == 0.0);
    CHECK(AutoTuneInputDelay::detectorDelaySeconds(-12000.0f) == 0.0);
}

TEST_CASE("AutoTuneInputDelay: prepare clamps frame count and channel count") {
    AutoTuneInputDelay delay;
    CHECK_FALSE(delay.isPrepared());
    CHECK(delay.process(0, 0.25f) == 0.25f);

    delay.prepare(0.0, 0, -1.0);
    CHECK(delay.isPrepared());
    CHECK(delay.frames() == 1);
    CHECK(delay.process(0, 0.25f) == 0.0f);
    CHECK(delay.process(1, 0.5f) == 0.5f);

    delay.prepare(48000.0, 100, 0.0);
    CHECK(delay.frames() == 1);
    CHECK(delay.process(1, 0.5f) == 0.0f);
    CHECK(delay.process(2, 0.75f) == 0.75f);
}

TEST_CASE("AutoTuneInputDelay: emits each channel exactly the prepared number of frames late") {
    AutoTuneInputDelay delay;
    delay.prepare(48000.0, 2, 3.0 / 48000.0);
    REQUIRE(delay.frames() == 3);

    for (int frame = 1; frame <= 8; ++frame) {
        const auto left = delay.process(0, static_cast<float>(frame));
        const auto right = delay.process(1, static_cast<float>(-frame));
        const auto expected =
            frame <= delay.frames() ? 0.0f : static_cast<float>(frame - delay.frames());

        CHECK(left == expected);
        CHECK(right == -expected);
    }
}

TEST_CASE("AutoTuneInputDelay: sampleAgo reads current and fractional history without advancing") {
    AutoTuneInputDelay delay;
    delay.prepare(48000.0, 1, 4.0 / 48000.0);

    for (int frame = 1; frame <= 4; ++frame)
        (void)delay.process(0, static_cast<float>(frame));

    CHECK(delay.sampleAgo(0, 0.0) == Catch::Approx(4.0f));
    CHECK(delay.sampleAgo(0, 1.0) == Catch::Approx(3.0f));
    CHECK(delay.sampleAgo(0, 1.5) == Catch::Approx(2.5f));
    CHECK(delay.sampleAgo(1, 0.0) == 0.0f);
    CHECK(delay.sampleAgo(-1, 0.0) == 0.0f);
    CHECK(delay.process(0, 5.0f) == 1.0f);
}

TEST_CASE("AutoTuneInputDelay: reset clears history and non-finite input becomes silence") {
    AutoTuneInputDelay delay;
    delay.prepare(48000.0, 1, 2.0 / 48000.0);
    CHECK(delay.process(0, 1.0f) == 0.0f);
    CHECK(delay.process(0, 2.0f) == 0.0f);
    CHECK(delay.process(0, 3.0f) == 1.0f);

    delay.reset();
    CHECK(delay.process(0, 4.0f) == 0.0f);
    CHECK(delay.process(0, std::numeric_limits<float>::quiet_NaN()) == 0.0f);
    CHECK(delay.process(0, std::numeric_limits<float>::infinity()) == 4.0f);
    CHECK(std::isfinite(delay.process(0, -std::numeric_limits<float>::infinity())));
}

TEST_CASE("AutoTuneInputDelay: priming a shorter ring carries resampled recent history") {
    AutoTuneInputDelay longDelay;
    AutoTuneInputDelay shortDelay;
    longDelay.prepare(48000.0, 1, 4.0 / 48000.0);
    shortDelay.prepare(48000.0, 1, 2.0 / 48000.0);

    for (int frame = 1; frame <= 6; ++frame)
        (void)longDelay.process(0, static_cast<float>(frame));

    shortDelay.primeFrom(longDelay, 1);
    CHECK(shortDelay.process(0, 99.0f) == Catch::Approx(2.0f));
}
