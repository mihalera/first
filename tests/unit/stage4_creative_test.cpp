// =============================================================================
//  Stage 4 Catch2 unit tests:
//    - SaturationModuleStage: bit-exact 1x bypass, local 1x/2x/4x/8x linear-phase
//      OS impulse latency, 4x aliasing suppression vs 1x, auto-gain loudness
//      compensation, block-rate tone stability across 44.1..192 kHz.
//    - FxPrimitives + split FX: AdaaTanh double overflow-free stability & tiny
//      |dx| guard, fastSin01/fastHann01/fastTanPi precision bounds, deterministic
//      seeded Granular, tail spillover and reset() clearing.
//    - ModulationEngine: 8 macros, 4 LFO shapes, 2 envelope followers, bounded
//      routes, deterministic S&H PRNG, creativeIntensity=0 -> strictly zero.
//    - ExciterProcessor: bit-exact 1x bypass / aligned OS null, harmonic lift
//      above crossover with sub-bass untouched, 4x aliasing suppression vs 1x,
//      multi-rate stability.
// =============================================================================
#include "shim.h"

#include "DSP/ExciterProcessor.h"
#include "DSP/Fx/FxDrive.h"
#include "DSP/Fx/FxFilter.h"
#include "DSP/Fx/FxModulation.h"
#include "DSP/Fx/FxPitch.h"
#include "DSP/Fx/FxPrimitives.h"
#include "DSP/SaturationModuleStage.h"
#include "Graph/ModulationEngine.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace
{
constexpr double kPi = 3.14159265358979323846;

double dftMagnitude (const std::vector<float>& x, std::size_t start, std::size_t len,
                     double freqHz, double sampleRate)
{
    double re = 0.0;
    double im = 0.0;
    double winSum = 0.0;
    const double w = 2.0 * kPi * freqHz / sampleRate;
    for (std::size_t i = 0; i < len; ++i)
    {
        const double win = 0.5 - 0.5 * std::cos (2.0 * kPi * static_cast<double> (i)
                                                 / static_cast<double> (len - 1));
        const double s = static_cast<double> (x[start + i]) * win;
        re += s * std::cos (w * static_cast<double> (i));
        im -= s * std::sin (w * static_cast<double> (i));
        winSum += win;
    }
    return 2.0 * std::sqrt (re * re + im * im) / std::max (1.0, winSum);
}

double rmsLevel (const std::vector<float>& x, std::size_t start, std::size_t end)
{
    double sum = 0.0;
    const std::size_t n = end > start ? (end - start) : 1u;
    for (std::size_t i = start; i < end; ++i)
        sum += static_cast<double> (x[i]) * static_cast<double> (x[i]);
    return std::sqrt (sum / static_cast<double> (n));
}

double aliasEnergyDb (const std::vector<float>& x, std::size_t start, std::size_t len,
                      double fundHz, double sampleRate)
{
    // Measure energy at odd/even harmonics folded into [0, Fs/2) excluding exact harmonics.
    const double fundMag = std::max (1.0e-12, dftMagnitude (x, start, len, fundHz, sampleRate));
    double maxSpur = 1.0e-12;
    const double bins[] = { 1000.0, 2000.0, 3000.0, 4000.0, 6000.0, 8000.0, 12000.0, 14000.0, 18000.0 };
    for (double f : bins)
    {
        if (f >= 0.5 * sampleRate)
            continue;
        const double m = dftMagnitude (x, start, len, f, sampleRate);
        maxSpur = std::max (maxSpur, m);
    }
    return 20.0 * std::log10 (maxSpur / fundMag);
}
} // namespace

