// =============================================================================
//  Stage 5a Catch2 unit tests:
//    - FxDynamics (6 cleanup tools): multi-parameter Settings overloads,
//      finite Gate range floor, and cleaned + DELTA == dry (< 1e-5).
//    - DeHumProcessor: 50/60 Hz + harmonics >= 12 dB attenuation, speech band
//      loss < 1.0 dB, adaptive tracking on drifted 51.0 Hz hum, DELTA.
//    - AdaptiveSpectralDenoise: exact 1024-sample impulse latency, neutral COLA
//      unity null (< -80 dB), learned-profile noise attenuation >= 12 dB with
//      < 1.0 dB tone loss, DELTA, multi-rate stability.
//    - DeReverbPrototype: tail attenuation >= 6 dB while protecting onset.
//    - DeClipPrototype: SNR improvement >= 6 dB on hard-clipped sine and clean
//      unclipped passthrough at exact 64-sample latency.
// =============================================================================
#include "shim.h"

#include "DSP/DeHumProcessor.h"
#include "DSP/Fx/FxDynamics.h"
#include "DSP/RestorationPrototypes.h"
#include "DSP/SpectralDenoise.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace
{
constexpr double kPi = 3.14159265358979323846;

double rmsLevel (const std::vector<float>& x, std::size_t start, std::size_t end)
{
    double sum = 0.0;
    const std::size_t n = end > start ? (end - start) : 1u;
    for (std::size_t i = start; i < end; ++i)
        sum += static_cast<double> (x[i]) * static_cast<double> (x[i]);
    return std::sqrt (sum / static_cast<double> (n));
}

double rmsDb (const std::vector<float>& x, std::size_t start, std::size_t end)
{
    return 20.0 * std::log10 (std::max (1.0e-12, rmsLevel (x, start, end)));
}

double dftMagDb (const std::vector<float>& x, std::size_t start, std::size_t len,
                 double freqHz, double sr)
{
    double re = 0.0;
    double im = 0.0;
    double winSum = 0.0;
    const double w = 2.0 * kPi * freqHz / sr;
    for (std::size_t i = 0; i < len; ++i)
    {
        const double win = 0.5 - 0.5 * std::cos (2.0 * kPi * static_cast<double> (i)
                                                 / static_cast<double> (len - 1));
        const double s = static_cast<double> (x[start + i]) * win;
        re += s * std::cos (w * static_cast<double> (i));
        im -= s * std::sin (w * static_cast<double> (i));
        winSum += win;
    }
    const double mag = 2.0 * std::sqrt (re * re + im * im) / std::max (1.0, winSum);
    return 20.0 * std::log10 (std::max (1.0e-12, mag));
}

std::vector<float> makeWhiteNoise (int n, std::uint32_t seed, float amp)
{
    std::vector<float> v (static_cast<std::size_t> (n));
    std::uint32_t st = seed;
    for (int i = 0; i < n; ++i)
    {
        st = st * 1664525u + 1013904223u;
        const float u = static_cast<float> ((st >> 8) & 0x00ffffffu) * (1.0f / 8388608.0f) - 1.0f;
        v[static_cast<std::size_t> (i)] = u * amp;
    }
    return v;
}
} // namespace

