// =============================================================================
//  Unit tests for tape stock and instrument voicing - Source/DSP/TapeVoicing.h.
// =============================================================================
#include "shim.h"

#include "DSP/TapeVoicing.h"

#include <catch_amalgamated.hpp>

#include <initializer_list>
#include <limits>

TEST_CASE("TapeVoicing: character crossfade reaches both machine states") {
    const auto slow = j37voice::makeTapeVoicing(0.0f, 0, 0);
    const auto fast = j37voice::makeTapeVoicing(1.0f, 0, 0);

    CHECK(slow.tapeCurve == Catch::Approx(1.18f));
    CHECK(fast.tapeCurve == Catch::Approx(1.44f));
    CHECK(slow.tapeAsymmetry > fast.tapeAsymmetry);
    CHECK(slow.tapeHiss > fast.tapeHiss);
    CHECK(slow.headDampingHz < fast.headDampingHz);
    CHECK(slow.hysteresis < fast.hysteresis);
}

TEST_CASE("TapeVoicing: out-of-range finite character clamps to both endpoints") {
    const auto low = j37voice::makeTapeVoicing(-10.0f, 0, 0);
    const auto high = j37voice::makeTapeVoicing(10.0f, 0, 0);
    const auto negativeInfinity =
        j37voice::makeTapeVoicing(-std::numeric_limits<float>::infinity(), 0, 0);
    const auto positiveInfinity =
        j37voice::makeTapeVoicing(std::numeric_limits<float>::infinity(), 0, 0);

    CHECK(low.tapeCurve == Catch::Approx(1.18f));
    CHECK(high.tapeCurve == Catch::Approx(1.44f));
    CHECK(negativeInfinity.tapeCurve == Catch::Approx(1.18f));
    CHECK(positiveInfinity.tapeCurve == Catch::Approx(1.44f));
}

TEST_CASE("TapeVoicing: OFF removes the medium properties but leaves transport calibrated") {
    const auto off = j37voice::makeTapeVoicing(0.5f, j37voice::tapeModelOffIndex, 0);

    CHECK(off.tapeHiss == 0.0f);
    CHECK(off.tapeAsymmetry == 0.0f);
    CHECK(off.headDampingHz == 26000.0f);
    CHECK(off.hysteresis == Catch::Approx(0.10f));
    CHECK(off.instrumentTransportScale == 1.0f);
}

TEST_CASE("TapeVoicing: formula and instrument selections change their intended properties") {
    const auto reference = j37voice::makeTapeVoicing(0.5f, 0, 0);
    const auto hotterStock = j37voice::makeTapeVoicing(0.5f, 2, 0);
    const auto bass = j37voice::makeTapeVoicing(0.5f, 0, 2);
    const auto guitar = j37voice::makeTapeVoicing(0.5f, 0, 3);

    CHECK(hotterStock.tapeCurve > reference.tapeCurve);
    CHECK(hotterStock.hysteresis > reference.hysteresis);
    CHECK(bass.instrumentTransportScale < 1.0f);
    CHECK(guitar.instrumentTransportScale > 1.0f);
    CHECK(bass.tapeCurve > reference.tapeCurve);
    CHECK(guitar.tapeCurve < reference.tapeCurve);
}

TEST_CASE("TapeVoicing: every supported stock stays within documented ranges") {
    for (int stock = 0; stock <= j37voice::tapeModelOffIndex; ++stock) {
        for (const auto character : {0.0f, 0.5f, 1.0f}) {
            const auto voice = j37voice::makeTapeVoicing(character, stock, 0);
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