TEST_CASE ("Stage 4: SaturationModuleStage bypass, OS latency, aliasing, auto-gain", "[stage4][sat]")
{
    constexpr double sr = 48000.0;
    constexpr int n = 2048;

    SECTION ("Bit-exact bypass at 1x when drive or mix is zero")
    {
        mibox::SaturationModuleStage sat (mibox::SaturationFlavor::valve);
        sat.prepare (static_cast<float> (sr));
        sat.setOversampleFactor (1);

        std::vector<float> origL (n), origR (n);
        for (int i = 0; i < n; ++i)
        {
            origL[static_cast<std::size_t> (i)] = 0.5f * std::sin (2.0f * static_cast<float> (kPi) * 440.0f * static_cast<float> (i) / static_cast<float> (sr));
            origR[static_cast<std::size_t> (i)] = -0.3f * std::sin (2.0f * static_cast<float> (kPi) * 330.0f * static_cast<float> (i) / static_cast<float> (sr));
        }

        auto l1 = origL, r1 = origR;
        sat.processBlock (l1.data(), r1.data(), n, 0.0f, 0.5f, 0.5f, 1.0f);
        REQUIRE (l1 == origL);
        REQUIRE (r1 == origR);

        auto l2 = origL, r2 = origR;
        sat.processBlock (l2.data(), r2.data(), n, 0.8f, 0.5f, 0.5f, 0.0f);
        REQUIRE (l2 == origL);
        REQUIRE (r2 == origR);
    }

    SECTION ("Linear-phase OS latency matches getLatencySamples on impulse")
    {
        for (int factor : { 1, 2, 4, 8 })
        {
            mibox::SaturationModuleStage sat (mibox::SaturationFlavor::valve);
            sat.prepare (static_cast<float> (sr));
            sat.setOversampleFactor (factor);
            const int expectedLat = sat.getLatencySamples();

            std::vector<float> l (256, 0.0f), r (256, 0.0f);
            l[32] = 0.5f;
            r[32] = 0.5f;
            // Drive=0.0f with OS > 1 verifies exact aligned dry delay ring latency.
            sat.processBlock (l.data(), r.data(), 256, 0.0f, 0.5f, 0.5f, 1.0f);

            int peakIdx = 0;
            float peakVal = 0.0f;
            for (int i = 0; i < 256; ++i)
            {
                const float a = std::abs (l[static_cast<std::size_t> (i)]);
                if (a > peakVal)
                {
                    peakVal = a;
                    peakIdx = i;
                }
            }
            CHECK (peakIdx == 32 + expectedLat);
            CHECK (peakVal == Catch::Approx (0.5f).margin (1.0e-5f));
        }
    }

    SECTION ("4x OS reduces 10 kHz aliasing vs 1x")
    {
        constexpr double freq = 10000.0;
        const float amp = 0.891f; // -1 dBFS
        std::vector<float> in (n);
        for (int i = 0; i < n; ++i)
            in[static_cast<std::size_t> (i)] = amp * static_cast<float> (std::sin (2.0 * kPi * freq * static_cast<double> (i) / sr));

        auto l1 = in, r1 = in;
        mibox::SaturationModuleStage sat1 (mibox::SaturationFlavor::transistor);
        sat1.prepare (static_cast<float> (sr));
        sat1.setOversampleFactor (1);
        sat1.processBlock (l1.data(), r1.data(), n, 0.85f, 0.55f, 0.5f, 1.0f);

        auto l4 = in, r4 = in;
        mibox::SaturationModuleStage sat4 (mibox::SaturationFlavor::transistor);
        sat4.prepare (static_cast<float> (sr));
        sat4.setOversampleFactor (4);
        sat4.processBlock (l4.data(), r4.data(), n, 0.85f, 0.55f, 0.5f, 1.0f);

        const double alias1 = aliasEnergyDb (l1, 512, 1024, freq, sr);
        const double alias4 = aliasEnergyDb (l4, 512, 1024, freq, sr);
        CHECK (alias4 < alias1 - 10.0);
    }

    SECTION ("Auto-gain keeps wet RMS within +/- 2 dB of dry under high drive")
    {
        constexpr int total = 48000;
        std::vector<float> l (total), r (total);
        for (int i = 0; i < total; ++i)
        {
            const float s = 0.25f * static_cast<float> (std::sin (2.0 * kPi * 220.0 * static_cast<double> (i) / sr));
            l[static_cast<std::size_t> (i)] = s;
            r[static_cast<std::size_t> (i)] = s;
        }
        const double dryRms = rmsLevel (l, 24000, 48000);

        mibox::SaturationModuleStage sat (mibox::SaturationFlavor::pentode);
        sat.prepare (static_cast<float> (sr));
        sat.setAutoGain (true);
        for (int off = 0; off < total; off += 256)
        {
            const int chunk = std::min (256, total - off);
            sat.processBlock (l.data() + off, r.data() + off, chunk, 0.9f, 0.5f, 0.5f, 1.0f);
        }

        const double wetRms = rmsLevel (l, 24000, 48000);
        const double diffDb = 20.0 * std::log10 (std::max (1.0e-9, wetRms) / std::max (1.0e-9, dryRms));
        CHECK (std::abs (diffDb) <= 2.0);
    }

    SECTION ("Block-rate tone sweep is finite across 44.1..192 kHz")
    {
        for (float rate : { 44100.0f, 48000.0f, 96000.0f, 192000.0f })
        {
            mibox::SaturationModuleStage sat (mibox::SaturationFlavor::triode);
            sat.prepare (rate);
            sat.setOversampleFactor (2);
            std::vector<float> l (256, 0.0f), r (256, 0.0f);
            for (int blk = 0; blk < 16; ++blk)
            {
                const float tone = static_cast<float> (blk) / 15.0f;
                for (int i = 0; i < 256; ++i)
                {
                    const float s = 0.4f * std::sin (2.0f * static_cast<float> (kPi) * 1000.0f * static_cast<float> (i) / rate);
                    l[static_cast<std::size_t> (i)] = s;
                    r[static_cast<std::size_t> (i)] = -s;
                }
                sat.processBlock (l.data(), r.data(), 256, 0.6f, 0.6f, tone, 1.0f);
                for (float v : l)
                    CHECK (std::isfinite (v));
            }
        }
    }
}

