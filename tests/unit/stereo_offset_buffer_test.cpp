// =============================================================================
//  Unit tests for the stereo offset's delay buffer - Source/DSP/StereoOffsetBuffer.h.
//
//  The read index is a float turned into an int, so the one thing this header can
//  do that no guard elsewhere can catch is index outside its own 64 samples.
//  Measured before the guard, readInterpolated() with a NaN offset segfaulted
//  (exit 139). The case below is the cheap proof that it cannot happen again: the
//  read is finite for every offset, and under the sanitizer pass an out-of-range
//  index would be reported.
// =============================================================================
#include "shim.h"

#include "DSP/StereoOffsetBuffer.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <limits>

namespace
{
/** A buffer holding a ramp, so a read's value says exactly which sample it used. */
StereoOffsetBuffer rampedBuffer()
{
    StereoOffsetBuffer buffer;
    buffer.reset();

    for (int i = 0; i < StereoOffsetBuffer::length; ++i)
    {
        buffer.write (0, static_cast<float> (i));
        buffer.advanceFrame();
    }

    return buffer;
}
} // namespace

TEST_CASE ("StereoOffsetBuffer: a delay of n reads the sample n frames back")
{
    const auto buffer = rampedBuffer();

    // The history holds 0 .. 63 with the write head back at 0, so a read of n
    // frames lands on sample 64 - n, wrapped into the buffer.
    CHECK (buffer.readInterpolated (0, 0.0f) == Catch::Approx (0.0f));
    CHECK (buffer.readInterpolated (0, 1.0f) == Catch::Approx (63.0f));

    // Halfway between two written samples is halfway between their values.
    CHECK (buffer.readInterpolated (0, 2.5f) == Catch::Approx (61.5f));

    // The end stops: anything past the history reads the oldest sample it has,
    // and anything before the present reads the newest.
    CHECK (buffer.readInterpolated (0, 1.0e6f) == Catch::Approx (2.0f));
    CHECK (buffer.readInterpolated (0, -1.0e6f) == Catch::Approx (0.0f));
}

TEST_CASE ("StereoOffsetBuffer: a non-finite offset reads a frame instead of indexing nowhere")
{
    // The cast to int is the hazard: a NaN or an infinity lands the index far
    // outside the buffer, which is a read of nothing (and, measured, a crash).
    const auto buffer = rampedBuffer();

    for (const auto offset : { std::numeric_limits<float>::quiet_NaN(),
                               std::numeric_limits<float>::infinity(),
                               -std::numeric_limits<float>::infinity() })
    {
        const auto value = buffer.readInterpolated (0, offset);

        REQUIRE (std::isfinite (value));
        // Zero offset is the nearest real one, so the frame is the newest sample.
        CHECK (value == Catch::Approx (0.0f));
    }
}
