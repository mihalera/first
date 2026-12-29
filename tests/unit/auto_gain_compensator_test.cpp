// =============================================================================
//  Unit tests for the per-module bidirectional RMS loudness matcher -
//  Source/DSP/ModuleAutoGain.h.
// =============================================================================
#include "DSP/ModuleAutoGain.h"
#include "DSP/ModuleStereoLink.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <limits>

TEST_CASE("ModuleAutoGain: reset and disabled state stay bit-exact unity") {
    j37dsp::ModuleAutoGain ag;
    ag.prepare(48000.0);
    REQUIRE_FALSE(ag.isActive());
    REQUIRE(ag.getGain() == 1.0f);

    float l = 0.25f, r = -0.5f;
    ag.processSample(0.5f, -0.5f, l, r, 2, false);
    CHECK(l == 0.25f);
    CHECK(r == -0.5f);
    CHECK(ag.getGain() == 1.0f);
    CHECK_FALSE(ag.isActive());
}

TEST_CASE("ModuleAutoGain: attenuates boosts and restores cuts symmetrically") {
    j37dsp::ModuleAutoGain agBoost;
    agBoost.prepare(48000.0);
    j37dsp::ModuleAutoGain agCut;
    agCut.prepare(48000.0);

    for (int i = 0; i < 144000; ++i) {
        float l1 = 0.5f, r1 = 0.5f;
        agBoost.processSample(0.25f, 0.25f, l1, r1, 2, true);
        float l2 = 0.125f, r2 = 0.125f;
        agCut.processSample(0.25f, 0.25f, l2, r2, 2, true);
    }

    CHECK(agBoost.getGainDb() == Catch::Approx(-6.0206f).margin(0.15f));
    CHECK(agCut.getGainDb() == Catch::Approx(6.0206f).margin(0.15f));
}

TEST_CASE("ModuleAutoGain: clamps extreme corrections to +-18 dB") {
    j37dsp::ModuleAutoGain agBoost;
    agBoost.prepare(48000.0);
    j37dsp::ModuleAutoGain agCut;
    agCut.prepare(48000.0);

    for (int i = 0; i < 192000; ++i) {
        float l1 = 4.0f, r1 = 4.0f;
        agBoost.processSample(0.05f, 0.05f, l1, r1, 2, true);
        float l2 = 0.005f, r2 = 0.005f;
        agCut.processSample(0.5f, 0.5f, l2, r2, 2, true);
    }

    CHECK(agBoost.getGainDb() == Catch::Approx(-j37dsp::ModuleAutoGain::maxCorrectionDb).margin(0.15f));
    CHECK(agCut.getGainDb() == Catch::Approx(j37dsp::ModuleAutoGain::maxCorrectionDb).margin(0.15f));
}

TEST_CASE("ModuleAutoGain: silence and non-finite inputs hold converged gain") {
    j37dsp::ModuleAutoGain ag;
    ag.prepare(48000.0);
    for (int i = 0; i < 96000; ++i) {
        float l = 0.125f, r = 0.125f;
        ag.processSample(0.25f, 0.25f, l, r, 2, true);
    }
    const float held = ag.getGain();
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();

    for (int i = 0; i < 24000; ++i) {
        float l = 0.0f, r = 0.0f;
        ag.processSample(0.0f, 0.0f, l, r, 2, true);
    }
    CHECK(ag.getGain() == Catch::Approx(held).margin(1.0e-4f));

    for (int i = 0; i < 1024; ++i) {
        float l = nan, r = inf;
        ag.processSample(nan, inf, l, r, 2, true);
    }
    CHECK(std::isfinite(ag.getGain()));
    CHECK(ag.getGain() == Catch::Approx(held).margin(1.0e-4f));
}

