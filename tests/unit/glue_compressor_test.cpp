// =============================================================================
//  Unit tests for the glue compressor's detector - Source/DSP/GlueCompressor.h.
//
//  tests/dsp/bench.cpp drives this stage for TIMING and tests/dsp/run.sh renders
//  the signal path it sits in, but nothing held the detector itself to its own
//  contract: what it reports for a frame, and what it does with a frame that is
//  not a level at all. That second question is the one this file exists for - the
//  stage is a pair of one-pole followers, and a one-pole that has taken a NaN
//  never leaves it.
// =============================================================================
#include "shim.h"

#include "DSP/GlueCompressor.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <limits>

namespace
{
constexpr float kRate = 48000.0f;

/** The block-rate coefficients the signal path builds once per block. */
GlueCompressor::Coefficients coefficients()
{
    return GlueCompressor::makeCoefficients (kRate, 0.003f, 0.120f, 0.3f);
}

/** Detector power for a 440 Hz tone at 0.4, the way the call site builds it. */
float powerAt (int i)
{
    const auto x = 0.4f * std::sin (juce::MathConstants<float>::twoPi * 440.0f
                                    * static_cast<float> (i) / kRate);
    return x * x;
}
} // namespace

TEST_CASE ("GlueCompressor: a tone reads a level rather than the floor")
{
    // The baseline the poisoning case is measured against: on a steady tone the
    // detector settles well above the -100 dB floor it reports for silence.
    const auto blockCoefficients = coefficients();
    GlueCompressor glue;
    float reading = 0.0f;

    for (int i = 0; i < 48000; ++i)
        reading = glue.processDetection (powerAt (i), kRate, blockCoefficients);

    CHECK (reading == Catch::Approx (-8.0f).margin (1.0f));
}

TEST_CASE ("GlueCompressor: one non-finite detector frame does not latch the stage at full reduction")
{
    // Measured before the guard: a single NaN / +Inf / -Inf frame left `envelope`
    // at nan and every later frame reporting -100.0 dB - full gain reduction - for
    // the rest of the session, which is a compressor that has silently gone to
    // maximum squeeze and stayed there while the audio still passes.
    const auto blockCoefficients = coefficients();
    GlueCompressor clean;
    GlueCompressor tested;

    for (int i = 0; i < 48000; ++i)
    {
        clean.processDetection (powerAt (i), kRate, blockCoefficients);
        tested.processDetection (powerAt (i), kRate, blockCoefficients);
    }

    for (const auto bad : { std::numeric_limits<float>::quiet_NaN(),
                            std::numeric_limits<float>::infinity(),
                            -std::numeric_limits<float>::infinity() })
    {
        const auto reading = tested.processDetection (bad, kRate, blockCoefficients);

        REQUIRE (std::isfinite (reading));
        REQUIRE (reading > -60.0f);   // not latched at the -100 dB floor
        REQUIRE (std::isfinite (tested.envelope));
        REQUIRE (std::isfinite (tested.slowEnvelope));
    }

    // The next programme must be detected exactly as the untouched stage detects
    // it: dropping the frame leaves the followers on the values they had.
    for (int i = 0; i < 4800; ++i)
    {
        const auto expected = clean.processDetection (powerAt (i), kRate, blockCoefficients);
        const auto actual = tested.processDetection (powerAt (i), kRate, blockCoefficients);

        REQUIRE (std::isfinite (actual));
        REQUIRE (actual == Catch::Approx (expected).margin (1.0e-4));
    }
}
