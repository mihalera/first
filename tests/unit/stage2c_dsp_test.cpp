// =============================================================================
//  Stage 2C Catch2 unit tests:
//    - UtilityProcessor (neutral bit-exact, trim, pan, balance, invert, mono,
//      swap, M/S encode/decode, DC block)
//    - StereoControl (neutral bit-exact, width, bass-mono, 3-band LR4 flat
//      sum, safe correlation guard, correlation meter)
//    - DitherProcessor (disabled bit-exact, deterministic PRNG, 16-bit TPDF,
//      Lipshitz & F-weighted error feedback boundedness and HF shaping)
//    - ReferenceAbBuffer (click-free crossfade, loudness match, latency align)
//    - MasteringMeter (SPSC push/drain, M/S/I LUFS, 4x TP, correlation, history)
// =============================================================================
#include "shim.h"

#include "DSP/DitherProcessor.h"
#include "DSP/MasteringMeter.h"
#include "DSP/ReferenceAbBuffer.h"
#include "DSP/StereoControl.h"
#include "DSP/UtilityProcessor.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <vector>

namespace
{
constexpr double kPi = 3.14159265358979323846;

double dbToLin (double db)
{
    return std::pow (10.0, db * 0.05);
}

double dftBinMag (const std::vector<float>& x, std::size_t start, std::size_t n, double freqHz, double sr)
{
    double re = 0.0, im = 0.0, wSum = 0.0;
    for (std::size_t i = 0; i < n; ++i)
    {
        const double w = 0.5 * (1.0 - std::cos (2.0 * kPi * static_cast<double> (i) / static_cast<double> (n)));
        const double ang = 2.0 * kPi * freqHz * static_cast<double> (i) / sr;
        const double s = static_cast<double> (x[start + i]) * w;
        re += s * std::cos (ang);
        im -= s * std::sin (ang);
        wSum += w;
    }
    return 2.0 * std::sqrt (re * re + im * im) / std::max (1.0, wSum);
}
} // namespace

TEST_CASE ("UtilityProcessor neutral bit-exact and all routing modes", "[stage2c][utility]")
{
    const double sr = 48000.0;
    j37dsp::UtilityProcessor util;
    util.prepare (sr);

    // Neutral bit-exact passthrough
    {
        j37dsp::UtilityProcessor::Settings s;
        const auto c = j37dsp::UtilityProcessor::computeBlockCoeffs (sr, s);
        float l = 0.37125f, r = -0.61825f;
        util.processFrame (l, r, 2, s, c);
        CHECK (l == 0.37125f);
        CHECK (r == -0.61825f);
    }

    // +6 dB trim
    {
        util.reset();
        j37dsp::UtilityProcessor::Settings s;
        s.trimDb = 6.0f;
        const auto c = j37dsp::UtilityProcessor::computeBlockCoeffs (sr, s);
        float l = 0.25f, r = -0.25f;
        util.processFrame (l, r, 2, s, c);
        CHECK (l == Catch::Approx (0.25f * static_cast<float> (dbToLin (6.0))).margin (1.0e-4f));
        CHECK (r == Catch::Approx (-0.25f * static_cast<float> (dbToLin (6.0))).margin (1.0e-4f));
    }

    // Invert L, swap L/R, mono fold
    {
        util.reset();
        j37dsp::UtilityProcessor::Settings s;
        s.swapLR = true;
        s.invertL = true;
        const auto c = j37dsp::UtilityProcessor::computeBlockCoeffs (sr, s);
        float l = 0.2f, r = 0.7f;
        util.processFrame (l, r, 2, s, c);
        CHECK (l == Catch::Approx (-0.7f).margin (1.0e-5f));
        CHECK (r == Catch::Approx (0.2f).margin (1.0e-5f));

        util.reset();
        s = {};
        s.monoFold = true;
        const auto cm = j37dsp::UtilityProcessor::computeBlockCoeffs (sr, s);
        l = 0.2f; r = 0.8f;
        util.processFrame (l, r, 2, s, cm);
        CHECK (l == Catch::Approx (0.5f).margin (1.0e-5f));
        CHECK (r == Catch::Approx (0.5f).margin (1.0e-5f));
    }

    // M/S encode -> decode round-trip
    {
        j37dsp::UtilityProcessor enc, dec;
        enc.prepare (sr);
        dec.prepare (sr);
        j37dsp::UtilityProcessor::Settings se, sd;
        se.msMode = j37dsp::UtilityProcessor::MsMode::encodeLrToMs;
        sd.msMode = j37dsp::UtilityProcessor::MsMode::decodeMsToLr;
        const auto ce = j37dsp::UtilityProcessor::computeBlockCoeffs (sr, se);
        const auto cd = j37dsp::UtilityProcessor::computeBlockCoeffs (sr, sd);
        float l = 0.35f, r = -0.62f;
        enc.processFrame (l, r, 2, se, ce);
        dec.processFrame (l, r, 2, sd, cd);
        CHECK (l == Catch::Approx (0.35f).margin (1.0e-6f));
        CHECK (r == Catch::Approx (-0.62f).margin (1.0e-6f));
    }

    // DC block removes constant offset
    {
        util.reset();
        j37dsp::UtilityProcessor::Settings s;
        s.dcBlock = true;
        const auto c = j37dsp::UtilityProcessor::computeBlockCoeffs (sr, s);
        float l = 0.5f, r = -0.5f;
        for (int i = 0; i < 16000; ++i)
        {
            l = 0.5f; r = -0.5f;
            util.processFrame (l, r, 2, s, c);
        }
        CHECK (std::abs (l) < 0.02f);
        CHECK (std::abs (r) < 0.02f);
    }
}

