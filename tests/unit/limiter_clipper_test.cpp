// =============================================================================
//  Unit tests for LimiterProcessor and ClipperProcessor (Soft & Hard modes).
// =============================================================================
#include "DSP/ClipperProcessor.h"
#include "DSP/LimiterProcessor.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <limits>
#include <vector>

namespace
{
constexpr double kPi = 3.14159265358979323846;

double dbToLin (double db)
{
    return std::pow (10.0, db * 0.05);
}

float runLimiterPeak (double sr, j37dsp::LimiterProcessor::Settings s,
                      const std::vector<float>& in, j37dsp::LimiterProcessor* outLim = nullptr)
{
    j37dsp::LimiterProcessor lim;
    lim.prepare (sr);
    const auto coeffs = j37dsp::LimiterProcessor::computeBlockCoeffs (sr, s);
    float peak = 0.0f;
    for (float x : in)
    {
        float l = x;
        float r = x;
        lim.processFrame (l, r, 2, s, 1.0f, coeffs);
        REQUIRE (std::isfinite (l));
        REQUIRE (std::isfinite (r));
        peak = std::max (peak, std::max (std::abs (l), std::abs (r)));
    }
    if (outLim != nullptr)
        *outLim = lim;
    return peak;
}
} // namespace

TEST_CASE ("LimiterProcessor: brickwall ceiling holds across sample rates")
{
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        j37dsp::LimiterProcessor::Settings s;
        s.inputGainDb = 12.0f;
        s.ceilingDb = -1.0f;
        s.releaseMs = 60.0f;
        s.lookaheadMs = 1.5f;
        s.mode = j37dsp::LimiterProcessor::Mode::transparent;

        std::vector<float> signal (static_cast<std::size_t> (sr * 0.05));
        for (std::size_t i = 0; i < signal.size(); ++i)
            signal[i] = 0.6f * static_cast<float> (std::sin (2.0 * kPi * 1000.0 * static_cast<double> (i) / sr));
        signal[signal.size() / 2] = 2.0f; // sharp impulse transient

        j37dsp::LimiterProcessor lim;
        const float peak = runLimiterPeak (sr, s, signal, &lim);
        const float ceilLin = static_cast<float> (dbToLin (s.ceilingDb));
        CHECK (peak <= ceilLin + 1.0e-5f);
        CHECK (lim.getLastGainReductionDb() > 0.5f);
    }
}

TEST_CASE ("LimiterProcessor: True Peak catches Fs/4 inter-sample peaks")
{
    const double sr = 48000.0;
    // Fs/4 sine at +45 deg: sample peak = 0.90 * 0.7071 = 0.6364 (-3.93 dBFS),
    // true inter-sample peak = 0.90 (-0.92 dBFS). Against a -3.0 dB ceiling
    // (0.7079), Transparent leaves samples alone while True Peak catches the ISP.
    std::vector<float> isp (2048);
    for (std::size_t i = 0; i < isp.size(); ++i)
        isp[i] = 0.90f * static_cast<float> (std::sin (kPi * 0.5 * static_cast<double> (i) + kPi * 0.25));

    j37dsp::LimiterProcessor::Settings sTrans;
    sTrans.ceilingDb = -3.0f;
    sTrans.mode = j37dsp::LimiterProcessor::Mode::transparent;

    j37dsp::LimiterProcessor::Settings sTrue = sTrans;
    sTrue.mode = j37dsp::LimiterProcessor::Mode::truePeak;

    const float pTrans = runLimiterPeak (sr, sTrans, isp);
    const float pTrue = runLimiterPeak (sr, sTrue, isp);
    CHECK (pTrue < pTrans);
    CHECK (pTrue <= static_cast<float> (dbToLin (-3.1)) + 1.0e-4f);
}

TEST_CASE ("LimiterProcessor: transparent below ceiling, phase-aligned dry/wet, NaN-safe")
{
    const double sr = 48000.0;
    j37dsp::LimiterProcessor::Settings s;
    s.inputGainDb = 0.0f;
    s.ceilingDb = -0.3f;
    s.lookaheadMs = 0.0f;

    j37dsp::LimiterProcessor lim;
    lim.prepare (sr);
    const auto coeffs = j37dsp::LimiterProcessor::computeBlockCoeffs (sr, s);

    float l = 0.25f, r = -0.18f;
    lim.processFrame (l, r, 2, s, 1.0f, coeffs);
    CHECK (l == Catch::Approx (0.25f).margin (1.0e-6f));
    CHECK (r == Catch::Approx (-0.18f).margin (1.0e-6f));
    CHECK (lim.getLastGainReductionDb() == 0.0f);

    // Non-finite input sanitized to zero
    l = std::numeric_limits<float>::quiet_NaN();
    r = std::numeric_limits<float>::infinity();
    lim.processFrame (l, r, 2, s, 1.0f, coeffs);
    CHECK (std::isfinite (l));
    CHECK (std::isfinite (r));

    // Zero mix leaves input untouched
    l = 0.9f;
    r = -0.9f;
    lim.processFrame (l, r, 2, s, 0.0f, coeffs);
    CHECK (l == 0.9f);
    CHECK (r == -0.9f);
}

