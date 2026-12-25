// =============================================================================
//  Unit tests for AntiResonantProcessor, StereoCompressor::Topology::tube,
//  and DelayTime 14-division BPM sync mapping.
// =============================================================================
#include "shim.h"

#include "DSP/AntiResonantProcessor.h"
#include "DSP/DelayTime.h"
#include "DSP/StandardCompressor.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace
{
    double computeRms (const std::vector<float>& buf, std::size_t start, std::size_t end)
    {
        double sum = 0.0;
        const std::size_t n = end - start;
        for (std::size_t i = start; i < end; ++i)
            sum += static_cast<double> (buf[i]) * static_cast<double> (buf[i]);
        return n > 0 ? std::sqrt (sum / static_cast<double> (n)) : 0.0;
    }

    double computeToneMag (const std::vector<float>& buf, double freqHz, double sr,
                           std::size_t start, std::size_t end)
    {
        constexpr double twoPi = 6.28318530717958647692;
        double re = 0.0;
        double im = 0.0;
        const std::size_t n = end - start;
        for (std::size_t i = start; i < end; ++i)
        {
            const double ph = twoPi * freqHz * static_cast<double> (i) / sr;
            re += static_cast<double> (buf[i]) * std::cos (ph);
            im -= static_cast<double> (buf[i]) * std::sin (ph);
        }
        return n > 0 ? (2.0 * std::hypot (re, im) / static_cast<double> (n)) : 0.0;
    }
} // namespace

TEST_CASE("AntiResonantProcessor: bit-exact bypass when depth is zero")
{
    j37dsp::AntiResonantProcessor proc;
    proc.prepare (48000.0);

    std::vector<float> left (1024), right (1024), origL (1024), origR (1024);
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        left[i] = 0.4f * std::sin (0.13f * static_cast<float> (i));
        right[i] = -0.35f * std::cos (0.09f * static_cast<float> (i));
    }
    origL = left;
    origR = right;

    j37dsp::AntiResonantProcessor::Settings s;
    s.depth01 = 0.0f;
    s.deltaListen = false;
    REQUIRE (proc.getLatencySamples (s.depth01, s.deltaListen) == 0);

    proc.processBlock (left.data(), right.data(), static_cast<int> (left.size()), s);
    CHECK (left == origL);
    CHECK (right == origR);
}

TEST_CASE("AntiResonantProcessor: DELTA nulls at depth zero and isolates resonance when active")
{
    constexpr double sr = 48000.0;
    constexpr std::size_t total = 8192;
    j37dsp::AntiResonantProcessor proc;
    proc.prepare (sr);

    std::vector<float> left (total), right (total);
    for (std::size_t i = 0; i < total; ++i)
    {
        const float x = 0.35f * std::sin (2.0 * 3.14159265358979323846 * 2400.0 * static_cast<double> (i) / sr);
        left[i] = x;
        right[i] = x;
    }

    j37dsp::AntiResonantProcessor::Settings s;
    s.depth01 = 0.0f;
    s.deltaListen = true;
    REQUIRE (proc.getLatencySamples (s.depth01, s.deltaListen) == 1024);
    proc.processBlock (left.data(), right.data(), static_cast<int> (total), s);

    float maxResidual = 0.0f;
    for (std::size_t i = 2048; i < total; ++i)
        maxResidual = std::max (maxResidual, std::abs (left[i]));
    CHECK (maxResidual < 1.0e-4f);

    proc.reset();
    for (std::size_t i = 0; i < total; ++i)
    {
        const float x = 0.35f * std::sin (2.0 * 3.14159265358979323846 * 2400.0 * static_cast<double> (i) / sr);
        left[i] = x;
        right[i] = x;
    }
    s.depth01 = 0.9f;
    s.deltaListen = true;
    proc.processBlock (left.data(), right.data(), static_cast<int> (total), s);
    CHECK (computeRms (left, 4096, total) > 0.05);
}

TEST_CASE("AntiResonantProcessor: cuts resonant peak while sparing broadband signal")
{
    constexpr double sr = 48000.0;
    constexpr std::size_t total = 16384;
    constexpr double resHz = 2400.0;
    constexpr double twoPi = 6.28318530717958647692;

    std::uint32_t rng = 0x12345678u;
    auto nextWhite = [&rng]() noexcept
    {
        rng = rng * 1664525u + 1013904223u;
        return (static_cast<float> (rng >> 8) / 8388608.0f) - 1.0f;
    };

    std::vector<float> dryNoise (total), dryMix (total);
    for (std::size_t i = 0; i < total; ++i)
    {
        const float n = 0.06f * nextWhite();
        const float res = 0.45f * static_cast<float> (std::sin (twoPi * resHz * static_cast<double> (i) / sr));
        dryNoise[i] = n;
        dryMix[i] = n + res;
    }

    j37dsp::AntiResonantProcessor proc;
    proc.prepare (sr);
    j37dsp::AntiResonantProcessor::Settings s;
    s.depth01 = 0.95f;
    s.sharpness01 = 0.85f;
    s.selectivity01 = 0.4f;
    s.attackMs = 4.0f;
    s.releaseMs = 120.0f;
    s.hardMode = true;

    std::vector<float> wetMixL = dryMix, wetMixR = dryMix;
    proc.processBlock (wetMixL.data(), wetMixR.data(), static_cast<int> (total), s);

    const double dryResMag = computeToneMag (dryMix, resHz, sr, 6000, total);
    const double wetResMag = computeToneMag (wetMixL, resHz, sr, 6000, total);
    const double cutDb = 20.0 * std::log10 (std::max (1.0e-6, dryResMag) / std::max (1.0e-6, wetResMag));
    CHECK (cutDb >= 8.0);
    CHECK (proc.getLivePeakReductionDb() < -6.0f);

    // Broadband noise alone must lose < 1.5 dB.
    proc.reset();
    std::vector<float> wetNoiseL = dryNoise, wetNoiseR = dryNoise;
    proc.processBlock (wetNoiseL.data(), wetNoiseR.data(), static_cast<int> (total), s);
    const double dryNoiseRms = computeRms (dryNoise, 6000, total);
    const double wetNoiseRms = computeRms (wetNoiseL, 6000, total);
    const double noiseLossDb = 20.0 * std::log10 (std::max (1.0e-6, dryNoiseRms) / std::max (1.0e-6, wetNoiseRms));
    CHECK (noiseLossDb < 1.5);
}

