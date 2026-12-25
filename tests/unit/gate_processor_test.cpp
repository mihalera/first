// =============================================================================
//  Unit tests for standalone GateProcessor - Source/DSP/GateProcessor.h.
// =============================================================================
#include "shim.h"

#include "DSP/GateProcessor.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace
{
    double rmsWindow (const std::vector<float>& buf, std::size_t start, std::size_t end)
    {
        double sum = 0.0;
        for (std::size_t i = start; i < end; ++i)
            sum += static_cast<double> (buf[i]) * static_cast<double> (buf[i]);
        return std::sqrt (sum / static_cast<double> (end - start));
    }

    std::vector<float> makeSine (double freqHz, double sr, std::size_t n, float amp)
    {
        std::vector<float> out (n);
        for (std::size_t i = 0; i < n; ++i)
            out[i] = amp * static_cast<float> (std::sin (6.28318530717958647692 * freqHz * static_cast<double> (i) / sr));
        return out;
    }
} // namespace

TEST_CASE("GateProcessor: bit-exact bypass when threshold is at -80 dB with no lookahead")
{
    j37dsp::GateProcessor gate;
    gate.prepare (48000.0);
    j37dsp::GateProcessor::Settings s;
    s.thresholdDb = -80.0f;
    s.lookaheadMs = 0.0f;
    s.flipListen = false;
    const auto c = j37dsp::GateProcessor::computeBlockCoeffs (48000.0, s);

    auto l = makeSine (440.0, 48000.0, 1024, 0.25f);
    auto r = l;
    const auto orig = l;
    for (std::size_t i = 0; i < l.size(); ++i)
        gate.processFrame (l[i], r[i], 2, s, 1.0f, c);

    CHECK (l == orig);
    CHECK (r == orig);
}

TEST_CASE("GateProcessor: closes below threshold respecting range and opens above")
{
    constexpr double sr = 48000.0;
    j37dsp::GateProcessor gate;
    gate.prepare (sr);
    j37dsp::GateProcessor::Settings s;
    s.thresholdDb = -20.0f;
    s.rangeDb = -40.0f;
    s.hysteresisDb = 4.0f;
    s.attackMs = 0.5f;
    s.holdMs = 5.0f;
    s.releaseMs = 20.0f;
    const auto c = j37dsp::GateProcessor::computeBlockCoeffs (sr, s);

    // Quiet signal at ~-34 dBFS should attenuate sharply.
    auto ql = makeSine (440.0, sr, 9600, 0.02f);
    auto qr = ql;
    for (std::size_t i = 0; i < ql.size(); ++i)
        gate.processFrame (ql[i], qr[i], 2, s, 1.0f, c);
    CHECK (rmsWindow (ql, 6000, 9600) < rmsWindow (makeSine (440.0, sr, 9600, 0.02f), 6000, 9600) * 0.1);

    // Loud signal at ~-6 dBFS should pass at full level.
    auto ll = makeSine (440.0, sr, 9600, 0.5f);
    auto lr = ll;
    const auto lorig = ll;
    for (std::size_t i = 0; i < ll.size(); ++i)
        gate.processFrame (ll[i], lr[i], 2, s, 1.0f, c);
    CHECK (rmsWindow (ll, 4800, 9600) > rmsWindow (lorig, 4800, 9600) * 0.98);
}

TEST_CASE("GateProcessor: hold keeps gate open during brief dip below threshold")
{
    constexpr double sr = 48000.0;
    j37dsp::GateProcessor gate;
    gate.prepare (sr);
    j37dsp::GateProcessor::Settings s;
    s.thresholdDb = -18.0f;
    s.rangeDb = -80.0f;
    s.holdMs = 80.0f;
    s.releaseMs = 15.0f;
    const auto c = j37dsp::GateProcessor::computeBlockCoeffs (sr, s);

    // 100 ms loud then 50 ms quiet (lets 25 ms detector dip below -18 dB while still inside 80 ms hold).
    auto l = makeSine (440.0, sr, 7200, 0.5f);
    for (std::size_t i = 4800; i < 7200; ++i)
        l[i] *= 0.05f;
    auto r = l;
    for (std::size_t i = 0; i < l.size(); ++i)
        gate.processFrame (l[i], r[i], 2, s, 1.0f, c);
    CHECK (gate.getLastGateState() == j37dsp::GateProcessor::GateState::hold);
}