TEST_CASE ("Stage 5a: FxDynamics Settings overloads, Gate floor, DELTA sum", "[stage5a][fxdyn]")
{
    constexpr double sr = 48000.0;
    constexpr int n = 2048;

    auto verifyDelta = [&] (auto& stageA, auto& stageB, const auto& settings,
                            const std::vector<float>& input)
    {
        stageA.prepare (sr);
        stageB.prepare (sr);
        auto cleanS = settings;
        cleanS.deltaListen = false;
        auto deltaS = settings;
        deltaS.deltaListen = true;

        float maxSumErr = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float x = input[static_cast<std::size_t> (i)];
            float cL = x, cR = x;
            float dL = x, dR = x;
            stageA.process (cL, cR, cleanS);
            stageB.process (dL, dR, deltaS);
            maxSumErr = std::max (maxSumErr, std::abs ((cL + dL) - x));
            maxSumErr = std::max (maxSumErr, std::abs ((cR + dR) - x));
        }
        CHECK (maxSumErr < 1.0e-5f);
    };

    std::vector<float> sig (n);
    for (int i = 0; i < n; ++i)
        sig[static_cast<std::size_t> (i)] = 0.4f * std::sin (2.0f * static_cast<float> (kPi) * 6000.0f * static_cast<float> (i) / static_cast<float> (sr))
                                           + ((i == 500) ? 0.9f : 0.0f);

    {
        j37dsp::fx::Gate a, b;
        j37dsp::fx::Gate::Settings s;
        s.thresholdDb = -20.0f;
        s.rangeDb = -18.0f;
        verifyDelta (a, b, s, sig);

        // Verify finite range floor (-18 dB on quiet tone)
        j37dsp::fx::Gate g;
        g.prepare (sr);
        std::vector<float> quiet (16384);
        for (int i = 0; i < 16384; ++i)
            quiet[static_cast<std::size_t> (i)] = 0.01f * std::sin (2.0f * static_cast<float> (kPi) * 440.0f * static_cast<float> (i) / static_cast<float> (sr));
        const double inDb = rmsDb (quiet, 12000, 16384);
        for (int i = 0; i < 16384; ++i)
            g.process (quiet[static_cast<std::size_t> (i)], quiet[static_cast<std::size_t> (i)], s);
        const double outDb = rmsDb (quiet, 12000, 16384);
        CHECK (std::abs ((outDb - inDb) - (-18.0)) < 1.5);
    }
    {
        j37dsp::fx::DeEsser a, b;
        verifyDelta (a, b, j37dsp::fx::DeEsser::Settings {}, sig);
    }
    {
        j37dsp::fx::AntiSpike a, b;
        verifyDelta (a, b, j37dsp::fx::AntiSpike::Settings {}, sig);
    }
    {
        j37dsp::fx::DeHarsh a, b;
        verifyDelta (a, b, j37dsp::fx::DeHarsh::Settings {}, sig);
    }
    {
        j37dsp::fx::DeBox a, b;
        verifyDelta (a, b, j37dsp::fx::DeBox::Settings {}, sig);
    }
    {
        j37dsp::fx::MouthDeClick a, b;
        verifyDelta (a, b, j37dsp::fx::MouthDeClick::Settings {}, sig);
    }
}

