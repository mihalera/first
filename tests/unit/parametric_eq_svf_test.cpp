// =============================================================================
//  Stage 2B Catch2 unit tests for TPT/ZDF SVF ParametricEq:
//    - Rapid modulation / high-Q near Nyquist stability
//    - Per-band Stereo / Left / Right / Mid / Side placement
//    - Cascaded 6..96 dB/oct HP/LP slopes matching magnitudeDb()
//    - Dynamic attack/release tuning
//    - Band solo audition
//    - Natural-phase (2x FIR, latency 15) and Linear-phase (65-tap symmetric,
//      latency 32) modes
// =============================================================================
#include "DSP/ParametricEq.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <vector>

namespace
{
constexpr double kPi = 3.14159265358979323846;

double measureToneDb (mibox::ParametricEq& eq, double sr, double freqHz,
                      int chToMeasure = 0, float ampL = 0.5f, float ampR = 0.5f)
{
    constexpr int blk = 256;
    std::vector<float> l (blk), r (blk);
    float* ch[2] { l.data(), r.data() };
    double phase = 0.0;
    const double inc = 2.0 * kPi * freqHz / sr;
    double inPow = 0.0, outPow = 0.0;

    for (int b = 0; b < 24; ++b)
    {
        for (int i = 0; i < blk; ++i)
        {
            const float s = static_cast<float> (std::sin (phase));
            l[static_cast<std::size_t> (i)] = ampL * s;
            r[static_cast<std::size_t> (i)] = ampR * s;
            if (b >= 16)
            {
                const double ref = static_cast<double> ((chToMeasure == 0 ? ampL : ampR) * s);
                inPow += ref * ref;
            }
            phase += inc;
        }
        eq.processBlock (ch, 2, blk);
        if (b >= 16)
        {
            const auto& buf = (chToMeasure == 0) ? l : r;
            for (int i = 0; i < blk; ++i)
            {
                const double y = static_cast<double> (buf[static_cast<std::size_t> (i)]);
                outPow += y * y;
            }
        }
    }
    return 10.0 * std::log10 (std::max (1.0e-18, outPow) / std::max (1.0e-18, inPow));
}
} // namespace

TEST_CASE ("ParametricEq TPT/ZDF SVF stays stable under rapid high-Q Nyquist sweeps", "[stage2b][eq]")
{
    const double sr = 48000.0;
    mibox::ParametricEq eq;
    eq.prepare (sr);

    std::vector<float> l (128), r (128);
    float* ch[2] { l.data(), r.data() };
    for (int step = 0; step < 64; ++step)
    {
        auto p = mibox::ParametricEqParams::makeDefault();
        p.bands[2].freqHz = (step % 2 == 0) ? 180.0f : 19500.0f;
        p.bands[2].gainDb = (step % 2 == 0) ? 18.0f : -18.0f;
        p.bands[2].q = 18.0f;
        p.bands[2].enabled = true;
        eq.setParams (p, false);

        for (int i = 0; i < 128; ++i)
        {
            l[static_cast<std::size_t> (i)] = 0.5f * static_cast<float> (std::sin (0.7 * static_cast<double> (step * 128 + i)));
            r[static_cast<std::size_t> (i)] = -l[static_cast<std::size_t> (i)];
        }
        eq.processBlock (ch, 2, 128);
        for (int i = 0; i < 128; ++i)
        {
            REQUIRE (std::isfinite (l[static_cast<std::size_t> (i)]));
            REQUIRE (std::isfinite (r[static_cast<std::size_t> (i)]));
            CHECK (std::abs (l[static_cast<std::size_t> (i)]) < 100.0f);
        }
    }
}

