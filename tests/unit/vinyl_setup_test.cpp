// =============================================================================
//  Unit tests for per-block vinyl setup - Source/DSP/VinylSetup.h.
// =============================================================================
#include "shim.h"

#include "DSP/VinylSetup.h"

#include <catch_amalgamated.hpp>

#include <cmath>

TEST_CASE("VinylSetup: standard pressing configures both stages symmetrically") {
    VinylStage left;
    VinylStage right;
    j37vinyl::Setup setup;
    setup.dust = 0.4f;
    setup.scratch = 0.2f;
    setup.warp = 0.1f;
    setup.electrical = 0.3f;
    setup.clicks = 0.5f;

    j37vinyl::configureStages(left, right, 48000.0f, setup, 0.5f);

    CHECK(left.riaaAmount == 0.45f);
    CHECK(right.riaaAmount == left.riaaAmount);
    CHECK(left.rumbleAmount == 1.0f);
    CHECK(left.crackleAmount == 0.6f);
    CHECK(left.crackleDecay == 0.9985f);
    CHECK(left.dustAmount == Catch::Approx(0.2f));
    CHECK(left.scratchAmount == Catch::Approx(0.1f));
    CHECK(left.warpAmount == Catch::Approx(0.05f));
    CHECK(left.electricalAmount == Catch::Approx(0.15f));
    CHECK(left.clickAmount == Catch::Approx(0.25f));
    CHECK(right.dustAmount == left.dustAmount);
    CHECK(right.clickIncrement == left.clickIncrement);
}

TEST_CASE("VinylSetup: selecting a type changes disc voicing") {
    VinylStage standardLeft;
    VinylStage standardRight;
    VinylStage shellacLeft;
    VinylStage shellacRight;
    j37vinyl::Setup standard;
    auto shellac = standard;
    shellac.type = 2;

    j37vinyl::configureStages(standardLeft, standardRight, 48000.0f, standard, 1.0f);
    j37vinyl::configureStages(shellacLeft, shellacRight, 48000.0f, shellac, 1.0f);

    CHECK(shellacLeft.surfaceNoise == 1.0f);
    CHECK(shellacLeft.surfaceNoise > standardLeft.surfaceNoise);
    CHECK(shellacLeft.crackleAmount > standardLeft.crackleAmount);
    CHECK(shellacLeft.riaaAmount < standardLeft.riaaAmount);
    CHECK(shellacRight.surfaceNoise == shellacLeft.surfaceNoise);
}

TEST_CASE("VinylSetup: out-of-range type clamps to Half-Speed Master") {
    VinylStage clampedLeft;
    VinylStage clampedRight;
    VinylStage halfLeft;
    VinylStage halfRight;
    j37vinyl::Setup clamped;
    clamped.type = 99;
    clamped.dust = 0.4f;
    j37vinyl::Setup half;
    half.type = 5;
    half.dust = 0.4f;

    j37vinyl::configureStages(clampedLeft, clampedRight, 48000.0f, clamped, 1.0f);
    j37vinyl::configureStages(halfLeft, halfRight, 48000.0f, half, 1.0f);

    CHECK(clampedLeft.riaaAmount == Catch::Approx(halfLeft.riaaAmount));
    CHECK(clampedLeft.rumbleAmount == Catch::Approx(halfLeft.rumbleAmount));
    CHECK(clampedLeft.crackleAmount == Catch::Approx(halfLeft.crackleAmount));
    CHECK(clampedLeft.dustAmount == Catch::Approx(0.4f));
    CHECK(clampedRight.dustAmount == Catch::Approx(0.4f));
}

TEST_CASE("VinylSetup: platter speed selects depth and rate and clamps out-of-range") {
    VinylStage slowLeft;
    VinylStage slowRight;
    VinylStage fastLeft;
    VinylStage fastRight;
    VinylStage clampedLeft;
    VinylStage clampedRight;
    j37vinyl::Setup slow;
    slow.speed = 0;
    j37vinyl::Setup fast;
    fast.speed = 2;
    j37vinyl::Setup clamped;
    clamped.speed = 99;

    j37vinyl::configureStages(slowLeft, slowRight, 48000.0f, slow, 1.0f);
    j37vinyl::configureStages(fastLeft, fastRight, 48000.0f, fast, 1.0f);
    j37vinyl::configureStages(clampedLeft, clampedRight, 48000.0f, clamped, 1.0f);

    CHECK(fastLeft.speedModulation > slowLeft.speedModulation);
    CHECK(fastLeft.vinylWowIncrement > slowLeft.vinylWowIncrement);
    CHECK(clampedLeft.speedModulation == Catch::Approx(fastLeft.speedModulation));
    CHECK(clampedLeft.vinylWowIncrement == Catch::Approx(fastLeft.vinylWowIncrement));
}

TEST_CASE("VinylSetup: generation and cartridge voices feed independent scales") {
    VinylStage firstLeft;
    VinylStage firstRight;
    VinylStage secondLeft;
    VinylStage secondRight;
    j37vinyl::Setup first;
    first.generation = 0;
    first.cartridge = 0;
    j37vinyl::Setup second = first;
    second.generation = 2;
    second.cartridge = 1;

    j37vinyl::configureStages(firstLeft, firstRight, 48000.0f, first, 1.0f);
    j37vinyl::configureStages(secondLeft, secondRight, 48000.0f, second, 1.0f);

    CHECK(secondLeft.generationTopLoss < firstLeft.generationTopLoss);
    CHECK(secondLeft.generationBottomLift > firstLeft.generationBottomLift);
    CHECK(secondLeft.cartridgeTopGain == 1.12f);
    CHECK(secondLeft.cartridgeNoiseGain == Catch::Approx(1.05f * 1.35f));
    CHECK(secondRight.cartridgeNoiseGain == secondLeft.cartridgeNoiseGain);
}
