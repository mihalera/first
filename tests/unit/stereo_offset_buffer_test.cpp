// =============================================================================
//  Unit tests for the stereo offset's delay buffer - Source/DSP/StereoOffsetBuffer.h.
//
//  The read index is a float turned into an int, so the two things this header can
//  do that no guard elsewhere can catch are index outside its own history and
//  read it at the wrong length. Measured before the fix, with ST OFFSET at 125 us
//  (6.00000048 samples) a 997 Hz tone came out with 749 of every 48000 frames
//  replaced by garbage - the wrap landed on exactly 64 in float, cast to 64, and
//  read the int that follows the samples as a float: a 750 Hz click train only
//  18.1 dB under the signal. And with a history fixed at 64 samples, a 500 us
//  offset was 500 us at 48 and 96 kHz but 323 us at 192 kHz and 161 us at 384 kHz.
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

    for (int i = 0; i < StereoOffsetBuffer::baseLength; ++i)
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
    const auto buffer = rampedBuffer();

    for (const auto offset : { std::numeric_limits<float>::quiet_NaN(),
                               std::numeric_limits<float>::infinity(),
                               -std::numeric_limits<float>::infinity() })
    {
        const auto value = buffer.readInterpolated (0, offset);

        REQUIRE (std::isfinite (value));
        CHECK (value == Catch::Approx (0.0f));
    }
}

TEST_CASE ("StereoOffsetBuffer: an offset that wraps to exactly the history reads the sample, not the cursor")
{
    // The value the engine builds for ST OFFSET at 125 us: six samples and a
    // rounding error, which is what makes `0 - 6.00000048 + 64` round to 64.
    const auto offset = 125.0f * 1.0e-6f * 48000.0f;
    REQUIRE (offset > 6.0f);

    StereoOffsetBuffer buffer;
    buffer.reset();

    // Written the way the engine writes it: one sample at a time, reading the
    // offset every frame. The frame at which `writePosition` is 6 is the one that
    // wrapped to the history length and read past the array.
    float last = 0.0f;

    for (int i = 0; i <= 6; ++i)
    {
        const auto sample = 0.5f * static_cast<float> (i + 1);
        buffer.write (0, sample);
        last = buffer.readInterpolated (0, offset);
        buffer.advanceFrame();
    }

    // Six frames back is the first sample written, 0.5 - not the cursor, and not
    // a denormal made of its integer value.
    REQUIRE (std::isfinite (last));
    CHECK (last == Catch::Approx (0.5f).margin (1.0e-6));

    // And the same at every other offset that lands on the boundary.
    for (const auto micros : { 250.0f, 500.0f })
    {
        StereoOffsetBuffer probe;
        probe.reset();

        for (int i = 0; i < 64; ++i)
            probe.write (0, static_cast<float> (i));

        const auto value = probe.readInterpolated (0, micros * 1.0e-6f * 48000.0f);
        REQUIRE (std::isfinite (value));
        CHECK (std::abs (value) < 64.0f);
    }
}

TEST_CASE ("StereoOffsetBuffer: the history is 64 samples at 48 kHz and grows with the engine rate")
{
    // 48 kHz is the render the control has always had.
    CHECK (StereoOffsetBuffer::usableLength (48000.0f) == 64);
    CHECK (StereoOffsetBuffer::usableLength (44100.0f) == 64);

    // The control is 500 us wide; in samples that is 24 at 48 kHz and 192 at 8x.
    CHECK (StereoOffsetBuffer::usableLength (96000.0f) == 128);
    CHECK (StereoOffsetBuffer::usableLength (192000.0f) == 256);
    CHECK (StereoOffsetBuffer::usableLength (384000.0f) == 512);

    // A buffer prepared at 48 kHz keeps its history, so the block-rate call costs
    // nothing and does not clear the delay.
    StereoOffsetBuffer buffer;
    buffer.reset();
    buffer.write (0, 1.0f);
    buffer.advanceFrame();
    buffer.prepare (48000.0f);
    CHECK (buffer.length == 64);
    CHECK (buffer.readInterpolated (0, 1.0f) == Catch::Approx (1.0f));

    buffer.prepare (384000.0f);
    CHECK (buffer.length == 512);
}
