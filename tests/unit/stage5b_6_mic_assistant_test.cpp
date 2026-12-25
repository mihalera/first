// =============================================================================
//  Stage 5b & Stage 6 Catch2 unit tests:
//    - MicModelProcessor: release gate (only Neutral Reference by default),
//      source/target deconvolution accuracy (<= +/- 1.5 dB, 80 Hz..16 kHz),
//      hard +12 dB boost cap, 1 kHz matched loudness, proximity/off-axis/HP/LP.
//    - DspAssistant: 3-minute stereo streaming benchmark (< 2 s wall time),
//      accurate LUFS/crest/correlation detection, bounded deltas across all
//      3 profiles, parameter lock enforcement, exact single-step undo.
//    - WorkflowLibrary & ChainTransferCodec: search/tag/category filtering,
//      checksum-verified round-trip, corrupt/truncated refusal.
// =============================================================================
#include "shim.h"

#include "DSP/DspAssistant.h"
#include "DSP/MicModelProcessor.h"
#include "Graph/WorkflowLibrary.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace
{
constexpr double kPi = 3.14159265358979323846;

double rmsDb (const std::vector<float>& x, std::size_t start, std::size_t end)
{
    double sum = 0.0;
    const std::size_t n = end > start ? (end - start) : 1u;
    for (std::size_t i = start; i < end; ++i)
        sum += static_cast<double> (x[i]) * static_cast<double> (x[i]);
    return 10.0 * std::log10 (std::max (1.0e-18, sum / static_cast<double> (n)));
}
} // namespace

TEST_CASE ("Stage 5b: MicModelProcessor release gate, deconvolution, +12 dB cap, level match", "[stage5b][mic]")
{
    constexpr double sr = 48000.0;

    SECTION ("Default Release catalog contains only Neutral Reference")
    {
        const auto profiles = j37dsp::MicModelProcessor::getAvailableProfiles();
        REQUIRE (profiles.size() == 1u);
        CHECK (profiles[0].provenance == j37dsp::MicProvenance::neutralReference);
        CHECK (j37dsp::MicProfile::isProfileAllowedInRelease (profiles[0]));

        j37dsp::MicProfile badProto;
        badProto.id = "unverified";
        badProto.provenance = j37dsp::MicProvenance::unverifiedPrototype;
        CHECK (! j37dsp::MicProfile::isProfileAllowedInRelease (badProto));

        j37dsp::MicProfile noisyVerified;
        noisyVerified.id = "noisy";
        noisyVerified.provenance = j37dsp::MicProvenance::verifiedMeasurement;
        noisyVerified.provenanceRef = "LAB-001";
        noisyVerified.noiseFloorDbfs = -50.0f;
        CHECK (! j37dsp::MicProfile::isProfileAllowedInRelease (noisyVerified));

        j37dsp::MicProfile noProv;
        noProv.id = "noprov";
        noProv.provenance = j37dsp::MicProvenance::verifiedMeasurement;
        noProv.provenanceRef = "";
        noProv.noiseFloorDbfs = -90.0f;
        CHECK (! j37dsp::MicProfile::isProfileAllowedInRelease (noProv));
    }

    SECTION ("Verified profile deconvolution matches analytical curve <= +/- 1.5 dB")
    {
        j37dsp::MicProfile target;
        target.id = "test_verified_target";
        target.provenance = j37dsp::MicProvenance::verifiedMeasurement;
        target.provenanceRef = "TEST-MEASUREMENT-2026";
        target.noiseFloorDbfs = -92.0f;
        target.numBands = 2;
        target.bands[0] = { 250.0f, -3.0f, 1.0f };
        target.bands[1] = { 3000.0f, 4.0f, 1.2f };

        j37dsp::MicModelProcessor mic;
        mic.prepare (sr);
        j37dsp::MicModelProcessor::Settings s;
        s.sourceProfile = j37dsp::MicModelProcessor::neutralReferenceProfile();
        s.targetProfile = target;
        s.levelMatch = true;

        const double freqs[] { 80.0, 250.0, 1000.0, 3000.0, 8000.0, 16000.0 };
        for (double f : freqs)
        {
            mic.reset();
            std::vector<float> l (8192), r (8192);
            for (int i = 0; i < 8192; ++i)
                l[static_cast<std::size_t> (i)] = r[static_cast<std::size_t> (i)]
                    = 0.25f * static_cast<float> (std::sin (2.0 * kPi * f * static_cast<double> (i) / sr));
            const double inDb = rmsDb (l, 4096, 8192);
            mic.processBlock (l.data(), r.data(), 8192, s);
            const double outDb = rmsDb (l, 4096, 8192);
            const double measuredDb = outDb - inDb;
            const double expectedDb = static_cast<double> (mic.evaluateResponseDb (f));
            CHECK (std::abs (measuredDb - expectedDb) <= 1.5);
            if (std::abs (f - 1000.0) < 1.0)
                CHECK (std::abs (measuredDb) <= 0.25);
        }

        // Same source & target nulls cleanly
        s.sourceProfile = target;
        s.targetProfile = target;
        mic.reset();
        std::vector<float> orig (2048);
        for (int i = 0; i < 2048; ++i)
            orig[static_cast<std::size_t> (i)] = 0.3f * static_cast<float> (std::sin (2.0 * kPi * 1000.0 * static_cast<double> (i) / sr));
        auto sl = orig, srBuf = orig;
        mic.processBlock (sl.data(), srBuf.data(), 2048, s);
        REQUIRE (sl == orig);
    }

    SECTION ("Hard +12 dB boost cap and proximity / off-axis / HP / LP controls")
    {
        j37dsp::MicProfile extreme;
        extreme.id = "extreme_boost";
        extreme.provenance = j37dsp::MicProvenance::verifiedMeasurement;
        extreme.provenanceRef = "TEST-EXTREME";
        extreme.noiseFloorDbfs = -90.0f;
        extreme.numBands = 1;
        extreme.bands[0] = { 3000.0f, 18.0f, 1.0f };

        j37dsp::MicModelProcessor mic;
        mic.prepare (sr);
        j37dsp::MicModelProcessor::Settings s;
        s.sourceProfile = j37dsp::MicModelProcessor::neutralReferenceProfile();
        s.targetProfile = extreme;
        s.levelMatch = false;
        std::vector<float> dummy (128, 0.0f);
        mic.processBlock (dummy.data(), dummy.data(), 128, s);
        CHECK (mic.evaluateResponseDb (3000.0) <= 12.5f);

        // Proximity +6 dB lifts 100 Hz; Off-axis 90 deg rolls off 10 kHz; HP/LP act cleanly
        s.targetProfile = j37dsp::MicModelProcessor::neutralReferenceProfile();
        s.proximityDb = 6.0f;
        s.offAxisDeg = 90.0f;
        s.hpFreqHz = 80.0f;
        s.lpFreqHz = 10000.0f;
        s.levelMatch = false;
        mic.processBlock (dummy.data(), dummy.data(), 128, s);
        CHECK (mic.evaluateResponseDb (100.0) > 1.5f);
        CHECK (mic.evaluateResponseDb (12000.0) < -3.0f);
        CHECK (mic.evaluateResponseDb (30.0) < -10.0f);
    }
}

