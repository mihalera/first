// =============================================================================
//  Unit tests for the tape output-stage coefficients -
//  Source/DSP/TapeOutputStage.h.
// =============================================================================
#include "shim.h"

#include "DSP/HotPathMath.h"
#include "DSP/TapeOutputStage.h"

#include <catch_amalgamated.hpp>

#include <cmath>

TEST_CASE("TapeOutputStage: nominal setup derives all three output coefficients") {
    const auto setup = j37out::makeTapeOutputStage(0.0f, 1.0f, 48000.0f);

    CHECK(setup.hissBandLimit ==
          onePoleCoefficient(1000.0f / (juce::MathConstants<float>::twoPi * 16000.0f), 48000.0f));
    CHECK(setup.dcBlockR ==
          Catch::Approx(1.0f - juce::MathConstants<float>::twoPi * 8.0f / 48000.0f));
    CHECK(setup.finalOutputGain == Catch::Approx(0.78f * 1.02f));
}

TEST_CASE("TapeOutputStage: hiss band limit and DC pole shorten with higher rate") {
    const auto at48k = j37out::makeTapeOutputStage(0.0f, 1.0f, 48000.0f);
    const auto at96k = j37out::makeTapeOutputStage(0.0f, 1.0f, 96000.0f);

    CHECK(at96k.hissBandLimit < at48k.hissBandLimit);
    CHECK(at96k.dcBlockR > at48k.dcBlockR);
    CHECK(at48k.dcBlockR >= 0.5f);
    CHECK(at48k.dcBlockR <= 0.9999f);
}

TEST_CASE("TapeOutputStage: drive and speed move the static output trim") {
    const auto nominal = j37out::makeTapeOutputStage(0.0f, 1.0f, 48000.0f);
    const auto driven = j37out::makeTapeOutputStage(1.0f, 1.0f, 48000.0f);
    const auto slow = j37out::makeTapeOutputStage(0.0f, 0.76f, 48000.0f);
    const auto fast = j37out::makeTapeOutputStage(0.0f, 1.34f, 48000.0f);

    CHECK(driven.finalOutputGain < nominal.finalOutputGain);
    CHECK(fast.finalOutputGain > slow.finalOutputGain);
    CHECK(slow.finalOutputGain < nominal.finalOutputGain);
}

TEST_CASE("TapeOutputStage: replacement stock does not alter drive gain formula") {
    const auto zeroDrive = j37out::makeTapeOutputStage(0.0f, 1.0f, 48000.0f);
    const auto fullDrive = j37out::makeTapeOutputStage(1.0f, 1.0f, 48000.0f);

    CHECK(zeroDrive.finalOutputGain ==
          Catch::Approx(0.78f * j37dsp::tapeDriveGainCompensation(0.0f) * 1.02f));
    CHECK(fullDrive.finalOutputGain ==
          Catch::Approx(0.78f * j37dsp::tapeDriveGainCompensation(1.0f) * 1.02f));
}
