// =============================================================================
//  Unit tests for the engine/model sample-rate bridge - Source/DSP/RateBridge.h.
// =============================================================================
#include "../dsp/shim.h"

#include "DSP/RateBridge.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <limits>

TEST_CASE("RateBridge: equal and near-equal rates bypass conversion exactly") {
    RateBridge bridge;
    bridge.prepare(48000.0, 48000.0);
    CHECK_FALSE(bridge.active);
    CHECK(bridge.delay() == 0.0);
    CHECK(bridge.step == 1.0);
    CHECK(bridge.spacing == 1.0);

    int calls = 0;
    const auto result = bridge.process(0.375f, [&calls](float input) {
        ++calls;
        return input * 2.0f;
    });
    CHECK(calls == 1);
    CHECK(result.wet == 0.75f);
    CHECK(result.dry == 0.375f);

    bridge.prepare(48000.0, 48000.0 * (1.0 + RateBridge::sameRate * 0.5));
    CHECK_FALSE(bridge.active);
    CHECK(bridge.delay() == 0.0);
}

TEST_CASE("RateBridge: known rate ratios and delay are reciprocal") {
    RateBridge bridge;
    bridge.prepare(48000.0, 192000.0);

    REQUIRE(bridge.active);
    CHECK(bridge.step == Catch::Approx(0.25));
    CHECK(bridge.spacing == Catch::Approx(4.0));
    CHECK(bridge.delay() == Catch::Approx(10.0));

    bridge.prepare(96000.0, 48000.0);
    CHECK(bridge.step == Catch::Approx(2.0));
    CHECK(bridge.spacing == Catch::Approx(0.5));
    CHECK(bridge.delay() == Catch::Approx(3.0));
}

TEST_CASE("RateBridge: unknown rates fall back to inactive unity-rate operation") {
    RateBridge bridge;

    for (const auto rates :
         {std::array<double, 2>{0.0, 48000.0}, std::array<double, 2>{48000.0, 1.0},
          std::array<double, 2>{-1.0, 192000.0}}) {
        bridge.prepare(rates[0], rates[1]);
        CHECK_FALSE(bridge.active);
        CHECK(bridge.step == 1.0);
        CHECK(bridge.spacing == 1.0);
        CHECK(bridge.delay() == 0.0);
    }
}

TEST_CASE("RateBridge: non-finite samples become silence before the model call") {
    RateBridge bridge;
    bridge.prepare(48000.0, 48000.0);
    int calls = 0;

    for (const auto invalid :
         {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
          -std::numeric_limits<float>::infinity()}) {
        const auto result = bridge.process(invalid, [&calls](float input) {
            ++calls;
            return input + 1.0f;
        });
        CHECK(result.dry == 0.0f);
        CHECK(result.wet == 1.0f);
    }

    CHECK(calls == 3);
}

TEST_CASE("RateBridge: active conversion delays startup and eventually returns finite legs") {
    RateBridge bridge;
    bridge.prepare(48000.0, 96000.0);
    int modelCalls = 0;

    for (int frame = 0; frame < RateBridge::ready; ++frame) {
        const auto result =
            bridge.process(static_cast<float>(frame + 1), [&modelCalls](float input) {
                ++modelCalls;
                return input;
            });
        CHECK(result.wet == result.dry);
    }

    RateBridge warmed;
    warmed.prepare(48000.0, 96000.0);
    for (int frame = 0; frame < 32; ++frame) {
        const auto result = warmed.process(std::sin(static_cast<float>(frame) * 0.1f),
                                           [](float input) { return input; });
        CHECK(std::isfinite(result.wet));
        CHECK(std::isfinite(result.dry));
    }
    CHECK(modelCalls > 0);
}
