// Per-module bidirectional AUTO GAIN matcher, measured on signal.
//
// Source/DSP/ModuleAutoGain.h compares pre-module and post-module stereo RMS
// power with a 200 ms one-pole detector, clamps the correction to +-18 dB, and
// smooths the applied gain over 80 ms.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

#include "DSP/ModuleAutoGain.h"

namespace
{
int gFailures = 0;

void check (bool condition, const std::string& what)
{
    std::printf ("%s %s\n", condition ? "  ok  " : "FAILED", what.c_str());
    if (! condition)
        ++gFailures;
}

constexpr double kTwoPi = 6.283185307179586;

double dbOf (double gain)
{
    return 20.0 * std::log10 (std::max (1.0e-12, gain));
}

struct StereoTone
{
    double rate = 48000.0;
    double freq = 1000.0;
    double amp = 0.25;
    double phase = 0.0;

    std::array<float, 2> next() noexcept
    {
        const float l = static_cast<float> (amp * std::sin (phase));
        const float r = static_cast<float> (amp * std::sin (phase - 0.35));
        phase += kTwoPi * freq / rate;
        if (phase > kTwoPi)
            phase -= kTwoPi;
        return { l, r };
    }
};

void testIdleOffIsBitExact()
{
    j37dsp::ModuleAutoGain ag;
    ag.prepare (48000.0);
    StereoTone tone;
    float worstErr = 0.0f;
    for (int i = 0; i < 48000; ++i)
    {
        const auto in = tone.next();
        float outL = in[0] * 0.25f;
        float outR = in[1] * 0.25f;
        ag.processSample (in[0], in[1], outL, outR, 2, false);
        worstErr = std::max (worstErr, std::abs (outL - in[0] * 0.25f));
        worstErr = std::max (worstErr, std::abs (outR - in[1] * 0.25f));
    }
    check (worstErr == 0.0f && ! ag.isActive() && ag.getGain() == 1.0f,
           "disabled module auto gain is bit-exact unity");
}

void testBidirectionalMatch()
{
    const auto runGainTest = [] (double stageDb, double sr, const char* label)
    {
        j37dsp::ModuleAutoGain ag;
        ag.prepare (sr);
        StereoTone tone;
        tone.rate = sr;
        const float stageLin = static_cast<float> (std::pow (10.0, stageDb / 20.0));
        const int total = static_cast<int> (sr * 3.0);
        const int startMeasure = static_cast<int> (sr * 2.0);
        double inSq = 0.0;
        double outSq = 0.0;
        int n = 0;
        for (int i = 0; i < total; ++i)
        {
            const auto in = tone.next();
            float outL = in[0] * stageLin;
            float outR = in[1] * stageLin;
            ag.processSample (in[0], in[1], outL, outR, 2, true);
            if (i >= startMeasure)
            {
                inSq += static_cast<double> (in[0]) * in[0] + static_cast<double> (in[1]) * in[1];
                outSq += static_cast<double> (outL) * outL + static_cast<double> (outR) * outR;
                ++n;
            }
        }
        const double errDb = std::abs (dbOf (std::sqrt (outSq / n)) - dbOf (std::sqrt (inSq / n)));
        check (errDb < 0.15, std::string (label) + " matched within 0.15 dB (err=" + std::to_string (errDb) + " dB)");
    };

    runGainTest (-6.0, 48000.0, "-6 dB cut @ 48 kHz");
    runGainTest (+9.0, 48000.0, "+9 dB boost @ 48 kHz");
    runGainTest (-6.0, 96000.0, "-6 dB cut @ 96 kHz");
    runGainTest (+9.0, 96000.0, "+9 dB boost @ 96 kHz");
}

void testClampCeiling()
{
    j37dsp::ModuleAutoGain agCut;
    agCut.prepare (48000.0);
    j37dsp::ModuleAutoGain agBoost;
    agBoost.prepare (48000.0);
    for (int i = 0; i < 192000; ++i)
    {
        float oL1 = 0.01f, oR1 = 0.01f;
        agCut.processSample (0.5f, 0.5f, oL1, oR1, 2, true); // -34 dB loss
        float oL2 = 4.0f, oR2 = 4.0f;
        agBoost.processSample (0.05f, 0.05f, oL2, oR2, 2, true); // +38 dB boost
    }
    check (std::abs (agCut.getGainDb() - 18.0f) < 0.15f,
           "large cut clamps restoration at +18 dB (" + std::to_string (agCut.getGainDb()) + " dB)");
    check (std::abs (agBoost.getGainDb() + 18.0f) < 0.15f,
           "large boost clamps attenuation at -18 dB (" + std::to_string (agBoost.getGainDb()) + " dB)");
}

void testSilenceAndNonFiniteHold()
{
    j37dsp::ModuleAutoGain ag;
    ag.prepare (48000.0);
    for (int i = 0; i < 96000; ++i)
    {
        float oL = 0.125f, oR = 0.125f;
        ag.processSample (0.25f, 0.25f, oL, oR, 2, true);
    }
    const float held = ag.getGain();
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    for (int i = 0; i < 48000; ++i)
    {
        float oL = 0.0f, oR = 0.0f;
        ag.processSample (0.0f, 0.0f, oL, oR, 2, true);
    }
    check (std::abs (ag.getGain() - held) < 1.0e-4f,
           "silence holds converged gain instead of ramping");
    for (int i = 0; i < 4096; ++i)
    {
        float oL = nan, oR = inf;
        ag.processSample (nan, inf, oL, oR, 2, true);
    }
    check (std::isfinite (ag.getGain()) && std::abs (ag.getGain() - held) < 1.0e-4f,
           "non-finite powers hold converged gain");
}

void testDisengageRampsBackToUnity()
{
    j37dsp::ModuleAutoGain ag;
    ag.prepare (48000.0);
    for (int i = 0; i < 96000; ++i)
    {
        float oL = 0.125f, oR = 0.125f;
        ag.processSample (0.25f, 0.25f, oL, oR, 2, true);
    }
    const float startGain = ag.getGain();
    float oL = 0.25f, oR = 0.25f;
    ag.processSample (0.25f, 0.25f, oL, oR, 2, false);
    check (ag.getGain() < startGain && ag.getGain() > 1.0f,
           "disengage ramps smoothly rather than snapping to 1.0");
    for (int i = 0; i < 96000; ++i)
    {
        float l = 0.25f, r = 0.25f;
        ag.processSample (0.25f, 0.25f, l, r, 2, false);
    }
    check (! ag.isActive() && ag.getGain() == 1.0f,
           "disengage settles at exact unity 1.0f and goes idle");
}

void testBlockMatchesSample()
{
    j37dsp::ModuleAutoGain agSample;
    j37dsp::ModuleAutoGain agBlock;
    agSample.prepare (48000.0);
    agBlock.prepare (48000.0);
    constexpr int N = 2048;
    std::vector<float> preL (N), preR (N), outLS (N), outRS (N), outLB (N), outRB (N);
    StereoTone tone;
    for (int i = 0; i < N; ++i)
    {
        const auto in = tone.next();
        preL[static_cast<std::size_t> (i)] = in[0];
        preR[static_cast<std::size_t> (i)] = in[1];
        outLS[static_cast<std::size_t> (i)] = outLB[static_cast<std::size_t> (i)] = in[0] * 0.5f;
        outRS[static_cast<std::size_t> (i)] = outRB[static_cast<std::size_t> (i)] = in[1] * 0.5f;
        agSample.processSample (in[0], in[1], outLS[static_cast<std::size_t> (i)],
                                outRS[static_cast<std::size_t> (i)], 2, true);
    }
    agBlock.processBlock (preL.data(), preR.data(), outLB.data(), outRB.data(), N, 2, true);
    float maxErr = 0.0f;
    for (int i = 0; i < N; ++i)
        maxErr = std::max ({ maxErr,
                             std::abs (outLS[static_cast<std::size_t> (i)] - outLB[static_cast<std::size_t> (i)]),
                             std::abs (outRS[static_cast<std::size_t> (i)] - outRB[static_cast<std::size_t> (i)]) });
    check (maxErr == 0.0f, "processBlock matches processSample bit-for-bit");
}
} // namespace

int main()
{
    std::printf ("module auto gain\n");
    testIdleOffIsBitExact();
    testBidirectionalMatch();
    testClampCeiling();
    testSilenceAndNonFiniteHold();
    testDisengageRampsBackToUnity();
    testBlockMatchesSample();

    if (gFailures != 0)
    {
        std::printf ("\n%d check(s) failed\n", gFailures);
        return 1;
    }
    std::printf ("\nall checks passed\n");
    return 0;
}
