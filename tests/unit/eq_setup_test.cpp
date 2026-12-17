// =============================================================================
//  Unit tests for per-block EQ configuration - Source/DSP/EqSetup.h.
// =============================================================================
#include "shim.h"

#include "DSP/EqSetup.h"

#include <catch_amalgamated.hpp>

#include <atomic>
#include <cmath>

TEST_CASE("EqSetup: missing parameter handles load documented defaults") {
    const auto params = j37eq::paramsFrom(nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);

    CHECK(params.hpFrequencyHz == 20.0f);
    CHECK(params.lpFrequencyHz == 20000.0f);
    CHECK(params.orderIndex == 0);
    CHECK(params.q == 0.7f);
    CHECK_FALSE(params.hpEnabled);
    CHECK_FALSE(params.hpEnabledKnown);
    CHECK_FALSE(params.lpEnabled);
    CHECK_FALSE(params.lpEnabledKnown);
}

TEST_CASE("EqSetup: parameter handles map values and switch thresholds") {
    std::atomic<float> hp{80.0f};
    std::atomic<float> lp{16000.0f};
    std::atomic<float> order{4.0f};
    std::atomic<float> q{1.2f};
    std::atomic<float> hpOn{0.49f};
    std::atomic<float> lpOn{0.50f};

    const auto params = j37eq::paramsFrom(&hp, &lp, &order, &q, &hpOn, &lpOn);

    CHECK(params.hpFrequencyHz == 80.0f);
    CHECK(params.lpFrequencyHz == 16000.0f);
    CHECK(params.orderIndex == 4);
    CHECK(params.q == 1.2f);
    CHECK_FALSE(params.hpEnabled);
    CHECK(params.hpEnabledKnown);
    CHECK(params.lpEnabled);
    CHECK(params.lpEnabledKnown);
}

TEST_CASE("EqSetup: apply prepares the stage and clamps filter slopes") {
    ThreeBandEq lowOrder;
    ThreeBandEq highOrder;
    j37eq::Params low;
    low.orderIndex = -100;
    j37eq::Params high;
    high.orderIndex = 100;

    const auto lowCoefficient = j37eq::applyEqSetup(lowOrder, 48000.0f, low);
    const auto highCoefficient = j37eq::applyEqSetup(highOrder, 48000.0f, high);

    CHECK(lowCoefficient > 0.0f);
    CHECK(lowCoefficient <= 1.0f);
    CHECK(lowOrder.hpPoles == 1);
    CHECK(lowOrder.lpPoles == 1);
    CHECK(highOrder.hpPoles == ThreeBandEq::maxPoles);
    CHECK(highOrder.lpPoles == ThreeBandEq::maxPoles);
    CHECK(highCoefficient == lowCoefficient);
}

TEST_CASE("EqSetup: known disabled filters override automatic activation") {
    ThreeBandEq eq;
    j37eq::Params params;
    params.hpFrequencyHz = 1000.0f;
    params.lpFrequencyHz = 1000.0f;
    params.hpEnabled = false;
    params.lpEnabled = false;

    j37eq::applyEqSetup(eq, 48000.0f, params);

    CHECK_FALSE(eq.hpActive);
    CHECK_FALSE(eq.lpActive);
}

TEST_CASE("EqSetup: unknown switch state keeps frequency-derived filter activation") {
    ThreeBandEq eq;
    eq.hpActive = false;
    eq.lpActive = false;
    j37eq::Params params;
    params.hpFrequencyHz = 1000.0f;
    params.lpFrequencyHz = 1000.0f;
    params.hpEnabled = false;
    params.hpEnabledKnown = false;
    params.lpEnabled = false;
    params.lpEnabledKnown = false;

    j37eq::applyEqSetup(eq, 48000.0f, params);

    CHECK(eq.hpActive);
    CHECK(eq.lpActive);
}