TEST_CASE("ModuleAutoGain: disabling ramps smoothly back to exact unity") {
    j37dsp::ModuleAutoGain ag;
    ag.prepare(48000.0);
    for (int i = 0; i < 96000; ++i) {
        float l = 0.125f, r = 0.125f;
        ag.processSample(0.25f, 0.25f, l, r, 2, true);
    }
    const float peak = ag.getGain();
    float l = 0.25f, r = 0.25f;
    ag.processSample(0.25f, 0.25f, l, r, 2, false);
    CHECK(ag.getGain() < peak);
    CHECK(ag.getGain() > 1.0f);

    for (int i = 0; i < 96000; ++i) {
        float a = 0.25f, b = 0.25f;
        ag.processSample(0.25f, 0.25f, a, b, 2, false);
    }
    CHECK_FALSE(ag.isActive());
    CHECK(ag.getGain() == 1.0f);
}

TEST_CASE("ModuleAutoGain: unlinked stereo diverges from linked on asymmetric L/R") {
    j37dsp::ModuleAutoGain agLinked;
    j37dsp::ModuleAutoGain agUnlinked;
    agLinked.prepare(48000.0);
    agUnlinked.prepare(48000.0);

    float lLink = 0.0f, rLink = 0.0f;
    float lUnlink = 0.0f, rUnlink = 0.0f;
    for (int i = 0; i < 96000; ++i) {
        const float inL = 0.10f;
        const float inR = 0.50f;
        lLink = 0.20f; // +6 dB on L
        rLink = 0.25f; // -6 dB on R
        agLinked.processSample(inL, inR, lLink, rLink, 2, true, 1.0f);

        lUnlink = 0.20f;
        rUnlink = 0.25f;
        agUnlinked.processSample(inL, inR, lUnlink, rUnlink, 2, true, 0.0f);
    }

    CHECK(std::abs(lLink - lUnlink) > 0.05f);
    CHECK(std::abs(rLink - rUnlink) > 0.05f);
    CHECK(lUnlink == Catch::Approx(0.10f).margin(0.01f));
    CHECK(rUnlink == Catch::Approx(0.50f).margin(0.01f));
}

TEST_CASE("ModuleStereoLink: bit-exact passthrough at 100%, mono, and zero delta") {
    j37dsp::ModuleStereoLink sl;
    sl.prepare(48000.0);

    float l = 0.1234567f, r = -0.7654321f;
    sl.processSample(0.05f, 0.40f, l, r, 2, 1.0f);
    CHECK(l == 0.1234567f);
    CHECK(r == -0.7654321f);

    sl.processSample(0.05f, 0.40f, l, r, 1, 0.0f);
    CHECK(l == 0.1234567f);
    CHECK(r == -0.7654321f);

    // Zero wet delta stays bit-exact even when unlinked.
    float preL = 0.1f, preR = 0.8f;
    l = preL;
    r = preR;
    sl.processSample(preL, preR, l, r, 2, 0.0f);
    CHECK(l == preL);
    CHECK(r == preR);
}

TEST_CASE("ModuleStereoLink: unlinked stereo produces measurable L/R difference and guards non-finite") {
    j37dsp::ModuleStereoLink sl;
    sl.prepare(48000.0);

    double maxDiff = 0.0;
    for (int i = 0; i < 4096; ++i) {
        const float ph = 6.2831853f * 440.0f * static_cast<float>(i) / 48000.0f;
        const float preL = 0.08f * std::sin(ph);
        const float preR = 0.65f * std::sin(ph);
        float outL = preL * 1.4f;
        float outR = preR * 1.4f;
        sl.processSample(preL, preR, outL, outR, 2, 0.0f);
        maxDiff = std::max(maxDiff, static_cast<double>(std::abs(outR - preR * 1.4f)));
        REQUIRE(std::isfinite(outL));
        REQUIRE(std::isfinite(outR));
    }
    CHECK(maxDiff > 1.0e-3);

    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    float outL = nan, outR = inf;
    sl.processSample(nan, inf, outL, outR, 2, 0.0f);
    CHECK(std::isfinite(outL));
    CHECK(std::isfinite(outR));
}
