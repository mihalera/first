// =============================================================================
//  Unit tests for glue-compressor calibration - Source/DSP/GlueOperatingPoints.h.
//
//  Input and output trims independently drive their compressors, while stock, speed
//  and engine rate determine their detector constants.
// =============================================================================
#include "shim.h"

#include "DSP/GlueOperatingPoints.h"

#include <catch_amalgamated.hpp>

#include <cmath>

TEST_CASE("GlueOperatingPoints: neutral trims place both thresholds at calibration midpoints") {
    const auto points = j37glueop::makeGlueOperatingPoints(0.0f, 0.0f, 0, 1.0f, 48000.0f);

    CHECK(points.inputThresholdDb == Catch::Approx(-10.0f));
    CHECK(points.outputThresholdDb == Catch::Approx(-10.5f));
    CHECK(points.inputMakeupFraction > 0.0f);
    CHECK(points.outputMakeupFraction > 0.0f);
}

TEST_CASE("GlueOperatingPoints: input and output trims affect only their own stage") {
    const auto neutral = j37glueop::makeGlueOperatingPoints(0.0f, 0.0f, 0, 1.0f, 48000.0f);
    const auto hotInput = j37glueop::makeGlueOperatingPoints(24.0f, 0.0f, 0, 1.0f, 48000.0f);
    const auto hotOutput = j37glueop::makeGlueOperatingPoints(0.0f, 24.0f, 0, 1.0f, 48000.0f);

    CHECK(hotInput.inputThresholdDb > neutral.inputThresholdDb);
    CHECK(hotInput.inputCompressorRatio > neutral.inputCompressorRatio);
    CHECK(hotInput.inputMakeupFraction > neutral.inputMakeupFraction);
    CHECK(hotInput.outputThresholdDb == neutral.outputThresholdDb);
    CHECK(hotOutput.outputThresholdDb > neutral.outputThresholdDb);
    CHECK(hotOutput.outputCompressorRatio > neutral.outputCompressorRatio);
    CHECK(hotOutput.outputMakeupFraction > neutral.outputMakeupFraction);
    CHECK(hotOutput.inputThresholdDb == neutral.inputThresholdDb);
}

TEST_CASE("GlueOperatingPoints: trims and stock indices clamp to supported endpoints") {
    const auto soft = j37glueop::makeGlueOperatingPoints(-1000.0f, -1000.0f, -50, 1.0f, 48000.0f);
    const auto hot = j37glueop::makeGlueOperatingPoints(1000.0f, 1000.0f, 50, 1.0f, 48000.0f);
    const auto minTrim = j37glueop::makeGlueOperatingPoints(-24.0f, -24.0f, 0, 1.0f, 48000.0f);
    const auto maxTrim = j37glueop::makeGlueOperatingPoints(24.0f, 24.0f, 7, 1.0f, 48000.0f);

    CHECK(soft.inputThresholdDb == minTrim.inputThresholdDb);
    CHECK(soft.outputThresholdDb == minTrim.outputThresholdDb);
    CHECK(hot.inputThresholdDb == maxTrim.inputThresholdDb);
    CHECK(hot.outputThresholdDb == maxTrim.outputThresholdDb);
    CHECK(hot.inputMakeupFraction == maxTrim.inputMakeupFraction);
    CHECK(hot.outputMakeupFraction == maxTrim.outputMakeupFraction);
}

TEST_CASE("GlueOperatingPoints: faster speed and hotter stock shorten attack constants") {
    const auto slow = j37glueop::makeGlueOperatingPoints(0.0f, 0.0f, 0, 0.76f, 48000.0f);
    const auto fast = j37glueop::makeGlueOperatingPoints(0.0f, 0.0f, 0, 1.34f, 48000.0f);
    const auto hotStock = j37glueop::makeGlueOperatingPoints(0.0f, 0.0f, 7, 1.0f, 48000.0f);

    CHECK(fast.inputCoefficients.attack < slow.inputCoefficients.attack);
    CHECK(
        hotStock.inputCoefficients.attack <
        j37glueop::makeGlueOperatingPoints(0.0f, 0.0f, 0, 1.0f, 48000.0f).inputCoefficients.attack);
    CHECK(std::isfinite(fast.inputCoefficients.slow));
    CHECK(std::isfinite(fast.outputCoefficients.release));
}