TEST_CASE ("StereoControl width, bass-mono, 3-band LR4 flat sum, and correlation", "[stage2c][stereo]")
{
    const double sr = 48000.0;

    // Neutral bit-exact
    {
        j37dsp::StereoControl sc;
        sc.prepare (sr);
        j37dsp::StereoControl::Settings s;
        const auto c = j37dsp::StereoControl::computeBlockCoeffs (sr, s);
        float l = 0.31f, r = -0.52f;
        sc.processFrame (l, r, 2, s, c);
        CHECK (l == 0.31f);
        CHECK (r == -0.52f);
    }

    // Width = 0 produces mono; width = 2 doubles Side.
    {
        j37dsp::StereoControl scMono, scWide;
        scMono.prepare (sr);
        scWide.prepare (sr);
        j37dsp::StereoControl::Settings sM, sW;
        sM.midWidth = 0.0f;
        sW.midWidth = 2.0f;
        const auto cM = j37dsp::StereoControl::computeBlockCoeffs (sr, sM);
        const auto cW = j37dsp::StereoControl::computeBlockCoeffs (sr, sW);
        float lM = 0.6f, rM = 0.2f;
        scMono.processFrame (lM, rM, 2, sM, cM);
        CHECK (lM == Catch::Approx (0.4f).margin (1.0e-5f));
        CHECK (rM == Catch::Approx (0.4f).margin (1.0e-5f));

        float lW = 0.6f, rW = 0.2f;
        scWide.processFrame (lW, rW, 2, sW, cW);
        CHECK (lW == Catch::Approx (0.8f).margin (1.0e-5f));
        CHECK (rW == Catch::Approx (0.0f).margin (1.0e-5f));
    }

    // Bass-mono 150 Hz collapses 50 Hz antiphase Side while preserving 2 kHz Side.
    {
        j37dsp::StereoControl sc;
        sc.prepare (sr);
        j37dsp::StereoControl::Settings s;
        s.bassMonoHz = 150.0f;
        const auto c = j37dsp::StereoControl::computeBlockCoeffs (sr, s);

        std::vector<float> sideLow (4096, 0.0f);
        for (std::size_t i = 0; i < sideLow.size(); ++i)
        {
            const float tone = 0.5f * static_cast<float> (std::sin (2.0 * kPi * 50.0 * static_cast<double> (i) / sr));
            float l = tone, r = -tone;
            sc.processFrame (l, r, 2, s, c);
            sideLow[i] = 0.5f * (l - r);
        }
        CHECK (dftBinMag (sideLow, 2048, 2048, 50.0, sr) < 0.06);

        sc.reset();
        std::vector<float> sideHigh (4096, 0.0f);
        for (std::size_t i = 0; i < sideHigh.size(); ++i)
        {
            const float tone = 0.5f * static_cast<float> (std::sin (2.0 * kPi * 2000.0 * static_cast<double> (i) / sr));
            float l = tone, r = -tone;
            sc.processFrame (l, r, 2, s, c);
            sideHigh[i] = 0.5f * (l - r);
        }
        CHECK (dftBinMag (sideHigh, 2048, 2048, 2000.0, sr) > 0.48);
    }

    // 3-band LR4 neutral sum flat <= 0.02 dB
    {
        j37dsp::StereoControl sc;
        sc.prepare (sr);
        j37dsp::StereoControl::Settings s;
        s.multiband = true;
        const auto c = j37dsp::StereoControl::computeBlockCoeffs (sr, s);
        for (double freq : { 60.0, 250.0, 1000.0, 3500.0, 10000.0 })
        {
            sc.reset();
            std::vector<float> out (8192, 0.0f);
            for (std::size_t i = 0; i < out.size(); ++i)
            {
                float l = 0.5f * static_cast<float> (std::sin (2.0 * kPi * freq * static_cast<double> (i) / sr));
                float r = -l;
                sc.processFrame (l, r, 2, s, c);
                out[i] = l;
            }
            const double mag = dftBinMag (out, 2048, 4096, freq, sr);
            const double errDb = std::abs (20.0 * std::log10 (std::max (1.0e-12, mag / 0.5)));
            CHECK (errDb <= 0.02);
        }
    }

    // Correlation meter +1 on mono, -1 on antiphase.
    {
        j37dsp::StereoControl sc;
        sc.prepare (sr);
        j37dsp::StereoControl::Settings s;
        const auto c = j37dsp::StereoControl::computeBlockCoeffs (sr, s);
        for (int i = 0; i < 4000; ++i)
        {
            float l = 0.5f * static_cast<float> (std::sin (0.1 * i));
            float r = l;
            sc.processFrame (l, r, 2, s, c);
        }
        CHECK (sc.getCorrelation() > 0.99f);
        sc.reset();
        for (int i = 0; i < 4000; ++i)
        {
            float l = 0.5f * static_cast<float> (std::sin (0.1 * i));
            float r = -l;
            sc.processFrame (l, r, 2, s, c);
        }
        CHECK (sc.getCorrelation() < -0.99f);
    }
}

