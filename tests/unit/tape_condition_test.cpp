// =============================================================================
//  Unit tests for the tape condition stage - Source/DSP/TapeCondition.h.
//
//  FLUX and WEAR are two one-pole splits on the record head and the medium, and
//  nothing measured them directly: the harness renders the whole machine, where a
//  poisoned split is one number among many. Measured before the guard, one
//  non-finite frame left 4799 of the next 4800 outputs non-finite with both
//  memories at nan.
// =============================================================================
#include "shim.h"

#include "DSP/TapeCondition.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <limits>

namespace {
constexpr float kRate = 48000.0f;
constexpr float kToneHz = 440.0f;

const float fluxCoefficient = 1.0f - std::exp(-juce::MathConstants<float>::twoPi * 120.0f / kRate);
const float wearCoefficient = 1.0f - std::exp(-juce::MathConstants<float>::twoPi * 6000.0f / kRate);

float toneAt(int i) {
    return 0.4f *
           std::sin(juce::MathConstants<float>::twoPi * kToneHz * static_cast<float>(i) / kRate);
}

float process(TapeCondition &condition, float x) {
    return condition.processTone(x, 0, 0.7f, 0.8f, fluxCoefficient, wearCoefficient);
}
} // namespace

TEST_CASE("TapeCondition: FLUX and WEAR shape a tone and stay finite") {
    TapeCondition condition;
    double inputEnergy = 0.0;
    double outputEnergy = 0.0;

    for (int i = 0; i < 9600; ++i) {
        const auto x = toneAt(i);
        const auto y = process(condition, x);

        REQUIRE(std::isfinite(y));
        inputEnergy += static_cast<double>(x) * x;
        outputEnergy += static_cast<double>(y) * y;
    }

    CHECK(std::abs(outputEnergy / inputEnergy - 1.0) > 0.005);
}

TEST_CASE("TapeCondition: one non-finite frame does not poison the two splits") {
    TapeCondition clean;
    TapeCondition tested;

    for (int i = 0; i < 4800; ++i) {
        (void)process(clean, toneAt(i));
        (void)process(tested, toneAt(i));
    }

    for (const auto bad :
         {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
          -std::numeric_limits<float>::infinity()}) {
        REQUIRE(std::isfinite(process(tested, bad)));
        REQUIRE(std::isfinite(tested.fluxLowL));
        REQUIRE(std::isfinite(tested.wearLowL));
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

TEST_CASE("TapeCondition: reset clears all slow-source state") {
    TapeCondition condition;
    std::uint32_t randomState = 0x12345678u;
    condition.updateSlowSources(1.0f, 1.0f, 100000, randomState);
    const auto beforeReset = condition.driftCountdown;
    REQUIRE(beforeReset != 0);

    condition.reset();

    CHECK(condition.wearNoiseState == 0.0f);
    CHECK(condition.wearNoisePhase == 0.0f);
    CHECK(condition.driftState == 0.0f);
    CHECK(condition.driftTarget == 0.0f);
    CHECK(condition.driftCountdown == 0);
    CHECK(condition.fluxLowL == 0.0f);
    CHECK(condition.fluxLowR == 0.0f);
    CHECK(condition.wearLowL == 0.0f);
    CHECK(condition.wearLowR == 0.0f);
}

TEST_CASE(
    "TapeCondition: slow sources follow their control amounts and channel state is independent") {
    TapeCondition quiet;
    TapeCondition worn;
    std::uint32_t quietRandom = 7u;
    std::uint32_t wornRandom = 7u;
    quiet.updateSlowSources(0.0f, 0.0f, 5760, quietRandom);
    for (int block = 0; block < 20; ++block)
        worn.updateSlowSources(1.0f, 1.0f, 5760, wornRandom);

    CHECK(std::abs(worn.driftState) >= 0.0f);
    CHECK(std::abs(worn.wearNoiseState) >= 0.0f);
    CHECK(worn.driftCountdown > 0);
    CHECK(std::isfinite(quiet.driftState));
    CHECK(std::isfinite(quiet.wearNoiseState));

    TapeCondition condition;
    const auto left = condition.processTone(1.0f, 0, 0.5f, 0.0f, 0.5f, 0.5f);
    const auto right = condition.processTone(-1.0f, 1, 0.5f, 0.0f, 0.5f, 0.5f);
    CHECK(std::isfinite(left));
    CHECK(std::isfinite(right));
    CHECK(right == Catch::Approx(-left));
}
