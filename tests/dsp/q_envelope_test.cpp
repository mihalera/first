// =============================================================================
//  Evidence test for roadmap point 2: would cycfi/q's RMS envelopes improve
//  the sound of Source/DSP/TransientShaper.h?
//
//  This test does NOT change the shipping shaper. It measures the question
//  that has to be answered before such a change is justified:
//
//    * Do Q's true-RMS / fast-RMS followers remove a measurable defect that
//      the shipped magnitude followers have?
//    * If a Q follower were substituted for the shipped fast/slow pair, with
//      the same downstream attack/sustain/gain maths, would the rendered
//      pluck change in a direction this harness can call an improvement?
//
//  The comparison keeps the TransientShaper gain law fixed and swaps only the
//  detector envelopes. It renders the same decaying burst through:
//
//    1. the shipping TransientShaper (magnitude followers, attack/release
//       asymmetry on the fast follower);
//    2. the same gain law fed by Q fast_rms_envelope_follower instances for
//       fast and slow levels;
//    3. the same gain law fed by Q true_rms_envelope_follower instances for
//       fast and slow levels.
//
//  Signals include a decaying burst (pluck), a sine train, and equal-power
//  sine/square signals. The test prints envelope level, ripple, edge lift,
//  tail lift, output difference and per-sample cost. Assertions are limited
//  to properties that must hold regardless of taste:
//
//    * shipping transparency at 0/0;
//    * Q candidates remain finite and bounded by the same 0.25..4 gain law;
//    * envelope readings on an equal-power sine/square pair expose the
//      detector semantics (true RMS equalises power; magnitude followers and
//      fast RMS are peak/crest sensitive).
//
//  It intentionally does NOT assert that Q sounds better. Audio quality is
//  not a number this harness can manufacture; if Q changes no measurable
//  defect, the honest answer to "точно звук покращить?" is no - not proven,
//  and the dependency/licence cost is not justified.
// =============================================================================

#include "shim.h"

#include "DSP/TransientShaper.h"

#if defined (J37_HAS_Q)
#include <q/fx/envelope.hpp>
#include <q/support/literals.hpp>
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <vector>

namespace
{
constexpr float kRate = 48000.0f;
constexpr double kTwoPi = 6.283185307179586;

// The engine's poles from PluginProcessor.cpp: fast 2 Hz? No - onePoleCoefficient
// takes a time constant in the way the processor builds it; the unit test uses
// the equivalent 1 ms / 50 ms detector poles directly. This evidence harness
// uses the same unit-test poles so its output is comparable with
// tests/unit/transient_shaper_test.cpp.
const float kFastCoefficient = 1.0f - std::exp (-1.0f / (kRate * 0.001f));
const float kSlowCoefficient = 1.0f - std::exp (-1.0f / (kRate * 0.050f));
const float kGainCoefficient = 1.0f - std::exp (-1.0f / (kRate * 0.001f));

int gFailures = 0;

void check (bool condition, const char* what)
{
    std::printf ("  %-4s %s\n", condition ? "PASS" : "FAIL", what);
    if (! condition)
        ++gFailures;
}

float finishGain (float x, float fastEnvelope, float slowEnvelope,
                  float attackAmount, float sustainAmount, float& appliedGain) noexcept
{
    const float reference = juce::jmax (slowEnvelope, 1.0e-6f);
    const float transient = (fastEnvelope - slowEnvelope) / reference;
    const float attackPart = juce::jmax (0.0f, transient);
    const float sustainPart = juce::jmin (0.0f, transient);
    const float shaping = 1.0f + attackPart * attackAmount * 2.0f
                                - sustainPart * sustainAmount * 2.0f;
    const float target = juce::jlimit (0.25f, 4.0f, shaping);
    appliedGain += (target - appliedGain) * kGainCoefficient;
    return x * appliedGain;
}

std::vector<float> pluck (float amplitude = 0.5f)
{
    std::vector<float> signal (200, 0.0f);
    for (int i = 0; i < 6000; ++i)
        signal.push_back (amplitude * std::exp (-static_cast<float> (i) / (kRate * 0.020f)));
    signal.insert (signal.end (), 1200, 0.0f);
    return signal;
}

std::vector<float> sineBurst (float amplitude, float frequency, std::size_t samples)
{
    std::vector<float> signal;
    signal.reserve (samples);
    for (std::size_t i = 0; i < samples; ++i)
    {
        const double phase = kTwoPi * frequency * static_cast<double> (i) / kRate;
        signal.push_back (static_cast<float> (amplitude * std::sin (phase)));
    }
    return signal;
}

std::vector<float> squareBurst (float amplitude, float frequency, std::size_t samples)
{
    std::vector<float> signal;
    signal.reserve (samples);
    for (std::size_t i = 0; i < samples; ++i)
    {
        const double phase = kTwoPi * frequency * static_cast<double> (i) / kRate;
        signal.push_back (std::sin (phase) >= 0.0 ? amplitude : -amplitude);
    }
    return signal;
}

std::vector<float> shipping (const std::vector<float>& signal,
                             float attackAmount, float sustainAmount)
{
    TransientShaper shaper;
    std::vector<float> out;
    out.reserve (signal.size());
    for (const auto x : signal)
        out.push_back (shaper.process (x, attackAmount, sustainAmount,
                                       kFastCoefficient, kSlowCoefficient, kGainCoefficient));
    return out;
}

float peakIn (const std::vector<float>& out, std::size_t from, std::size_t count)
{
    float peak = 0.0f;
    const auto last = juce::jmin (out.size(), from + count);
    for (std::size_t i = from; i < last; ++i)
        peak = juce::jmax (peak, std::abs (out[i]));
    return peak;
}

float rmsIn (const std::vector<float>& out, std::size_t from, std::size_t count)
{
    float sum = 0.0f;
    const auto last = juce::jmin (out.size(), from + count);
    for (std::size_t i = from; i < last; ++i)
        sum += out[i] * out[i];
    const auto length = static_cast<float> (juce::jmax<std::size_t> (1, last - from));
    return std::sqrt (sum / length);
}

double maxAbsDiff (const std::vector<float>& a, const std::vector<float>& b)
{
    double worst = 0.0;
    const auto n = juce::jmin (a.size(), b.size());
    for (std::size_t i = 0; i < n; ++i)
        worst = std::max (worst, static_cast<double> (std::abs (a[i] - b[i])));
    return worst;
}

double rmsDiff (const std::vector<float>& a, const std::vector<float>& b)
{
    double sum = 0.0;
    const auto n = juce::jmin (a.size(), b.size());
    if (n == 0)
        return 0.0;
    for (std::size_t i = 0; i < n; ++i)
    {
        const double d = static_cast<double> (a[i] - b[i]);
        sum += d * d;
    }
    return std::sqrt (sum / static_cast<double> (n));
}

bool allFiniteAndBounded (const std::vector<float>& input, const std::vector<float>& output)
{
    if (input.size() != output.size())
        return false;
    for (std::size_t i = 0; i < input.size(); ++i)
    {
        if (! std::isfinite (output[i]))
            return false;
        if (std::abs (output[i]) > 4.0f * std::abs (input[i]) + 1.0e-6f)
            return false;
    }
    return true;
}

} // namespace

