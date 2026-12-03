// =============================================================================
//  Unit tests for the input stage - Source/DSP/InputStage.h.
//
//  The preamp, the diode clipper and the DI box are the three stages a user hears
//  before the machine does anything, and each of them keeps one-pole state: the
//  transformer's low-cut and the bias drift, the clipper's AC coupling, and the
//  DI's input load and transformer. A one-pole that has taken a NaN is NaN for
//  every later sample, so one bad frame is a permanently silent preamp, clipper or
//  DI - which is why the poisoning cases below exist beside the baseline one.
//
//  Measured before the guard: one NaN / +Inf / -Inf sample left 23 999 of the next
//  23 999 preamp outputs non-finite with both memories at nan.
// =============================================================================
#include "shim.h"

#include "DSP/InputStage.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <limits>
#include <vector>

namespace
{
constexpr float kRate = 48000.0f;
constexpr float kToneHz = 440.0f;

/** The programme: a steady tone, long enough for every one-pole to settle. */
float toneAt (int i)
{
    return 0.4f * std::sin (juce::MathConstants<float>::twoPi * kToneHz
                            * static_cast<float> (i) / kRate);
}

/** The coefficients the signal path builds per block for the three stages. */
const float lowCutCoefficient = 1.0f - std::exp (-juce::MathConstants<float>::twoPi
                                                 * 30.0f / kRate);
const float loadCoefficient = 1.0f - std::exp (-juce::MathConstants<float>::twoPi
                                               * 6000.0f / kRate);
const float transformerCoefficient = 1.0f - std::exp (-juce::MathConstants<float>::twoPi
                                                      * 40.0f / kRate);
const float humIncrement = 50.0f / kRate;

std::vector<float> badFrames()
{
    return { std::numeric_limits<float>::quiet_NaN(),
             std::numeric_limits<float>::infinity(),
             -std::numeric_limits<float>::infinity() };
}
} // namespace

TEST_CASE ("InputStage: the preamp, the clipper and the DI all shape a tone")
{
    // The baseline the poisoning cases are measured against: each box is engaged,
    // its output is finite, and it is not a straight wire.
    InputStage stage;
    double inputEnergy = 0.0;
    double preampEnergy = 0.0;
    double distortionEnergy = 0.0;
    double diEnergy = 0.0;

    for (int i = 0; i < 24000; ++i)
    {
        const auto x = toneAt (i);
        const auto preamp = stage.processPreamp (x, 0.7f, lowCutCoefficient);
        const auto clipped = stage.processDistortion (x, 0.5f);
        const auto boxed = stage.processDiBox (x, 1.0f, 0.6f, -6.0f, 0.0f,
                                              loadCoefficient, transformerCoefficient,
                                              humIncrement);

        REQUIRE (std::isfinite (preamp));
        REQUIRE (std::isfinite (clipped));
        REQUIRE (std::isfinite (boxed));

        inputEnergy += static_cast<double> (x) * x;
        preampEnergy += static_cast<double> (preamp) * preamp;
        distortionEnergy += static_cast<double> (clipped) * clipped;
        diEnergy += static_cast<double> (boxed) * boxed;
    }

    // Each is doing something audible rather than passing the tone through.
    CHECK (std::abs (preampEnergy / inputEnergy - 1.0) > 0.01);
    CHECK (std::abs (distortionEnergy / inputEnergy - 1.0) > 0.01);
    CHECK (std::abs (diEnergy / inputEnergy - 1.0) > 0.01);
}

TEST_CASE ("InputStage: one non-finite sample does not poison the preamp")
{
    InputStage clean;
    InputStage tested;

    for (int i = 0; i < 4800; ++i)
    {
        (void) clean.processPreamp (toneAt (i), 0.7f, lowCutCoefficient);
        (void) tested.processPreamp (toneAt (i), 0.7f, lowCutCoefficient);
    }

    for (const auto bad : badFrames())
    {
        REQUIRE (std::isfinite (tested.processPreamp (bad, 0.7f, lowCutCoefficient)));
        REQUIRE (std::isfinite (tested.preampLowState));
        REQUIRE (std::isfinite (tested.preampBiasState));
    }

    double cleanEnergy = 0.0;
    double testedEnergy = 0.0;

    for (int i = 0; i < 4800; ++i)
    {
        const auto expected = clean.processPreamp (toneAt (i), 0.7f, lowCutCoefficient);
        const auto actual = tested.processPreamp (toneAt (i), 0.7f, lowCutCoefficient);

        REQUIRE (std::isfinite (actual));
        cleanEnergy += static_cast<double> (expected) * expected;
        testedEnergy += static_cast<double> (actual) * actual;
    }

    CHECK (testedEnergy == Catch::Approx (cleanEnergy).epsilon (1.0e-3));
}

TEST_CASE ("InputStage: one non-finite sample does not poison the clipper")
{
    InputStage clean;
    InputStage tested;

    for (int i = 0; i < 4800; ++i)
    {
        (void) clean.processDistortion (toneAt (i), 0.5f);
        (void) tested.processDistortion (toneAt (i), 0.5f);
    }

    for (const auto bad : badFrames())
    {
        REQUIRE (std::isfinite (tested.processDistortion (bad, 0.5f)));
        REQUIRE (std::isfinite (tested.distortionLowState));
    }

    double cleanEnergy = 0.0;
    double testedEnergy = 0.0;

    for (int i = 0; i < 4800; ++i)
    {
        const auto expected = clean.processDistortion (toneAt (i), 0.5f);
        const auto actual = tested.processDistortion (toneAt (i), 0.5f);

        REQUIRE (std::isfinite (actual));
        cleanEnergy += static_cast<double> (expected) * expected;
        testedEnergy += static_cast<double> (actual) * actual;
    }

    CHECK (testedEnergy == Catch::Approx (cleanEnergy).epsilon (1.0e-3));
}

TEST_CASE ("InputStage: one non-finite sample does not poison the DI box")
{
    InputStage clean;
    InputStage tested;

    const auto through = [] (InputStage& stage, float x)
    {
        return stage.processDiBox (x, 1.0f, 0.6f, -6.0f, 0.4f,
                                   loadCoefficient, transformerCoefficient, humIncrement);
    };

    for (int i = 0; i < 4800; ++i)
    {
        (void) through (clean, toneAt (i));
        (void) through (tested, toneAt (i));
    }

    for (const auto bad : badFrames())
    {
        REQUIRE (std::isfinite (through (tested, bad)));
        REQUIRE (std::isfinite (tested.diLoadState));
        REQUIRE (std::isfinite (tested.diTransformerState));
        REQUIRE (std::isfinite (tested.diGroundHumPhase));
    }

    double cleanEnergy = 0.0;
    double testedEnergy = 0.0;

    for (int i = 0; i < 4800; ++i)
    {
        const auto expected = through (clean, toneAt (i));
        const auto actual = through (tested, toneAt (i));

        REQUIRE (std::isfinite (actual));
        cleanEnergy += static_cast<double> (expected) * expected;
        testedEnergy += static_cast<double> (actual) * actual;
    }

    CHECK (testedEnergy == Catch::Approx (cleanEnergy).epsilon (1.0e-3));
}