TEST_CASE ("Stage 6: DspAssistant 3-min streaming benchmark, bounded deltas, locks, undo", "[stage6][assistant]")
{
    constexpr double sr = 48000.0;

    SECTION ("3-minute stereo track streams in < 2 s wall time")
    {
        constexpr int totalFrames = 48000 * 180; // 8,640,000 frames (3 min)
        constexpr int chunk = 4096;
        std::vector<float> l (chunk), r (chunk);

        mibox::AudioFeatureAnalyzer analyzer;
        analyzer.prepare (sr);
        const float amp = 0.2f; // ~ -17 dBFS sine
        double phase = 0.0;
        const double inc = 2.0 * kPi * 1000.0 / sr;
        for (int off = 0; off < totalFrames; off += chunk)
        {
            const int n = std::min (chunk, totalFrames - off);
            for (int i = 0; i < n; ++i)
            {
                const float s = amp * static_cast<float> (std::sin (phase));
                l[static_cast<std::size_t> (i)] = s;
                r[static_cast<std::size_t> (i)] = s;
                phase += inc;
            }
            analyzer.pushBlock (l.data(), r.data(), n);
        }
        const auto report = analyzer.finalize();
        CHECK (report.analysisWallMs < 2000.0);
        CHECK (report.stereoCorrelation > 0.98f);
        CHECK (report.crestFactorDb == Catch::Approx (3.01f).margin (0.3f));
        CHECK (report.integratedLufs > -20.0f);
        CHECK (report.integratedLufs < -10.0f);
    }

    SECTION ("Bounded suggestions, locks, and exact single-step undo")
    {
        mibox::AudioFeatureReport rep;
        rep.integratedLufs = -22.0f;
        rep.truePeakDbtp = -4.0f;
        rep.crestFactorDb = 16.0f;
        rep.stereoCorrelation = 0.1f;
        rep.spectralTiltDbPerOct = -6.0f;
        rep.subEnergyDb = -2.0f;
        rep.mudEnergyDb = 6.0f;
        rep.harshEnergyDb = 5.0f;
        rep.sibilanceDb = 0.0f;
        rep.peakResonanceProminenceDb = 9.0f;

        mibox::ChainSnapshot state;
        state.moduleOrder = { "eq", "comp", "limiter" };
        state.params = { { "eq_hpf_hz", 30.0f }, { "limiter_ceiling_db", -0.3f }, { "comp_ratio", 1.5f } };
        const auto originalState = state;

        std::set<std::string> locked { "limiter_ceiling_db" };
        for (auto prof : { mibox::AssistantProfile::vocal,
                           mibox::AssistantProfile::instrument,
                           mibox::AssistantProfile::mastering })
        {
            const auto sug = mibox::DspAssistant::generateSuggestion (rep, prof, state, locked);
            CHECK (! sug.formatDiff().empty());
            CHECK (sug.previewMakeupDb >= -6.0f);
            CHECK (sug.previewMakeupDb <= 6.0f);
            for (const auto& d : sug.deltas)
            {
                CHECK (d.paramId != "limiter_ceiling_db");
                CHECK (std::abs (d.afterValue - d.beforeValue) <= d.maxDeltaCap + 1.0e-4f);
            }
        }

        mibox::AssistantSession session;
        const auto sug = mibox::DspAssistant::generateSuggestion (rep, mibox::AssistantProfile::mastering, state, locked);
        REQUIRE (! sug.deltas.empty());
        session.apply (state, sug, locked);
        CHECK (state.params["limiter_ceiling_db"] == Catch::Approx (-0.3f));
        CHECK (session.canUndo());
        REQUIRE (session.undo (state));
        CHECK (! session.canUndo());
        REQUIRE (state.moduleOrder == originalState.moduleOrder);
        REQUIRE (state.params == originalState.params);
    }
}

