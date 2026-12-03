// =============================================================================
//  Unit tests for the vinyl stage - Source/DSP/VinylStage.h.
//
//  The stage keeps its RIAA tilt and its rumble as one-poles, and its crackle,
//  dust and hum run off a caller-owned random state. A one-pole that has taken a
//  NaN is NaN for every later sample: measured before the guard, one non-finite
//  frame left 4799 of the next 4800 outputs non-finite with warmthLow at nan.
//
//  The poisoning case compares two instances' LEVELS rather than their samples.
//  The damage model draws from a caller-owned generator, and a dropped frame is a
//  draw the tested instance never made, so the two noise sequences part company
//  after it - which is a difference in which tick happens where, not in what the
//  stage is doing. What has to match is the tilt, the state and the level.
// =============================================================================
#include "shim.h"

#include "DSP/J37Math.h"
#include "DSP/VinylStage.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <cstdint>
#include <limits>

namespace
{
constexpr float kRate = 48000.0f;
constexpr float kToneHz = 440.0f;

const float rumbleCoefficient = 1.0f - std::exp (-juce::MathConstants<float>::twoPi
                                                 * 30.0f / kRate);
const float warmthCoefficient = 1.0f - std::exp (-juce::MathConstants<float>::twoPi
                                                 * 200.0f / kRate);

float toneAt (int i)
{
    return 0.4f * std::sin (juce::MathConstants<float>::twoPi * kToneHz
                            * static_cast<float> (i) / kRate);
}

float process (VinylStage& stage, std::uint32_t& random, float x)
{
    return stage.process (x, 0, 0.5f, 0.5f, 0.5f,
                          rumbleCoefficient, warmthCoefficient, random, 0.0f);
}
} // namespace

TEST_CASE ("VinylStage: a tone comes out finite and tilted")
{
    VinylStage stage;
    std::uint32_t random = 12345u;
    double inputEnergy = 0.0;
    double outputEnergy = 0.0;

    for (int i = 0; i < 9600; ++i)
    {
        const auto x = toneAt (i);
        const auto y = process (stage, random, x);

        REQUIRE (std::isfinite (y));
        inputEnergy += static_cast<double> (x) * x;
        outputEnergy += static_cast<double> (y) * y;
    }

    CHECK (std::abs (outputEnergy / inputEnergy - 1.0) > 0.005);
}

TEST_CASE ("VinylStage: one non-finite frame does not poison the tilt or the rumble")
{
    VinylStage clean;
    VinylStage tested;
    std::uint32_t cleanRandom = 12345u;
    std::uint32_t testedRandom = 12345u;

    for (int i = 0; i < 4800; ++i)
    {
        (void) process (clean, cleanRandom, toneAt (i));
        (void) process (tested, testedRandom, toneAt (i));
    }

    for (const auto bad : { std::numeric_limits<float>::quiet_NaN(),
                            std::numeric_limits<float>::infinity(),
                            -std::numeric_limits<float>::infinity() })
    {
        REQUIRE (std::isfinite (process (tested, testedRandom, bad)));
        REQUIRE (std::isfinite (tested.warmthLowL));
        REQUIRE (std::isfinite (tested.rumbleL));
        REQUIRE (std::isfinite (tested.dustLowL));
    }

    double cleanEnergy = 0.0;
    double testedEnergy = 0.0;

    for (int i = 0; i < 4800; ++i)
    {
        const auto expected = process (clean, cleanRandom, toneAt (i));
        const auto actual = process (tested, testedRandom, toneAt (i));

        REQUIRE (std::isfinite (actual));
        cleanEnergy += static_cast<double> (expected) * expected;
        testedEnergy += static_cast<double> (actual) * actual;
    }

    CHECK (testedEnergy == Catch::Approx (cleanEnergy).epsilon (2.0e-2));
}
