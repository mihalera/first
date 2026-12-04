// =============================================================================
//  Unit tests for the per-sample servos - Source/DSP/InputStage.h and
//  Source/DSP/SaturationCore.h.
//
//  InputStage's valve bias and AC coupling, and SaturationCore's germanium bias,
//  are one-poles that run once per sample. Each was written as a fixed
//  coefficient, which makes it a TIME constant that depends on the session rate:
//  measured before prepare(), the bias reached 63% of a step at 17.35 ms in a
//  48 kHz session and 8.68 ms in a 96 kHz one, the coupling at 34.71 ms against
//  17.35 ms, and the germanium bias at 10.42 ms against 5.21 ms - the same
//  machine sounding different because the host chose a different rate.
//
//  The stages' own contract (see the coefficient setup in
//  ProcessorSignalPath.cpp: "Every frequency is converted with
//  onePoleCoefficientHz, so they mean the same thing at every sample rate") is
//  that the response is in seconds, not in samples. These tests hold the servos
//  to it, and hold 48 kHz to the values the stages shipped with.
// =============================================================================
#include "shim.h"

#include "DSP/InputStage.h"
#include "DSP/SaturationCore.h"

#include <catch_amalgamated.hpp>

#include <cmath>

namespace
{
constexpr float kStep = 0.1f;
constexpr int kMaxSamples = 400000;

/** Milliseconds until `reached` says a one-pole fed a DC step has passed 63.2%. */
template <typename Advance, typename Reached>
double settleMilliseconds (double rate, Advance advance, Reached reached)
{
    for (int i = 0; i < kMaxSamples; ++i)
    {
        advance();

        if (reached())
            return 1000.0 * static_cast<double> (i + 1) / rate;
    }

    return -1.0;
}

double preampBiasSettle (double rate)
{
    InputStage stage;
    stage.prepare (static_cast<float> (rate));
    stage.reset();

    return settleMilliseconds (rate,
                               [&] { (void) stage.processPreamp (kStep, 0.7f, 0.0f); },
                               [&] { return stage.preampBiasState >= 0.632f * kStep; });
}

double distortionBlockSettle (double rate)
{
    InputStage stage;
    stage.prepare (static_cast<float> (rate));
    stage.reset();

    return settleMilliseconds (rate,
                               [&] { (void) stage.processDistortion (kStep, 0.5f); },
                               [&] { return stage.distortionLowState >= 0.632f * kStep; });
}

double transistorBiasSettle (double rate)
{
    SaturationCore core;
    core.setWeights (0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    core.prepare (static_cast<float> (rate));

    return settleMilliseconds (rate,
                               [&] { (void) core.process (kStep, 0.5f, 0.3f); },
                               [&] { return std::abs (core.transistorBiasState) >= 0.632f * kStep; });
}
} // namespace

TEST_CASE ("InputStage: the servos keep their 48 kHz values and their seconds")
{
    // Untouched, the stage is the one that shipped: 48 kHz keeps both values.
    REQUIRE (InputStage().preampBiasCoefficient == Catch::Approx (0.0012f));
    REQUIRE (InputStage().distortionBlockCoefficient == Catch::Approx (0.0006f));

    const auto preampAt48 = preampBiasSettle (48000.0);
    const auto blockAt48 = distortionBlockSettle (48000.0);

    REQUIRE (preampAt48 == Catch::Approx (17.35).epsilon (0.02));
    REQUIRE (blockAt48 == Catch::Approx (34.71).epsilon (0.02));

    for (const double rate : { 44100.0, 96000.0, 192000.0 })
    {
        // The same seconds, not the same samples. 2% is the one-sample resolution
        // of the 63% crossing; the divergence this guards against is 100%.
        CHECK (preampBiasSettle (rate) == Catch::Approx (preampAt48).epsilon (0.02));
        CHECK (distortionBlockSettle (rate) == Catch::Approx (blockAt48).epsilon (0.02));
    }
}

TEST_CASE ("SaturationCore: the germanium bias keeps its 48 kHz value and its seconds")
{
    REQUIRE (SaturationCore().transistorBiasCoefficient == Catch::Approx (0.002f));

    const auto at48k = transistorBiasSettle (48000.0);
    REQUIRE (at48k == Catch::Approx (10.42).epsilon (0.02));

    for (const double rate : { 44100.0, 96000.0, 192000.0 })
        CHECK (transistorBiasSettle (rate) == Catch::Approx (at48k).epsilon (0.02));
}
