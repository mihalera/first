// =============================================================================
//  Unit tests for stereo delay feedback routing - Source/DSP/StereoDelayFeedback.h.
// =============================================================================
#include "DSP/StereoDelayFeedback.h"

#include <catch_amalgamated.hpp>

#include <array>

TEST_CASE("StereoDelayFeedback: disabled feedback leaves existing writes untouched") {
    std::array<float, 2> writes{0.2f, -0.3f};
    StereoDelayFeedback::accumulate(writes, 0, 2, 0.8f, 1.0f, false);

    CHECK(writes[0] == 0.2f);
    CHECK(writes[1] == -0.3f);
}

TEST_CASE("StereoDelayFeedback: normal mode writes feedback to its own channel") {
    std::array<float, 2> writes{};
    StereoDelayFeedback::accumulate(writes, 0, 2, 0.5f, 0.0f, true);
    StereoDelayFeedback::accumulate(writes, 1, 2, 0.25f, 0.0f, true);

    CHECK(writes[0] == Catch::Approx(0.5f));
    CHECK(writes[1] == Catch::Approx(0.25f));
}

TEST_CASE("StereoDelayFeedback: ping-pong cross-feeds the opposite channel") {
    std::array<float, 2> writes{};
    StereoDelayFeedback::accumulate(writes, 0, 2, 0.6f, 1.0f, true);
    StereoDelayFeedback::accumulate(writes, 1, 2, 0.2f, 1.0f, true);

    CHECK(writes[0] == Catch::Approx(0.2f));
    CHECK(writes[1] == Catch::Approx(0.6f));
}

TEST_CASE("StereoDelayFeedback: intermediate ping-pong ratio splits feedback and accumulates") {
    std::array<float, 2> writes{0.1f, -0.1f};
    StereoDelayFeedback::accumulate(writes, 0, 2, 0.8f, 0.25f, true);

    CHECK(writes[0] == Catch::Approx(0.1f + 0.6f));
    CHECK(writes[1] == Catch::Approx(-0.1f + 0.2f));
}

TEST_CASE("StereoDelayFeedback: mono mode retains full local feedback regardless of ping-pong") {
    std::array<float, 2> writes{};
    StereoDelayFeedback::accumulate(writes, 0, 1, 0.4f, 1.0f, true);

    CHECK(writes[0] == Catch::Approx(0.4f));
    CHECK(writes[1] == 0.0f);
}