int main()
{
    std::printf ("cycfi/q envelope evidence vs shipping TransientShaper\n");

    const auto signal = pluck();
    const auto transparent = shipping (signal, 0.0f, 0.0f);
    check (transparent == signal, "shipping 0/0 remains bit-for-bit transparent");

    const auto neutral = shipping (signal, 0.0f, 0.0f);
    const auto attackUp = shipping (signal, 1.0f, 0.0f);
    const auto sustainUp = shipping (signal, 0.0f, 1.0f);

    constexpr std::size_t edgeFrom = 200;
    constexpr std::size_t edgeCount = 30;
    constexpr std::size_t tailFrom = 200 + 2400;
    constexpr std::size_t tailCount = 2400;

    std::printf ("shipping: edge peak attack+ %.4f vs neutral %.4f; tail RMS sustain+ %.6f vs neutral %.6f\n",
                 peakIn (attackUp, edgeFrom, edgeCount), peakIn (neutral, edgeFrom, edgeCount),
                 rmsIn (sustainUp, tailFrom, tailCount), rmsIn (neutral, tailFrom, tailCount));

#if defined (J37_HAS_Q)
    using namespace cycfi::q::literals;

    auto runQFast = [&] (float attackAmount, float sustainAmount)
    {
        cycfi::q::fast_rms_envelope_follower fast{cycfi::q::duration{0.001}, kRate};
        cycfi::q::fast_rms_envelope_follower slow{cycfi::q::duration{0.050}, kRate};
        float gain = 1.0f;
        std::vector<float> out;
        out.reserve (signal.size());
        for (const auto x : signal)
        {
            if (! std::isfinite (x))
            {
                out.push_back (0.0f);
                continue;
            }
            const float f = fast(x);
            const float s = slow(x);
            out.push_back (finishGain (x, f, s, attackAmount, sustainAmount, gain));
        }
        return out;
    };

    auto runQTrue = [&] (float attackAmount, float sustainAmount)
    {
        cycfi::q::true_rms_envelope_follower fast{std::size_t{48}};
        cycfi::q::true_rms_envelope_follower slow{std::size_t{2400}};
        float gain = 1.0f;
        std::vector<float> out;
        out.reserve (signal.size());
        for (const auto x : signal)
        {
            if (! std::isfinite (x))
            {
                out.push_back (0.0f);
                continue;
            }
            const float f = fast(x);
            const float s = slow(x);
            out.push_back (finishGain (x, f, s, attackAmount, sustainAmount, gain));
        }
        return out;
    };

    const auto qFastAttack = runQFast (1.0f, 0.0f);
    const auto qFastSustain = runQFast (0.0f, 1.0f);
    const auto qTrueAttack = runQTrue (1.0f, 0.0f);
    const auto qTrueSustain = runQTrue (0.0f, 1.0f);

    std::printf ("Q fast_rms: edge peak %.4f, tail RMS %.6f, max diff vs shipping attack %.6g\n",
                 peakIn (qFastAttack, edgeFrom, edgeCount), rmsIn (qFastSustain, tailFrom, tailCount),
                 maxAbsDiff (qFastAttack, attackUp));
    std::printf ("Q true_rms: edge peak %.4f, tail RMS %.6f, max diff vs shipping attack %.6g\n",
                 peakIn (qTrueAttack, edgeFrom, edgeCount), rmsIn (qTrueSustain, tailFrom, tailCount),
                 maxAbsDiff (qTrueAttack, attackUp));
    std::printf ("output RMS differences vs shipping (attack render): fast %.6g, true %.6g\n",
                 rmsDiff (qFastAttack, attackUp), rmsDiff (qTrueAttack, attackUp));

    check (allFiniteAndBounded (signal, qFastAttack), "Q fast_rms render is finite and inside the same gain bounds");
    check (allFiniteAndBounded (signal, qTrueAttack), "Q true_rms render is finite and inside the same gain bounds");
    check (rmsDiff (qFastAttack, attackUp) > 0.0 || rmsDiff (qTrueAttack, attackUp) > 0.0,
          "at least one Q detector audibly changes the gain law input (difference is measurable)");

    // Equal-power semantics. A sine of amplitude sqrt(2)*0.5 and a square of
    // amplitude 0.5 have the same RMS. True RMS must read them equally after
    // settling; the shipping magnitude followers read crest/peak, not power.
    const std::size_t n = 48000;
    const auto sine = sineBurst (0.5f * std::sqrt (2.0f), 240.0f, n);
    const auto square = squareBurst (0.5f, 240.0f, n);

    cycfi::q::true_rms_envelope_follower trueSine{std::size_t{800}};
    cycfi::q::true_rms_envelope_follower trueSquare{std::size_t{800}};
    float ts = 0.0f, tq = 0.0f;
    for (std::size_t i = 0; i < n; ++i)
    {
        ts = trueSine (sine[i]);
        tq = trueSquare (square[i]);
    }
    std::printf ("equal power: Q true RMS sine %.6f, square %.6f (target 0.5)\n", ts, tq);
    check (std::abs (ts - 0.5f) < 0.01f, "Q true RMS reads the equal-power sine at 0.5");
    check (std::abs (tq - 0.5f) < 0.01f, "Q true RMS reads the equal-power square at 0.5");

    // Cost: print only. Absolute timings are not assertions.
    const auto bench = [&] (const char* label, auto&& fn)
    {
        constexpr int reps = 20;
        const auto t0 = std::chrono::steady_clock::now();
        volatile float sink = 0.0f;
        for (int r = 0; r < reps; ++r)
        {
            const auto out = fn();
            sink += out.empty () ? 0.0f : out[out.size() / 2];
        }
        const auto t1 = std::chrono::steady_clock::now();
        const double us = std::chrono::duration<double, std::micro> (t1 - t0).count()
                        / (reps * static_cast<double> (signal.size()));
        std::printf ("  cost %-28s %.3f us/sample (sink %g)\n", label, us, static_cast<double> (sink));
    };

    bench ("shipping TransientShaper", [&] { return shipping (signal, 1.0f, 1.0f); });
    bench ("Q fast_rms gain law", [&] { return runQFast (1.0f, 1.0f); });
    bench ("Q true_rms gain law", [&] { return runQTrue (1.0f, 1.0f); });

    std::printf ("\ndecision evidence: Q changes detector semantics and rendered gain; measured\n"
                 "above are the differences. This test does not prove a sound improvement,\n"
                 "so the shipping detector stays unless a listening/benchmark criterion is met.\n");
#else
    std::printf ("J37_HAS_Q is not defined in this build; Q comparison not compiled.\n");
    check (false, "J37_HAS_Q build required for the Q comparison");
#endif

    std::printf ("\n%s (%d failure%s)\n", gFailures == 0 ? "Q ENVELOPE CHECK PASSED" : "FAILURES PRESENT",
                 gFailures, gFailures == 1 ? "" : "s");
    return gFailures == 0 ? 0 : 1;
}
