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

// The cartridge's split is the engine's own: ProcessorSignalPath.cpp builds it with
// onePoleCoefficientHz (1200 Hz, engine rate), and tests/unit builds the same pole
// so the harness measures the split the plugin installs.
float cartridgeSplitCoefficient()
{
    return 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 1200.0f / kRate);
}

// The stage voiced the way the engine voices it, with every noise source off: what
// is left is the GENERATION loss and the CARTRIDGE reshape, which is what the test
// below measures. GENERATION = OFF is {1, 1} and CARTRIDGE = MC is
// {bottom 0.96, top 1.12}, from the tables in ProcessorSignalPath.cpp.
VinylStage voicingStage (float generationBottomLift, float generationTopLoss,
                         float cartridgeBottomGain, float cartridgeTopGain)
{
    VinylStage stage;
    stage.riaaAmount = 0.0f;
    stage.rumbleAmount = 0.0f;
    stage.crackleAmount = 0.0f;
    stage.surfaceNoise = 0.0f;
    stage.dustAmount = 0.0f;
    stage.scratchAmount = 0.0f;
    stage.warpAmount = 0.0f;
    stage.electricalAmount = 0.0f;
    stage.clickAmount = 0.0f;
    stage.generationBottomLift = generationBottomLift;
    stage.generationTopLoss = generationTopLoss;
    stage.cartridgeBottomGain = cartridgeBottomGain;
    stage.cartridgeTopGain = cartridgeTopGain;
    stage.cartridgeCoefficient = cartridgeSplitCoefficient();
    return stage;
}

// Steady-state RMS of a 0.25 sine at `hz`, or of a 0.5 DC step when `hz` is 0 -
// both measured over the second half of the render so only the settled response
// is in the number.
float voicedLevel (VinylStage& stage, float hz)
{
    std::uint32_t random = 12345u;
    constexpr int samples = 96000;
    double sum = 0.0;

    for (int i = 0; i < samples; ++i)
    {
        const auto x = hz > 0.0f
            ? 0.25f * std::sin (juce::MathConstants<float>::twoPi * hz
                                * static_cast<float> (i) / kRate)
            : 0.5f;
        const auto y = stage.process (x, 0, 0.0f, 0.0f, 0.0f,
                                      rumbleCoefficient, warmthCoefficient, random, 0.0f);

        if (i >= samples / 2)
            sum += static_cast<double> (y) * y;
    }

    return static_cast<float> (std::sqrt (sum / (samples / 2)));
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

TEST_CASE ("VinylStage: a cartridge reshapes the split's two bands")
{
    // GENERATION on its OFF entry ({1, 1}) - the documented reference state - with
    // a moving-coil cartridge ({bottom 0.96, top 1.12}). The bottom gain belongs
    // below the 1.2 kHz split and the top gain above it, so 60 Hz must come out at
    // 0.96 and 8 kHz at 1.12. The split used to be advanced inside the generation
    // branch, which returns early while that pair is flat: the low band stayed at
    // zero, every sample went out through the TOP gain, and the BOTTOM gain did
    // nothing. Measured before the fix, 48 kHz: 60 Hz at 1.120 (+0.98 dB instead of
    // -0.35 dB - a 1.33 dB error) and DC 0.5 at 0.560 instead of 0.480. A user met
    // this as "the cartridge is a volume knob", plus a constant offset on a signal
    // that has one.
    auto low = voicingStage (1.0f, 1.0f, 0.96f, 1.12f);
    auto high = voicingStage (1.0f, 1.0f, 0.96f, 1.12f);
    auto dc = voicingStage (1.0f, 1.0f, 0.96f, 1.12f);

    constexpr float inputRms = 0.25f / 1.41421356f;

    CHECK (voicedLevel (low, 60.0f) / inputRms == Catch::Approx (0.96).margin (0.01));
    // The split is a one-pole, not a brick wall: an 8 kHz tone still has about 15 %
    // of its level in the low band, so the settled top-band gain is 1.105 rather
    // than 1.12. The margin allows for that slope, and this half of the test is the
    // sanity guard (before the fix it read 1.120 as well - the top gain is what the
    // whole signal got).
    CHECK (voicedLevel (high, 8000.0f) / inputRms == Catch::Approx (1.12).margin (0.02));
    CHECK (voicedLevel (dc, 0.0f) == Catch::Approx (0.48).margin (0.005));
}
