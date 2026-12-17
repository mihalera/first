// =============================================================================
//  Unit tests for the saturation core - Source/DSP/SaturationCore.h.
//
//  tests/dsp/subfund_test.cpp drives this stage as part of the shipping path and
//  measures its harmonics; nothing held it to the one property its state has to
//  keep, which is that a frame which is not a level must not become the state.
//  Each of the nine principles keeps a memory or a one-pole, and a one-pole that
//  has taken a NaN is NaN for every later sample: measured before the guard, one
//  bad frame left 4799 of the next 4800 outputs non-finite with the tape memory
//  and the valve, triode, transistor, glass and transformer states all at nan.
// =============================================================================
#include "shim.h"

#include "DSP/SaturationCore.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <limits>

namespace {
constexpr float kRate = 48000.0f;
constexpr float kToneHz = 440.0f;

float toneAt(int i) {
    return 0.4f *
           std::sin(juce::MathConstants<float>::twoPi * kToneHz * static_cast<float>(i) / kRate);
}

/** Every principle live at once, which is the only way one frame can reach all of
    the core's memories. */
SaturationCore allPrinciples() {
    SaturationCore core;
    core.setWeights(1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    return core;
}

float process(SaturationCore &core, float x) { return core.process(x, 0.8f, 0.3f); }
} // namespace

TEST_CASE("SaturationCore: the mix shapes a tone and keeps every state finite") {
    auto core = allPrinciples();
    double inputEnergy = 0.0;
    double outputEnergy = 0.0;

    for (int i = 0; i < 9600; ++i) {
        const auto x = toneAt(i);
        const auto y = process(core, x);

        REQUIRE(std::isfinite(y));
        inputEnergy += static_cast<double>(x) * x;
        outputEnergy += static_cast<double>(y) * y;
    }

    // It is a shaper, not a wire.
    CHECK(std::abs(outputEnergy / inputEnergy - 1.0) > 0.01);
}

TEST_CASE("SaturationCore: one non-finite frame does not poison the principles") {
    auto clean = allPrinciples();
    auto tested = allPrinciples();

    for (int i = 0; i < 4800; ++i) {
        (void)process(clean, toneAt(i));
        (void)process(tested, toneAt(i));
    }

    for (const auto bad :
         {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
          -std::numeric_limits<float>::infinity()}) {
        REQUIRE(std::isfinite(process(tested, bad)));
        REQUIRE(std::isfinite(tested.tapeMemory));
        REQUIRE(std::isfinite(tested.valveBiasState));
        REQUIRE(std::isfinite(tested.pentodeBiasState));
        REQUIRE(std::isfinite(tested.triodeBiasState));
        REQUIRE(std::isfinite(tested.transistorBiasState));
        REQUIRE(std::isfinite(tested.glassDrift));
        REQUIRE(std::isfinite(tested.transformerFlux));
        REQUIRE(std::isfinite(tested.digitalHold));
    }

    double cleanEnergy = 0.0;
    double testedEnergy = 0.0;

    for (int i = 0; i < 4800; ++i) {
        const auto expected = process(clean, toneAt(i));
        const auto actual = process(tested, toneAt(i));

        REQUIRE(std::isfinite(actual));
        cleanEnergy += static_cast<double>(expected) * expected;
        testedEnergy += static_cast<double>(actual) * actual;
    }

    CHECK(testedEnergy == Catch::Approx(cleanEnergy).epsilon(1.0e-3));
}

TEST_CASE("SaturationCore: zero sources are idle and all-zero processing is exact") {
    SaturationCore core;
    core.setWeights(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);

    CHECK(core.isIdle());
    CHECK(core.saturationAmount == 0.0f);
    CHECK(core.tapeWeight == Catch::Approx(1.0f / 9.0f));
    CHECK(core.valveWeight == Catch::Approx(1.0f / 9.0f));
    CHECK(core.process(0.37f, 0.8f, 0.3f) == 0.37f);
}

TEST_CASE(
    "SaturationCore: source weights are clamped, normalized and determine saturation amount") {
    SaturationCore core;
    core.setWeights(2.0f, -1.0f, 0.25f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);

    CHECK(core.tapeWeight == Catch::Approx(1.0f / 1.25f));
    CHECK(core.pentodeWeight == Catch::Approx(0.25f / 1.25f));
    CHECK(core.valveWeight == 0.0f);
    CHECK(core.saturationAmount == 1.0f);
    CHECK_FALSE(core.isIdle());
}

TEST_CASE("SaturationCore: prepare clamps rate and reset clears processing memories") {
    SaturationCore core;
    core.prepare(0.0f);
    const auto fallbackCoefficient = core.transistorBiasCoefficient;
    core.prepare(48000.0f);
    CHECK(core.transistorBiasCoefficient == fallbackCoefficient);
    core.prepare(96000.0f);
    CHECK(core.transistorBiasCoefficient == Catch::Approx(fallbackCoefficient * 0.5f));

    (void)core.process(0.5f, 0.8f, 0.3f);
    core.reset();
    CHECK(core.tapeMemory == 0.0f);
    CHECK(core.valveBiasState == 0.0f);
    CHECK(core.pentodeBiasState == 0.0f);
    CHECK(core.triodeBiasState == 0.0f);
    CHECK(core.transistorBiasState == 0.0f);
    CHECK(core.glassDrift == 0.0f);
    CHECK(core.transformerFlux == 0.0f);
    CHECK(core.digitalHold == 0.0f);
}
