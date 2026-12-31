// =============================================================================
//  Stage 5 Catch2 unit tests:
//    - UnmaskProcessor: disconnected bypass, selective external-SC ducking,
//      DELTA audition.
//    - MultibandDynamics: 3-band and 6-band exact-phase LR4 reconstruction
//      (<= 0.02 dB), Pro-MB precision compression/solo/external SC, OTT
//      expressive upward/downward + silence floor protection, multi-rate.
//    - ParametricEq Stage 5: external SC dynamic EQ + disconnected fallback,
//      Spatial EQ boost early reflections + Side-weighted cuts, mono-compatibility
//      stereo correlation meter.
// =============================================================================
#include "shim.h"

#include "DSP/MultibandDynamics.h"
#include "DSP/ParametricEq.h"
#include "DSP/UnmaskProcessor.h"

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

double hannRmsDb (const std::vector<float>& x, std::size_t start, std::size_t end)
{
    double num = 0.0;
    double den = 0.0;
    const std::size_t n = end > start ? (end - start) : 1u;
    for (std::size_t i = 0; i < n; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * static_cast<double> (i)
                                               / static_cast<double> (n > 1u ? n - 1u : 1u));
        const double s = static_cast<double> (x[start + i]) * w;
        num += s * s;
        den += w * w;
    }
    return 10.0 * std::log10 (std::max (1.0e-24, num / std::max (1.0e-12, den)));
}

std::vector<float> makeSine (int n, double freqHz, double amp, double sr, double phaseRad = 0.0)
{
    std::vector<float> v (static_cast<std::size_t> (n));
    for (int i = 0; i < n; ++i)
        v[static_cast<std::size_t> (i)] = static_cast<float> (
            amp * std::sin (2.0 * kPi * freqHz * static_cast<double> (i) / sr + phaseRad));
    return v;
}
} // namespace

TEST_CASE ("Stage 5: UnmaskProcessor bypass, external SC ducking, DELTA", "[stage5][unmask]")
{
    constexpr double sr = 48000.0;
    constexpr int n = 8192;

    j37dsp::UnmaskProcessor unmask;
    unmask.prepare (sr);
    j37dsp::UnmaskProcessor::Settings s;
    s.amount01 = 1.0f;
    s.maxCutDb = 12.0f;
    s.sensitivityDb = -24.0f;
    s.attackMs = 2.0f;
    s.releaseMs = 80.0f;
    s.mix01 = 1.0f;

    SECTION ("Disconnected sidechain passes dry bit-exact")
    {
        auto orig = makeSine (n, 1000.0, 0.5, sr);
        auto l = orig, r = orig;
        unmask.processBlock (l.data(), r.data(), n, nullptr, nullptr, s);
        REQUIRE (l == orig);
        REQUIRE (r == orig);
        CHECK (! unmask.isSidechainActive());
    }

    SECTION ("1 kHz external SC ducks 1 kHz main while leaving 120 Hz steady")
    {
        auto sc = makeSine (n, 1000.0, 0.5, sr); // -6 dBFS
        auto hiL = makeSine (n, 1000.0, 0.25, sr);
        auto hiR = hiL;
        const double hiInDb = rmsDb (hiL, 4096, 8192);
        unmask.processBlock (hiL.data(), hiR.data(), n, sc.data(), sc.data(), s);
        const double hiOutDb = rmsDb (hiL, 4096, 8192);
        CHECK (unmask.isSidechainActive());
        CHECK (hiOutDb <= hiInDb - 4.5);

        unmask.reset();
        auto loL = makeSine (n, 120.0, 0.25, sr);
        auto loR = loL;
        const double loInDb = rmsDb (loL, 4096, 8192);
        unmask.processBlock (loL.data(), loR.data(), n, sc.data(), sc.data(), s);
        const double loOutDb = rmsDb (loL, 4096, 8192);
        CHECK (std::abs (loOutDb - loInDb) < 1.0);
    }

    SECTION ("DELTA listen outputs carved-out signal")
    {
        auto sc = makeSine (n, 1000.0, 0.5, sr);
        auto l = makeSine (n, 1000.0, 0.25, sr);
        auto r = l;
        s.deltaListen = true;
        unmask.processBlock (l.data(), r.data(), n, sc.data(), sc.data(), s);
        CHECK (rmsLevel (l, 4096, 8192) > 0.05);
    }
}

