// =============================================================================
//  Unit tests for per-frame transport arithmetic - Source/DSP/TapeTransportFrame.h.
// =============================================================================
#include "DSP/TapeTransportFrame.h"

#include <catch_amalgamated.hpp>

#include <cmath>

TEST_CASE("TapeTransportFrame: at speed it passes the signal without error") {
    const auto frame = j37dsp::tapeTransportFrame(1.0f, 0.3f, 1.35f, 2.5f, 0.0f);

    CHECK(frame.platterSpeed == 1.0f);
    CHECK(frame.speedError == Catch::Approx(1.0f));
    CHECK(frame.platterGate == Catch::Approx(1.0f));
    CHECK(frame.spindown == 0.3f);
}

TEST_CASE("TapeTransportFrame: a stopped platter closes the gate and retains load reach") {
    const auto frame = j37dsp::tapeTransportFrame(0.0f, 1.0f, 2.0f, 2.5f, 0.0f);

    CHECK(frame.platterGate == 0.0f);
    CHECK(frame.speedError == Catch::Approx(1.0f - j37dsp::kTransportLoadReach));
    CHECK(frame.spindown == 1.0f);
}

TEST_CASE("TapeTransportFrame: platter load slows the tape without changing gate") {
    const auto unloaded = j37dsp::tapeTransportFrame(0.5f, 0.0f, 2.0f, 3.0f, 0.0f);
    const auto loaded = j37dsp::tapeTransportFrame(0.5f, 0.0f, 2.0f, 3.0f, 0.1f);

    CHECK(unloaded.platterGate == Catch::Approx(0.125f));
    CHECK(loaded.platterGate == unloaded.platterGate);
    CHECK(loaded.speedError < unloaded.speedError);
    CHECK(loaded.speedError == Catch::Approx(unloaded.speedError * 0.9f));
}

TEST_CASE("TapeTransportFrame: gate increases monotonically over valid platter speeds") {
    float previousGate = -1.0f;

    for (int step = 0; step <= 20; ++step) {
        const auto speed = static_cast<float>(step) / 20.0f;
        const auto gate = j37dsp::tapeTransportFrame(speed, 0.0f, 2.0f, 3.0f, 0.0f).platterGate;
        REQUIRE(std::isfinite(gate));
        CHECK(gate >= previousGate);
        previousGate = gate;
    }
}
