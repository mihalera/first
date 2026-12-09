// =============================================================================
//  Unit tests for the decoded noise-print loop - Source/DSP/NoiseDecoder.h.
// =============================================================================
#include "../dsp/shim.h"

#include "DSP/NoiseDecoder.h"

#include <catch_amalgamated.hpp>

#include <cstddef>
#include <limits>

TEST_CASE("NoisePrint: default and incomplete buffers are empty") {
    const j37dsp::NoisePrint defaultPrint;
    CHECK(defaultPrint.empty());

    j37dsp::NoisePrint missingLeft;
    missingLeft.length = 2;
    missingLeft.right = {0.1f, 0.2f};
    CHECK(missingLeft.empty());

    j37dsp::NoisePrint missingRight;
    missingRight.length = 2;
    missingRight.left = {0.1f, 0.2f};
    CHECK(missingRight.empty());
}

TEST_CASE("NoisePrint: complete stereo buffers are non-empty and preserve frame count") {
    j37dsp::NoisePrint print;
    print.left = {0.1f, 0.2f, 0.3f};
    print.right = {-0.1f, -0.2f, -0.3f};
    print.length = 3;
    print.sampleRate = 96000.0;
    print.sourceRate = 44100.0;
    print.sourceFrames = 2;

    CHECK_FALSE(print.empty());
    CHECK(print.length == 3);
    CHECK(print.sampleRate == 96000.0);
    CHECK(print.sourceRate == 44100.0);
    CHECK(print.sourceFrames == 2);
}

TEST_CASE("NoisePrint: sample access wraps each channel around the loop") {
    j37dsp::NoisePrint print;
    print.left = {0.1f, 0.2f, 0.3f};
    print.right = {-0.1f, -0.2f, -0.3f};
    print.length = 3;

    CHECK(print.sample(0, 0) == 0.1f);
    CHECK(print.sample(0, 2) == 0.3f);
    CHECK(print.sample(0, 3) == 0.1f);
    CHECK(print.sample(0, 8) == 0.3f);

    CHECK(print.sample(1, 0) == -0.1f);
    CHECK(print.sample(2, 1) == -0.2f);
    CHECK(print.sample(-1, 4) == -0.2f);
    CHECK(print.sample(1, std::numeric_limits<std::size_t>::max()) == -0.1f);
}

TEST_CASE("NoisePrint: storage beyond declared loop length is ignored") {
    j37dsp::NoisePrint print;
    print.left = {1.0f, 2.0f, 99.0f};
    print.right = {-1.0f, -2.0f, -99.0f};
    print.length = 2;

    CHECK_FALSE(print.empty());
    CHECK(print.sample(0, 2) == 1.0f);
    CHECK(print.sample(1, 3) == -2.0f);
}