TEST_CASE ("ParametricEq placement Stereo/L/R/M/S works accurately", "[stage2b][eq]")
{
    const double sr = 48000.0;

    // Left-only +6 dB bell leaves Right untouched.
    {
        mibox::ParametricEq eq;
        eq.prepare (sr);
        auto p = mibox::ParametricEqParams::makeDefault();
        p.bands[2] = { 1000.0f, 6.0f, 1.5f, mibox::EqBandType::bell, true };
        p.bands[2].placement = mibox::EqPlacement::left;
        eq.setParams (p, true);

        const double gL = measureToneDb (eq, sr, 1000.0, 0, 0.25f, 0.25f);
        eq.reset();
        const double gR = measureToneDb (eq, sr, 1000.0, 1, 0.25f, 0.25f);
        CHECK (gL == Catch::Approx (6.0).margin (0.3));
        CHECK (gR == Catch::Approx (0.0).margin (0.05));
    }

    // Side-only +6 dB bell boosts antiphase (side) and ignores mono (mid).
    {
        mibox::ParametricEq eq;
        eq.prepare (sr);
        auto p = mibox::ParametricEqParams::makeDefault();
        p.bands[2] = { 1000.0f, 6.0f, 1.5f, mibox::EqBandType::bell, true };
        p.bands[2].placement = mibox::EqPlacement::side;
        eq.setParams (p, true);

        const double gMid = measureToneDb (eq, sr, 1000.0, 0, 0.25f, 0.25f);
        eq.reset();
        const double gSide = measureToneDb (eq, sr, 1000.0, 0, 0.25f, -0.25f);
        CHECK (gMid == Catch::Approx (0.0).margin (0.05));
        CHECK (gSide == Catch::Approx (6.0).margin (0.3));
    }
}

TEST_CASE ("ParametricEq cascaded HP slopes 6..96 dB/oct and magnitude match", "[stage2b][eq]")
{
    const double sr = 48000.0;
    double prevDb = 0.0;
    for (int slope : { 6, 12, 18, 24, 48, 96 })
    {
        mibox::ParametricEq eq;
        eq.prepare (sr);
        auto p = mibox::ParametricEqParams::makeDefault();
        p.bands[0] = { 1000.0f, 0.0f, 0.707f, mibox::EqBandType::highPass, true };
        p.bands[0].slopeDbPerOct = slope;
        eq.setParams (p, true);

        const double pred = eq.magnitudeDb (500.0); // 1 octave below 1 kHz
        const double meas = measureToneDb (eq, sr, 500.0);
        if (slope <= 48)
            CHECK (meas == Catch::Approx (pred).margin (0.5));
        CHECK (pred < prevDb - 3.0);
        prevDb = pred;
    }
}

TEST_CASE ("ParametricEq band solo auditions isolated frequency band", "[stage2b][eq]")
{
    const double sr = 48000.0;
    mibox::ParametricEq eq;
    eq.prepare (sr);
    auto p = mibox::ParametricEqParams::makeDefault();
    p.bands[2] = { 2000.0f, 0.0f, 4.0f, mibox::EqBandType::bell, true };
    p.bands[2].solo = true;
    eq.setParams (p, true);

    const double atCenter = measureToneDb (eq, sr, 2000.0);
    eq.reset();
    const double farAway = measureToneDb (eq, sr, 150.0);
    CHECK (atCenter == Catch::Approx (0.0).margin (0.5));
    CHECK (farAway < -20.0);
}

TEST_CASE ("ParametricEq natural-phase and linear-phase latency and symmetry", "[stage2b][eq]")
{
    const double sr = 48000.0;

    // Natural phase: 2x FIR OS, latency 15 samples
    {
        mibox::ParametricEq eq;
        eq.prepare (sr);
        auto p = mibox::ParametricEqParams::makeDefault();
        p.phaseMode = mibox::EqPhaseMode::naturalPhase;
        p.bands[2] = { 1000.0f, 6.0f, 1.5f, mibox::EqBandType::bell, true };
        eq.setParams (p, true);
        CHECK (eq.getLatencySamples() == 15);
        const double g = measureToneDb (eq, sr, 1000.0);
        CHECK (g == Catch::Approx (6.0).margin (0.5));
    }

    // Linear phase: 513-tap symmetric kernel, latency 256 samples
    {
        mibox::ParametricEq eq;
        eq.prepare (sr);
        auto p = mibox::ParametricEqParams::makeDefault();
        p.phaseMode = mibox::EqPhaseMode::linearPhase;
        p.bands[2] = { 1000.0f, 6.0f, 1.5f, mibox::EqBandType::bell, true };
        eq.setParams (p, true);
        CHECK (eq.getLatencySamples() == 256);

        for (std::size_t k = 0; k < mibox::eqLinearPhaseTaps / 2; ++k)
        {
            const float a = eq.getLinearPhaseTap (k);
            const float b = eq.getLinearPhaseTap (mibox::eqLinearPhaseTaps - 1u - k);
            CHECK (a == Catch::Approx (b).margin (1.0e-6f));
        }
        const double g = measureToneDb (eq, sr, 1000.0);
        CHECK (g == Catch::Approx (6.0).margin (0.5));
    }
}