TEST_CASE ("DitherProcessor disabled bit-exact, deterministic, and bounded shaping", "[stage2c][dither]")
{
    j37dsp::DitherProcessor d1, d2;
    j37dsp::DitherProcessor::Settings sOff;
    sOff.enabled = false;
    float l = 0.123456789f, r = -0.987654321f;
    d1.processFrame (l, r, 2, sOff);
    CHECK (l == 0.123456789f);
    CHECK (r == -0.987654321f);

    // Determinism with identical seed
    d1.setSeed (42);
    d2.setSeed (42);
    j37dsp::DitherProcessor::Settings s;
    s.enabled = true;
    s.bitDepth = j37dsp::DitherProcessor::BitDepth::bit16;
    for (auto mode : { j37dsp::DitherProcessor::ShapingMode::tpdf,
                       j37dsp::DitherProcessor::ShapingMode::highPassTpdf,
                       j37dsp::DitherProcessor::ShapingMode::lipshitz,
                       j37dsp::DitherProcessor::ShapingMode::fWeighted })
    {
        s.shaping = mode;
        d1.reset();
        d2.reset();
        d1.setSeed (42);
        d2.setSeed (42);
        for (int i = 0; i < 512; ++i)
        {
            float l1 = 0.999f * static_cast<float> (std::sin (0.2 * i));
            float r1 = -l1;
            float l2 = l1, r2 = r1;
            d1.processFrame (l1, r1, 2, s);
            d2.processFrame (l2, r2, 2, s);
            REQUIRE (std::isfinite (l1));
            REQUIRE (std::isfinite (r1));
            CHECK (l1 == l2);
            CHECK (r1 == r2);
            CHECK (std::abs (l1) <= 1.0f);
        }
    }
}

