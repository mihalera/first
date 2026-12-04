// =============================================================================
//  Unit tests for stereo width and track-width tilt - Source/DSP/StereoWidth.h.
//
//  The matrix must fold to mono at zero width, preserve stereo at unity and change
//  side energy without changing the mono fold-down. Control and layout limits are
//  also pinned here.
// =============================================================================
#include "DSP/StereoWidth.h"

#include <catch_amalgamated.hpp>

TEST_CASE("StereoWidth: control maps to the full matrix travel and clamps") {
    CHECK(j37dsp::stereoWidthFromControl(0.0f) == 0.0f);
    CHECK(j37dsp::stereoWidthFromControl(0.25f) == 0.5f);
    CHECK(j37dsp::stereoWidthFromControl(0.5f) == 1.0f);
    CHECK(j37dsp::stereoWidthFromControl(1.0f) == 2.0f);
    CHECK(j37dsp::stereoWidthFromControl(-1.0f) == 0.0f);
    CHECK(j37dsp::stereoWidthFromControl(2.0f) == 2.0f);
}

TEST_CASE("StereoWidth: zero width folds to mono and unity width is an identity") {
    constexpr float left = 0.8f;
    constexpr float right = -0.2f;

    const auto mono = j37dsp::stereoWidthFrame(left, right, 0.0f);
    CHECK(mono.left == Catch::Approx(0.3f));
    CHECK(mono.right == Catch::Approx(0.3f));

    const auto unchanged = j37dsp::stereoWidthFrame(left, right, 1.0f);
    CHECK(unchanged.left == Catch::Approx(left));
    CHECK(unchanged.right == Catch::Approx(right));
}

TEST_CASE("StereoWidth: widening changes sides but preserves the mono fold-down") {
    constexpr float left = 0.7f;
    constexpr float right = 0.1f;
    const auto originalMid = 0.5f * (left + right);

    const auto widened = j37dsp::stereoWidthFrame(left, right, 2.0f);
    CHECK(widened.left == Catch::Approx(1.0f));
    CHECK(widened.right == Catch::Approx(-0.2f));
    CHECK(0.5f * (widened.left + widened.right) == Catch::Approx(originalMid));

    const auto swapped = j37dsp::stereoWidthFrame(right, left, 2.0f);
    CHECK(swapped.left == Catch::Approx(widened.right));
    CHECK(swapped.right == Catch::Approx(widened.left));
}

TEST_CASE("StereoWidth: track tilt is neutral at reference and bounded at extremes") {
    CHECK(j37dsp::trackWidthTilt(1.0f) == 1.0f);
    CHECK(j37dsp::trackWidthTilt(0.82f) < 1.0f);
    CHECK(j37dsp::trackWidthTilt(1.2f) > 1.0f);
    CHECK(j37dsp::trackWidthTilt(-10.0f) == j37dsp::kTrackWidthTiltMin);
    CHECK(j37dsp::trackWidthTilt(10.0f) == j37dsp::kTrackWidthTiltMax);
}
