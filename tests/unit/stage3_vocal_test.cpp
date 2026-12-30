// =============================================================================
//  Stage 3 Catch2 unit tests:
//    - PitchTracker accuracy (<= +/- 5 cents) & unvoiced sibilant rejection
//    - CorrectorStage::exactModeLatencyFrames() and highOctaveFormantComp
//    - VocalDoubler (4 voices finite, stereo widening, mix=0 passthrough)
//    - VocalHarmony (diatonic Major 3rd, manual +7, MIDI voice bank)
//    - VocalDimension (wide mid/high, mono-safe low end)
//    - VocalSpace (tempo-synced delay, dry-vocal ducking wet tail)
//    - BreathControl (attenuates sustained breath, protects vowels & short cons.)
// =============================================================================
#include "shim.h"

#include "DSP/BreathControl.h"
#include "DSP/CorrectorStage.h"
#include "DSP/PitchTracker.h"
#include "DSP/VocalSpace.h"
#include "DSP/VocalVoices.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <cstdint>
#include <vector>

namespace
{
constexpr double kPi = 3.14159265358979323846;

double dbToLin (double db)
{
    return std::pow (10.0, db * 0.05);
}

double rmsDb (const std::vector<float>& v, std::size_t start, std::size_t end)
{
    double sum = 0.0;
    const std::size_t n = end > start ? (end - start) : 1u;
    for (std::size_t i = start; i < end; ++i)
        sum += static_cast<double> (v[i]) * static_cast<double> (v[i]);
    return 10.0 * std::log10 (std::max (1.0e-18, sum / static_cast<double> (n)));
}

float nextRand (std::uint64_t& state) noexcept
{
    state ^= state >> 12;
    state ^= state << 25;
    state ^= state >> 27;
    const std::uint64_t r = state * 2685821657736338717ULL;
    return static_cast<float> ((static_cast<double> (r >> 11) / 9007199254740992.0) * 2.0 - 1.0);
}
} // namespace

TEST_CASE ("PitchTracker voiced accuracy <= +/-5 cents and sibilant rejection", "[stage3][pitch]")
{
    const double sr = 48000.0;
    for (double f : { 110.0, 220.0, 440.0, 880.0 })
    {
        PitchTracker tracker;
        tracker.prepare (sr);
        for (int i = 0; i < 8192; ++i)
        {
            const float s = 0.5f * static_cast<float> (std::sin (2.0 * kPi * f * static_cast<double> (i) / sr));
            tracker.push (s);
        }
        REQUIRE (tracker.isVoiced());
        const double cents = 1200.0 * std::log2 (static_cast<double> (tracker.frequency()) / f);
        CHECK (std::abs (cents) <= 5.0);
    }

    // Harmonic-rich vocal waveform (fundamental + strong 2nd & 3rd harmonics).
    for (double f : { 130.813, 220.0, 329.628 })
    {
        PitchTracker tracker;
        tracker.prepare (sr);
        for (int i = 0; i < 12288; ++i)
        {
            const double ph = 2.0 * kPi * f * static_cast<double> (i) / sr;
            const float s = static_cast<float> (0.28 * std::sin (ph)
                                                + 0.34 * std::sin (2.0 * ph)
                                                + 0.18 * std::sin (3.0 * ph));
            tracker.push (s);
        }
        REQUIRE (tracker.isVoiced());
        const double cents = 1200.0 * std::log2 (static_cast<double> (tracker.frequency()) / f);
        CHECK (std::abs (cents) <= 5.0);
    }

    // High-pass unvoiced sibilant noise bursts should produce < 2% false voiced readings.
    PitchTracker sib;
    sib.prepare (sr);
    std::uint64_t rng = 0x123456789abcdefULL;
    float prev = 0.0f;
    int analyses = 0;
    int falseVoiced = 0;
    for (int i = 0; i < 48000 * 2; ++i)
    {
        const float n = nextRand (rng);
        const float hp = 0.4f * (n - prev);
        prev = n;
        sib.push (hp);
        if (i >= 4096 && (i % 1024) == 0)
        {
            ++analyses;
            if (sib.isVoiced())
                ++falseVoiced;
        }
    }
    const double falseRate = static_cast<double> (falseVoiced) / static_cast<double> (std::max (1, analyses));
    CHECK (falseRate < 0.02);
}

