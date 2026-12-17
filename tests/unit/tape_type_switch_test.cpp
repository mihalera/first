// =============================================================================
//  Unit tests for tape formula switch detection and memory fade -
//  Source/DSP/TapeTypeSwitch.h.
// =============================================================================
#include "juce_math_shim.h"

#include "DSP/TapeTypeSwitch.h"

#include <catch_amalgamated.hpp>

#include <array>

namespace {
struct Fixture {
    int activeType = 0;
    int countdown = 0;
    bool switching = false;
    std::array<float, 3> left{1.0f, -0.5f, 0.25f};
    std::array<float, 3> right{-1.0f, 0.5f, -0.25f};

    j37tapetype::State state() { return {activeType, countdown, switching, left, right}; }
};
} // namespace
TEST_CASE("TapeTypeSwitch: a formula change fades both channels and starts the 150 ms ramp") {
    Fixture fixture;
    auto state = fixture.state();

    j37tapetype::update(state, {.tapeType = 4, .engineSampleRate = 48000.0f, .numSamples = 64});

    CHECK(fixture.activeType == 4);
    CHECK(fixture.left == std::array<float, 3>{0.5f, -0.25f, 0.125f});
    CHECK(fixture.right == std::array<float, 3>{-0.5f, 0.25f, -0.125f});
    CHECK(fixture.countdown == 7200 - 64);
    CHECK(fixture.switching);
}

TEST_CASE("TapeTypeSwitch: unchanged formula preserves memory and only counts down") {
    Fixture fixture;
    fixture.activeType = 2;
    fixture.countdown = 500;
    const auto originalLeft = fixture.left;
    const auto originalRight = fixture.right;
    auto state = fixture.state();

    j37tapetype::update(state, {.tapeType = 2, .engineSampleRate = 48000.0f, .numSamples = 128});

    CHECK(fixture.left == originalLeft);
    CHECK(fixture.right == originalRight);
    CHECK(fixture.countdown == 372);
    CHECK(fixture.switching);
}

TEST_CASE("TapeTypeSwitch: block processing can exhaust the countdown, then closes next block") {
    Fixture fixture;
    fixture.countdown = 64;
    auto state = fixture.state();

    j37tapetype::update(state, {.tapeType = 0, .engineSampleRate = 48000.0f, .numSamples = 64});

    CHECK(fixture.countdown == 0);
    CHECK(fixture.switching);

    j37tapetype::update(state, {.tapeType = 0, .engineSampleRate = 48000.0f, .numSamples = 64});
    CHECK_FALSE(fixture.switching);
    CHECK(fixture.countdown == 0);
}

TEST_CASE("TapeTypeSwitch: ramp duration follows engine rate and rounds to samples") {
    Fixture at48k;
    Fixture at96k;
    auto state48k = at48k.state();
    auto state96k = at96k.state();

    j37tapetype::update(state48k, {.tapeType = 1, .engineSampleRate = 48000.0f, .numSamples = 0});
    j37tapetype::update(state96k, {.tapeType = 1, .engineSampleRate = 96000.0f, .numSamples = 0});

    CHECK(at48k.countdown == 7200);
    CHECK(at96k.countdown == 14400);
    CHECK(at48k.switching);
    CHECK(at96k.switching);
}
