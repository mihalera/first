// =============================================================================
//  Unit tests for tape stock and instrument voicing - Source/DSP/TapeVoicing.h.
// =============================================================================
#include "shim.h"

#include "DSP/TapeVoicing.h"

#include <catch_amalgamated.hpp>

#include <initializer_list>
#include <limits>

TEST_CASE("TapeVoicing: character crossfade reaches both machine states") {
    const auto slow = j37voice::makeTapeVoicing(0.0f, 0);
    const auto fast = j37voice::makeTapeVoicing(1.0f, 0);

    CHECK(slow.tapeCurve == Catch::Approx(1.18f));
    CHECK(fast.tapeCurve == Catch::Approx(1.44f));
    CHECK(slow.tapeAsymmetry > fast.tapeAsymmetry);
    CHECK(slow.tapeHiss > fast.tapeHiss);
    CHECK(slow.headDampingHz < fast.headDampingHz);
    CHECK(slow.hysteresis < fast.hysteresis);
}

TEST_CASE("TapeVoicing: out-of-range finite character clamps to both endpoints") {
    const auto low = j37voice::makeTapeVoicing(-10.0f, 0);
    const auto high = j37voice::makeTapeVoicing(10.0f, 0);
    const auto negativeInfinity =
        j37voice::makeTapeVoicing(-std::numeric_limits<float>::infinity(), 0);
    const auto positiveInfinity =
        j37voice::makeTapeVoicing(std::numeric_limits<float>::infinity(), 0);

    CHECK(low.tapeCurve == Catch::Approx(1.18f));
    CHECK(high.tapeCurve == Catch::Approx(1.44f));
    CHECK(negativeInfinity.tapeCurve == Catch::Approx(1.18f));
    CHECK(positiveInfinity.tapeCurve == Catch::Approx(1.44f));
}

TEST_CASE("TapeVoicing: out-of-range tape stock clamps to the last valid stock") {
    const auto clamped = j37voice::makeTapeVoicing(0.5f, 99);
    const auto last = j37voice::makeTapeVoicing(0.5f, j37voice::tapeModelCount - 1);

    CHECK(clamped.tapeCurve == Catch::Approx(last.tapeCurve));
    CHECK(clamped.tapeHiss == Catch::Approx(last.tapeHiss));
    CHECK(clamped.tapeAsymmetry == Catch::Approx(last.tapeAsymmetry));
    CHECK(clamped.headDampingHz == Catch::Approx(last.headDampingHz));
    CHECK(clamped.hysteresis == Catch::Approx(last.hysteresis));
    CHECK(clamped.instrumentTransportScale == 1.0f);
}

TEST_CASE("TapeVoicing: formula selections change their intended properties") {
    const auto reference = j37voice::makeTapeVoicing(0.5f, 0);
    const auto hotterStock = j37voice::makeTapeVoicing(0.5f, 2);

    CHECK(hotterStock.tapeCurve > reference.tapeCurve);
    CHECK(hotterStock.hysteresis > reference.hysteresis);
    CHECK(reference.instrumentTransportScale == 1.0f);
    CHECK(hotterStock.instrumentTransportScale == 1.0f);
}

TEST_CASE("TapeVoicing: every supported stock stays within documented ranges") {
    for (int stock = 0; stock < j37voice::tapeModelCount; ++stock) {
        for (const auto character : {0.0f, 0.5f, 1.0f}) {
            const auto voice = j37voice::makeTapeVoicing(character, stock);
            CHECK(voice.tapeCurve >= 1.0f);
            CHECK(voice.tapeCurve <= 1.8f);
            CHECK(voice.tapeAsymmetry >= 0.0f);
            CHECK(voice.tapeAsymmetry <= 0.4f);
            CHECK(voice.tapeHiss >= 0.0f);
            CHECK(voice.tapeHiss <= 0.6f);
            CHECK(voice.headDampingHz >= 4000.0f);
            CHECK(voice.headDampingHz <= 26000.0f);
            CHECK(voice.hysteresis >= 0.1f);
            CHECK(voice.hysteresis <= 0.7f);
        }
    }
}
