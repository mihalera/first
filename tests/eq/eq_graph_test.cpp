#include "DSP/ParametricEq.h"
#include "GUI/FormFactor.h"
#include "Graph/ChainModel.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace
{
    int failures = 0;

    void expect (bool cond, const char* msg)
    {
        if (! cond)
        {
            std::fprintf (stderr, "FAIL: %s\n", msg);
            ++failures;
        }
    }

    double measureSineResponseDb (mibox::ParametricEq& eq, double sampleRate, double freqHz)
    {
        constexpr int settleBlocks = 16;
        constexpr int measureBlocks = 8;
        constexpr int blockSize = 256;
        constexpr double twoPi = 6.283185307179586476925286766559;

        std::vector<float> left (blockSize, 0.0f);
        std::vector<float> right (blockSize, 0.0f);
        float* chans[2] { left.data(), right.data() };

        double phase = 0.0;
        const double inc = twoPi * freqHz / sampleRate;
        double inPower = 0.0;
        double outPower = 0.0;

        for (int b = 0; b < settleBlocks + measureBlocks; ++b)
        {
            for (int i = 0; i < blockSize; ++i)
            {
                const float s = static_cast<float> (std::sin (phase));
                left[static_cast<std::size_t> (i)] = s;
                right[static_cast<std::size_t> (i)] = s;
                if (b >= settleBlocks)
                    inPower += static_cast<double> (s) * static_cast<double> (s);
                phase += inc;
            }

            eq.processBlock (chans, 2, blockSize);

            if (b >= settleBlocks)
            {
                for (int i = 0; i < blockSize; ++i)
                {
                    const double y = static_cast<double> (left[static_cast<std::size_t> (i)]);
                    outPower += y * y;
                }
            }
        }

        if (inPower <= 1.0e-18 || outPower <= 1.0e-18)
            return -120.0;
        return 10.0 * std::log10 (outPower / inPower);
    }

    void testParametricEqFlatBitExact()
    {
        mibox::ParametricEq eq;
        eq.prepare (48000.0);
        eq.setParams (mibox::ParametricEqParams::makeDefault(), true);
        expect (eq.isFlat(), "default ParametricEq must be flat bypass");

        constexpr int n = 128;
        std::vector<float> origL (n), origR (n), bufL (n), bufR (n);
        for (int i = 0; i < n; ++i)
        {
            origL[static_cast<std::size_t> (i)] = std::sin (0.13f * static_cast<float> (i));
            origR[static_cast<std::size_t> (i)] = std::cos (0.21f * static_cast<float> (i));
        }
        bufL = origL;
        bufR = origR;
        float* chans[2] { bufL.data(), bufR.data() };
        eq.processBlock (chans, 2, n);

        expect (std::memcmp (origL.data(), bufL.data(), sizeof (float) * n) == 0,
                "flat ParametricEq left channel must be bit-exact");
        expect (std::memcmp (origR.data(), bufR.data(), sizeof (float) * n) == 0,
                "flat ParametricEq right channel must be bit-exact");
    }

    void testParametricEqResponseMatchesCurve()
    {
        for (const double sr : { 48000.0, 96000.0, 192000.0 })
        {
            mibox::ParametricEq eq;
            eq.prepare (sr);

            auto p = mibox::ParametricEqParams::makeDefault();
            p.bands[2] = { 1000.0f, 12.0f, 1.5f, mibox::EqBandType::bell, true };
            eq.setParams (p, true);

            const double predicted = eq.magnitudeDb (1000.0);
            const double measured = measureSineResponseDb (eq, sr, 1000.0);
            expect (std::abs (predicted - 12.0) < 0.05, "bell predicted gain at center ~ +12 dB");
            expect (std::abs (measured - predicted) < 0.5,
                    "bell measured response matches magnitudeDb within 0.5 dB");

            // High-pass 12 dB/oct check: 50 Hz with 200 Hz HP should drop ~24 dB
            p = mibox::ParametricEqParams::makeDefault();
            p.bands[0] = { 200.0f, 0.0f, 0.707f, mibox::EqBandType::highPass, true };
            eq.setParams (p, true);
            const double hpPred = eq.magnitudeDb (50.0);
            const double hpMeas = measureSineResponseDb (eq, sr, 50.0);
            expect (hpPred < -20.0 && std::abs (hpMeas - hpPred) < 0.8,
                    "HP 12 dB/oct attenuation matches predicted curve");

            // Notch check at 1 kHz
            p = mibox::ParametricEqParams::makeDefault();
            p.bands[2] = { 1000.0f, 0.0f, 4.0f, mibox::EqBandType::notch, true };
            eq.setParams (p, true);
            const double notchMeas = measureSineResponseDb (eq, sr, 1000.0);
            expect (notchMeas < -30.0, "notch attenuates center frequency strongly");
        }
    }

    void testTwelveBandsHighQStability()
    {
        for (const double sr : { 48000.0, 96000.0, 192000.0 })
        {
            mibox::ParametricEq eq;
            eq.prepare (sr);
            auto p = mibox::ParametricEqParams::makeDefault();
            p.activeBands = 12;
            for (std::size_t i = 0; i < 12; ++i)
            {
                p.bands[i].freqHz = 60.0f * std::pow (1.55f, static_cast<float> (i));
                p.bands[i].gainDb = (i % 2 == 0) ? 6.0f : -6.0f;
                p.bands[i].q = (i % 3 == 0) ? 18.0f : 0.1f;
                p.bands[i].type = mibox::EqBandType::bell;
                p.bands[i].enabled = true;
            }
            eq.setParams (p, false); // test smoothed transition from flat -> 12 bands

            constexpr int n = 256;
            std::vector<float> l (n, 0.0f), r (n, 0.0f);
            l[0] = 1.0f;
            r[0] = -1.0f;
            float* chans[2] { l.data(), r.data() };

            for (int blk = 0; blk < 16; ++blk)
            {
                eq.processBlock (chans, 2, n);
                for (int i = 0; i < n; ++i)
                {
                    expect (std::isfinite (l[static_cast<std::size_t> (i)])
                            && std::isfinite (r[static_cast<std::size_t> (i)]),
                            "12-band extreme Q output remains finite");
                }
            }
        }
    }

    void testChainModelAndFormFactor()
    {
        mibox::ModuleKind parsed = mibox::ModuleKind::tape;
        expect (mibox::parseModuleKind ("ins_eq", parsed) && parsed == mibox::ModuleKind::insertEq,
                "parseModuleKind round-trips ins_eq");
        expect (mibox::isInsertKind (mibox::ModuleKind::insertEq)
                && ! mibox::isCoreKind (mibox::ModuleKind::insertEq),
                "insert kind classification");

        std::vector<mibox::ChainEntry> validCore;
        for (int k = 0; k < static_cast<int> (mibox::coreKindCount); ++k)
            validCore.push_back ({ static_cast<mibox::ModuleKind> (k), 0, false });
        expect (mibox::isValidCoreOrder (validCore), "all 10 core kinds pass isValidCoreOrder");
        validCore.pop_back();
        expect (! mibox::isValidCoreOrder (validCore), "missing core kind fails isValidCoreOrder");

        // Multi-form-factor resolution checks
        j37panel::phoneLayoutRenderOverride = false;
        expect (mibox::ui::resolveFormFactor (1440, 1000) == mibox::ui::UiFormFactor::desktopLarge,
                "1440x1000 resolves desktopLarge");
        expect (mibox::ui::resolveFormFactor (1180, 760) == mibox::ui::UiFormFactor::desktopStandard,
                "1180x760 resolves desktopStandard");
        expect (mibox::ui::resolveFormFactor (780, 664) == mibox::ui::UiFormFactor::desktopCompact,
                "780x664 resolves desktopCompact");

        j37panel::phoneLayoutRenderOverride = true;
        expect (mibox::ui::resolveFormFactor (390, 844) == mibox::ui::UiFormFactor::phonePortrait,
                "390x844 with override resolves phonePortrait");
        expect (mibox::ui::resolveFormFactor (915, 412) == mibox::ui::UiFormFactor::phoneLandscape,
                "915x412 with override resolves phoneLandscape");
        const auto phoneTokens = mibox::ui::tokensForFormFactor (mibox::ui::UiFormFactor::phonePortrait);
        expect (phoneTokens.minTouchTarget >= 44 && phoneTokens.eqNodeHitRadius >= 32,
                "phonePortrait tokens enforce touch target >= 44 px and EQ hit radius >= 32 px");
        j37panel::phoneLayoutRenderOverride = false;
    }
}

int main()
{
    testParametricEqFlatBitExact();
    testParametricEqResponseMatchesCurve();
    testTwelveBandsHighQStability();
    testChainModelAndFormFactor();

    if (failures != 0)
    {
        std::fprintf (stderr, "eq_graph_test: %d failure(s)\n", failures);
        return 1;
    }
    std::printf ("eq_graph_test: all assertions passed\n");
    return 0;
}
