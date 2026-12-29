// =============================================================================
//  Unit tests for the machine's block-rate coefficients -
//  Source/DSP/BlockRateCoefficients.h.
// =============================================================================
#include "shim.h"

#include "DSP/BlockRateCoefficients.h"

#include <catch_amalgamated.hpp>

#include <cmath>

TEST_CASE("BlockRateCoefficients: all generated poles are finite and in the unit interval") {
    const auto coefficients = j37rate::makeBlockRateCoefficients(48000.0f, 0.5f);
    const float poles[]{coefficients.cabinetLow,
                        coefficients.cabinetPeak,
                        coefficients.presence,
                        coefficients.sagAttack,
                        coefficients.sagRelease,
                        coefficients.antiPhase};

    for (const auto pole : poles) {
        CHECK(std::isfinite(pole));
        CHECK(pole >= 0.0f);
        CHECK(pole <= 1.0f);
    }
}

TEST_CASE("BlockRateCoefficients: cabinet control only moves its low-pass pole") {
    const auto open = j37rate::makeBlockRateCoefficients(48000.0f, 0.0f);
    const auto closed = j37rate::makeBlockRateCoefficients(48000.0f, 1.0f);

    CHECK(open.cabinetLow > closed.cabinetLow);
    CHECK(open.cabinetPeak == closed.cabinetPeak);
    CHECK(open.presence == closed.presence);
    CHECK(open.sagAttack == closed.sagAttack);
    CHECK(open.sagRelease == closed.sagRelease);
    CHECK(open.antiPhase == closed.antiPhase);
}

TEST_CASE("BlockRateCoefficients: sag attacks faster than it releases and anti-phase guard is slowest") {
    const auto coefficients = j37rate::makeBlockRateCoefficients(48000.0f, 0.5f);

    CHECK(coefficients.sagAttack > coefficients.sagRelease);
    CHECK(coefficients.antiPhase < coefficients.sagRelease);
}

TEST_CASE("BlockRateCoefficients: time-based poles retain their time constants across rates") {
    const auto at48k = j37rate::makeBlockRateCoefficients(48000.0f, 0.5f);
    const auto at96k = j37rate::makeBlockRateCoefficients(96000.0f, 0.5f);

    CHECK(at96k.sagAttack < at48k.sagAttack);
    CHECK(at96k.sagRelease < at48k.sagRelease);
    CHECK(at96k.antiPhase < at48k.antiPhase);
    CHECK((1.0f - at96k.sagAttack) * (1.0f - at96k.sagAttack) ==
          Catch::Approx(1.0f - at48k.sagAttack).margin(1.0e-6f));
}