TEST_CASE ("ClipperProcessor: Hard Mode bit-exact below ceiling and flat above")
{
    const float ceilLin = 0.5f;
    CHECK (j37dsp::ClipperProcessor::shapeSample (0.25f, ceilLin, false, 0.5f, j37dsp::ClipperProcessor::SoftCurve::tanhCurve) == 0.25f);
    CHECK (j37dsp::ClipperProcessor::shapeSample (-0.49f, ceilLin, false, 0.5f, j37dsp::ClipperProcessor::SoftCurve::tanhCurve) == -0.49f);
    CHECK (j37dsp::ClipperProcessor::shapeSample (1.2f, ceilLin, false, 0.5f, j37dsp::ClipperProcessor::SoftCurve::tanhCurve) == ceilLin);
    CHECK (j37dsp::ClipperProcessor::shapeSample (-1.2f, ceilLin, false, 0.5f, j37dsp::ClipperProcessor::SoftCurve::tanhCurve) == -ceilLin);
}

TEST_CASE ("ClipperProcessor: all 4 Soft Mode curves are monotonic, bounded, and linear below knee")
{
    using Curve = j37dsp::ClipperProcessor::SoftCurve;
    const float ceilLin = 0.75f;
    const float knee = 0.6f;
    const float t = (1.0f - 0.85f * knee) * ceilLin;

    for (Curve curve : { Curve::tanhCurve, Curve::cubic, Curve::arctan, Curve::quintic })
    {
        float prev = -ceilLin - 1.0f;
        for (int i = -400; i <= 400; ++i)
        {
            const float x = static_cast<float> (i) * 0.01f;
            const float y = j37dsp::ClipperProcessor::shapeSample (x, ceilLin, true, knee, curve);
            REQUIRE (std::isfinite (y));
            CHECK (std::abs (y) <= ceilLin + 1.0e-6f);
            CHECK (y >= prev - 1.0e-6f);
            prev = y;

            if (std::abs (x) <= t - 1.0e-4f)
                CHECK (y == Catch::Approx (x).margin (1.0e-6f));
        }

        // Odd symmetry
        const float yp = j37dsp::ClipperProcessor::shapeSample (0.9f, ceilLin, true, knee, curve);
        const float yn = j37dsp::ClipperProcessor::shapeSample (-0.9f, ceilLin, true, knee, curve);
        CHECK (yp == Catch::Approx (-yn).margin (1.0e-6f));
    }

    // Distinct shape between Soft (tanh) and Hard at mid-knee
    const float xMid = t + 0.35f * (ceilLin - t);
    const float ySoft = j37dsp::ClipperProcessor::shapeSample (xMid, ceilLin, true, knee, Curve::tanhCurve);
    const float yHard = j37dsp::ClipperProcessor::shapeSample (xMid, ceilLin, false, knee, Curve::tanhCurve);
    CHECK (ySoft < yHard - 0.005f);

    // Output trim & NaN safety
    j37dsp::ClipperProcessor clip;
    clip.prepare (48000.0);
    j37dsp::ClipperProcessor::Settings s;
    s.driveDb = 6.0f;
    s.ceilingDb = -3.0f;
    s.softMode = true;
    s.knee01 = 0.5f;
    s.outputDb = -6.0f;
    const auto coeffs = j37dsp::ClipperProcessor::computeBlockCoeffs (48000.0, s);
    float l = 0.8f, r = -0.8f;
    clip.processFrame (l, r, 2, s, 1.0f, coeffs);
    CHECK (std::isfinite (l));
    CHECK (clip.getLastClipDb() > 0.5f);
    CHECK (std::abs (l) <= static_cast<float> (dbToLin (-3.0 - 6.0)) + 1.0e-4f);

    l = std::numeric_limits<float>::quiet_NaN();
    r = std::numeric_limits<float>::infinity();
    clip.processFrame (l, r, 2, s, 1.0f, coeffs);
    CHECK (l == 0.0f);
    CHECK (r == 0.0f);
}

TEST_CASE ("LimiterProcessor dynamically sizes lookahead buffer for 192 kHz x 8x", "[limiter]")
{
    constexpr double highRate = 192000.0 * 8.0; // 1536 kHz
    j37dsp::LimiterProcessor lim;
    lim.prepare (highRate);

    j37dsp::LimiterProcessor::Settings s;
    s.inputGainDb = 0.0f;
    s.ceilingDb = 0.0f;
    s.lookaheadMs = 5.0f;
    s.mode = j37dsp::LimiterProcessor::Mode::transparent;

    const auto coeffs = j37dsp::LimiterProcessor::computeBlockCoeffs (highRate, s);
    CHECK (lim.getBufferCapacity() > 7680u);
    CHECK (coeffs.lookaheadSamples == 7680);
    CHECK (j37dsp::LimiterProcessor::lookaheadSamplesFor (highRate, 5.0f) == 7680);

    // Feed unit impulse and verify it arrives at exact sample 7680 (zero clamping).
    int peakIdx = -1;
    float peakVal = 0.0f;
    for (int i = 0; i < 8000; ++i)
    {
        float l = (i == 0) ? 0.5f : 0.0f;
        float r = l;
        lim.processFrame (l, r, 2, s, 1.0f, coeffs);
        if (std::abs (l) > peakVal)
        {
            peakVal = std::abs (l);
            peakIdx = i;
        }
    }
    CHECK (peakIdx == 7680);
    CHECK (peakVal == Catch::Approx (0.5f).margin (1.0e-5f));
}
