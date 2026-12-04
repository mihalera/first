// =============================================================================
//  Unit tests for the LO-FI sample-and-hold - Source/DSP/LoFiHoldClock.h.
//
//  The mode is band-limited to 3.2 kHz and then HELD, and the aliasing that hold
//  produces is what the mode is named for. The hold was written as four samples,
//  which is a time only at 48 kHz and with oversampling off: measured on a 1 kHz
//  tone at a 48 kHz session, the aliasing (energy 4-20 kHz, relative to the tone)
//  sat at -17.6 dB at 1x, -69.8 dB at 2x, -71.0 dB at 4x and -71.6 dB at 8x -
//  enabling oversampling quietly turned the mode into a plain 3.2 kHz low-pass.
//  A 96 kHz session at 1x measured the same -69.8 dB, because four samples of a
//  96 kHz stream are half the time of four samples of a 48 kHz one.
// =============================================================================
#include "shim.h"

#include "DSP/HotPathMath.h"
#include "DSP/LoFiHoldClock.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <vector>

namespace
{
/** The mode's aliasing: energy 4-20 kHz relative to a 1 kHz tone, in dB. This is
    the LO-FI branch of processTapeEngine with the hold length handed in. */
double gritDb (double engineRate, int holdSamples)
{
    const auto coefficient = onePoleCoefficientHz (3200.0f, static_cast<float> (engineRate));
    const auto samples = static_cast<int> (0.5 * engineRate);

    LofiHoldClock clock;
    float low = 0.0f;
    float hold = 0.0f;
    std::vector<double> out;
    out.reserve (static_cast<std::size_t> (samples));

    for (int i = 0; i < samples; ++i)
    {
        const auto x = static_cast<float> (0.5 * std::sin (juce::MathConstants<double>::twoPi
                                                           * 1000.0 * i / engineRate));
        low += (x - low) * coefficient;

        if (clock.beginFrame (holdSamples))
            hold = low;

        out.push_back (static_cast<double> (hold));
    }

    const auto powerAt = [&out] (double hz, double rate)
    {
        const auto omega = 2.0 * juce::MathConstants<double>::pi * hz / rate;
        const auto c = 2.0 * std::cos (omega);
        double s1 = 0.0, s2 = 0.0;

        for (const auto sample : out)
        {
            const auto s0 = sample + c * s1 - s2;
            s2 = s1;
            s1 = s0;
        }

        return std::max (0.0, s1 * s1 + s2 * s2 - c * s1 * s2);
    };

    double band = 0.0;
    for (int hz = 4000; hz <= 20000; hz += 100)
        band += powerAt (hz, engineRate);

    const auto fundamental = powerAt (1000.0, engineRate);
    return 10.0 * std::log10 (band / fundamental + 1.0e-30);
}
} // namespace

TEST_CASE ("LoFiHoldClock: the hold is four samples at 48 kHz at every engine rate")
{
    // 48 kHz at 1x is the render the mode has always had: four samples.
    CHECK (LofiHoldClock::samplesForEngineRate (48000.0f) == 4);
    CHECK (LofiHoldClock::samplesForEngineRate (44100.0f) == 4);

    // Oversampling raises the engine rate; the hold is the same time, so it grows.
    CHECK (LofiHoldClock::samplesForEngineRate (96000.0f) == 8);
    CHECK (LofiHoldClock::samplesForEngineRate (192000.0f) == 16);
    CHECK (LofiHoldClock::samplesForEngineRate (384000.0f) == 32);
    CHECK (LofiHoldClock::samplesForEngineRate (88200.0f) == 7);

    // Never zero, whatever it is handed.
    CHECK (LofiHoldClock::samplesForEngineRate (0.0f) == 4);
    CHECK (LofiHoldClock::samplesForEngineRate (-1.0f) == 4);
}

TEST_CASE ("LoFiHoldClock: the mode's aliasing survives oversampling")
{
    const auto at48 = gritDb (48000.0, LofiHoldClock::samplesForEngineRate (48000.0f));

    // The measurement itself: at 1x the mode is audible grit, not a low-pass.
    REQUIRE (at48 > -25.0);

    for (const double engineRate : { 96000.0, 192000.0, 384000.0 })
    {
        const auto hold = LofiHoldClock::samplesForEngineRate (static_cast<float> (engineRate));
        CHECK (gritDb (engineRate, hold) == Catch::Approx (at48).margin (3.0));
    }

    // What a fixed four samples did instead: the aliasing all but disappears.
    CHECK (gritDb (384000.0, 4) < at48 - 40.0);
}