TEST_CASE ("Stage 6: WorkflowLibrary search and ChainTransferCodec round-trip", "[stage6][workflow]")
{
    mibox::WorkflowLibrary lib;
    CHECK (lib.all().size() == 8u);
    CHECK (! lib.search ("vocal").empty());
    CHECK (! lib.search ("master").empty());
    CHECK (! lib.search ("cleanup").empty());
    CHECK (lib.search ("", "Vocal").size() == 2u);
    CHECK (lib.findById ("mastering") != nullptr);
    CHECK (lib.findById ("does_not_exist") == nullptr);

    mibox::ParameterLockSet locks;
    locks.lock ("eq_hpf_hz");
    CHECK (locks.isLocked ("eq_hpf_hz"));
    locks.toggle ("eq_hpf_hz");
    CHECK (! locks.isLocked ("eq_hpf_hz"));

    mibox::ChainSnapshot src;
    src.moduleOrder = { "eq", "comp", "limiter" };
    src.params = { { "eq_hpf_hz", 85.0f }, { "comp_ratio", 3.25f }, { "limiter_ceiling_db", -1.0f } };

    const std::string payload = mibox::ChainTransferCodec::serialize (src);
    mibox::ChainSnapshot dst;
    REQUIRE (mibox::ChainTransferCodec::deserialize (payload, dst));
    REQUIRE (dst.moduleOrder == src.moduleOrder);
    REQUIRE (dst.params.size() == src.params.size());
    CHECK (dst.params["eq_hpf_hz"] == Catch::Approx (85.0f));
    CHECK (dst.params["comp_ratio"] == Catch::Approx (3.25f));
    CHECK (dst.params["limiter_ceiling_db"] == Catch::Approx (-1.0f));

    // Corrupt checksum and truncated payload rejected without mutating dst
    auto corrupt = payload;
    corrupt.back() = (corrupt.back() == '0') ? '1' : '0';
    CHECK (! mibox::ChainTransferCodec::deserialize (corrupt, dst));
    CHECK (! mibox::ChainTransferCodec::deserialize ("MIBOX_CHAIN_V1\n", dst));
    CHECK (dst.params["eq_hpf_hz"] == Catch::Approx (85.0f));
}