TEST_CASE ("Stage 5a: DeHumProcessor 50/60 Hz notches, speech safety, tracking, DELTA", "[stage5a][dehum]")
{
    constexpr double sr = 48000.0;
    constexpr int n = 16384;

    auto testBase = [&] (double baseHz)
    {
        j37dsp::DeHumProcessor dh;
        dh.prepare (sr);
        j37dsp::DeHumProcessor::Settings s;
        s.baseFreqHz = static_cast<float> (baseHz);
        s.harmonics = 6;
        s.amount01 = 1.0f;
        s.maxDepthDb = 24.0f;
        s.adaptiveTracking = false;

        std::vector<float> l (n), r (n);
        for (int i = 0; i < n; ++i)
        {
            const double t = static_cast<double> (i) / sr;
            const double hum = 0.25 * std::sin (2.0 * kPi * baseHz * t)
                             + 0.15 * std::sin (2.0 * kPi * (2.0 * baseHz) * t)
                             + 0.10 * std::sin (2.0 * kPi * (3.0 * baseHz) * t);
            const double speech = 0.25 * std::sin (2.0 * kPi * 440.0 * t)
                                + 0.20 * std::sin (2.0 * kPi * 1500.0 * t);
            l[static_cast<std::size_t> (i)] = r[static_cast<std::size_t> (i)] = static_cast<float> (hum + speech);
        }

        const auto dry = l;
        const double h1In = dftMagDb (dry, 8192, 8192, baseHz, sr);
        const double h2In = dftMagDb (dry, 8192, 8192, 2.0 * baseHz, sr);
        const double s1In = dftMagDb (dry, 8192, 8192, 440.0, sr);
        const double s2In = dftMagDb (dry, 8192, 8192, 1500.0, sr);

        dh.processBlock (l.data(), r.data(), n, s);

        CHECK (dftMagDb (l, 8192, 8192, baseHz, sr) <= h1In - 12.0);
        CHECK (dftMagDb (l, 8192, 8192, 2.0 * baseHz, sr) <= h2In - 12.0);
        CHECK (std::abs (dftMagDb (l, 8192, 8192, 440.0, sr) - s1In) < 1.0);
        CHECK (std::abs (dftMagDb (l, 8192, 8192, 1500.0, sr) - s2In) < 1.0);

        // DELTA isolates removed hum
        dh.reset();
        auto dl = dry, dr = dry;
        s.deltaListen = true;
        dh.processBlock (dl.data(), dr.data(), n, s);
        CHECK (rmsLevel (dl, 8192, n) > 0.1);
    };

    testBase (50.0);
    testBase (60.0);

    SECTION ("Adaptive fine tracking locks onto drifted 51.0 Hz hum")
    {
        j37dsp::DeHumProcessor dh;
        dh.prepare (sr);
        j37dsp::DeHumProcessor::Settings s;
        s.baseFreqHz = 50.0f;
        s.harmonics = 4;
        s.amount01 = 1.0f;
        s.maxDepthDb = 24.0f;
        s.adaptiveTracking = true;

        constexpr int total = 48000;
        std::vector<float> l (total), r (total);
        for (int i = 0; i < total; ++i)
        {
            const float hum = 0.4f * static_cast<float> (std::sin (2.0 * kPi * 51.0 * static_cast<double> (i) / sr));
            l[static_cast<std::size_t> (i)] = r[static_cast<std::size_t> (i)] = hum;
        }
        dh.processBlock (l.data(), r.data(), total, s);
        CHECK (std::abs (dh.getTrackedFreqHz() - 51.0f) <= 0.4f);
    }
}