TEST_CASE("GateProcessor: Expander, Duck, SC HPF, Lookahead, and FLIP modes work")
{
    constexpr double sr = 48000.0;

    // 1. Duck mode attenuates loud signal above threshold.
    {
        j37dsp::GateProcessor gate;
        gate.prepare (sr);
        j37dsp::GateProcessor::Settings s;
        s.mode = j37dsp::GateProcessor::Mode::duck;
        s.thresholdDb = -20.0f;
        s.rangeDb = -24.0f;
        s.attackMs = 1.0f;
        s.holdMs = 10.0f;
        s.releaseMs = 40.0f;
        const auto c = j37dsp::GateProcessor::computeBlockCoeffs (sr, s);
        auto l = makeSine (440.0, sr, 9600, 0.5f);
        auto r = l;
        const auto orig = l;
        for (std::size_t i = 0; i < l.size(); ++i)
            gate.processFrame (l[i], r[i], 2, s, 1.0f, c);
        CHECK (rmsWindow (l, 4800, 9600) < rmsWindow (orig, 4800, 9600) * 0.25);
    }

    // 2. Expander smoothly attenuates quiet signal less aggressively than hard mute.
    {
        j37dsp::GateProcessor gate;
        gate.prepare (sr);
        j37dsp::GateProcessor::Settings s;
        s.mode = j37dsp::GateProcessor::Mode::expander;
        s.thresholdDb = -12.0f;
        s.rangeDb = -60.0f;
        s.holdMs = 0.0f;
        s.releaseMs = 20.0f;
        const auto c = j37dsp::GateProcessor::computeBlockCoeffs (sr, s);
        auto l = makeSine (440.0, sr, 9600, 0.125f); // ~-18 dBFS (6 dB under thresh)
        auto r = l;
        const auto orig = l;
        for (std::size_t i = 0; i < l.size(); ++i)
            gate.processFrame (l[i], r[i], 2, s, 1.0f, c);
        const double ratio = rmsWindow (l, 6000, 9600) / rmsWindow (orig, 6000, 9600);
        CHECK (ratio < 0.5);
        CHECK (ratio > 0.02);
    }

    // 3. Sidechain HPF ignores sub-bass rumble so gate stays closed.
    {
        j37dsp::GateProcessor gate;
        gate.prepare (sr);
        j37dsp::GateProcessor::Settings s;
        s.thresholdDb = -20.0f;
        s.rangeDb = -40.0f;
        s.scHpfHz = 1000.0f;
        s.holdMs = 0.0f;
        s.releaseMs = 15.0f;
        const auto c = j37dsp::GateProcessor::computeBlockCoeffs (sr, s);
        auto l = makeSine (60.0, sr, 9600, 0.5f);
        auto r = l;
        const auto orig = l;
        for (std::size_t i = 0; i < l.size(); ++i)
            gate.processFrame (l[i], r[i], 2, s, 1.0f, c);
        CHECK (rmsWindow (l, 6000, 9600) < rmsWindow (orig, 6000, 9600) * 0.2);
    }

    // 4. Lookahead reports exact sample count and FLIP outputs removed signal.
    {
        CHECK (j37dsp::GateProcessor::lookaheadSamplesFor (48000.0, 5.0f) == 240);
        CHECK (j37dsp::GateProcessor::lookaheadSamplesFor (48000.0, 0.0f) == 0);

        j37dsp::GateProcessor gate;
        gate.prepare (sr);
        j37dsp::GateProcessor::Settings s;
        s.thresholdDb = -10.0f;
        s.rangeDb = -60.0f;
        s.holdMs = 0.0f;
        s.releaseMs = 10.0f;
        s.flipListen = true;
        const auto c = j37dsp::GateProcessor::computeBlockCoeffs (sr, s);
        auto l = makeSine (440.0, sr, 9600, 0.05f); // well below thresh -> mostly removed -> loud FLIP!
        auto r = l;
        const auto orig = l;
        for (std::size_t i = 0; i < l.size(); ++i)
            gate.processFrame (l[i], r[i], 2, s, 1.0f, c);
        CHECK (rmsWindow (l, 6000, 9600) > rmsWindow (orig, 6000, 9600) * 0.9);
    }

    // 5. All sample rates 44.1..192 kHz stay finite.
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        j37dsp::GateProcessor gate;
        gate.prepare (rate);
        j37dsp::GateProcessor::Settings s;
        s.thresholdDb = -24.0f;
        s.lookaheadMs = 5.0f;
        s.scHpfHz = 120.0f;
        s.scLpfHz = 8000.0f;
        const auto c = j37dsp::GateProcessor::computeBlockCoeffs (rate, s);
        auto l = makeSine (500.0, rate, 2048, 0.3f);
        auto r = l;
        for (std::size_t i = 0; i < l.size(); ++i)
        {
            gate.processFrame (l[i], r[i], 2, s, 1.0f, c);
            REQUIRE (std::isfinite (l[i]));
        }
    }
}