TEST_CASE ("Stage 4: FxPrimitives LUTs, AdaaTanh, deterministic Granular, reset clearing", "[stage4][fx]")
{
    SECTION ("fastSin01, fastHann01, fastTanPi accuracy bounds")
    {
        double maxSinErr = 0.0;
        double maxHannErr = 0.0;
        for (int i = -1000; i <= 1000; ++i)
        {
            const float p = static_cast<float> (i) / 400.0f;
            const double err = std::abs (static_cast<double> (j37dsp::fx::fastSin01 (p))
                                         - std::sin (2.0 * kPi * static_cast<double> (p)));
            maxSinErr = std::max (maxSinErr, err);
        }
        for (int i = 0; i <= 1000; ++i)
        {
            const float p = static_cast<float> (i) / 1000.0f;
            const double expected = 0.5 - 0.5 * std::cos (2.0 * kPi * static_cast<double> (p));
            maxHannErr = std::max (maxHannErr, std::abs (static_cast<double> (j37dsp::fx::fastHann01 (p)) - expected));
        }
        double maxTanErr = 0.0;
        for (int i = 0; i <= 1000; ++i)
        {
            const float x = 0.45f * static_cast<float> (i) / 1000.0f;
            const double expected = std::tan (kPi * static_cast<double> (x));
            maxTanErr = std::max (maxTanErr, std::abs (static_cast<double> (j37dsp::fx::fastTanPi (x)) - expected));
        }
        CHECK (maxSinErr < 5.0e-4);
        CHECK (maxHannErr < 5.0e-4);
        CHECK (maxTanErr < 5.0e-4);
    }

    SECTION ("AdaaTanh double stability across [-18, +18] and tiny |dx|")
    {
        j37dsp::fx::AdaaTanh adaa;
        adaa.reset();
        (void) adaa.process (-18.0f);
        float prevOut = -2.0f;
        for (int i = -180; i <= 180; ++i)
        {
            const float x = static_cast<float> (i) * 0.1f;
            const float y = adaa.process (x);
            REQUIRE (std::isfinite (y));
            CHECK (y >= -1.0001f);
            CHECK (y <= 1.0001f);
            CHECK (y >= prevOut - 1.0e-5f);
            prevOut = y;
        }
        // Tiny delta singularity guard
        adaa.reset();
        const float y0 = adaa.process (0.5f);
        const float y1 = adaa.process (0.5f + 1.0e-7f);
        const float y2 = adaa.process (0.5f + 1.0e-5f);
        CHECK (std::isfinite (y0));
        CHECK (std::isfinite (y1));
        CHECK (std::isfinite (y2));
        CHECK (std::abs (y1 - std::tanh (0.5f)) < 1.0e-3f);
    }

    SECTION ("Granular determinism with explicit seed")
    {
        auto render = [] (unsigned seed)
        {
            j37dsp::fx::Granular g;
            g.prepare (48000.0);
            g.setSeed (seed);
            g.reset();
            std::vector<float> out (2048);
            for (int i = 0; i < 2048; ++i)
            {
                float l = 0.5f * std::sin (2.0f * static_cast<float> (kPi) * 330.0f * static_cast<float> (i) / 48000.0f);
                float r = -l;
                g.process (l, r, 0.8f);
                out[static_cast<std::size_t> (i)] = l;
            }
            return out;
        };

        const auto a = render (0x1234abcdU);
        const auto b = render (0x1234abcdU);
        REQUIRE (a == b);
    }

    SECTION ("Split FX reset clears tails cleanly")
    {
        j37dsp::fx::CombFilter comb;
        j37dsp::fx::Flanger flanger;
        j37dsp::fx::Phaser phaser;
        j37dsp::fx::Chorus chorus;
        j37dsp::fx::SpectralGate gate;

        comb.prepare (48000.0);
        flanger.prepare (48000.0);
        phaser.prepare (48000.0);
        chorus.prepare (48000.0);
        gate.prepare (48000.0);

        for (int i = 0; i < 512; ++i)
        {
            float l = (i == 0) ? 1.0f : 0.0f;
            float r = l;
            comb.process (l, r, 0.9f);
            flanger.process (l, r, 0.9f);
            phaser.process (l, r, 0.9f);
            chorus.process (l, r, 0.9f);
            gate.process (l, r, 0.9f);
        }

        comb.reset();
        flanger.reset();
        phaser.reset();
        chorus.reset();
        gate.reset();

        float l = 0.0f, r = 0.0f;
        comb.process (l, r, 0.9f);
        flanger.process (l, r, 0.9f);
        phaser.process (l, r, 0.9f);
        chorus.process (l, r, 0.9f);
        gate.process (l, r, 0.9f);
        CHECK (std::abs (l) < 1.0e-6f);
        CHECK (std::abs (r) < 1.0e-6f);
    }
}