TEST_CASE ("Stage 5: MultibandDynamics LR4 null, Pro-MB precision, OTT expressive", "[stage5][mb]")
{
    constexpr double sr = 48000.0;
    constexpr int n = 8192;

    SECTION ("Neutral 3-band and 6-band LR4 reconstruction <= 0.02 dB")
    {
        const double testFreqs[] { 60.0, 120.0, 250.0, 500.0, 1000.0, 2500.0, 5000.0, 10000.0, 14000.0 };
        for (int numBands : { 3, 6 })
        {
            j37dsp::MultibandDynamics mb;
            mb.prepare (sr);
            j37dsp::MultibandDynamics::Settings s;
            s.numBands = numBands;
            if (numBands == 3)
                s.crossoversHz = { 120.0f, 2500.0f, 6000.0f, 10000.0f, 14000.0f };
            else
                s.crossoversHz = { 100.0f, 320.0f, 1000.0f, 3200.0f, 10000.0f };
            for (std::size_t b = 0; b < j37dsp::MultibandDynamics::maxBands; ++b)
            {
                s.bands[b].enabled = true;
                s.bands[b].ratio = 1.0f;
                s.bands[b].upwardRatio = 1.0f;
                s.bands[b].makeupDb = 0.0f;
            }

            for (double f : testFreqs)
            {
                mb.reset();
                auto l = makeSine (n, f, 0.25, sr);
                auto r = l;
                const double inDb = hannRmsDb (l, 4096, 8192);
                mb.processBlock (l.data(), r.data(), n, s);
                const double outDb = hannRmsDb (l, 4096, 8192);
                CHECK (std::abs (outDb - inDb) <= 0.02);
            }
        }
    }

    SECTION ("Precision mode: per-band compression, solo, external SC")
    {
        j37dsp::MultibandDynamics mb;
        mb.prepare (sr);
        j37dsp::MultibandDynamics::Settings s;
        s.numBands = 3;
        s.crossoversHz = { 200.0f, 3000.0f, 6000.0f, 10000.0f, 14000.0f };
        s.bands[1].thresholdDb = -24.0f;
        s.bands[1].ratio = 8.0f;
        s.bands[1].attackMs = 2.0f;
        s.bands[1].releaseMs = 80.0f;

        auto l = makeSine (n, 1000.0, 0.5, sr);
        auto r = l;
        mb.processBlock (l.data(), r.data(), n, s);
        CHECK (mb.getBandGainDb (1) < -3.0f);

        // External SC triggers compression on quiet main tone
        mb.reset();
        s.bands[1].externalSc = true;
        auto quietL = makeSine (n, 1000.0, 0.01, sr); // -40 dBFS (below -24 dB threshold)
        auto quietR = quietL;
        auto hotSc = makeSine (n, 1000.0, 0.5, sr);   // -6 dBFS
        mb.processBlock (quietL.data(), quietR.data(), n, s, hotSc.data(), hotSc.data());
        CHECK (mb.getBandGainDb (1) < -3.0f);

        // Solo isolates band 0 (1000 Hz strongly attenuated)
        mb.reset();
        s.bands[1].externalSc = false;
        s.bands[0].solo = true;
        auto soloL = makeSine (n, 1000.0, 0.5, sr);
        auto soloR = soloL;
        const double soloInDb = rmsDb (soloL, 4096, 8192);
        mb.processBlock (soloL.data(), soloR.data(), n, s);
        const double soloOutDb = rmsDb (soloL, 4096, 8192);
        CHECK (soloOutDb < soloInDb - 20.0);
    }

    SECTION ("Expressive OTT mode: upward lift, downward clamp, silence floor protection")
    {
        auto s = j37dsp::MultibandDynamics::makeExpressiveSettings (1.0f, 1.0f, 1.0f, 0.35f);
        j37dsp::MultibandDynamics mb;
        mb.prepare (sr);

        // Quiet -36 dBFS tone gets upward compression lift
        constexpr int longN = 24000;
        const double quietAmp = std::pow (10.0, -36.0 / 20.0);
        auto qL = makeSine (longN, 1000.0, quietAmp, sr);
        auto qR = qL;
        const double qInDb = rmsDb (qL, 12000, longN);
        mb.processBlock (qL.data(), qR.data(), longN, s);
        const double qOutDb = rmsDb (qL, 12000, longN);
        CHECK (qOutDb >= qInDb + 3.0);

        // Hot -2 dBFS tone gets downward compression
        mb.reset();
        const double hotAmp = std::pow (10.0, -2.0 / 20.0);
        auto hL = makeSine (longN, 1000.0, hotAmp, sr);
        auto hR = hL;
        const double hInDb = rmsDb (hL, 12000, longN);
        mb.processBlock (hL.data(), hR.data(), longN, s);
        const double hOutDb = rmsDb (hL, 12000, longN);
        CHECK (hOutDb <= hInDb - 3.0);

        // Silence / -80 dBFS noise floor must stay below -75 dBFS (no upward pumping!)
        mb.reset();
        const double floorAmp = std::pow (10.0, -80.0 / 20.0);
        auto fL = makeSine (longN, 1000.0, floorAmp, sr);
        auto fR = fL;
        mb.processBlock (fL.data(), fR.data(), longN, s);
        CHECK (rmsDb (fL, 12000, longN) < -75.0);
    }

    SECTION ("Multi-rate stability across 44.1..192 kHz")
    {
        auto s = j37dsp::MultibandDynamics::makeExpressiveSettings (0.8f, 0.7f, 0.7f, 1.0f);
        for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            j37dsp::MultibandDynamics mb;
            mb.prepare (rate);
            auto l = makeSine (512, 1000.0, 0.3, rate);
            auto r = l;
            mb.processBlock (l.data(), r.data(), 512, s);
            for (float v : l)
                CHECK (std::isfinite (v));
        }
    }

    SECTION ("ExtendedConfig: per-band MB makeup/bypass/solo/level and OTT dual thresholds")
    {
        j37dsp::MultibandDynamics mb;
        mb.prepare (sr);
        auto ext = j37dsp::MultibandDynamics::ExtendedConfig::makeDefault();
        ext.mb.numBands = 4;
        ext.mb.customPerBand = true;
        ext.mb.crossoversHz = { 120.0f, 900.0f, 4200.0f, 9000.0f, 14000.0f };
        for (std::size_t b = 0; b < 4; ++b)
        {
            ext.mb.bands[b].ratio = 1.0f;
            ext.mb.bands[b].upward01 = 0.0f;
            ext.mb.bands[b].makeupDb = 0.0f;
        }
        // Boost band 1 (120..900 Hz) by +6 dB, leave other bands flat
        ext.mb.bands[1].makeupDb = 6.0f;
        auto sBoost = j37dsp::MultibandDynamics::buildSettingsFromExtended (
            ext, false, -18.0f, 3.0f, 10.0f, 120.0f, 6.0f, 24.0f, 0.0f, 0.0f, 0.0f,
            100.0f, 50.0f, 0.0f, 0.0f, 0.0f, 1.0f);

        auto midL = makeSine (n, 440.0, 0.2, sr);
        auto midR = midL;
        const double midIn = rmsDb (midL, 4096, n);
        mb.processBlock (midL.data(), midR.data(), n, sBoost);
        const double midOut = rmsDb (midL, 4096, n);
        CHECK (midOut >= midIn + 4.5);
        CHECK (mb.getBandInputDb (1) > -20.0f);

        // Bypass band 1 cancels makeup boost
        ext.mb.bands[1].bypass = true;
        auto sByp = j37dsp::MultibandDynamics::buildSettingsFromExtended (
            ext, false, -18.0f, 3.0f, 10.0f, 120.0f, 6.0f, 24.0f, 0.0f, 0.0f, 0.0f,
            100.0f, 50.0f, 0.0f, 0.0f, 0.0f, 1.0f);
        mb.reset();
        auto bypL = makeSine (n, 440.0, 0.2, sr);
        auto bypR = bypL;
        mb.processBlock (bypL.data(), bypR.data(), n, sByp);
        CHECK (std::abs (rmsDb (bypL, 4096, n) - midIn) <= 0.15);
        CHECK (std::abs (mb.getBandGainDb (1)) < 0.01f);

        // OTT custom crossover + band solo isolates LOW band
        auto ottExt = j37dsp::MultibandDynamics::ExtendedConfig::makeDefault();
        ottExt.ott.crossoversHz = { 160.0f, 3200.0f, 6000.0f, 10000.0f, 14000.0f };
        ottExt.ott.bands[0].downThreshDb = -20.0f;
        ottExt.ott.bands[0].upThreshDb = -34.0f;
        ottExt.ott.bands[0].solo = true;
        auto sOtt = j37dsp::MultibandDynamics::buildSettingsFromExtended (
            ottExt, true, -18.0f, 3.0f, 10.0f, 120.0f, 6.0f, 24.0f, 0.5f, 0.0f, 0.0f,
            100.0f, 50.0f, 0.0f, 0.0f, 0.0f, 1.0f);
        mb.reset();
        auto hiL = makeSine (n, 5000.0, 0.3, sr);
        auto hiR = hiL;
        const double hiIn = rmsDb (hiL, 4096, n);
        mb.processBlock (hiL.data(), hiR.data(), n, sOtt);
        CHECK (rmsDb (hiL, 4096, n) < hiIn - 20.0);
        // Live band input telemetry still updates for unsoloed HIGH band
        CHECK (mb.getBandInputDb (2) > -18.0f);

        // 6-band OTT: custom crossovers, per-band gainDb, solo & live telemetry
        auto ott6 = j37dsp::MultibandDynamics::ExtendedConfig::makeDefault();
        ott6.ott.numBands = 6;
        ott6.ott.crossoversHz = j37dsp::MultibandDynamics::OttUserConfig::defaultCrossoversForBands (6);
        ott6.ott.bands[5].gainDb = 6.0f;
        auto sOtt6 = j37dsp::MultibandDynamics::buildSettingsFromExtended (
            ott6, true, -18.0f, 3.0f, 10.0f, 120.0f, 6.0f, 24.0f, 0.8f, 0.0f, 0.0f,
            50.0f, 80.0f, 0.0f, 0.0f, 0.0f, 1.0f);
        CHECK (sOtt6.numBands == 6);
        CHECK (sOtt6.bands[5].ratio > 20.0f);
        CHECK (sOtt6.bands[5].upwardRatio > 8.0f);
        mb.reset();
        auto airL = makeSine (n, 10000.0, 0.15, sr);
        auto airR = airL;
        mb.processBlock (airL.data(), airR.data(), n, sOtt6);
        CHECK (mb.getBandInputDb (5) > -24.0f);
        for (float v : airL)
            CHECK (std::isfinite (v));

        // Sonic contrast: on identical quiet tone, OTT lifts dramatically more than neutral MB
        auto sMbDef = j37dsp::MultibandDynamics::buildSettingsFromExtended (
            j37dsp::MultibandDynamics::ExtendedConfig::makeDefault(), false,
            -18.0f, 3.0f, 10.0f, 120.0f, 6.0f, 24.0f, 0.0f, 0.0f, 0.0f,
            100.0f, 50.0f, 0.0f, 0.0f, 0.0f, 1.0f);
        auto sOttFull = j37dsp::MultibandDynamics::makeExpressiveSettings (1.0f, 1.0f, 1.0f, 0.4f);
        const double qAmp = std::pow (10.0, -38.0 / 20.0);
        auto mbQL = makeSine (16384, 1000.0, qAmp, sr);
        auto mbQR = mbQL;
        auto ottQL = mbQL;
        auto ottQR = mbQL;
        mb.reset();
        mb.processBlock (mbQL.data(), mbQR.data(), 16384, sMbDef);
        mb.reset();
        mb.processBlock (ottQL.data(), ottQR.data(), 16384, sOttFull);
        CHECK (rmsDb (ottQL, 8192, 16384) > rmsDb (mbQL, 8192, 16384) + 10.0);
    }
}

