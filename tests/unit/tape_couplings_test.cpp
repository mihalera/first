// =============================================================================
//  Unit tests for machine-control interactions - Source/DSP/TapeCouplings.h.
//
//  Each coupling is a bounded function of its inputs. Pin neutral behavior, direction
//  of change, transport gating and clamps at control extremes.
// =============================================================================
#include "shim.h"

#include "DSP/TapeCouplings.h"

#include <catch_amalgamated.hpp>

TEST_CASE("TapeCouplings: zero inputs do not invent motion, hiss or load") {
    const auto idle = j37coupling::makeTapeCouplings(0.0f, 0.0f, 0.0f, 0.5f, 0.0f, 0.0f);

    CHECK(idle.wearWowCoupling == 0.0f);
    CHECK(idle.driveHissCoupling == 0.0f);
    CHECK(idle.loadInducedSpeedError == 0.0f);
    CHECK(idle.transportActivityGate == 0.0f);
    CHECK(idle.headGapModulationMask == Catch::Approx(0.775f));
}

TEST_CASE("TapeCouplings: wear and drive increase bounded mechanical couplings") {
    const auto worn = j37coupling::makeTapeCouplings(0.4f, 0.4f, 0.0f, 0.5f, 0.0f, 0.0f);
    CHECK(worn.wearWowCoupling == Catch::Approx(0.0048f));

    const auto driven = j37coupling::makeTapeCouplings(0.0f, 0.0f, 2.0f, 0.5f, 0.0f, 0.0f);
    CHECK(driven.driveHissCoupling == Catch::Approx(0.7f));
    CHECK(driven.loadInducedSpeedError == Catch::Approx(0.008f));

    const auto overdriven = j37coupling::makeTapeCouplings(0.0f, 0.0f, 100.0f, 1.0f, 0.0f, 0.0f);
    CHECK(overdriven.driveHissCoupling == 1.0f);
}

TEST_CASE("TapeCouplings: tone and transport controls stay within their floors and ceilings") {
    const auto dark = j37coupling::makeTapeCouplings(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    const auto bright = j37coupling::makeTapeCouplings(0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);
    CHECK(dark.headGapModulationMask == 0.55f);
    CHECK(bright.headGapModulationMask == 1.0f);

    const auto halfActive = j37coupling::makeTapeCouplings(0.0f, 0.0f, 0.0f, 0.5f, 0.25f, 0.0f);
    const auto fullyActive = j37coupling::makeTapeCouplings(0.0f, 0.0f, 0.0f, 0.5f, 1.0f, 1.0f);
    CHECK(halfActive.transportActivityGate == Catch::Approx(0.5f));
    CHECK(fullyActive.transportActivityGate == 1.0f);

    const auto extreme =
        j37coupling::makeTapeCouplings(100.0f, 100.0f, 100.0f, -10.0f, -10.0f, 10.0f);
    CHECK(extreme.wearWowCoupling == Catch::Approx(0.006f));
    CHECK(extreme.driveHissCoupling == 1.0f);
    CHECK(extreme.headGapModulationMask == 0.55f);
    CHECK(extreme.transportActivityGate == 1.0f);
}