TEST_CASE ("Stage 4: ModulationEngine macros, LFO shapes, env followers, bounds, intensity", "[stage4][mod]")
{
    mibox::ModulationEngine eng;
    eng.prepare (48000.0);
    eng.setSeed (0x42424242u);

    SECTION ("Bounded routes and creativeIntensity=0 zeroes all targets")
    {
        eng.setMacro (0, 1.0f);
        eng.setMacro (1, 1.0f);
        mibox::ModRoute r0;
        r0.enabled = true;
        r0.source = mibox::ModSource::macro0;
        r0.targetIndex = 3;
        r0.depth = 0.8f;
        r0.minBound = -0.5f;
        r0.maxBound = 0.5f;
        eng.setRoute (0, r0);

        mibox::ModRoute r1;
        r1.enabled = true;
        r1.source = mibox::ModSource::macro1;
        r1.targetIndex = 3;
        r1.depth = 0.9f;
        r1.minBound = -0.5f;
        r1.maxBound = 0.5f;
        eng.setRoute (1, r1);

        eng.setCreativeIntensity (1.0f);
        eng.processBlock (nullptr, nullptr, 256, 48000.0, 120.0);
        CHECK (eng.getOffset (3) == Catch::Approx (0.5f).margin (1.0e-5f));

        eng.setCreativeIntensity (0.0f);
        eng.processBlock (nullptr, nullptr, 256, 48000.0, 120.0);
        for (std::size_t t = 0; t < mibox::modMaxTargets; ++t)
            CHECK (std::abs (eng.getOffset (t)) <= 0.0f);
    }

    SECTION ("Deterministic S&H LFO and all 4 shapes stay within [-1, 1]")
    {
        eng.setLfoConfig (0, { 2.0f, false, 0.25f, mibox::ModLfoShape::sine });
        eng.setLfoConfig (1, { 2.0f, false, 0.25f, mibox::ModLfoShape::triangle });
        eng.setLfoConfig (2, { 2.0f, false, 0.25f, mibox::ModLfoShape::saw });
        eng.setLfoConfig (3, { 20.0f, false, 0.25f, mibox::ModLfoShape::sampleAndHold });

        auto runSh = [&eng] ()
        {
            eng.reset();
            std::vector<float> seq;
            for (int b = 0; b < 20; ++b)
            {
                eng.processBlock (nullptr, nullptr, 1024, 48000.0, 120.0);
                for (std::size_t l = 0; l < mibox::modLfoCount; ++l)
                {
                    CHECK (eng.lfos()[l] >= -1.0001f);
                    CHECK (eng.lfos()[l] <= 1.0001f);
                }
                seq.push_back (eng.lfos()[3]);
            }
            return seq;
        };

        const auto a = runSh();
        const auto b = runSh();
        REQUIRE (a == b);
    }

    SECTION ("Envelope follower rises on loud block and decays on silence")
    {
        eng.reset();
        eng.setEnvConfig (0, { 2.0f, 30.0f, 1.0f });
        std::vector<float> loud (1024, 0.8f);
        std::vector<float> silence (1024, 0.0f);
        eng.processBlock (loud.data(), loud.data(), 1024, 48000.0, 120.0);
        const float risen = eng.envelopes()[0];
        CHECK (risen > 0.5f);

        for (int b = 0; b < 8; ++b)
            eng.processBlock (silence.data(), silence.data(), 1024, 48000.0, 120.0);
        CHECK (eng.envelopes()[0] < risen * 0.1f);
    }
}