TEST_CASE ("Stage 5: ParametricEq external SC, Spatial EQ, and correlation meter", "[stage5][spatial]")
{
    constexpr double sr = 48000.0;
    constexpr int n = 8192;

    SECTION ("External SC triggers dynamic bell and falls back when disconnected")
    {
        mibox::ParametricEq eq;
        eq.prepare (sr);
        auto p = mibox::ParametricEqParams::makeDefault();
        p.bands[2].freqHz = 1000.0f;
        p.bands[2].gainDb = 0.0f;
        p.bands[2].q = 1.4f;
        p.bands[2].dynRangeDb = -10.0f;
        p.bands[2].dynThresholdDb = -24.0f;
        p.bands[2].dynAttackMs = 2.0f;
        p.bands[2].dynReleaseMs = 80.0f;
        p.bands[2].dynExternalSc = true;
        eq.setParams (p, true);

        auto quietL = makeSine (n, 1000.0, 0.01, sr); // -40 dBFS (below threshold)
        auto quietR = quietL;
        auto hotSc = makeSine (n, 1000.0, 0.5, sr);   // -6 dBFS
        float* audioPtrs[2] { quietL.data(), quietR.data() };
        const float* scPtrs[2] { hotSc.data(), hotSc.data() };
        eq.processBlock (audioPtrs, 2, n, scPtrs, 2, n, 0);
        CHECK (eq.getLiveDynGainDb (2) < -2.0f);

        // Disconnected SC falls back to internal detector (quiet signal -> ~0 dB gain change)
        eq.reset();
        eq.setParams (p, true);
        auto fbL = makeSine (n, 1000.0, 0.01, sr);
        auto fbR = fbL;
        float* fbPtrs[2] { fbL.data(), fbR.data() };
        eq.processBlock (fbPtrs, 2, n);
        CHECK (std::abs (eq.getLiveDynGainDb (2)) < 0.5f);
    }

    SECTION ("Spatial EQ boost adds decorrelated early reflections; cut attenuates Side")
    {
        // Boost on mono-in stereo-out produces non-zero bounded Side energy
        mibox::ParametricEq eqBoost;
        eqBoost.prepare (sr);
        auto pb = mibox::ParametricEqParams::makeDefault();
        pb.bands[2].freqHz = 2000.0f;
        pb.bands[2].gainDb = 6.0f;
        pb.bands[2].q = 1.2f;
        pb.bands[2].spatialDepth01 = 0.8f;
        eqBoost.setParams (pb, true);

        auto l = makeSine (n, 2000.0, 0.3, sr);
        auto r = l;
        float* ptrs[2] { l.data(), r.data() };
        eqBoost.processBlock (ptrs, 2, n);

        double sideSum = 0.0;
        float maxPk = 0.0f;
        for (int i = 2048; i < n; ++i)
        {
            const std::size_t idx = static_cast<std::size_t> (i);
            const double sd = 0.5 * (static_cast<double> (l[idx]) - static_cast<double> (r[idx]));
            sideSum += sd * sd;
            maxPk = std::max (maxPk, std::max (std::abs (l[idx]), std::abs (r[idx])));
        }
        CHECK (std::sqrt (sideSum / static_cast<double> (n - 2048)) > 1.0e-3);
        CHECK (std::isfinite (maxPk));
        CHECK (maxPk < 2.0f);

        // Cut with spatialDepth01 attenuates Side energy more than normal stereo cut
        auto pcNorm = mibox::ParametricEqParams::makeDefault();
        pcNorm.bands[2].freqHz = 1000.0f;
        pcNorm.bands[2].gainDb = -6.0f;
        pcNorm.bands[2].q = 1.2f;
        pcNorm.bands[2].spatialDepth01 = 0.0f;
        auto pcSpat = pcNorm;
        pcSpat.bands[2].spatialDepth01 = 0.8f;

        auto inL = makeSine (n, 1000.0, 0.3, sr);
        auto inR = makeSine (n, 1000.0, 0.3, sr, kPi); // pure Side
        auto nL = inL, nR = inR;
        auto sL = inL, sR = inR;

        mibox::ParametricEq eqN, eqS;
        eqN.prepare (sr); eqN.setParams (pcNorm, true);
        eqS.prepare (sr); eqS.setParams (pcSpat, true);
        float* np[2] { nL.data(), nR.data() };
        float* sp[2] { sL.data(), sR.data() };
        eqN.processBlock (np, 2, n);
        eqS.processBlock (sp, 2, n);

        double sideNorm = 0.0, sideSpat = 0.0;
        for (int i = 2048; i < n; ++i)
        {
            const std::size_t idx = static_cast<std::size_t> (i);
            const double sn = 0.5 * (static_cast<double> (nL[idx]) - static_cast<double> (nR[idx]));
            const double ss = 0.5 * (static_cast<double> (sL[idx]) - static_cast<double> (sR[idx]));
            sideNorm += sn * sn;
            sideSpat += ss * ss;
        }
        CHECK (sideSpat < sideNorm);
    }

    SECTION ("Stereo correlation meter reports +1, ~0, and -1 accurately")
    {
        mibox::ParametricEq eq;
        eq.prepare (sr);
        auto p = mibox::ParametricEqParams::makeDefault();
        p.bands[2].freqHz = 1000.0f;
        p.bands[2].gainDb = 0.1f; // keep non-flat so correlation updates
        eq.setParams (p, true);

        // Identical L=R -> +1
        auto l1 = makeSine (2048, 1000.0, 0.3, sr);
        auto r1 = l1;
        float* p1[2] { l1.data(), r1.data() };
        eq.processBlock (p1, 2, 2048);
        CHECK (eq.getStereoCorrelation() > 0.98f);

        // Orthogonal L/R (90 deg) -> ~0
        auto l2 = makeSine (2048, 1000.0, 0.3, sr, 0.0);
        auto r2 = makeSine (2048, 1000.0, 0.3, sr, 0.5 * kPi);
        float* p2[2] { l2.data(), r2.data() };
        eq.processBlock (p2, 2, 2048);
        CHECK (std::abs (eq.getStereoCorrelation()) < 0.1f);

        // Antiphase L = -R -> -1
        auto l3 = makeSine (2048, 1000.0, 0.3, sr, 0.0);
        auto r3 = makeSine (2048, 1000.0, 0.3, sr, kPi);
        float* p3[2] { l3.data(), r3.data() };
        eq.processBlock (p3, 2, 2048);
        CHECK (eq.getStereoCorrelation() < -0.98f);
    }
}