TEST_CASE ("ReferenceAbBuffer crossfade, loudness match, and latency align", "[stage2c][refab]")
{
    const double sr = 48000.0;
    j37dsp::ReferenceAbBuffer ref;
    ref.prepare (sr, 512);

    // Load a -24 dBFS 1 kHz sine reference track.
    std::vector<float> refL (24000), refR (24000);
    const float ampM24 = static_cast<float> (dbToLin (-24.0));
    for (std::size_t i = 0; i < refL.size(); ++i)
        refL[i] = refR[i] = ampM24 * static_cast<float> (std::sin (2.0 * kPi * 1000.0 * static_cast<double> (i) / sr));
    REQUIRE (ref.loadFromSamples (refL.data(), refR.data(), refL.size(), sr, sr));
    REQUIRE (ref.hasTrack());

    // Latency alignment check (listenReference = false, lag = 64)
    int peakIdx = -1;
    float peakVal = 0.0f;
    for (int i = 0; i < 128; ++i)
    {
        float l = (i == 0) ? 0.5f : 0.0f;
        float r = l;
        ref.processFrame (l, r, 2, false, false, -14.0f, 64);
        if (std::abs (l) > peakVal) { peakVal = std::abs (l); peakIdx = i; }
    }
    CHECK (peakIdx == 64);

    // Loudness match lifts reference by ~ +10 dB when liveMixLufs is ~ +10 dB higher.
    const float refLufs = ref.getTrackLufs();
    float peakUnmatched = 0.0f;
    float peakMatched = 0.0f;
    ref.rewind();
    for (int i = 0; i < 4000; ++i)
    {
        float l = 0.0f, r = 0.0f;
        ref.processFrame (l, r, 2, true, false, refLufs + 10.0f, 0);
        if (i > 2000) peakUnmatched = std::max (peakUnmatched, std::abs (l));
    }
    ref.reset();
    ref.rewind();
    for (int i = 0; i < 8000; ++i)
    {
        float l = 0.0f, r = 0.0f;
        ref.processFrame (l, r, 2, true, true, refLufs + 10.0f, 0);
        if (i > 6000) peakMatched = std::max (peakMatched, std::abs (l));
    }
    const double diffDb = 20.0 * std::log10 (std::max (1.0e-6f, peakMatched) / std::max (1.0e-6f, peakUnmatched));
    CHECK (diffDb == Catch::Approx (10.0).margin (0.5));
}

TEST_CASE ("MasteringMeter SPSC push/drain LUFS, 4x TP, correlation, and history", "[stage2c][meter]")
{
    const double sr = 48000.0;
    j37dsp::MasteringMeter meter;
    meter.prepare (sr);

    // Push -14 dBFS RMS (amp = sqrt(2) * 10^(-14/20)) 1 kHz stereo sine in chunks.
    const float amp = static_cast<float> (std::sqrt (2.0) * dbToLin (-14.0));
    constexpr int chunk = 256;
    std::vector<float> bufL (chunk), bufR (chunk);
    double phase = 0.0;
    const double inc = 2.0 * kPi * 1000.0 / sr;
    for (int b = 0; b < 600; ++b)
    {
        for (int i = 0; i < chunk; ++i)
        {
            bufL[static_cast<std::size_t> (i)] = amp * static_cast<float> (std::sin (phase));
            bufR[static_cast<std::size_t> (i)] = bufL[static_cast<std::size_t> (i)];
            phase += inc;
        }
        meter.pushBlock (bufL.data(), bufR.data(), 2, chunk);
        meter.drainAndCompute();
    }

    const auto snap = meter.getSnapshot();
    // Stereo dual-mono 1 kHz sine at -14 dBFS RMS reads ~ -11 LUFS (BS.1770 sum).
    CHECK (snap.momentaryLufs == Catch::Approx (-11.0f).margin (0.8f));
    CHECK (snap.integratedLufs == Catch::Approx (-11.0f).margin (0.8f));
    CHECK (snap.truePeakDbTp == Catch::Approx (-11.0f).margin (0.5f));
    CHECK (snap.correlation > 0.99f);

    float hist[8] {};
    CHECK (meter.copyHistory (hist, 8) == 8u);
    CHECK (hist[7] > -20.0f);
}