TEST_CASE ("Stage 4: ExciterProcessor bypass, band isolation, aliasing, multi-rate", "[stage4][exciter]")
{
    constexpr double sr = 48000.0;
    constexpr int n = 2048;

    SECTION ("Bit-exact 1x bypass and exact latency-aligned null at 2x/4x")
    {
        std::vector<float> orig (n);
        for (int i = 0; i < n; ++i)
            orig[static_cast<std::size_t> (i)] = 0.4f * static_cast<float> (std::sin (2.0 * kPi * 1000.0 * static_cast<double> (i) / sr));

        j37dsp::ExciterProcessor ex1;
        ex1.prepare (sr);
        ex1.setOversampleFactor (1);
        auto l1 = orig, r1 = orig;
        j37dsp::ExciterProcessor::Settings s;
        s.drive01 = 0.7f;
        s.mix01 = 0.0f;
        ex1.processBlock (l1.data(), r1.data(), n, s);
        REQUIRE (l1 == orig);

        s.mix01 = 1.0f;
        s.creativeIntensity01 = 0.0f;
        ex1.processBlock (l1.data(), r1.data(), n, s);
        REQUIRE (l1 == orig);

        for (int factor : { 2, 4 })
        {
            j37dsp::ExciterProcessor ex;
            ex.prepare (sr);
            ex.setOversampleFactor (factor);
            const int lat = ex.getLatencySamples();
            auto l = orig, r = orig;
            s.creativeIntensity01 = 0.0f;
            ex.processBlock (l.data(), r.data(), n, s);
            double maxErr = 0.0;
            for (int i = lat + 16; i < n; ++i)
                maxErr = std::max (maxErr, std::abs (static_cast<double> (l[static_cast<std::size_t> (i)] - orig[static_cast<std::size_t> (i - lat)])));
            CHECK (maxErr < 1.0e-5);
        }
    }

    SECTION ("Generates harmonics above crossover while keeping 200 Hz untouched")
    {
        j37dsp::ExciterProcessor ex;
        ex.prepare (sr);
        ex.setOversampleFactor (2);
        j37dsp::ExciterProcessor::Settings s;
        s.freqHz = 3500.0f;
        s.drive01 = 0.8f;
        s.harmonics01 = 0.0f; // even-order 2nd harmonic
        s.mix01 = 1.0f;

        std::vector<float> subL (n), subR (n);
        for (int i = 0; i < n; ++i)
            subL[static_cast<std::size_t> (i)] = subR[static_cast<std::size_t> (i)] = 0.4f * static_cast<float> (std::sin (2.0 * kPi * 200.0 * static_cast<double> (i) / sr));
        const double subInRms = rmsLevel (subL, 512, 1536);
        ex.processBlock (subL.data(), subR.data(), n, s);
        const double subOutRms = rmsLevel (subL, 512, 1536);
        const double subDiffDb = 20.0 * std::log10 (std::max (1.0e-9, subOutRms) / std::max (1.0e-9, subInRms));
        CHECK (std::abs (subDiffDb) < 0.2);

        ex.reset();
        std::vector<float> hiL (n), hiR (n);
        for (int i = 0; i < n; ++i)
            hiL[static_cast<std::size_t> (i)] = hiR[static_cast<std::size_t> (i)] = 0.4f * static_cast<float> (std::sin (2.0 * kPi * 4000.0 * static_cast<double> (i) / sr));
        ex.processBlock (hiL.data(), hiR.data(), n, s);
        const double h2 = dftMagnitude (hiL, 512, 1024, 8000.0, sr);
        const double h1 = dftMagnitude (hiL, 512, 1024, 4000.0, sr);
        CHECK (h2 > 0.01 * h1);
    }

    SECTION ("4x OS reduces 10 kHz aliasing vs 1x")
    {
        constexpr double freq = 10000.0;
        std::vector<float> in (n);
        for (int i = 0; i < n; ++i)
            in[static_cast<std::size_t> (i)] = 0.7f * static_cast<float> (std::sin (2.0 * kPi * freq * static_cast<double> (i) / sr));

        j37dsp::ExciterProcessor::Settings s;
        s.freqHz = 2500.0f;
        s.drive01 = 0.9f;
        s.harmonics01 = 0.5f;
        s.mix01 = 1.0f;

        auto l1 = in, r1 = in;
        j37dsp::ExciterProcessor ex1;
        ex1.prepare (sr);
        ex1.setOversampleFactor (1);
        ex1.processBlock (l1.data(), r1.data(), n, s);

        auto l4 = in, r4 = in;
        j37dsp::ExciterProcessor ex4;
        ex4.prepare (sr);
        ex4.setOversampleFactor (4);
        ex4.processBlock (l4.data(), r4.data(), n, s);

        CHECK (aliasEnergyDb (l4, 512, 1024, freq, sr) < aliasEnergyDb (l1, 512, 1024, freq, sr) - 10.0);
    }

    SECTION ("Multi-rate finite output")
    {
        for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            j37dsp::ExciterProcessor ex;
            ex.prepare (rate);
            ex.setOversampleFactor (2);
            std::vector<float> l (256, 0.2f), r (256, -0.2f);
            j37dsp::ExciterProcessor::Settings s;
            s.drive01 = 0.6f;
            s.mix01 = 0.8f;
            ex.processBlock (l.data(), r.data(), 256, s);
            for (float v : l)
                CHECK (std::isfinite (v));
        }
    }
}
