// =============================================================================
//  Unit tests for per-block smoother target mapping - Source/DSP/TapeSmootherTargets.h.
// =============================================================================
#include "juce_math_shim.h"
#include "DSP/TapeSmootherTargets.h"

#include <catch_amalgamated.hpp>

#include <atomic>

TEST_CASE("TapeSmootherTargets: missing handles receive legacy-compatible defaults") {
    const auto targets = j37targets::readSmootherTargets({});

    CHECK(targets.tapeSource == 1.0f);
    CHECK(targets.presence == 0.5f);
    CHECK(targets.ampBias == 0.5f);
    CHECK(targets.flux == 0.5f);
    CHECK(targets.transientAttackTime == 2.0f);
    CHECK(targets.transientReleaseTime == 120.0f);
    CHECK(targets.neuralDrive == 0.5f);
    CHECK(targets.reverbSize == 0.4f);
    CHECK(targets.vinylCrackle == 0.5f);
    CHECK(targets.vinylRumble == 0.35f);
    CHECK(targets.noiseTrim == 1.0f);
    CHECK(targets.noiseLevel == 1.0f);
    CHECK(targets.stLink == 1.0f);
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

TEST_CASE("TapeSmootherTargets: neural drive and stereo link clamp cleanly") {
    std::atomic<float> driveHigh{2.5f};
    std::atomic<float> linkLow{-0.5f};

    j37targets::Handles handles;
    handles.neuralDrive = &driveHigh;
    handles.stLink = &linkLow;

    const auto targets = j37targets::readSmootherTargets(handles);
    CHECK(targets.neuralDrive == 1.0f);
    CHECK(targets.stLink == 0.0f);
}

TEST_CASE("TapeSmootherTargets: atomics are loaded from their current values") {
    std::atomic<float> value{0.25f};
    j37targets::Handles handles;
    handles.sag = &value;

    CHECK(j37targets::readSmootherTargets(handles).sag == 0.25f);
    value.store(0.75f);
    CHECK(j37targets::readSmootherTargets(handles).sag == 0.75f);
}
