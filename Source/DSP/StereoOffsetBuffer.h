// =============================================================================
//  A short, independent history for each side of the stereo tape offset.
//
//  ST OFFSET is a TIME (microseconds), and its delay in samples grows with the
//  rate the engine runs at. The history used to be a fixed 64 samples, which is
//  1.33 ms at 48 kHz - more than twice the control's 500 us of travel - but only
//  0.33 ms at 4x oversampling and 0.16 ms at 8x: measured with 500 us asked for,
//  the right channel was delayed by 500 us at 48 and 96 kHz, 323 us at 192 kHz
//  and 161 us at 384 kHz, so the top of the knob was a no-op. prepare() sizes the
//  ring from the engine rate; at 48 kHz it is 64 samples, so that render is
//  unchanged.
// =============================================================================
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

/** Fixed-capacity fractional delay used by ST OFFSET. */
struct StereoOffsetBuffer
{
    /** The history at 48 kHz: 64 samples, 1.33 ms. */
    static constexpr int baseLength = 64;
    static constexpr int baseRate = 48000;

    /** The capacity: the 48 kHz history carried to the engine's 8x oversampling. */
    static constexpr int capacity = baseLength * 8;

    /** The history an engine rate needs, in samples: 64 at 48 kHz, 512 at 8x. */
    static int usableLength (float engineRate) noexcept
    {
        const auto rate = engineRate > 1.0f ? engineRate : static_cast<float> (baseRate);
        const auto scaled = std::lround (static_cast<double> (baseLength)
                                         * static_cast<double> (rate)
                                         / static_cast<double> (baseRate));
        return std::clamp (static_cast<int> (scaled), baseLength, capacity);
    }

    /** Sizes the ring for an engine rate. Called once per block from the engine's
        rate, so the control's whole travel fits at any oversampling; a rate that
        needs the same history costs nothing and keeps the state. */
    void prepare (float engineRate) noexcept
    {
        const auto wanted = usableLength (engineRate);

        if (wanted == length)
            return;

        length = wanted;
        reset();
    }

    void reset() noexcept
    {
        samples = {};
        writePosition = 0;
    }

    void write (int channel, float sample) noexcept
    {
        samples[static_cast<std::size_t> (channel)][static_cast<std::size_t> (writePosition)] = sample;
    }

    float readInterpolated (int channel, float offsetSamples) const noexcept
    {
        // A non-finite offset is not a delay, and casting it to int for the read
        // index is undefined: measured here, a NaN offset segfaults (exit 139)
        // because the index lands far outside the history. It is read as zero - the
        // nearest real offset - so the frame arrives undelayed rather than not at all.
        if (! std::isfinite (offsetSamples))
            offsetSamples = 0.0f;

        const auto offset = offsetSamples < 0.0f ? 0.0f
            : (offsetSamples > static_cast<float> (length - 2)
                ? static_cast<float> (length - 2) : offsetSamples);
        auto readPosition = static_cast<float> (writePosition) - offset;
        if (readPosition < 0.0f)
            readPosition += static_cast<float> (length);

        // The wrap is done in FLOAT, and near the top of the range a float has
        // less resolution than a sample: `0 - 6.0000005 + 64` rounds to exactly 64,
        // and casting that truncates to `length` - one past the history. Measured
        // before this guard, ST OFFSET at 125 us (6.00000048 samples) emitted
        // 8.4e-45 on the frame where the wrap landed there: the int 6 that follows
        // the samples, read as a float. The index is wrapped back into the ring.
        if (readPosition >= static_cast<float> (length))
            readPosition -= static_cast<float> (length);

        const auto readIndex = static_cast<int> (readPosition);
        const auto fraction = readPosition - static_cast<float> (readIndex);
        const auto nextIndex = (readIndex + 1) % length;
        const auto& channelSamples = samples[static_cast<std::size_t> (channel)];
        const auto first = channelSamples[static_cast<std::size_t> (readIndex)];
        return first + (channelSamples[static_cast<std::size_t> (nextIndex)] - first) * fraction;
    }

    void advanceFrame() noexcept
    {
        writePosition = (writePosition + 1) % length;
    }

    /** The history in use, in samples. 64 until prepare() asks for more. */
    int length = baseLength;

private:
    std::array<std::array<float, capacity>, 2> samples {};
    int writePosition = 0;
};