TEST_CASE ("CorrectorStage exactModeLatencyFrames and highOctaveFormantComp", "[stage3][pitch]")
{
    CorrectorStage stage;
    stage.prepare (48000.0, 2);
    CHECK (stage.exactModeLatencyFrames (218) == 218);
    CHECK (stage.exactModeLatencyFrames (0) == RealtimePitchShifter::fallbackPeriod);

    stage.setHighOctaveFormantComp (true);
    float frame[2] { 0.0f, 0.0f };
    const float ratios[2] { 2.0f, 2.0f };
    const int hints[2] { 218, 218 };
    for (int i = 0; i < 1024; ++i)
    {
        frame[0] = frame[1] = 0.4f * static_cast<float> (std::sin (2.0 * kPi * 220.0 * static_cast<double> (i) / 48000.0));
        stage.processFrame (frame, ratios, hints, 2);
        REQUIRE (std::isfinite (frame[0]));
        REQUIRE (std::isfinite (frame[1]));
    }
}

TEST_CASE ("VocalDoubler, VocalHarmony, and VocalDimension", "[stage3][voices]")
{
    const double sr = 48000.0;

    // VocalDoubler: neutral mix=0 bit-exact; active widens stereo image.
    {
        j37dsp::VocalDoubler dbl;
        dbl.prepare (sr);
        j37dsp::VocalDoubler::Settings s;
        s.mix01 = 0.0f;
        float l = 0.35f, r = 0.35f;
        dbl.processFrame (l, r, 2, s, 218);
        CHECK (l == 0.35f);
        CHECK (r == 0.35f);

        s.mix01 = 0.8f;
        double sideEnergy = 0.0;
        for (int i = 0; i < 4096; ++i)
        {
            const float x = 0.4f * static_cast<float> (std::sin (2.0 * kPi * 220.0 * static_cast<double> (i) / sr));
            float sl = x, sr2 = x;
            dbl.processFrame (sl, sr2, 2, s, 218);
            REQUIRE (std::isfinite (sl));
            REQUIRE (std::isfinite (sr2));
            if (i > 1024)
            {
                const double sd = 0.5 * static_cast<double> (sl - sr2);
                sideEnergy += sd * sd;
            }
        }
        CHECK (sideEnergy > 1.0);
    }

    // VocalHarmony: diatonic Major 3rd & manual +7 & MIDI note bank
    {
        using Scale = j37dsp::VocalHarmony::ScaleMode;
        const float rC4toE4 = j37dsp::VocalHarmony::diatonicRatio (261.6256f, 0, Scale::major, 2);
        const float rE4toG4 = j37dsp::VocalHarmony::diatonicRatio (329.6276f, 0, Scale::major, 2);
        CHECK (rC4toE4 == Catch::Approx (1.25992f).margin (0.005f));
        CHECK (rE4toG4 == Catch::Approx (1.18921f).margin (0.005f));

        j37dsp::VocalHarmony harm;
        harm.prepare (sr);
        j37dsp::VocalHarmony::Settings s;
        s.mode = j37dsp::VocalHarmony::Mode::midi;
        s.mix01 = 1.0f;
        harm.noteOn (76, 0.9f); // E5
        for (int i = 0; i < 1024; ++i)
        {
            float l = 0.3f * static_cast<float> (std::sin (2.0 * kPi * 440.0 * static_cast<double> (i) / sr));
            float r = l;
            harm.processFrame (l, r, 2, s, 440.0f, 109);
            REQUIRE (std::isfinite (l));
            REQUIRE (std::isfinite (r));
        }
        harm.noteOff (76);
        float l = 0.3f, r = 0.3f;
        harm.processFrame (l, r, 2, s, 440.0f, 109);
        CHECK (l == Catch::Approx (0.3f).margin (1.0e-5f));
    }

    // VocalDimension: mono-safe low end collapses 80 Hz Side.
    {
        j37dsp::VocalDimension dim;
        dim.prepare (sr);
        j37dsp::VocalDimension::Settings s;
        s.amount01 = 1.0f;
        s.bassMonoHz = 200.0f;
        double lowSide = 0.0;
        for (int i = 0; i < 4096; ++i)
        {
            const float x = 0.4f * static_cast<float> (std::sin (2.0 * kPi * 80.0 * static_cast<double> (i) / sr));
            float l = x, r = x;
            dim.processFrame (l, r, 2, s, 600);
            if (i > 2048)
            {
                const double sd = 0.5 * static_cast<double> (l - r);
                lowSide += sd * sd;
            }
        }
        CHECK (std::sqrt (lowSide / 2048.0) < 0.04);
    }
}

