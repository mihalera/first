// =============================================================================
//  Unit tests for the equal-power mix law - Source/DSP/MixCrossfader.h.
//
//  Pin the endpoints, travel clamping, equal-power invariant and transport gate on
//  both legs independently of the rendered-signal harness.
// =============================================================================
#include "DSP/MixCrossfader.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <limits>

using Crossfader = j37dsp::MixCrossfader;

TEST_CASE("MixCrossfader: endpoints select dry and wet paths exactly") {
    const auto dry = Crossfader::gainsFor(0.0f);
    CHECK(dry.dry == 1.0f);
    CHECK(dry.wet == 0.0f);

    const auto wet = Crossfader::gainsFor(1.0f);
    CHECK(wet.wet == 1.0f);
    CHECK(std::abs(wet.dry) < 1.0e-7f);
}

TEST_CASE("MixCrossfader: gains stay equal-power and monotonic across the travel") {
    float previousDry = 1.0f;
    float previousWet = 0.0f;

    for (int step = 0; step <= 100; ++step) {
        const auto gains = Crossfader::gainsFor(static_cast<float>(step) / 100.0f);
        CHECK(gains.dry * gains.dry + gains.wet * gains.wet == Catch::Approx(1.0f).margin(1.0e-6));
        CHECK(gains.dry <= previousDry + 1.0e-7f);
        CHECK(gains.wet + 1.0e-7f >= previousWet);
        previousDry = gains.dry;
        previousWet = gains.wet;
    }

    const auto midpoint = Crossfader::gainsFor(0.5f);
    CHECK(midpoint.dry == Catch::Approx(std::sqrt(0.5f)));
    CHECK(midpoint.wet == Catch::Approx(std::sqrt(0.5f)));
}

TEST_CASE("MixCrossfader: positions clamp, including NaN, and gate both legs") {
    CHECK(Crossfader::clampMix(-1.0f) == 0.0f);
    CHECK(Crossfader::clampMix(2.0f) == 1.0f);
    CHECK(Crossfader::clampMix(std::numeric_limits<float>::quiet_NaN()) == 0.0f);

    const auto gains = Crossfader::gainsFor(0.0f);
    CHECK(Crossfader::dryLeg(0.75f, gains, 0.0f) == 0.0f);
    CHECK(Crossfader::wetLeg(-0.5f, gains, 0.0f) == 0.0f);
    CHECK(Crossfader::dryLeg(0.75f, gains, 0.4f) == Catch::Approx(0.3f));

    CHECK_FALSE(Crossfader::isOpen(0.0f));
    CHECK_FALSE(Crossfader::isOpen(Crossfader::openThreshold));
    CHECK(Crossfader::isOpen(Crossfader::openThreshold * 2.0f));
}
