// =============================================================================
//  Unit tests for hot-path scalar helpers - Source/DSP/HotPathMath.h.
// =============================================================================
#include "shim.h"

#include "DSP/HotPathMath.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <limits>

TEST_CASE("HotPathMath: one-pole time coefficients are positive and rate-aware") {
    const auto at48k = onePoleCoefficient(10.0f, 48000.0f);
    const auto at96k = onePoleCoefficient(10.0f, 96000.0f);

    REQUIRE(at48k > 0.0f);
    CHECK(at48k < 1.0f);
    CHECK(at96k < at48k);
    CHECK(at48k == Catch::Approx(1.0f - std::exp(-1.0f / 480.0f)));
}

TEST_CASE("HotPathMath: one-pole coefficient builders protect invalid low inputs") {
    const auto minimumTime = onePoleCoefficient(0.0f, 48000.0f);
    const auto negativeTime = onePoleCoefficient(-10.0f, 48000.0f);
    const auto minimumRate = onePoleCoefficient(10.0f, 0.0f);
    const auto oneHzRate = onePoleCoefficient(10.0f, 1.0f);

    CHECK(minimumTime == negativeTime);
    CHECK(minimumRate == oneHzRate);
    CHECK(std::isfinite(minimumTime));
    CHECK(std::isfinite(minimumRate));
    CHECK(onePoleCoefficientHz(0.0f, 48000.0f) > 0.0f);
    CHECK(onePoleCoefficientHz(-100.0f, 48000.0f) == onePoleCoefficientHz(1.0f, 48000.0f));
    CHECK(onePoleCoefficientHz(1000000.0f, 1.0f) == 1.0f);
}

TEST_CASE("HotPathMath: soft clip is transparent through its knee and symmetric") {
    for (const auto input : {-0.7f, -0.5f, 0.0f, 0.5f, 0.7f})
        CHECK(softClip(input) == input);

    for (const auto input : {0.71f, 0.9f, 1.0f, 10.0f})
        CHECK(softClip(-input) == Catch::Approx(-softClip(input)));

    CHECK(softClip(0.70f) == 0.70f);
    CHECK(softClip(0.70001f) == Catch::Approx(0.70f).margin(2.0e-5f));
    CHECK(std::abs(softClip(std::numeric_limits<float>::infinity())) <= 0.985f);
    CHECK(std::abs(softClip(-std::numeric_limits<float>::infinity())) <= 0.985f);
}

TEST_CASE("HotPathMath: soft clip asymptotically respects its output ceiling") {
    for (const auto input : {0.71f, 1.0f, 2.0f, 100.0f, 1.0e20f}) {
        const auto output = softClip(input);
        REQUIRE(std::isfinite(output));
        CHECK(output >= 0.70f);
        CHECK(output <= 0.985f);
    }

    CHECK(softClip(100.0f) > softClip(1.0f));
    CHECK(softClip(100.0f) == 0.985f);
}

TEST_CASE("HotPathMath: soft-knee reduction is zero below threshold and continuous") {
    constexpr float threshold = -12.0f;
    constexpr float knee = 6.0f;
    constexpr float ratio = 4.0f;

    CHECK(softKneeReductionDb(threshold - knee * 0.5f, threshold, knee, ratio) == 0.0f);
    CHECK(softKneeReductionDb(threshold - 10.0f, threshold, knee, ratio) == 0.0f);
    CHECK(softKneeReductionDb(threshold, threshold, knee, ratio) == Catch::Approx(-0.5625f));
    CHECK(softKneeReductionDb(threshold + knee * 0.5f, threshold, knee, ratio) ==
          Catch::Approx(-2.25f));
    CHECK(softKneeReductionDb(threshold + knee * 0.5f - 1.0e-4f, threshold, knee, ratio) ==
          Catch::Approx(-2.25f).margin(1.0e-4f));
    CHECK(softKneeReductionDb(threshold + 12.0f, threshold, knee, ratio) == Catch::Approx(-9.0f));
    CHECK(softKneeReductionDb(threshold + 12.0f, threshold, knee, 1.0f) == 0.0f);
}
