// =============================================================================
//  The lo-fi family: bitcrusher, rate crusher, and ring modulator.
//  (Retired duplicate Overdrive / Fuzz / Wavefolder stages: use dedicated
//  modular saturation modules in '+' instead.)
// =============================================================================
#pragma once

#include "FxPrimitives.h"

#include <algorithm>
#include <cmath>

namespace j37dsp::fx
{

// =============================================================================
//  Bitcrusher: peak-normalized quantisation latched per ~15 ms window (crisp
//  discrete steps on steady material without 2.7 ms zipper buzz) with a gentle
//  dry/wet engage ramp across 0..5%.
// =============================================================================
class Bitcrusher
{
public:
    void prepare (double sampleRate) noexcept
    {
        const auto rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        blockLength = std::max (32, static_cast<int> (std::lround (rate * 0.015)));
        reset();
    }

    void reset() noexcept
    {
        peak = 0.0f;
        blockPeak = 0.0f;
        counter = 0;
    }

    void process (float& left, float& right, float amount) noexcept
    {
        const auto depth = clamp01 (amount);
        const auto bits = 16.0f - 12.0f * depth;
        const auto levels = j37math::fastExp2 (bits - 1.0f);
        const auto inverse = 1.0f / levels;

        const auto absMax = std::max (std::abs (left), std::abs (right));
        if (absMax > peak)
            peak = absMax; // Instant upward track prevents clipping on sudden transients

        if (counter <= 0)
        {
            peak = std::max (blockPeak, peak * 0.96f);
            blockPeak = 0.0f;
            counter = blockLength;
        }
        --counter;
        blockPeak = std::max (blockPeak, absMax);

        const auto scale = std::max (peak, 1.0e-4f);
        const auto wetL = std::round (left / scale * levels) * inverse * scale;
        const auto wetR = std::round (right / scale * levels) * inverse * scale;
        const auto ramp = std::min (1.0f, depth * 20.0f);

        left = left + (wetL - left) * ramp;
        right = right + (wetR - right) * ramp;
    }

private:
    int blockLength = 720;
    int counter = 0;
    float peak = 0.0f;
    float blockPeak = 0.0f;
};

// =============================================================================
//  Rate crusher: sample-rate-independent sample-and-hold (consistent crush
//  pitch across 1x..8x oversampling) with a smooth engage ramp across 0..5%.
// =============================================================================
class RateCrusher
{
public:
    void prepare (double sampleRate) noexcept
    {
        rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        reset();
    }

    void reset() noexcept
    {
        counter = 0;
        heldLeft = heldRight = 0.0f;
    }

    void process (float& left, float& right, float amount) noexcept
    {
        const auto depth = clamp01 (amount);
        const auto rateScale = static_cast<float> (rate / 48000.0);
        const auto factor = 1.0f + 40.0f * depth * rateScale;
        hold = std::max (1, static_cast<int> (std::lround (factor)));

        if (counter == 0)
        {
            heldLeft = left;
            heldRight = right;
        }

        const auto ramp = std::min (1.0f, depth * 20.0f);
        left = left + (heldLeft - left) * ramp;
        right = right + (heldRight - right) * ramp;

        if (++counter >= hold)
            counter = 0;
    }

private:
    double rate = 48000.0;
    int hold = 1;
    int counter = 0;
    float heldLeft = 0.0f, heldRight = 0.0f;
};

// =============================================================================
//  Ring modulator: the signal times a carrier. The carrier's frequency is
//  mapped from the amount (30 Hz to a little under a kilohertz), and the amount
//  also sets how much of the product reaches the output, so the stage fades in
//  as a tremolo and arrives as a ring mod.
// =============================================================================
class RingModulator
{
public:
    void prepare (double sampleRate) noexcept
    {
        rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        (void) fastSin01 (0.0f);
        reset();
    }

    void reset() noexcept { phase = 0.0f; }

    void process (float& left, float& right, float amount) noexcept
    {
        const auto mix = clamp01 (amount);
        const auto hertz = 30.0f * j37math::fastExp2 (5.0f * mix);
        const auto increment = hertz / static_cast<float> (rate);

        const auto carrier = fastSin01 (phase);
        phase += increment;

        if (phase >= 1.0f)
            phase -= 1.0f;

        const auto dryLeft = left;
        const auto dryRight = right;

        left = dryLeft + (dryLeft * carrier - dryLeft) * mix;
        right = dryRight + (dryRight * carrier - dryRight) * mix;
    }

private:
    double rate = 48000.0;
    float phase = 0.0f;
};

} // namespace j37dsp::fx