TEST_CASE ("Stage 5a: AdaptiveSpectralDenoise latency, COLA null, learn profile, DELTA", "[stage5a][denoise]")
{
    constexpr double sr = 48000.0;

    SECTION ("Exact 1024-sample latency on impulse and COLA unity null < -80 dB")
    {
        j37dsp::AdaptiveSpectralDenoise dn;
        dn.prepare (sr);
        j37dsp::AdaptiveSpectralDenoise::Settings s;
        s.reductionDb = 0.0f;
        s.mix01 = 1.0f;
        const int lat = dn.getLatencySamples();
        REQUIRE (lat == 1024);

        std::vector<float> l (2048, 0.0f), r (2048, 0.0f);
        l[100] = 0.8f;
        r[100] = 0.8f;
        dn.processBlock (l.data(), r.data(), 2048, s);

        int peakIdx = 0;
        float peakVal = 0.0f;
        for (int i = 0; i < 2048; ++i)
        {
            if (std::abs (l[static_cast<std::size_t> (i)]) > peakVal)
            {
                peakVal = std::abs (l[static_cast<std::size_t> (i)]);
                peakIdx = i;
            }
        }
        CHECK (peakIdx == 100 + lat);
        CHECK (peakVal == Catch::Approx (0.8f).margin (1.0e-4f));

        // COLA unity null on continuous sine
        dn.reset();
        std::vector<float> orig (4096);
        for (int i = 0; i < 4096; ++i)
            orig[static_cast<std::size_t> (i)] = 0.4f * static_cast<float> (std::sin (2.0 * kPi * 1000.0 * static_cast<double> (i) / sr));
        auto wl = orig, wr = orig;
        dn.processBlock (wl.data(), wr.data(), 4096, s);

        double errSq = 0.0;
        double sigSq = 0.0;
        for (int i = lat + 256; i < 4096; ++i)
        {
            const double d = static_cast<double> (wl[static_cast<std::size_t> (i)] - orig[static_cast<std::size_t> (i - lat)]);
            const double x = static_cast<double> (orig[static_cast<std::size_t> (i - lat)]);
            errSq += d * d;
            sigSq += x * x;
        }
        const double nullDb = 10.0 * std::log10 (std::max (1.0e-18, errSq / std::max (1.0e-12, sigSq)));
        CHECK (nullDb < -80.0);
    }

    SECTION ("Learned profile attenuates noise >= 12 dB with < 1.0 dB tone loss")
    {
        j37dsp::AdaptiveSpectralDenoise dn;
        dn.prepare (sr);

        // Learn on white noise
        auto noiseLearn = makeWhiteNoise (12288, 0x11223344u, 0.04f);
        auto noiseLearnR = noiseLearn;
        j37dsp::AdaptiveSpectralDenoise::Settings s;
        s.learnNoiseProfile = true;
        s.reductionDb = 18.0f;
        dn.processBlock (noiseLearn.data(), noiseLearnR.data(), 12288, s);
        REQUIRE (dn.hasLearnedProfile());

        // Apply to noise-only signal
        s.learnNoiseProfile = false;
        s.sensitivity = 1.4f;
        s.smoothing01 = 0.8f;
        auto noiseTest = makeWhiteNoise (16384, 0x55667788u, 0.04f);
        auto noiseTestOrig = noiseTest;
        auto noiseTestR = noiseTest;
        dn.processBlock (noiseTest.data(), noiseTestR.data(), 16384, s);
        const double noiseInDb = rmsDb (noiseTestOrig, 8192, 16384);
        const double noiseOutDb = rmsDb (noiseTest, 8192, 16384);
        CHECK (noiseOutDb <= noiseInDb - 12.0);

        // Apply to loud 1 kHz tone + noise -> tone preserved < 1.0 dB
        std::vector<float> mixL (16384), mixR (16384);
        auto n2 = makeWhiteNoise (16384, 0x99aabbccu, 0.04f);
        for (int i = 0; i < 16384; ++i)
        {
            const float tone = 0.4f * static_cast<float> (std::sin (2.0 * kPi * 1000.0 * static_cast<double> (i) / sr));
            mixL[static_cast<std::size_t> (i)] = mixR[static_cast<std::size_t> (i)] = tone + n2[static_cast<std::size_t> (i)];
        }
        const auto mixOrig = mixL;
        const double toneInDb = dftMagDb (mixOrig, 8192, 4096, 1000.0, sr);
        dn.processBlock (mixL.data(), mixR.data(), 16384, s);
        CHECK (std::abs (dftMagDb (mixL, 8192, 4096, 1000.0, sr) - toneInDb) < 1.0);

        // DELTA isolates removed noise
        auto dL = noiseTestOrig, dR = noiseTestOrig;
        s.deltaListen = true;
        dn.processBlock (dL.data(), dR.data(), 16384, s);
        CHECK (rmsLevel (dL, 8192, 16384) > 0.01);
    }

    SECTION ("Multi-rate finite output across 44.1..192 kHz")
    {
        for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            j37dsp::AdaptiveSpectralDenoise dn;
            dn.prepare (rate);
            auto l = makeWhiteNoise (2048, 0x42424242u, 0.2f);
            auto r = l;
            j37dsp::AdaptiveSpectralDenoise::Settings s;
            s.reductionDb = 12.0f;
            dn.processBlock (l.data(), r.data(), 2048, s);
            for (float v : l)
                CHECK (std::isfinite (v));
        }
    }
}

