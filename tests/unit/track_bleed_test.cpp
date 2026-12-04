// =============================================================================
//  Unit tests for the inter-track bleed - Source/DSP/TrackBleed.h.
//
//  The cross-feed is a symmetric convex move toward the neighbouring track. Check
//  identity, layout calibration and bounds with deterministic sample pairs.
// =============================================================================
#include "DSP/TrackBleed.h"

#include <catch_amalgamated.hpp>

#include <array>

TEST_CASE("TrackBleed: zero crosstalk preserves both channels") {
    const auto frame = j37dsp::trackBleedFrame(0.5f, -0.25f, 1.0f, 1.0f, 0.0f);
    CHECK(frame.left == 0.5f);
    CHECK(frame.right == -0.25f);
}

TEST_CASE("TrackBleed: each channel moves toward the opposite track symmetrically") {
    const auto frame = j37dsp::trackBleedFrame(0.5f, -0.5f, 0.0f, 0.0f, 0.02f);
    CHECK(frame.left == Catch::Approx(0.49f));
    CHECK(frame.right == Catch::Approx(-0.49f));

    const auto mirrored = j37dsp::trackBleedFrame(-0.4f, 0.4f, 0.4f, -0.4f, 0.055f);
    CHECK(mirrored.left == Catch::Approx(-mirrored.right));
}

TEST_CASE("TrackBleed: cross-feed stays within the input-to-neighbour interval") {
    for (const auto crosstalk : {0.0f, 0.01f, 0.5f, 1.0f}) {
        const auto frame = j37dsp::trackBleedFrame(-2.0f, 3.0f, 7.0f, -9.0f, crosstalk);
        CHECK(frame.left >= -2.0f);
        CHECK(frame.left <= 7.0f);
        CHECK(frame.right <= 3.0f);
        CHECK(frame.right >= -9.0f);
    }
}

TEST_CASE("TrackBleed: layout tables preserve calibrated order and delay values") {
    constexpr std::array<float, 3> expectedCrosstalk{0.020f, 0.010f, 0.055f};
    constexpr std::array<float, 3> expectedSpacingMs{0.018f, 0.042f, 0.009f};

    CHECK(j37dsp::kTrackCrosstalk == expectedCrosstalk);
    CHECK(j37dsp::kTrackSpacingMs == expectedSpacingMs);
    CHECK(j37dsp::kTrackCrosstalk[1] < j37dsp::kTrackCrosstalk[0]);
    CHECK(j37dsp::kTrackCrosstalk[0] < j37dsp::kTrackCrosstalk[2]);
}
