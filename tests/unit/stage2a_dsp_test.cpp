// =============================================================================
//  Stage 2A Catch2 unit tests:
//    - j37math fast branchless log2/exp2/dB/tanh/atan accuracy
//    - LinearPhaseOversampler exact integer latency, DC gain, passband null
//    - LimiterProcessor 4x/8x BS.1770-4 True Peak, channel link, 6 modes,
//      gainMatch, and scrolling GR trace ring
//    - ClipperProcessor linear-phase FIR OS aliasing, MIX / CLIP DELTA integer
//      alignment, double ADAA1 singularity safety, asymmetry, bass-protect,
//      gainMatch, and scope ring
//    - StereoCompressor Linked/DualMono/MidSide, lookahead, SC HPF, 5 topologies
//    - StereoTransientShaper stereo link, lookahead, SC HPF, 2/3-band LR4 sum
//    - RiderProcessor idleGateDb, asymmetric boost/cut, returnSpeed01
// =============================================================================
#include "shim.h"

#include "DSP/ClipperProcessor.h"
#include "DSP/J37Math.h"
#include "DSP/LimiterProcessor.h"
#include "DSP/LinearPhaseOversampler.h"
#include "DSP/LoudnessMeter.h"
#include "DSP/RiderProcessor.h"
#include "DSP/StandardCompressor.h"
#include "DSP/TransientShaper.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <limits>
#include <vector>

