// =============================================================================
//  Unit tests for amplifier voicing state and processing - Source/DSP/AmpVoicing.h.
// =============================================================================
#include "DSP/AmpVoicing.h"

#include <catch_amalgamated.hpp>

TEST_CASE("AmpVoicing: reset restores every filter and sag state") {
    AmpVoicing amp;
    amp.sagEnvelope = 0.8f;
    amp.sagGain = 0.4f;
    amp.cabinetLow1 = 0.1f;
    amp.cabinetLow2 = 0.2f;
    amp.cabinetPeak = 0.3f;
    amp.presenceHighState = 0.4f;

    amp.reset();

    CHECK(amp.sagEnvelope == 0.0f);
    CHECK(amp.sagGain == 1.0f);
    CHECK(amp.cabinetLow1 == 0.0f);
    CHECK(amp.cabinetLow2 == 0.0f);
    CHECK(amp.cabinetPeak == 0.0f);
    CHECK(amp.presenceHighState == 0.0f);
}

TEST_CASE("AmpVoicing: unity coefficients pass a steady sample unchanged") {
    AmpVoicing amp;

    const auto output = amp.process(0.37f, 1.0f, 1.0f, 1.0f, 0.75f);

    CHECK(output == Catch::Approx(0.37f));
    CHECK(amp.cabinetLow1 == Catch::Approx(0.37f));
    CHECK(amp.cabinetLow2 == Catch::Approx(0.37f));
    CHECK(amp.cabinetPeak == Catch::Approx(0.0f));
    CHECK(amp.presenceHighState == Catch::Approx(0.37f));
}

TEST_CASE("AmpVoicing: first sample follows cabinet then resonance then presence order") {
    AmpVoicing amp;

    const auto output = amp.process(1.0f, 0.5f, 0.5f, 0.5f, 1.0f);

    CHECK(amp.cabinetLow1 == Catch::Approx(0.5f));
    CHECK(amp.cabinetLow2 == Catch::Approx(0.25f));
    CHECK(amp.cabinetPeak == Catch::Approx(0.125f));
    CHECK(amp.presenceHighState == Catch::Approx(0.178125f));
    CHECK(output == Catch::Approx(0.534375f));
}

TEST_CASE("AmpVoicing: cabinet poles converge to a held DC sample") {
    AmpVoicing amp;

    float output = 0.0f;
    for (int sample = 0; sample < 200; ++sample)
        output = amp.process(0.25f, 0.2f, 0.2f, 0.1f, 0.0f);

    CHECK(output == Catch::Approx(0.25f).margin(1.0e-4f));
    CHECK(amp.cabinetLow1 == Catch::Approx(0.25f).margin(1.0e-5f));
    CHECK(amp.cabinetLow2 == Catch::Approx(0.25f).margin(1.0e-4f));
}

TEST_CASE("AmpVoicing: presence boosts the high-band residual without changing cabinet state") {
    AmpVoicing dryAmp;
    AmpVoicing presenceAmp;

    // Keep the presence pole at zero so the first sample is entirely high-band.
    const auto dry = dryAmp.process(1.0f, 1.0f, 1.0f, 0.0f, 0.0f);
    const auto bright = presenceAmp.process(1.0f, 1.0f, 1.0f, 0.0f, 0.5f);

    CHECK(dry == Catch::Approx(1.0f));
    CHECK(bright == Catch::Approx(1.5f));
    CHECK(presenceAmp.cabinetLow1 == dryAmp.cabinetLow1);
    CHECK(presenceAmp.cabinetLow2 == dryAmp.cabinetLow2);
    CHECK(presenceAmp.cabinetPeak == dryAmp.cabinetPeak);
}
