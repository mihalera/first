// =============================================================================
//  Unit tests for per-block smoother target mapping - Source/DSP/TapeSmootherTargets.h.
// =============================================================================
#include "juce_math_shim.h"

namespace juce {
struct Decibels {
    static float decibelsToGain(float decibels) noexcept {
        return std::pow(10.0f, decibels / 20.0f);
    }
};
} // namespace juce
#include "DSP/TapeSmootherTargets.h"

#include <catch_amalgamated.hpp>

#include <atomic>
#include <cmath>

TEST_CASE("TapeSmootherTargets: missing handles receive legacy-compatible defaults") {
    const auto targets = j37targets::readSmootherTargets({});

    CHECK(targets.tapeSource == 1.0f);
    CHECK(targets.presence == 0.5f);
    CHECK(targets.ampBias == 0.5f);
    CHECK(targets.flux == 0.5f);
    CHECK(targets.transientAttackTime == 2.0f);
    CHECK(targets.transientReleaseTime == 120.0f);
    CHECK(targets.reverbSize == 0.4f);
    CHECK(targets.vinylCrackle == 0.5f);
    CHECK(targets.vinylRumble == 0.35f);
    CHECK(targets.noiseTrim == 1.0f);
    CHECK(targets.noiseLevel == 1.0f);
    CHECK(targets.stLink == 1.0f);
    CHECK(targets.inputEqLow == 1.0f);
    CHECK(targets.inputEqMid == 1.0f);
    CHECK(targets.outputEqHigh == 1.0f);
}

TEST_CASE("TapeSmootherTargets: unipolar and bipolar controls clamp to their ranges") {
    std::atomic<float> tape{-5.0f};
    std::atomic<float> attack{-2.0f};
    std::atomic<float> sustain{2.0f};
    std::atomic<float> attackTime{0.0f};
    std::atomic<float> releaseTime{900.0f};
    std::atomic<float> noise{3.0f};
    std::atomic<float> level{-2.0f};

    j37targets::Handles handles;
    handles.tapeSource = &tape;
    handles.transientAttack = &attack;
    handles.transientSustain = &sustain;
    handles.transientAttackTime = &attackTime;
    handles.transientReleaseTime = &releaseTime;
    handles.noise = &noise;
    handles.noiseLevel = &level;

    const auto targets = j37targets::readSmootherTargets(handles);
    CHECK(targets.tapeSource == 0.0f);
    CHECK(targets.transientAttack == -1.0f);
    CHECK(targets.transientSustain == 1.0f);
    CHECK(targets.transientAttackTime == 0.1f);
    CHECK(targets.transientReleaseTime == 500.0f);
    CHECK(targets.noiseTrim == 2.0f);
    CHECK(targets.noiseLevel == 0.0f);
}

TEST_CASE("TapeSmootherTargets: dB equalizer values become linear gains") {
    std::atomic<float> low{6.0f};
    std::atomic<float> mid{-6.0f};
    std::atomic<float> high{0.0f};

    j37targets::Handles handles;
    handles.inputEqLow = &low;
    handles.outputEqMid = &mid;
    handles.inputEqHigh = &high;

    const auto targets = j37targets::readSmootherTargets(handles);
    CHECK(targets.inputEqLow == Catch::Approx(std::pow(10.0f, 6.0f / 20.0f)));
    CHECK(targets.outputEqMid == Catch::Approx(std::pow(10.0f, -6.0f / 20.0f)));
    CHECK(targets.inputEqHigh == 1.0f);
}

TEST_CASE("TapeSmootherTargets: atomics are loaded from their current values") {
    std::atomic<float> value{0.25f};
    j37targets::Handles handles;
    handles.sag = &value;

    CHECK(j37targets::readSmootherTargets(handles).sag == 0.25f);
    value.store(0.75f);
    CHECK(j37targets::readSmootherTargets(handles).sag == 0.75f);
}
