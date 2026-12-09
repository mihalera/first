// =============================================================================
//  Unit tests for live even/odd harmonic analysis - Source/DSP/HarmonicAnalyser.h.
// =============================================================================
#include "juce_math_shim.h"

#include "DSP/HarmonicAnalyser.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <limits>

namespace {
void feedTone(HarmonicAnalyser &analyser,
              float frequency,
              float sampleRate,
              int harmonic,
              int frames = 96000) {
    constexpr double twoPi = 6.28318530717958647692;
    for (int frame = 0; frame < frames; ++frame) {
        const auto phase = twoPi * frequency * static_cast<double>(frame) / sampleRate;
        const auto input = 0.5f * static_cast<float>(std::sin(phase));
        const auto harmonicAmplitude = harmonic == 0 ? 0.0 : 0.15 * std::sin(harmonic * phase);
        const auto output = input + static_cast<float>(harmonicAmplitude);
        (void)analyser.analyse(input, output, sampleRate);
    }
}
} // namespace

TEST_CASE("HarmonicAnalyser: reset restores neutral readouts") {
    HarmonicAnalyser analyser;
    CHECK(analyser.getEvenRatio() == 0.0f);
    CHECK(analyser.getOddRatio() == 0.0f);
    CHECK(analyser.getFundamentalLevel() == 0.0f);

    feedTone(analyser, 440.0f, 48000.0f, 2);
    REQUIRE(analyser.getFundamentalLevel() > 0.0f);
    analyser.reset();

    CHECK(analyser.getEvenRatio() == 0.0f);
    CHECK(analyser.getOddRatio() == 0.0f);
    CHECK(analyser.getFundamentalLevel() == 0.0f);
}

TEST_CASE("HarmonicAnalyser: valid frames update and low-level input decays the level") {
    HarmonicAnalyser analyser;
    bool updated = false;
    for (int frame = 0; frame < 5000; ++frame) {
        const auto input =
            0.4f * std::sin(static_cast<float>(6.283185307179586 * 440.0 * frame / 48000.0));
        updated = analyser.analyse(input, input, 48000.0f) || updated;
    }
    CHECK(updated);
    CHECK(analyser.getFundamentalLevel() > 0.0f);

    const auto beforeSilence = analyser.getFundamentalLevel();
    for (int frame = 0; frame < 1000; ++frame)
        CHECK_FALSE(analyser.analyse(0.0f, 0.0f, 48000.0f));
    CHECK(analyser.getFundamentalLevel() < beforeSilence);
}

TEST_CASE("HarmonicAnalyser: invalid samples and rates reset the measurement safely") {
    HarmonicAnalyser analyser;
    const auto nan = std::numeric_limits<float>::quiet_NaN();
    const auto infinity = std::numeric_limits<float>::infinity();

    for (const auto bad : {nan, infinity, -infinity}) {
        CHECK_FALSE(analyser.analyse(bad, 0.0f, 48000.0f));
        CHECK_FALSE(analyser.analyse(0.0f, bad, 48000.0f));
        CHECK_FALSE(analyser.analyse(0.0f, 0.0f, bad));
    }
    CHECK_FALSE(analyser.analyse(0.0f, 0.0f, 0.0f));
    CHECK_FALSE(analyser.analyse(0.0f, 0.0f, -1.0f));
    CHECK(std::isfinite(analyser.getEvenRatio()));
    CHECK(std::isfinite(analyser.getOddRatio()));
    CHECK(std::isfinite(analyser.getFundamentalLevel()));
}

TEST_CASE("HarmonicAnalyser: even distortion registers warmth and odd distortion registers edge") {
    HarmonicAnalyser even;
    HarmonicAnalyser odd;
    feedTone(even, 440.0f, 48000.0f, 2);
    feedTone(odd, 440.0f, 48000.0f, 3);

    CHECK(even.getEvenRatio() > even.getOddRatio());
    CHECK(odd.getOddRatio() > odd.getEvenRatio());
    CHECK(even.getFundamentalLevel() > 0.0f);
    CHECK(odd.getFundamentalLevel() > 0.0f);
}