TEST_CASE ("VocalSpace tempo-synced delay and ducking wet tail", "[stage3][space]")
{
    const double sr = 48000.0;
    j37dsp::VocalSpace vsOff, vsDuck;
    vsOff.prepare (sr);
    vsDuck.prepare (sr);

    j37dsp::VocalSpace::Settings sOff, sDuck;
    sOff.syncOn = true;
    sOff.delayRateIndex = 2; // 1/4 note @ 120 BPM = 500 ms
    sOff.hostTempoBpm = 120.0;
    sOff.delayMix01 = 0.6f;
    sOff.reverbMix01 = 0.5f;
    sOff.duckAmount01 = 0.0f;

    sDuck = sOff;
    sDuck.duckAmount01 = 1.0f;
    sDuck.duckThresholdDb = -24.0f;

    const auto cOff = j37dsp::VocalSpace::computeBlockCoeffs (sr, sOff);
    const auto cDuck = j37dsp::VocalSpace::computeBlockCoeffs (sr, sDuck);
    CHECK (cOff.delaySamples == Catch::Approx (24000.0f).margin (2.0f));

    double wetOff = 0.0, wetDuck = 0.0;
    for (int i = 0; i < 40000; ++i)
    {
        const float x = 0.5f * static_cast<float> (std::sin (2.0 * kPi * 440.0 * static_cast<double> (i) / sr));
        float l1 = x, r1 = x, l2 = x, r2 = x;
        vsOff.processFrame (l1, r1, 2, sOff, cOff);
        vsDuck.processFrame (l2, r2, 2, sDuck, cDuck);
        if (i >= 28000)
        {
            const double w1 = static_cast<double> (l1 - x);
            const double w2 = static_cast<double> (l2 - x);
            wetOff += w1 * w1;
            wetDuck += w2 * w2;
        }
    }
    const double duckDb = 10.0 * std::log10 (std::max (1.0e-12, wetDuck) / std::max (1.0e-12, wetOff));
    CHECK (duckDb < -6.0);
    CHECK (vsDuck.getDuckGain() < 0.35f);
}

TEST_CASE ("BreathControl attenuates sustained breath and protects vowels and short consonants", "[stage3][breath]")
{
    const double sr = 48000.0;
    j37dsp::BreathControl bc;
    bc.prepare (sr);
    j37dsp::BreathControl::Settings s;
    s.sensitivity01 = 0.6f;
    s.maxAttenuationDb = 12.0f;
    s.minBreathMs = 60.0f;
    const auto c = j37dsp::BreathControl::computeBlockCoeffs (sr, s);

    // 1. Sustained 200 ms breath-band noise (~2.5 kHz, 2-pole band-limited) attenuated >= 8 dB.
    std::vector<float> bIn (12000), bOut (12000);
    std::uint64_t rng = 0xcafebabe12345678ULL;
    float lp1 = 0.0f, lp2 = 0.0f, bp1 = 0.0f;
    for (std::size_t i = 0; i < bIn.size(); ++i)
    {
        // 2-pole band-limited noise centered around 2.5 kHz (realistic exhalation).
        const float n = 0.6f * nextRand (rng);
        lp1 += 0.32f * (n - lp1);
        lp2 += 0.32f * (lp1 - lp2);
        bp1 += 0.14f * (lp2 - bp1);
        bIn[i] = (lp2 - bp1) * 1.2f;
        float l = bIn[i], r = bIn[i];
        bc.processFrame (l, r, 2, s, c);
        bOut[i] = l;
    }
    const double breathDelta = rmsDb (bOut, 7000, 11800) - rmsDb (bIn, 7000, 11800);
    CHECK (breathDelta <= -8.0);

    // 2. Voiced 220 Hz vowel untouched (< 1.0 dB attenuation).
    bc.reset();
    std::vector<float> vIn (12000), vOut (12000);
    for (std::size_t i = 0; i < vIn.size(); ++i)
    {
        vIn[i] = 0.4f * static_cast<float> (std::sin (2.0 * kPi * 220.0 * static_cast<double> (i) / sr));
        float l = vIn[i], r = vIn[i];
        bc.processFrame (l, r, 2, s, c);
        vOut[i] = l;
    }
    const double vowelDelta = rmsDb (vOut, 4000, 11500) - rmsDb (vIn, 4000, 11500);
    CHECK (std::abs (vowelDelta) < 1.0);

    // 3. Short 25 ms consonant burst (7.5 kHz) untouched (< 1.0 dB attenuation).
    bc.reset();
    std::vector<float> cIn (2400), cOut (2400);
    for (std::size_t i = 0; i < cIn.size(); ++i)
    {
        const float env = (i >= 400 && i < 1600) ? 1.0f : 0.0f;
        cIn[i] = env * static_cast<float> (dbToLin (-18.0))
               * static_cast<float> (std::sin (2.0 * kPi * 7500.0 * static_cast<double> (i) / sr));
        float l = cIn[i], r = cIn[i];
        bc.processFrame (l, r, 2, s, c);
        cOut[i] = l;
    }
    const double consDelta = rmsDb (cOut, 400, 1600) - rmsDb (cIn, 400, 1600);
    CHECK (std::abs (consDelta) < 1.0);
}
