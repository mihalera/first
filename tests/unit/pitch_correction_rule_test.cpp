// =============================================================================
//  Unit tests for the pitch-correction rule - Source/DSP/PitchCorrectionRule.h.
//
//  These pin the pure note-to-shifter mapping directly: cent calculations, the dead
//  zone, the correction grip, tune amount and octave limits.
// =============================================================================
#include "juce_math_shim.h"

#include "DSP/PitchCorrectionRule.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <initializer_list>
#include <limits>

namespace {
float frequencyAtCents(float referenceHz, double cents) {
    return static_cast<float>(static_cast<double>(referenceHz) * std::pow(2.0, cents / 1200.0));
}
} // namespace
TEST_CASE("PitchCorrectionRule: cents are signed and symmetric around the target") {
    using Rule = j37dsp::PitchCorrectionRule;
    constexpr float target = 440.0f;

    CHECK(Rule::cents(target, target) == Catch::Approx(0.0f));
    CHECK(Rule::cents(frequencyAtCents(target, -120.0), target) == Catch::Approx(120.0f));
    CHECK(Rule::cents(frequencyAtCents(target, 120.0), target) == Catch::Approx(-120.0f));
    CHECK(Rule::cents(target, frequencyAtCents(target, 1200.0)) == Catch::Approx(1200.0f));
}

TEST_CASE("PitchCorrectionRule: invalid and sub-1 Hz readings have neutral cents") {
    using Rule = j37dsp::PitchCorrectionRule;
    constexpr float target = 440.0f;
    const auto nan = std::numeric_limits<float>::quiet_NaN();
    const auto infinity = std::numeric_limits<float>::infinity();

    for (const auto invalid : {nan, infinity, -infinity, 1.0f, 0.0f, -1.0f}) {
        CHECK(Rule::cents(invalid, target) == 0.0f);
        CHECK(Rule::cents(target, invalid) == 0.0f);
        CHECK(Rule::ratio(invalid, target, 1.0f) == 1.0f);
        CHECK(Rule::ratio(target, invalid, 1.0f) == 1.0f);
    }
}

TEST_CASE("PitchCorrectionRule: readings within tolerance are left untouched") {
    using Rule = j37dsp::PitchCorrectionRule;
    constexpr float target = 440.0f;

    for (const auto cents : {-10.0, -9.9, 0.0, 9.9, 10.0}) {
        const auto detected = frequencyAtCents(target, cents);
        CHECK(Rule::inDeadZone(detected, target));
        CHECK(Rule::ratio(detected, target, 1.0f) == 1.0f);
    }

    CHECK_FALSE(Rule::inDeadZone(frequencyAtCents(target, 10.5), target));
    CHECK(Rule::inDeadZone(frequencyAtCents(target, 24.0), target, 25.0f));
    CHECK_FALSE(Rule::inDeadZone(frequencyAtCents(target, 26.0), target, 25.0f));
    CHECK(Rule::inDeadZone(frequencyAtCents(target, 50.0), target, 200.0f));
    CHECK_FALSE(Rule::inDeadZone(frequencyAtCents(target, 0.5), target, -1.0f));
}

TEST_CASE("PitchCorrectionRule: tune amount scales a bounded correction") {
    using Rule = j37dsp::PitchCorrectionRule;
    constexpr float target = 440.0f;
    const auto flat = frequencyAtCents(target, -50.0);
    const auto full = Rule::ratio(flat, target, 1.0f);
    const auto half = Rule::ratio(flat, target, 0.5f);

    CHECK(full > 1.0f);
    CHECK(half == Catch::Approx(1.0f + (full - 1.0f) * 0.5f));
    CHECK(Rule::ratio(flat, target, 0.0f) == 1.0f);
    CHECK(Rule::ratio(flat, target, -1.0f) == 1.0f);
    CHECK(Rule::ratio(flat, target, 2.0f) == full);

    const auto farSharp = frequencyAtCents(target, 2000.0);
    CHECK(Rule::ratio(farSharp, target, 1.0f, Rule::deadZoneCents, 12.0f) == Rule::minRatio);
}

TEST_CASE("PitchCorrectionRule: grip and octave controls clamp to their supported ranges") {
    using Rule = j37dsp::PitchCorrectionRule;

    CHECK(Rule::gripRatio(0.0f) == Rule::gripRatio(Rule::minRangeSemitones));
    CHECK(Rule::gripRatio(100.0f) == Rule::gripRatio(Rule::maxRangeSemitones));
    CHECK(Rule::gripRatio(12.0f) == Catch::Approx(2.0f));

    CHECK(Rule::octaveRatio(-10) == Rule::minRatio);
    CHECK(Rule::octaveRatio(-1) == Catch::Approx(0.5f));
    CHECK(Rule::octaveRatio(0) == Catch::Approx(1.0f));
    CHECK(Rule::octaveRatio(1) == Catch::Approx(2.0f));
    CHECK(Rule::octaveRatio(10) == Rule::maxRatio);

    constexpr float inTune = 440.0f;
    CHECK(Rule::ratio(inTune, inTune, 1.0f, Rule::deadZoneCents, Rule::defaultRangeSemitones, 1) ==
          Catch::Approx(2.0f));
    CHECK(Rule::ratio(inTune, inTune, 0.5f, Rule::deadZoneCents, Rule::defaultRangeSemitones, -1) ==
          Catch::Approx(0.75f));
}