TEST_CASE("AntiResonantProcessor: Soft vs Hard differ and all sample rates stay finite")
{
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        j37dsp::AntiResonantProcessor proc;
        proc.prepare (sr);
        std::vector<float> l (4096), r (4096);
        for (std::size_t i = 0; i < l.size(); ++i)
        {
            const float x = 0.5f * std::sin (6.2831853f * 1800.0f * static_cast<float> (i) / static_cast<float> (sr));
            l[i] = x;
            r[i] = x;
        }
        j37dsp::AntiResonantProcessor::Settings s;
        s.depth01 = 0.8f;
        proc.processBlock (l.data(), r.data(), static_cast<int> (l.size()), s);
        for (std::size_t i = 0; i < l.size(); ++i)
            REQUIRE (std::isfinite (l[i]));
    }

    j37dsp::AntiResonantProcessor softP, hardP;
    softP.prepare (48000.0);
    hardP.prepare (48000.0);
    std::vector<float> sl (8192), sr (8192), hl (8192), hr (8192);
    for (std::size_t i = 0; i < sl.size(); ++i)
    {
        const float x = 0.45f * std::sin (6.2831853f * 2400.0f * static_cast<float> (i) / 48000.0f);
        sl[i] = sr[i] = hl[i] = hr[i] = x;
    }
    j37dsp::AntiResonantProcessor::Settings s;
    s.depth01 = 0.85f;
    s.hardMode = false;
    softP.processBlock (sl.data(), sr.data(), static_cast<int> (sl.size()), s);
    s.hardMode = true;
    hardP.processBlock (hl.data(), hr.data(), static_cast<int> (hl.size()), s);

    double maxDiff = 0.0;
    for (std::size_t i = 2048; i < sl.size(); ++i)
        maxDiff = std::max (maxDiff, static_cast<double> (std::abs (sl[i] - hl[i])));
    CHECK (maxDiff > 1.0e-3);
}

TEST_CASE("StereoCompressor: Tube Vari-Mu topology compresses smoothly and stays finite")
{
    StereoCompressor comp;
    comp.prepare (48000.0);
    StereoCompressor::Settings s;
    s.topology = StereoCompressor::Topology::tube;
    s.thresholdDb = -20.0f;
    s.ratio = 4.0f;
    s.attackMs = 15.0f;
    s.releaseMs = 200.0f;
    s.makeupDb = 0.0f;

    constexpr int n = 8192;
    std::vector<float> l (n), r (n);
    for (int i = 0; i < n; ++i)
    {
        const float x = 0.6f * std::sin (6.2831853f * 440.0f * static_cast<float> (i) / 48000.0f);
        l[static_cast<std::size_t> (i)] = x;
        r[static_cast<std::size_t> (i)] = x;
    }
    const auto coeffs = StereoCompressor::computeBlockCoeffs (48000.0, s);
    for (int i = 0; i < n; ++i)
        comp.processFrame (l[static_cast<std::size_t> (i)], r[static_cast<std::size_t> (i)], 2, s, coeffs);

    const double inRms = 0.6 / std::sqrt (2.0);
    const double outRms = computeRms (l, 4096, static_cast<std::size_t> (n));
    CHECK (std::isfinite (outRms));
    CHECK (outRms < inRms * 0.85);
}

TEST_CASE("DelayTime: 14-division BPM sync mapping is exact and round-trips")
{
    REQUIRE (j37delay::numSyncDivisions == 14);
    CHECK (j37delay::syncDivisionMs (8, 120.0) == Catch::Approx (500.0f).margin (0.01f));  // 1/4 @ 120
    CHECK (j37delay::syncDivisionMs (9, 120.0) == Catch::Approx (750.0f).margin (0.01f));  // 1/4D @ 120
    CHECK (j37delay::syncDivisionMs (5, 120.0) == Catch::Approx (250.0f).margin (0.01f));  // 1/8 @ 120
    CHECK (j37delay::syncDivisionMs (13, 120.0) == Catch::Approx (2000.0f).margin (0.01f)); // 1/1 @ 120
    CHECK (j37delay::syncDivisionMs (8, 90.0) == Catch::Approx (666.666f).margin (0.1f));  // 1/4 @ 90

    for (int d = 0; d < j37delay::numSyncDivisions; ++d)
    {
        const float snapped = j37delay::syncDivisionSnappedDelayMs (d);
        CHECK (j37delay::syncDivisionIndexFromDelayMs (snapped) == d);
        CHECK (j37delay::syncDivisionLabel (d) != nullptr);
    }
}
