// =============================================================================
//  Unit tests for the anti-phase frame detector - Source/DSP/AntiPhaseDetector.h.
//
//  The guard's detector and engagement functions are stateless, so test their numeric
//  contracts directly at healthy, inverted, silent and clamped boundaries.
// =============================================================================
#include "DSP/AntiPhaseDetector.h"

#include <catch_amalgamated.hpp>

#include <cmath>

TEST_CASE("AntiPhaseDetector: frame energy separates sum and difference") {
    CHECK(j37dsp::antiPhaseFrameEnergy(1.0f, 0.0f) == Catch::Approx(1.0f));
    CHECK(j37dsp::antiPhaseFrameEnergy(0.0f, 1.0f) == Catch::Approx(-1.0f));
    CHECK(j37dsp::antiPhaseFrameEnergy(0.5f, 0.5f) == Catch::Approx(0.0f));
    CHECK(j37dsp::antiPhaseFrameMagnitude(0.5f, 0.5f) == Catch::Approx(0.5f));
    CHECK(j37dsp::antiPhaseFrameMagnitude(0.0f, 0.0f) == 0.0f);
}

TEST_CASE("AntiPhaseDetector: opposition is normalized and bounded") {
    CHECK(j37dsp::antiPhaseOpposition(1.0f, 1.0f) == 0.0f);
    CHECK(j37dsp::antiPhaseOpposition(0.0f, 1.0f) == 0.0f);
    CHECK(j37dsp::antiPhaseOpposition(-3.0f, 5.0f) == Catch::Approx(0.6f));
    CHECK(j37dsp::antiPhaseOpposition(-1.0f, 1.0f) == 1.0f);
    CHECK(j37dsp::antiPhaseOpposition(-20.0f, 1.0f) == 1.0f);
    CHECK(j37dsp::antiPhaseOpposition(-1.0f, 0.0f) == 1.0f);
    CHECK(j37dsp::antiPhaseOpposition(0.0f, 0.0f) == 0.0f);
}

TEST_CASE("AntiPhaseDetector: energy envelopes move by the supplied one-pole") {
    CHECK(j37dsp::antiPhaseTrackEnergy(0.0f, 1.0f, 0.5f) == Catch::Approx(0.5f));
    CHECK(j37dsp::antiPhaseTrackEnergy(0.5f, 1.0f, 0.5f) == Catch::Approx(0.75f));
    CHECK(j37dsp::antiPhaseTrackEnergy(1.0f, 0.0f, 0.25f) == Catch::Approx(0.75f));

    CHECK(j37dsp::antiPhaseTrackMagnitude(0.0f, 1.0f, 0.5f) == Catch::Approx(0.5f));
    CHECK(j37dsp::antiPhaseTrackMagnitude(0.0f, -5.0f, 0.5f) == j37dsp::kAntiPhaseMagnitudeFloor);
}

TEST_CASE("AntiPhaseDetector: guard engagement follows opposition or relaxes smoothly") {
    CHECK(j37dsp::antiPhaseEngage(0.8f, 1.0f, 0.5f, true) == Catch::Approx(0.9f));
    CHECK(j37dsp::antiPhaseEngage(0.8f, 1.0f, 0.5f, false) == Catch::Approx(0.4f));
    CHECK(j37dsp::antiPhaseEngage(0.0f, 0.0f, 0.5f, true) == 0.0f);

    CHECK_FALSE(j37dsp::antiPhaseIsEngaged(0.0f));
    CHECK_FALSE(j37dsp::antiPhaseIsEngaged(j37dsp::kAntiPhaseEngageThreshold));
    CHECK(j37dsp::antiPhaseIsEngaged(2.0f * j37dsp::kAntiPhaseEngageThreshold));
}