namespace
{
constexpr double kPi = 3.14159265358979323846;

double dbToLin (double db)
{
    return std::pow (10.0, db * 0.05);
}

double linToDb (double lin)
{
    return 20.0 * std::log10 (std::max (1.0e-12, lin));
}

// Compute Hann-windowed DFT magnitude at bin k (0..N/2) in dB relative to max bin.
std::vector<double> dftMagnitudeDb (const std::vector<float>& x, std::size_t start, std::size_t n)
{
    std::vector<double> w (n);
    for (std::size_t i = 0; i < n; ++i)
        w[i] = 0.5 * (1.0 - std::cos (2.0 * kPi * static_cast<double> (i) / static_cast<double> (n)));

    std::vector<double> mags (n / 2 + 1, 0.0);
    for (std::size_t k = 0; k <= n / 2; ++k)
    {
        double re = 0.0;
        double im = 0.0;
        const double omega = 2.0 * kPi * static_cast<double> (k) / static_cast<double> (n);
        for (std::size_t i = 0; i < n; ++i)
        {
            const double s = static_cast<double> (x[start + i]) * w[i];
            re += s * std::cos (omega * static_cast<double> (i));
            im -= s * std::sin (omega * static_cast<double> (i));
        }
        mags[k] = std::sqrt (re * re + im * im);
    }
    double maxMag = 1.0e-12;
    for (double m : mags)
        maxMag = std::max (maxMag, m);
    std::vector<double> db (mags.size(), -140.0);
    for (std::size_t k = 0; k < mags.size(); ++k)
        db[k] = 20.0 * std::log10 (std::max (1.0e-12, mags[k] / maxMag));
    return db;
}

double dftBinMag (const std::vector<float>& x, std::size_t start, std::size_t n, double freqHz, double sr)
{
    double re = 0.0;
    double im = 0.0;
    double wSum = 0.0;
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

TEST_CASE ("j37math fast helpers meet accuracy and monotonicity bounds", "[stage2a][math]")
{
    for (double v : { 1.0e-6, 1.0e-4, 0.01, 0.1, 0.5, 0.7071, 1.0, 1.4142, 2.5, 10.0, 1000.0 })
    {
        const float expected = static_cast<float> (std::log2 (v));
        const float got = j37math::fastLog2 (static_cast<float> (v));
        CHECK (got == Catch::Approx (expected).margin (1.0e-4f));
    }

    for (float x = -12.0f; x <= 12.0f; x += 0.37f)
    {
        const float expected = std::exp2 (x);
        const float got = j37math::fastExp2 (x);
        const float relErr = std::abs (got - expected) / std::max (1.0e-12f, expected);
        CHECK (relErr < 1.0e-4f);
    }

    for (float db = -60.0f; db <= 24.0f; db += 3.0f)
    {
        const float lin = j37math::fastDbToGain (db);
        CHECK (j37math::fastGainToDb (lin, -100.0f) == Catch::Approx (db).margin (0.01f));
        CHECK (j37math::fastPowerToDb (lin * lin, -120.0f) == Catch::Approx (db).margin (0.01f));
    }

    float prevTanh = -2.0f;
    float prevAtan = -2.0f;
    for (int i = -400; i <= 400; ++i)
    {
        const float x = static_cast<float> (i) * 0.02f;
        const float t = j37math::fastTanh (x);
        const float a = j37math::fastAtan (x);
        CHECK (t >= prevTanh - 1.0e-6f);
        CHECK (a >= prevAtan - 1.0e-6f);
        CHECK (std::abs (t) <= 1.0f);
        CHECK (a == Catch::Approx (std::atan (x)).margin (2.0e-4f));
        prevTanh = t;
        prevAtan = a;
    }
    CHECK (j37math::fastTanh (5.0f) == 1.0f);
    CHECK (j37math::fastTanh (-5.0f) == -1.0f);
}

TEST_CASE ("LinearPhaseOversampler has exact integer latency and unity passband", "[stage2a][os]")
{
    using Factor = j37dsp::LinearPhaseOversampler::Factor;
    const std::array<Factor, 5> factors {
        Factor::x1, Factor::x2, Factor::x4, Factor::x8, Factor::x16
    };
    const std::array<int, 5> expectedLat { 0, 31, 39, 41, 42 };

    for (std::size_t idx = 0; idx < factors.size(); ++idx)
    {
        const Factor f = factors[idx];
        const int lat = j37dsp::LinearPhaseOversampler::latencySamples (f);
        REQUIRE (lat == expectedLat[idx]);

        j37dsp::LinearPhaseOversampler os;
        int peakIdx = -1;
        float peakVal = 0.0f;
        std::vector<float> imp (128, 0.0f);
        for (int i = 0; i < 128; ++i)
        {
            const float x = (i == 0) ? 1.0f : 0.0f;
            const float y = os.processSample (x, f, [] (float v) noexcept { return v; });
            imp[static_cast<std::size_t> (i)] = y;
            if (std::abs (y) > peakVal)
            {
                peakVal = std::abs (y);
                peakIdx = i;
            }
        }
        CHECK (peakIdx == lat);
        CHECK (peakVal > 0.90f);

        // Unity DC gain
        os.reset();
        float dcOut = 0.0f;
        for (int i = 0; i < 200; ++i)
            dcOut = os.processSample (1.0f, f, [] (float v) noexcept { return v; });
        CHECK (dcOut == Catch::Approx (1.0f).margin (1.0e-5f));

        // 1 kHz sine null against exact integer-delayed dry
        os.reset();
        const double sr = 48000.0;
        double maxErr = 0.0;
        std::vector<float> in (512, 0.0f);
        for (int i = 0; i < 512; ++i)
        {
            in[static_cast<std::size_t> (i)] = static_cast<float> (
                0.5 * std::sin (2.0 * kPi * 1000.0 * static_cast<double> (i) / sr));
            const float y = os.processSample (in[static_cast<std::size_t> (i)], f,
                                              [] (float v) noexcept { return v; });
            if (i >= lat + 128)
            {
                const float dryDel = in[static_cast<std::size_t> (i - lat)];
                maxErr = std::max (maxErr, static_cast<double> (std::abs (y - dryDel)));
            }
        }
        CHECK (maxErr < 1.0e-4); // < -80 dB
    }
}

TEST_CASE ("LimiterProcessor BS.1770-4 True Peak holds across 44.1-192 kHz, links, modes, and trace", "[stage2a][limiter]")
{
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        for (bool use8x : { false, true })
        {
            j37dsp::LimiterProcessor lim;
            lim.prepare (sr);
            j37dsp::LimiterProcessor::Settings s;
            s.inputGainDb = 3.0f;
            s.ceilingDb = -1.0f;
            s.lookaheadMs = 1.5f;
            s.mode = j37dsp::LimiterProcessor::Mode::truePeak;
            s.truePeak8x = use8x;
            const auto coeffs = j37dsp::LimiterProcessor::computeBlockCoeffs (sr, s);

            std::vector<float> out (2048, 0.0f);
            for (std::size_t i = 0; i < out.size(); ++i)
            {
                float l = 0.85f * static_cast<float> (
                    std::sin (kPi * 0.5 * static_cast<double> (i) + kPi * 0.25));
                float r = l;
                lim.processFrame (l, r, 2, s, 1.0f, coeffs);
                out[i] = l;
            }
            lim.finishBlockMeters();

            const std::size_t settle = static_cast<std::size_t> (coeffs.lookaheadSamples) + 64u;
            const std::size_t len = (out.size() > settle + 128u) ? (out.size() - settle - 64u) : out.size();
            const float tp4 = j37dsp::LimiterProcessor::measureTruePeak4x (out.data() + settle, len);
            const float limitLin = static_cast<float> (dbToLin (-1.0 + 0.05));
            INFO ("sr=" << sr << " use8x=" << use8x << " lag=" << coeffs.lookaheadSamples
                  << " tp4=" << tp4 << " limitLin=" << limitLin);
            CHECK (tp4 <= limitLin);
        }
    }

    // Channel link = 0 leaves quiet R untouched; link = 1 reduces R equally.
    {
        j37dsp::LimiterProcessor limUnlinked, limLinked;
        limUnlinked.prepare (48000.0);
        limLinked.prepare (48000.0);
        j37dsp::LimiterProcessor::Settings sU, sL;
        sU.ceilingDb = -6.0f;
        sU.channelLink01 = 0.0f;
        sL = sU;
        sL.channelLink01 = 1.0f;
        const auto cU = j37dsp::LimiterProcessor::computeBlockCoeffs (48000.0, sU);
        const auto cL = j37dsp::LimiterProcessor::computeBlockCoeffs (48000.0, sL);

        float maxRU = 0.0f, maxRL = 0.0f;
        for (int i = 0; i < 1024; ++i)
        {
            const float loud = 0.9f;
            const float quiet = 0.2f;
            float lU = loud, rU = quiet, lL = loud, rL = quiet;
            limUnlinked.processFrame (lU, rU, 2, sU, 1.0f, cU);
            limLinked.processFrame (lL, rL, 2, sL, 1.0f, cL);
            if (i > 400)
            {
                maxRU = std::max (maxRU, std::abs (rU));
                maxRL = std::max (maxRL, std::abs (rL));
            }
        }
        CHECK (maxRU == Catch::Approx (0.2f).margin (0.01f));
        CHECK (maxRL < 0.13f);
    }

    // All 6 modes bounded and finite; scrolling GR trace populated.
    using Mode = j37dsp::LimiterProcessor::Mode;
    for (Mode m : { Mode::transparent, Mode::punch, Mode::truePeak, Mode::modern, Mode::dynamic, Mode::safe })
    {
        j37dsp::LimiterProcessor lim;
        lim.prepare (48000.0);
        j37dsp::LimiterProcessor::Settings s;
        s.inputGainDb = 9.0f;
        s.ceilingDb = -1.0f;
        s.mode = m;
        const auto c = j37dsp::LimiterProcessor::computeBlockCoeffs (48000.0, s);
        float maxPeak = 0.0f;
        for (int i = 0; i < 512; ++i)
        {
            float l = 0.6f * static_cast<float> (std::sin (2.0 * kPi * 440.0 * static_cast<double> (i) / 48000.0));
            float r = l;
            lim.processFrame (l, r, 2, s, 1.0f, c);
            REQUIRE (std::isfinite (l));
            maxPeak = std::max (maxPeak, std::abs (l));
        }
        lim.finishBlockMeters();
        CHECK (maxPeak <= static_cast<float> (dbToLin (-1.0)) + 1.0e-4f);
        float trace[4] {};
        CHECK (lim.copyGrTrace (trace, 4) == 4u);
        CHECK (trace[3] > 0.5f);
    }

    // 1:1 gainMatch reduces output level relative to un-matched.
    {
        j37dsp::LimiterProcessor limOff, limOn;
        limOff.prepare (48000.0);
        limOn.prepare (48000.0);
        j37dsp::LimiterProcessor::Settings sOff, sOn;
        sOff.inputGainDb = 6.0f;
        sOff.ceilingDb = 0.0f;
        sOff.gainMatch = false;
        sOn = sOff;
        sOn.gainMatch = true;
        const auto cOff = j37dsp::LimiterProcessor::computeBlockCoeffs (48000.0, sOff);
        const auto cOn = j37dsp::LimiterProcessor::computeBlockCoeffs (48000.0, sOn);
        float outOff = 0.0f, outOn = 0.0f;
        for (int i = 0; i < 2048; ++i)
        {
            float l1 = 0.25f, r1 = 0.25f, l2 = 0.25f, r2 = 0.25f;
            limOff.processFrame (l1, r1, 2, sOff, 1.0f, cOff);
            limOn.processFrame (l2, r2, 2, sOn, 1.0f, cOn);
            outOff = l1;
            outOn = l2;
        }
        CHECK (outOn == Catch::Approx (0.25f).margin (0.01f));
        CHECK (outOff == Catch::Approx (0.50f).margin (0.01f));
    }
}

TEST_CASE ("ClipperProcessor OS alignment, ADAA1 stability, asymmetry, bass-protect, delta, and scope", "[stage2a][clipper]")
{
    using OS = j37dsp::ClipperProcessor::OversampleFactor;
    using Curve = j37dsp::ClipperProcessor::SoftCurve;
    const double sr = 48000.0;

    // 1. MIX / CLIP DELTA integer phase alignment below ceiling.
    for (OS osFactor : { OS::x1, OS::x4 })
    {
        j37dsp::ClipperProcessor clip;
        clip.prepare (sr);
        j37dsp::ClipperProcessor::Settings s;
        s.ceilingDb = 0.0f;
        s.softMode = false;
        s.oversample = osFactor;
        s.clipDelta = true;
        const auto c = j37dsp::ClipperProcessor::computeBlockCoeffs (sr, s);
        const int lat = j37dsp::ClipperProcessor::getLatencySamples (osFactor);

        double maxDelta = 0.0;
        for (int i = 0; i < 512; ++i)
        {
            float l = 0.4f * static_cast<float> (std::sin (2.0 * kPi * 1000.0 * static_cast<double> (i) / sr));
            float r = l;
            clip.processFrame (l, r, 2, s, 1.0f, c);
            if (i >= lat + 128)
                maxDelta = std::max (maxDelta, static_cast<double> (std::abs (l)));
        }
        if (osFactor == OS::x1)
            CHECK (maxDelta == 0.0);
        else
            CHECK (maxDelta < 1.0e-4); // < -80 dB
    }

    // 2. 10 kHz -1 dBFS hard-clip aliasing: measure 4x & 8x vs 1x reduction.
    auto measureAliasMaxDb = [&] (OS osFactor, bool adaa, bool softMode)
    {
        j37dsp::ClipperProcessor clip;
        clip.prepare (sr);
        j37dsp::ClipperProcessor::Settings s;
        s.driveDb = 6.0f;
        s.ceilingDb = -1.0f;
        s.softMode = softMode;
        s.knee01 = 0.5f;
        s.curve = Curve::tanhCurve;
        s.oversample = osFactor;
        s.adaaEnabled = adaa;
        const auto c = j37dsp::ClipperProcessor::computeBlockCoeffs (sr, s);

        const std::size_t n = 1024;
        std::vector<float> out (n + 512, 0.0f);
        for (std::size_t i = 0; i < out.size(); ++i)
        {
            float l = 0.89f * static_cast<float> (std::sin (2.0 * kPi * 10000.0 * static_cast<double> (i) / sr));
            float r = l;
            clip.processFrame (l, r, 2, s, 1.0f, c);
            out[i] = l;
        }
        const auto spec = dftMagnitudeDb (out, 256, n);
        // Fundamental 10 kHz is near bin 213. Check max spurious bin away from fundamental (+/- 10 bins).
        const std::size_t fundBin = static_cast<std::size_t> (std::lround (10000.0 * static_cast<double> (n) / sr));
        double maxAliasDb = -140.0;
        for (std::size_t k = 10; k < spec.size() - 4; ++k)
        {
            if (k + 10 >= fundBin && k <= fundBin + 10)
                continue;
            maxAliasDb = std::max (maxAliasDb, spec[k]);
        }
        return maxAliasDb;
    };

    const double alias1x = measureAliasMaxDb (OS::x1, false, false);
    const double alias4x = measureAliasMaxDb (OS::x4, false, false);
    const double aliasAdaa = measureAliasMaxDb (OS::x1, true, true);
    INFO ("Hard clip 10 kHz aliasing: 1x=" << alias1x << " dB, 4x=" << alias4x
          << " dB, 1x+ADAA(soft)=" << aliasAdaa << " dB");
    CHECK (alias4x < alias1x - 10.0);
    CHECK (aliasAdaa < alias1x);

    // 3. ADAA1 singularity guard stability across all curves + hard mode.
    for (bool soft : { false, true })
    {
        for (Curve curve : { Curve::tanhCurve, Curve::cubic, Curve::arctan, Curve::quintic })
        {
            j37dsp::ClipperProcessor clip;
            clip.prepare (sr);
            j37dsp::ClipperProcessor::Settings s;
            s.driveDb = 6.0f;
            s.ceilingDb = -3.0f;
            s.softMode = soft;
            s.knee01 = 0.6f;
            s.curve = curve;
            s.adaaEnabled = true;
            const auto c = j37dsp::ClipperProcessor::computeBlockCoeffs (sr, s);

            // Feed constant DC and 1e-8 steps near/above ceiling.
            for (int i = 0; i < 64; ++i)
            {
                float l = 0.9f + 1.0e-8f * static_cast<float> (i);
                float r = -l;
                clip.processFrame (l, r, 2, s, 1.0f, c);
                REQUIRE (std::isfinite (l));
                REQUIRE (std::isfinite (r));
                CHECK (std::abs (l) <= 1.0f);
                CHECK (std::abs (r) <= 1.0f);
            }
        }
    }

    // 4. Asymmetry yields distinct +/- peak limits.
    {
        j37dsp::ClipperProcessor clip;
        clip.prepare (sr);
        j37dsp::ClipperProcessor::Settings s;
        s.ceilingDb = -6.0f;
        s.asymmetry = 0.8f;
        const auto c = j37dsp::ClipperProcessor::computeBlockCoeffs (sr, s);
        float lp = 2.0f, rp = 2.0f;
        clip.processFrame (lp, rp, 2, s, 1.0f, c);
        float ln = -2.0f, rn = -2.0f;
        clip.processFrame (ln, rn, 2, s, 1.0f, c);
        CHECK (lp > std::abs (ln) + 0.1f);
    }

    // 5. Bass-protect keeps 50 Hz clean while clipping 2 kHz.
    {
        j37dsp::ClipperProcessor clip;
        clip.prepare (sr);
        j37dsp::ClipperProcessor::Settings s;
        s.ceilingDb = -6.0f;
        s.bassProtectHz = 120.0f;
        s.softMode = false;
        const auto c = j37dsp::ClipperProcessor::computeBlockCoeffs (sr, s);

        std::vector<float> outLow (2048, 0.0f);
        for (std::size_t i = 0; i < outLow.size(); ++i)
        {
            float l = 0.8f * static_cast<float> (std::sin (2.0 * kPi * 50.0 * static_cast<double> (i) / sr));
            float r = l;
            clip.processFrame (l, r, 2, s, 1.0f, c);
            outLow[i] = l;
        }
        // 50 Hz fundamental preserved well above -6 dBFS ceiling (0.501).
        const double lowFund = dftBinMag (outLow, 512, 1024, 50.0, sr);
        CHECK (lowFund > 0.70);

        clip.reset();
        clip.finishBlockMeters();
        std::vector<float> outHigh (2048, 0.0f);
        for (std::size_t i = 0; i < outHigh.size(); ++i)
        {
            float l = 0.8f * static_cast<float> (std::sin (2.0 * kPi * 2000.0 * static_cast<double> (i) / sr));
            float r = l;
            clip.processFrame (l, r, 2, s, 1.0f, c);
            outHigh[i] = l;
        }
        clip.finishBlockMeters();
        float maxHi = 0.0f;
        for (std::size_t i = 512; i < outHigh.size(); ++i)
            maxHi = std::max (maxHi, std::abs (outHigh[i]));
        CHECK (maxHi <= static_cast<float> (dbToLin (-6.0)) + 0.05f);

        float sIn[4] {}, sOut[4] {};
        CHECK (clip.copyScopeFrames (sIn, sOut, 4) == 4u);
        CHECK (sIn[3] > 0.5f);
    }
}

TEST_CASE ("StereoCompressor modes, lookahead, SC HPF, and topologies", "[stage2a][comp]")
{
    const double sr = 48000.0;

    // Lookahead exact impulse latency
    {
        StereoCompressor comp;
        comp.prepare (sr);
        StereoCompressor::Settings s;
        s.thresholdDb = 0.0f;
        s.ratio = 1.0f;
        s.lookaheadMs = 2.0f;
        const auto c = StereoCompressor::computeBlockCoeffs (sr, s);
        REQUIRE (c.lookaheadSamples == 96);

        int peakIdx = -1;
        float peakVal = 0.0f;
        for (int i = 0; i < 200; ++i)
        {
            float l = (i == 0) ? 0.5f : 0.0f;
            float r = l;
            comp.processFrame (l, r, 2, s, c);
            if (std::abs (l) > peakVal)
            {
                peakVal = std::abs (l);
                peakIdx = i;
            }
        }
        CHECK (peakIdx == 96);
    }

    // Sidechain HPF ignores 50 Hz rumble while compressing 1 kHz.
    {
        StereoCompressor compLow, compHigh;
        compLow.prepare (sr);
        compHigh.prepare (sr);
        StereoCompressor::Settings s;
        s.thresholdDb = -20.0f;
        s.ratio = 8.0f;
        s.attackMs = 2.0f;
        s.releaseMs = 40.0f;
        s.scHpfHz = 200.0f;
        const auto c = StereoCompressor::computeBlockCoeffs (sr, s);

        for (int i = 0; i < 2000; ++i)
        {
            float l1 = 0.5f * static_cast<float> (std::sin (2.0 * kPi * 50.0 * static_cast<double> (i) / sr));
            float r1 = l1;
            compLow.processFrame (l1, r1, 2, s, c);
            float l2 = 0.5f * static_cast<float> (std::sin (2.0 * kPi * 1000.0 * static_cast<double> (i) / sr));
            float r2 = l2;
            compHigh.processFrame (l2, r2, 2, s, c);
        }
        CHECK (compLow.getLastGainReductionDb() > compHigh.getLastGainReductionDb() + 4.0f);
    }

    // Linked vs DualMono vs MidSide
    {
        StereoCompressor cLink, cDual, cMs;
        cLink.prepare (sr);
        cDual.prepare (sr);
        cMs.prepare (sr);
        StereoCompressor::Settings s;
        s.thresholdDb = -20.0f;
        s.ratio = 8.0f;
        s.attackMs = 1.0f;
        s.releaseMs = 50.0f;

        s.channelMode = StereoCompressor::ChannelMode::linked;
        auto co = StereoCompressor::computeBlockCoeffs (sr, s);
        float lL = 0.0f, rL = 0.0f;
        for (int i = 0; i < 1000; ++i)
        {
            lL = 0.8f; rL = 0.05f;
            cLink.processFrame (lL, rL, 2, s, co);
        }

        s.channelMode = StereoCompressor::ChannelMode::dualMono;
        co = StereoCompressor::computeBlockCoeffs (sr, s);
        float lD = 0.0f, rD = 0.0f;
        for (int i = 0; i < 1000; ++i)
        {
            lD = 0.8f; rD = 0.05f;
            cDual.processFrame (lD, rD, 2, s, co);
        }
        CHECK (rD > rL * 2.0f);

        s.channelMode = StereoCompressor::ChannelMode::midSide;
        co = StereoCompressor::computeBlockCoeffs (sr, s);
        float lM = 0.0f, rM = 0.0f;
        for (int i = 0; i < 1000; ++i)
        {
            lM = 0.6f; rM = -0.6f; // pure side
            cMs.processFrame (lM, rM, 2, s, co);
            REQUIRE (std::isfinite (lM));
            REQUIRE (std::isfinite (rM));
        }
        CHECK (std::abs (lM) < 0.35f);
        CHECK (lM == Catch::Approx (-rM).margin (1.0e-5f));
    }

    // All 5 topologies stay finite and compress.
    using Topo = StereoCompressor::Topology;
    for (Topo t : { Topo::clean, Topo::opto, Topo::vca, Topo::fet, Topo::bus })
    {
        StereoCompressor comp;
        comp.prepare (sr);
        StereoCompressor::Settings s;
        s.thresholdDb = -18.0f;
        s.ratio = 4.0f;
        s.topology = t;
        const auto c = StereoCompressor::computeBlockCoeffs (sr, s);
        for (int i = 0; i < 2000; ++i)
        {
            float l = 0.6f * static_cast<float> (std::sin (2.0 * kPi * 1000.0 * static_cast<double> (i) / sr));
            float r = l;
            comp.processFrame (l, r, 2, s, c);
            REQUIRE (std::isfinite (l));
        }
        CHECK (comp.getLastGainReductionDb() < -1.0f);
    }
}

TEST_CASE ("StereoTransientShaper link, lookahead, SC HPF, and LR4 flat sum", "[stage2a][transient]")
{
    const double sr = 48000.0;

    // 2-band and 3-band LR4 neutral sum stays flat within <= 0.02 dB.
    for (int bands : { 2, 3 })
    {
        StereoTransientShaper ts;
        ts.prepare (sr);
        StereoTransientShaper::Settings s;
        s.bandCount = bands;
        s.lowSplitHz = 250.0f;
        s.highSplitHz = 3500.0f;
        const auto c = StereoTransientShaper::computeBlockCoeffs (sr, s);

        for (double freq : { 60.0, 250.0, 1000.0, 3500.0, 10000.0 })
        {
            ts.reset();
            std::vector<float> out (8192, 0.0f);
            for (std::size_t i = 0; i < out.size(); ++i)
            {
                float l = 0.5f * static_cast<float> (std::sin (2.0 * kPi * freq * static_cast<double> (i) / sr));
                float r = l;
                ts.processFrame (l, r, 2, s, c);
                out[i] = l;
            }
            const double mag = dftBinMag (out, 2048, 4096, freq, sr);
            const double errDb = std::abs (linToDb (mag / 0.5));
            INFO ("bands=" << bands << " freq=" << freq << " errDb=" << errDb);
            CHECK (errDb <= 0.02);
        }
    }

    // Lookahead exact lag
    {
        StereoTransientShaper ts;
        ts.prepare (sr);
        StereoTransientShaper::Settings s;
        s.lookaheadMs = 1.5f;
        const auto c = StereoTransientShaper::computeBlockCoeffs (sr, s);
        int peakIdx = -1;
        float peakVal = 0.0f;
        for (int i = 0; i < 200; ++i)
        {
            float l = (i == 0) ? 0.5f : 0.0f;
            float r = l;
            ts.processFrame (l, r, 2, s, c);
            if (std::abs (l) > peakVal)
            {
                peakVal = std::abs (l);
                peakIdx = i;
            }
        }
        CHECK (peakIdx == 72);
    }

    // Stereo link preserves balance on asymmetric transient.
    {
        StereoTransientShaper ts;
        ts.prepare (sr);
        StereoTransientShaper::Settings s;
        s.attack = 1.0f;
        s.stereoLink01 = 1.0f;
        const auto c = StereoTransientShaper::computeBlockCoeffs (sr, s);
        for (int i = 0; i < 512; ++i)
        {
            float l = (i >= 100 && i < 200) ? 0.8f : 0.02f;
            float r = 0.02f;
            ts.processFrame (l, r, 2, s, c);
            if (i >= 100 && i < 200)
                CHECK (l / r == Catch::Approx (0.8f / 0.02f).margin (0.5f));
        }
    }
}

TEST_CASE ("RiderProcessor idleGateDb, asymmetric boost/cut, and returnSpeed01", "[stage2a][rider]")
{
    const double sr = 48000.0;
    const float ampM45 = static_cast<float> (dbToLin (-45.0));

    // idleGateDb: -45 dBFS signal is gated at -40 dB gate, ridden at -60 dB gate.
    {
        j37dsp::RiderProcessor rGated, rOpen;
        rGated.prepare (sr);
        rOpen.prepare (sr);
        j37dsp::RiderProcessor::Settings sG, sO;
        sG.autoEnabled = true;
        sG.targetDb = -18.0f;
        sG.speed01 = 1.0f;
        sG.rangeDb = 12.0f;
        sG.idleGateDb = -40.0f;
        sO = sG;
        sO.idleGateDb = -60.0f;
        const auto cG = j37dsp::RiderProcessor::computeBlockCoeffs (static_cast<float> (sr), sG);
        const auto cO = j37dsp::RiderProcessor::computeBlockCoeffs (static_cast<float> (sr), sO);

        for (int i = 0; i < 24000; ++i)
        {
            float l1 = ampM45, r1 = ampM45, l2 = ampM45, r2 = ampM45;
            rGated.processFrame (l1, r1, 2, sG, 1.0f, cG);
            rOpen.processFrame (l2, r2, 2, sO, 1.0f, cO);
        }
        CHECK (std::abs (rGated.getLastAppliedGainDb()) < 0.1f);
        CHECK (rOpen.getLastAppliedGainDb() > 6.0f);
    }

    // Separate maxBoostDb (+3) and maxCutDb (-9).
    {
        j37dsp::RiderProcessor rBoost, rCut;
        rBoost.prepare (sr);
        rCut.prepare (sr);
        j37dsp::RiderProcessor::Settings s;
        s.autoEnabled = true;
        s.targetDb = -18.0f;
        s.speed01 = 1.0f;
        s.idleGateDb = -70.0f;
        s.maxBoostDb = 3.0f;
        s.maxCutDb = 9.0f;
        const auto c = j37dsp::RiderProcessor::computeBlockCoeffs (static_cast<float> (sr), s);

        const float quiet = static_cast<float> (dbToLin (-36.0));
        const float loud = static_cast<float> (dbToLin (-2.0));
        for (int i = 0; i < 24000; ++i)
        {
            float l1 = quiet, r1 = quiet, l2 = loud, r2 = loud;
            rBoost.processFrame (l1, r1, 2, s, 1.0f, c);
            rCut.processFrame (l2, r2, 2, s, 1.0f, c);
        }
        CHECK (rBoost.getLastAppliedGainDb() == Catch::Approx (3.0f).margin (0.2f));
        CHECK (rCut.getLastAppliedGainDb() == Catch::Approx (-9.0f).margin (0.2f));
    }

    // returnSpeed01: 0.9 returns faster than 0.1 when entering silence.
    {
        j37dsp::RiderProcessor rFast, rSlow;
        rFast.prepare (sr);
        rSlow.prepare (sr);
        j37dsp::RiderProcessor::Settings sF, sS;
        sF.autoEnabled = true;
        sF.targetDb = -18.0f;
        sF.speed01 = 1.0f;
        sF.idleGateDb = -40.0f;
        sF.returnSpeed01 = 0.95f;
        sS = sF;
        sS.returnSpeed01 = 0.05f;
        const auto cF = j37dsp::RiderProcessor::computeBlockCoeffs (static_cast<float> (sr), sF);
        const auto cS = j37dsp::RiderProcessor::computeBlockCoeffs (static_cast<float> (sr), sS);

        const float active = static_cast<float> (dbToLin (-30.0));
        for (int i = 0; i < 16000; ++i)
        {
            float l1 = active, r1 = active, l2 = active, r2 = active;
            rFast.processFrame (l1, r1, 2, sF, 1.0f, cF);
            rSlow.processFrame (l2, r2, 2, sS, 1.0f, cS);
        }
        // Enter silence long enough for the 300 ms RMS detector to drop below -40 dB gate.
        for (int i = 0; i < 60000; ++i)
        {
            float l1 = 0.0f, r1 = 0.0f, l2 = 0.0f, r2 = 0.0f;
            rFast.processFrame (l1, r1, 2, sF, 1.0f, cF);
            rSlow.processFrame (l2, r2, 2, sS, 1.0f, cS);
        }
        INFO ("fast=" << rFast.getLastAppliedGainDb() << " slow=" << rSlow.getLastAppliedGainDb());
        CHECK (std::abs (rFast.getLastAppliedGainDb()) < std::abs (rSlow.getLastAppliedGainDb()) * 0.5f);
    }
}
