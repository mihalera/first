// =============================================================================
//  Unit tests for tape drive, squeeze and supply sag - Source/DSP/TapeSaturationDrive.h.
// =============================================================================
#include "DSP/TapeSaturationDrive.h"

#include <catch_amalgamated.hpp>

#include <cmath>

TEST_CASE("TapeSaturationDrive: drive and shaper arguments combine their independent inputs") {
    CHECK(j37dsp::tapeDriveAmount(0.0f, 0.0f) == 0.0f);
    CHECK(j37dsp::tapeDriveAmount(1.0f, 0.0f) == Catch::Approx(1.9f));
    CHECK(j37dsp::tapeDriveAmount(0.0f, 1.0f) == Catch::Approx(1.15f));
    CHECK(j37dsp::tapeShaperDrive(0.5f, 1.2f, 0.4f, 0.2f) ==
          Catch::Approx(0.5f * 1.2f + 0.4f * 0.25f + 0.2f * 0.30f));
}

TEST_CASE("TapeSaturationDrive: compensation and pre-drive are neutral at zero drive") {
    CHECK(j37dsp::tapeDriveGainCompensation(0.0f) == 1.0f);
    CHECK(j37dsp::tapeDriveGainCompensation(1.0f) == Catch::Approx(0.84f));
    CHECK(j37dsp::tapePreDrive(0.37f, 0.0f, 1.14f, 1.0f) == 0.37f);
    CHECK(j37dsp::tapePreDrive(0.5f, 1.0f, 1.0f, 1.0f) == Catch::Approx(1.1f));
}

TEST_CASE("TapeSaturationDrive: sag clamps negative and maximal envelope demand") {
    CHECK(j37dsp::tapeSagGain(1.0f, 0.0f) == 1.0f);
    CHECK(j37dsp::tapeSagGain(1.0f, -1.0f) == 1.0f);
    CHECK(j37dsp::tapeSagGain(1.0f, 1.0f) == Catch::Approx(0.65f));
    CHECK(j37dsp::tapeSagGain(0.5f, 100.0f) == Catch::Approx(0.825f));
}

TEST_CASE("TapeSaturationDrive: squeeze reduction is summed, floored and capped") {
    CHECK(j37dsp::tapeSqueezeDb(0.0f, 0.0f) == 0.0f);
    CHECK(j37dsp::tapeSqueezeDb(-3.0f, -4.0f) == 7.0f);
    CHECK(j37dsp::tapeSqueezeDb(2.0f, 0.0f) == 0.0f);
    CHECK(j37dsp::tapeSqueezeDb(-20.0f, -20.0f) == j37dsp::kTapeSqueezeCeilingDb);

    const auto zero = j37dsp::tapeSqueezeTarget(0.0f);
    const auto sixDb = j37dsp::tapeSqueezeTarget(6.0f);
    const auto twelveDb = j37dsp::tapeSqueezeTarget(12.0f);
    CHECK(zero == 0.0f);
    CHECK(sixDb == Catch::Approx(1.0f - std::exp(-1.2f)));
    CHECK(sixDb > zero);
    CHECK(twelveDb > sixDb);
}