TEST_CASE ("Stage 5a: DeReverbPrototype and DeClipPrototype", "[stage5a][proto]")
{
    constexpr double sr = 48000.0;

    SECTION ("DeReverb attenuates diffuse tail >= 6 dB while protecting dry onset")
    {
        constexpr int n = 24000;
        std::vector<float> dry (n, 0.0f);
        auto noise = makeWhiteNoise (n, 0x77777777u, 1.0f);
        for (int i = 0; i < n; ++i)
        {
            const double t = static_cast<double> (i) / sr;
            const double env = (i < 720) ? 0.6 : 0.45 * std::exp (-(t - 0.015) / 0.25);
            dry[static_cast<std::size_t> (i)] = static_cast<float> (env * std::sin (2.0 * kPi * 1000.0 * t))
                                              + static_cast<float> (env * 0.25) * noise[static_cast<std::size_t> (i)];
        }
        auto l = dry, r = dry;
        j37dsp::DeReverbPrototype dr;
        dr.prepare (sr);
        j37dsp::DeReverbPrototype::Settings s;
        s.amount01 = 1.0f;
        s.maxReductionDb = 14.0f;
        s.sensitivity01 = 0.8f;
        dr.processBlock (l.data(), r.data(), n, s);

        const double onsetIn = rmsDb (dry, 0, 720);
        const double onsetOut = rmsDb (l, 0, 720);
        const double tailIn = rmsDb (dry, 12000, 20000);
        const double tailOut = rmsDb (l, 12000, 20000);
        CHECK (std::abs (onsetOut - onsetIn) < 1.5);
        CHECK (tailOut <= tailIn - 6.0);
    }

    SECTION ("DeClip improves SNR >= 6 dB on hard-clipped sine and passes unclipped cleanly")
    {
        constexpr int n = 4096;
        j37dsp::DeClipPrototype dc;
        dc.prepare (sr);
        const int lat = dc.getLatencySamples();
        REQUIRE (lat == 64);

        // Clean unclipped passthrough at exact latency
        std::vector<float> clean (n);
        for (int i = 0; i < n; ++i)
            clean[static_cast<std::size_t> (i)] = 0.35f * static_cast<float> (std::sin (2.0 * kPi * 440.0 * static_cast<double> (i) / sr));
        auto ul = clean, ur = clean;
        j37dsp::DeClipPrototype::Settings s;
        s.threshold = 0.50f;
        s.amount01 = 1.0f;
        dc.processBlock (ul.data(), ur.data(), n, s);
        float maxCleanErr = 0.0f;
        for (int i = lat + 8; i < n; ++i)
            maxCleanErr = std::max (maxCleanErr, std::abs (ul[static_cast<std::size_t> (i)] - clean[static_cast<std::size_t> (i - lat)]));
        CHECK (maxCleanErr < 1.0e-4f);

        // Hard-clipped 440 Hz sine (amp = 0.85, clipped at +/- 0.50)
        dc.reset();
        std::vector<float> orig (n), clipped (n);
        for (int i = 0; i < n; ++i)
        {
            const float x = 0.85f * static_cast<float> (std::sin (2.0 * kPi * 440.0 * static_cast<double> (i) / sr));
            orig[static_cast<std::size_t> (i)] = x;
            clipped[static_cast<std::size_t> (i)] = std::clamp (x, -0.50f, 0.50f);
        }
        auto cl = clipped, cr = clipped;
        dc.processBlock (cl.data(), cr.data(), n, s);

        double errClipped = 0.0, errRestored = 0.0;
        for (int i = lat + 256; i < n - 64; ++i)
        {
            const double ref = static_cast<double> (orig[static_cast<std::size_t> (i - lat)]);
            const double dc0 = static_cast<double> (clipped[static_cast<std::size_t> (i - lat)]) - ref;
            const double dr0 = static_cast<double> (cl[static_cast<std::size_t> (i)]) - ref;
            errClipped += dc0 * dc0;
            errRestored += dr0 * dr0;
        }
        const double snrGainDb = 10.0 * std::log10 (std::max (1.0e-12, errClipped) / std::max (1.0e-12, errRestored));
        CHECK (snrGainDb >= 6.0);
    }
}
