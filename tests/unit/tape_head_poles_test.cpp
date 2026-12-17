// =============================================================================
//  Unit tests for playback head poles and tape hiss gains -
//  Source/DSP/TapeHeadPoles.h.
// =============================================================================
#include "shim.h"

#include "DSP/HotPathMath.h"
#include "DSP/TapeHeadPoles.h"

#include <catch_amalgamated.hpp>

#include <cmath>

TEST_CASE("TapeHeadPoles: unity scales preserve requested corners") {
    constexpr float rate = 48000.0f;
    const auto poles = j37head::makeHeadPoles(24000.0f, 8000.0f, 1.0f, 1.0f, rate);

    CHECK(poles.headGapHz == 24000.0f);
    CHECK(poles.headDampingHz == 8000.0f);
    CHECK(poles.headGapCoefficient == onePoleCoefficientHz(24000.0f, rate));
    CHECK(poles.hfPostCoefficient == onePoleCoefficientHz(8000.0f, rate));
}

TEST_CASE("TapeHeadPoles: speed and modern scales move both corners multiplicatively") {
    const auto nominal = j37head::makeHeadPoles(12000.0f, 6000.0f, 1.0f, 1.0f, 48000.0f);
    const auto faster = j37head::makeHeadPoles(12000.0f, 6000.0f, 1.5f, 1.0f, 48000.0f);
    const auto modern = j37head::makeHeadPoles(12000.0f, 6000.0f, 1.0f, 1.25f, 48000.0f);

    CHECK(faster.headGapHz == Catch::Approx(nominal.headGapHz * 1.5f));
    CHECK(faster.headDampingHz == Catch::Approx(nominal.headDampingHz * 1.5f));
    CHECK(modern.headGapHz == Catch::Approx(nominal.headGapHz * 1.25f));
    CHECK(modern.headDampingHz == Catch::Approx(nominal.headDampingHz * 1.25f));
    CHECK(faster.headGapCoefficient > nominal.headGapCoefficient);
    CHECK(modern.hfPostCoefficient > nominal.hfPostCoefficient);
}

TEST_CASE("TapeHeadPoles: transport and drive gate hiss, with a bounded coupled lift") {
    const auto moving = j37head::makeHissGains(0.5f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f);
    CHECK(moving.gain == Catch::Approx(0.5f * 0.00042f));
    CHECK(moving.gatedGain == moving.gain);

    const auto stopped = j37head::makeHissGains(0.5f, 1.0f, 1.0f, 1.0f, 0.0f, 0.8f);
    CHECK(stopped.gatedGain == 0.0f);

    const auto half = j37head::makeHissGains(0.5f, 1.0f, 1.0f, 1.0f, 0.5f, 0.0f);
    const auto coupled = j37head::makeHissGains(0.5f, 1.0f, 1.0f, 1.0f, 0.5f, 0.5f);
    CHECK(coupled.gatedGain > half.gatedGain);
    CHECK(coupled.gatedGain <= coupled.gain);

    const auto clamped = j37head::makeHissGains(0.5f, 1.0f, 1.0f, 1.0f, 2.0f, 1.0f);
    CHECK(clamped.gatedGain == clamped.gain);
}

TEST_CASE("TapeHeadPoles: hiss gain multiplies all source and tracking scales") {
    const auto baseline = j37head::makeHissGains(0.4f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f);
    const auto modern = j37head::makeHissGains(0.4f, 0.5f, 1.0f, 1.0f, 1.0f, 0.0f);
    const auto quietNoise = j37head::makeHissGains(0.4f, 1.0f, 0.25f, 1.0f, 1.0f, 0.0f);
    const auto narrowTrack = j37head::makeHissGains(0.4f, 1.0f, 1.0f, 0.5f, 1.0f, 0.0f);

    CHECK(modern.gain == Catch::Approx(baseline.gain * 0.5f));
    CHECK(quietNoise.gain == Catch::Approx(baseline.gain * 0.25f));
    CHECK(narrowTrack.gain == Catch::Approx(baseline.gain * 0.5f));
}
