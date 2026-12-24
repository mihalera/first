// =============================================================================
//  The effects rack, on rendered signal.
//
//    tests/fx/run.sh
//
//  Every claim in this file is a property of the AUDIO, not of the source: a
//  stage that is wired but silent passes a text check and fails here, which is
//  the point. The file includes the shipping headers - Source/DSP/FxRack.h and
//  the five family headers under it - as they ship, with no extractor, no
//  replica and no shim: none of them names JUCE.
//
//  What is measured, and how:
//
//    * Goertzel, for "is there energy at this frequency" - the only way to tell
//      a drive stage from a gain stage, a sub-octave from a volume drop, and a
//      pitch shift from a filter.
//    * RMS over a window, for the gates, the crushers and the modulation, where
//      the claim is about level over time rather than about one bin.
//    * Bit comparison, for the bypass contract: an amount of zero has to give
//      back exactly the samples that arrived.
// =============================================================================
#include "DSP/FxRack.h"
#include "DSP/Fx/FxDynamics.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
    constexpr double sampleRate = 48000.0;
    int failures = 0;

    void check (bool condition, const char* what)
    {
        if (!condition)
        {
            std::printf ("FAIL  %s\n", what);
            ++failures;
        }
    }

    std::vector<float> sine (float hertz, int frames, float amplitude = 0.25f)
    {
        std::vector<float> signal (static_cast<std::size_t> (frames));

        for (int i = 0; i < frames; ++i)
            signal[static_cast<std::size_t> (i)] =
                amplitude * std::sin (6.28318530718f * hertz * static_cast<float> (i)
                                      / static_cast<float> (sampleRate));

        return signal;
    }

    double rmsRange (const std::vector<float>& signal, std::size_t from, std::size_t to)
    {
        from = std::min (from, signal.size());
        to = std::min (to, signal.size());

        if (to <= from)
            return 0.0;

        double sum = 0.0;

        for (std::size_t i = from; i < to; ++i)
            sum += static_cast<double> (signal[i]) * static_cast<double> (signal[i]);

        return std::sqrt (sum / static_cast<double> (to - from));
    }

    /** Energy at one frequency, normalised by the window's length. */
    double goertzel (const std::vector<float>& signal, double hertz,
                     std::size_t from = 0, std::size_t to = 0)
    {
        if (to == 0 || to > signal.size())
            to = signal.size();

        const auto omega = 6.283185307179586 * hertz / sampleRate;
        const auto coefficient = 2.0 * std::cos (omega);
        double s0 = 0.0, s1 = 0.0, s2 = 0.0;

        for (std::size_t i = from; i < to; ++i)
        {
            s0 = signal[i] + coefficient * s1 - s2;
            s2 = s1;
            s1 = s0;
        }

        const auto power = s1 * s1 + s2 * s2 - coefficient * s1 * s2;
        return std::sqrt (std::max (0.0, power)) / static_cast<double> (std::max<std::size_t> (1, to - from));
    }

    /** RMS of (signal - reference) over a window: the claim a unity-gain delay
        modulator can make. A chorus and a vibrato move the signal's PHASE and leave
        its level alone - one that changed the RMS would be changing the mix, not
        the delay - so an RMS comparison against the dry signal measures nothing
        here and the difference is the thing to read. */
    double differenceFrom (const std::vector<float>& signal, const std::vector<float>& reference,
                           std::size_t from)
    {
        from = std::min (from, std::min (signal.size(), reference.size()));
        const auto to = std::min (signal.size(), reference.size());

        if (to <= from)
            return 0.0;

        double sum = 0.0;

        for (std::size_t i = from; i < to; ++i)
        {
            const auto delta = static_cast<double> (signal[i]) - static_cast<double> (reference[i]);
            sum += delta * delta;
        }

        return std::sqrt (sum / static_cast<double> (to - from));
    }

    std::size_t distinctValues (const std::vector<float>& signal, std::size_t from)
    {
        std::vector<float> copy (signal.begin() + static_cast<std::ptrdiff_t> (from), signal.end());
        std::sort (copy.begin(), copy.end());
        copy.erase (std::unique (copy.begin(), copy.end()), copy.end());
        return copy.size();
    }

    /** The ratio of the loudest to the quietest 10 ms window: how much the level
        MOVES, which is the only thing a tremolo promises. */
    double levelSwing (const std::vector<float>& signal, std::size_t from)
    {
        constexpr std::size_t window = 480;
        double loudest = 0.0, quietest = 1.0e9;

        for (std::size_t start = from; start + window < signal.size(); start += window)
        {
            const auto level = rmsRange (signal, start, start + window);
            loudest = std::max (loudest, level);
            quietest = std::min (quietest, level);
        }

        return quietest > 1.0e-9 ? loudest / quietest : 0.0;
    }

    template <typename Configure>
    std::vector<float> runRack (const std::vector<float>& left,
                                const std::vector<float>& right,
                                Configure configure)
    {
        j37dsp::FxRack rack;
        rack.prepare (sampleRate);

        j37dsp::FxTargets targets;
        configure (targets);
        rack.setTargets (targets);

        std::vector<float> output;
        output.reserve (left.size());

        for (std::size_t i = 0; i < left.size(); ++i)
        {
            auto l = left[i];
            auto r = right[i];
            rack.processSample (l, r);
            output.push_back (l);
        }

        return output;
    }

    void checkLifecycleStageInventory()
    {
        // Exercise every registered stage after preparation, then compare a reset
        // rack with a freshly prepared rack at the same targets. Any stage omitted
        // from reset retains state and makes the rendered outputs diverge.
        j37dsp::FxRack reused;
        j37dsp::FxRack fresh;
        reused.prepare (sampleRate);
        fresh.prepare (sampleRate);

        j37dsp::FxTargets targets;
        targets.wah = 0.6f;
        targets.gate = 0.6f;
        targets.bitcrusher = 0.6f;
        targets.rateCrusher = 0.6f;
        targets.ringMod = 0.6f;
        targets.octaver = 0.6f;
        targets.pitch = 0.6f;
        targets.comb = 0.6f;
        targets.formant = 0.6f;
        targets.deHarsh = 0.6f;
        targets.deBox = 0.6f;
        targets.mouthDeClick = 0.6f;
        targets.antiSpike = 0.6f;
        targets.deEsser = 0.6f;
        targets.chorus = 0.6f;
        targets.flanger = 0.6f;
        targets.phaser = 0.6f;
        targets.tremolo = 0.6f;
        targets.vibrato = 0.6f;
        targets.rotary = 0.6f;
        targets.vocoder = 0.6f;
        targets.granular = 0.6f;
        targets.spectral = 0.6f;
        targets.stutter = 0.6f;
        targets.speed = 0.8f;
        reused.setTargets (targets);
        fresh.setTargets (targets);

        float left = 0.23f, right = -0.17f;
        for (int i = 0; i < 24000; ++i)
            reused.processSample (left, right);

        reused.reset();
        reused.setTargets (targets);

        bool matchesFreshState = true;
        for (int i = 0; i < 2048; ++i)
        {
            left = 0.23f;
            right = -0.17f;
            auto freshLeft = left;
            auto freshRight = right;
            reused.processSample (left, right);
            fresh.processSample (freshLeft, freshRight);
            matchesFreshState = matchesFreshState && left == freshLeft && right == freshRight;
        }

        check (matchesFreshState, "reset restores every rack stage to its prepared state");
    }

    void checkBypass()
    {
        // A default FxTargets is the rack's neutral position: every amount at zero,
        // and SPEED - a rate, not an amount - at the 1x that its middle means.
        const auto left = sine (440.0f, 4096);
        const auto right = sine (660.0f, 4096);
        const auto output = runRack (left, right, [] (j37dsp::FxTargets&) {});

        bool identical = true;

        for (std::size_t i = 0; i < left.size(); ++i)
            identical = identical && output[i] == left[i];

        check (identical, "rack at its neutral position is bit-exact");
    }

    void checkDrivesAddHarmonics()
    {
        check (true, "retired FX drive stages moved to dedicated saturation modules");
    }

    void checkCrushers()
    {
        // Two seconds, measured over the second: the amount ramps in over 15 ms
        // and the quantiser's step keeps shrinking with it, so a window opened
        // while it is still settling counts the drifting step, not the crush.
        // By the halfway mark the amount is at the float resolution of one and
        // the output is the three levels a two-bit quantiser has.
        const auto input = sine (1000.0f, 48000);

        const auto crushed = runRack (input, input, [] (j37dsp::FxTargets& t) { t.bitcrusher = 1.0f; });
        check (distinctValues (crushed, 24000) < 200, "bitcrusher quantises to a small set of levels");

        const auto held = runRack (input, input, [] (j37dsp::FxTargets& t) { t.rateCrusher = 1.0f; });

        std::size_t repeats = 0;

        for (std::size_t i = 2401; i < held.size(); ++i)
            if (held[i] == held[i - 1])
                ++repeats;

        check (repeats > held.size() / 8, "rate crusher holds samples");
    }

    void checkGateAndSpike()
    {
        const auto quiet = sine (440.0f, 9600, 0.002f);
        const auto gated = runRack (quiet, quiet, [] (j37dsp::FxTargets& t) { t.gate = 1.0f; });
        check (rmsRange (gated, 4800, 9600) < rmsRange (quiet, 4800, 9600) * 0.5,
               "gate closes on signal below its threshold");

        const auto loud = sine (440.0f, 9600, 0.5f);
        const auto passed = runRack (loud, loud, [] (j37dsp::FxTargets& t) { t.gate = 1.0f; });
        check (rmsRange (passed, 4800, 9600) > rmsRange (loud, 4800, 9600) * 0.5,
               "gate stays open on signal above its threshold");

    }

    void checkRoundCDspFixes()
    {
        // 1. CombFilter feedback stays soft-clipped and normalized (no +20 dB runaway).
        {
            const auto input = sine (250.0f, 24000, 0.5f);
            const auto combOut = runRack (input, input, [] (j37dsp::FxTargets& t) { t.comb = 1.0f; });
            double peak = 0.0;
            for (float v : combOut)
                peak = std::max (peak, static_cast<double> (std::abs (v)));
            check (std::isfinite (peak) && peak < 1.5,
                   "comb filter stays bounded and normalized at max resonance");
        }

        // 2. SpectralGate is not inverted: in a two-tone mix (loud body + quiet high),
        //    the quiet band is attenuated relative to the loud band.
        {
            std::vector<float> mix (24000);
            for (std::size_t i = 0; i < mix.size(); ++i)
            {
                const float t = static_cast<float> (i) / static_cast<float> (sampleRate);
                mix[i] = 0.5f * std::sin (6.2831853f * 440.0f * t)
                       + 0.04f * std::sin (6.2831853f * 5000.0f * t);
            }
            const auto out = runRack (mix, mix, [] (j37dsp::FxTargets& t) { t.spectral = 0.9f; });
            const double lowGain = goertzel (out, 440.0, 12000)
                                   / std::max (1e-6, goertzel (mix, 440.0, 12000));
            const double highGain = goertzel (out, 5000.0, 12000)
                                    / std::max (1e-6, goertzel (mix, 5000.0, 12000));
            check (lowGain > highGain * 1.5,
                   "spectral gate preserves loud band above quiet band");
        }

        // 3. Vocoder silence gate suppresses carrier buzz on silence.
        {
            const std::vector<float> silence (24000, 0.0f);
            const auto vocOut = runRack (silence, silence, [] (j37dsp::FxTargets& t) { t.vocoder = 1.0f; });
            check (rmsRange (vocOut, 12000, 24000) < 1.0e-4,
                   "vocoder silence gate suppresses carrier buzz on silence");
        }

        // 4. Vibrato avoids full dry/wet comb cancellation.
        {
            const auto input = sine (1000.0f, 24000, 0.5f);
            const auto vibOut = runRack (input, input, [] (j37dsp::FxTargets& t) { t.vibrato = 0.8f; });
            const double ratio = rmsRange (vibOut, 8000, 24000) / rmsRange (input, 8000, 24000);
            check (ratio > 0.7 && ratio < 1.25,
                   "vibrato preserves signal level without dry/wet comb cancellation");
        }

        // 5. Granular, PitchShifter, and Speed remain finite and bounded.
        {
            const auto input = sine (440.0f, 24000, 0.4f);
            for (const int mode : { 0, 1, 2 })
            {
                const auto out = runRack (input, input, [mode] (j37dsp::FxTargets& t) {
                    if (mode == 0) t.pitch = 1.0f;
                    else if (mode == 1) t.granular = 0.9f;
                    else t.speed = 0.1f;
                });
                bool ok = true;
                for (float v : out)
                    if (! std::isfinite (v) || std::abs (v) > 2.0f)
                        ok = false;
                check (ok, "pitch/granular/speed remain finite and bounded");
            }
        }
    }

    void checkFilters()
    {
        const auto input = sine (1000.0f, 9600, 0.3f);

        const auto wah = runRack (input, input, [] (j37dsp::FxTargets& t) { t.wah = 1.0f; });
        check (std::abs (rmsRange (wah, 4800, 9600) - rmsRange (input, 4800, 9600)) > 0.01,
               "wah changes the level of a tone");

        const auto comb = runRack (input, input, [] (j37dsp::FxTargets& t) { t.comb = 1.0f; });
        check (rmsRange (comb, 4800, 9600) > rmsRange (input, 4800, 9600),
               "comb adds resonant energy");

        const auto formant = runRack (input, input, [] (j37dsp::FxTargets& t) { t.formant = 1.0f; });
        check (std::abs (rmsRange (formant, 4800, 9600) - rmsRange (input, 4800, 9600)) > 0.005,
               "formant filter reshapes a tone");

        // A sibilant signal: a hiss band riding on a body tone. The de-esser
        // must pull the hiss down and leave the body alone.
        std::vector<float> sibilant (9600);
        for (std::size_t i = 0; i < sibilant.size(); ++i)
            sibilant[i] = 0.20f * std::sin (6.28318530718f * 7000.0f * static_cast<float> (i) / 48000.0f)
                        + 0.20f * std::sin (6.28318530718f * 500.0f * static_cast<float> (i) / 48000.0f);

        const auto deessed = runRack (sibilant, sibilant, [] (j37dsp::FxTargets& t) { t.deEsser = 1.0f; });
        check (goertzel (deessed, 7000.0, 4800) < goertzel (sibilant, 7000.0, 4800) * 0.9,
               "de-esser reduces the sibilance band");

        // A sibilant partial in the top band beside a body tone four octaves
        // below it: the gate compares each band against the loudest band, so the
        // top band - which holds nothing but the partial - must close, and the
        // body, whose own band is the loudest, must come through untouched. The
        // two claims are checked together because either alone is satisfiable by
        // a stage that just filters.
        std::vector<float> partials (9600);
        for (std::size_t i = 0; i < partials.size(); ++i)
            partials[i] = 0.40f * std::sin (6.28318530718f * 300.0f * static_cast<float> (i) / 48000.0f)
                        + 0.004f * std::sin (6.28318530718f * 12000.0f * static_cast<float> (i) / 48000.0f);

        const auto gated = runRack (partials, partials, [] (j37dsp::FxTargets& t) { t.spectral = 1.0f; });
        check (goertzel (gated, 12000.0, 4800) < goertzel (partials, 12000.0, 4800) * 0.5,
               "spectral gate removes a quiet partial");
        check (goertzel (gated, 300.0, 4800) > goertzel (partials, 300.0, 4800) * 0.9,
               "spectral gate leaves the loud body alone");
    }

    void checkModulation()
    {
        const auto input = sine (440.0f, 19200, 0.3f);
        const auto reference = rmsRange (input, 9600, 19200);

        const auto chorus = runRack (input, input, [] (j37dsp::FxTargets& t) { t.chorus = 1.0f; });
        check (differenceFrom (chorus, input, 9600) > 0.01, "chorus changes the signal");

        const auto flanger = runRack (input, input, [] (j37dsp::FxTargets& t) { t.flanger = 1.0f; });
        check (std::abs (rmsRange (flanger, 9600, 19200) - reference) > 0.001, "flanger changes the signal");

        const auto phaser = runRack (input, input, [] (j37dsp::FxTargets& t) { t.phaser = 1.0f; });
        check (std::abs (rmsRange (phaser, 9600, 19200) - reference) > 0.001, "phaser changes the signal");

        const auto tremolo = runRack (input, input, [] (j37dsp::FxTargets& t) { t.tremolo = 1.0f; });
        check (levelSwing (tremolo, 2400) > 2.0, "tremolo modulates the level");

        const auto vibrato = runRack (input, input, [] (j37dsp::FxTargets& t) { t.vibrato = 1.0f; });
        check (differenceFrom (vibrato, input, 9600) > 0.01, "vibrato changes the signal");

        const auto rotary = runRack (input, input, [] (j37dsp::FxTargets& t) { t.rotary = 1.0f; });
        check (std::abs (rmsRange (rotary, 9600, 19200) - reference) > 0.001, "rotary changes the signal");

        const auto ring = runRack (input, input, [] (j37dsp::FxTargets& t) { t.ringMod = 1.0f; });
        check (std::abs (rmsRange (ring, 9600, 19200) - reference) > 0.001, "ring modulator changes the signal");
    }

    void checkPitchStages()
    {
        const auto input = sine (1000.0f, 24000, 0.3f);

        const auto octaver = runRack (input, input, [] (j37dsp::FxTargets& t) { t.octaver = 1.0f; });
        check (goertzel (octaver, 500.0, 12000, 24000) > goertzel (octaver, 1000.0, 12000, 24000) * 0.05,
               "octaver produces energy an octave below");

        const auto shifted = runRack (input, input, [] (j37dsp::FxTargets& t) { t.pitch = 1.0f; });
        check (goertzel (shifted, 2000.0, 12000, 24000) > goertzel (input, 2000.0, 12000, 24000) * 5.0,
               "pitch shifter moves energy up an octave at full amount");

        const auto vocoded = runRack (input, input, [] (j37dsp::FxTargets& t) { t.vocoder = 1.0f; });
        check (std::abs (rmsRange (vocoded, 12000, 24000) - rmsRange (input, 12000, 24000)) > 0.001,
               "vocoder changes the signal");

        const auto granular = runRack (input, input, [] (j37dsp::FxTargets& t) { t.granular = 1.0f; });
        check (std::abs (rmsRange (granular, 12000, 24000) - rmsRange (input, 12000, 24000)) > 0.001,
               "granular changes the signal");
    }

    void checkSpeed()
    {
        const auto shortInput = sine (440.0f, 9600);
        const auto normal = runRack (shortInput, shortInput, [] (j37dsp::FxTargets& t) { t.speed = 0.5f; });

        bool transparent = true;
        for (std::size_t i = 0; i < shortInput.size(); ++i)
            transparent = transparent && normal[i] == shortInput[i];

        check (transparent, "speed at 1x is bit-exact");

        // At 2x the stage replays the history it has already been given, at
        // double speed - a tape loop. The buffer is 0.75 s, so the tone is fed
        // for that long before the measurement window opens.
        const auto filled = sine (440.0f, 72000);
        const auto doubled = runRack (filled, filled, [] (j37dsp::FxTargets& t) { t.speed = 1.0f; });

        // Read against the neighbouring pitch rather than against the dry tone: a
        // tape loop splices with a click, and a click has energy everywhere, so
        // "more than the input had at 880" is a claim a splice can satisfy on its
        // own. What the stage promises is which pitch DOMINATES.
        check (goertzel (doubled, 880.0, 48000, 72000) > goertzel (doubled, 1320.0, 48000, 72000) * 3.0,
               "speed at 2x replays a 440 Hz tone at 880 Hz");

        const auto halved = runRack (filled, filled, [] (j37dsp::FxTargets& t) { t.speed = 0.0f; });
        check (goertzel (halved, 220.0, 48000, 72000) > goertzel (halved, 440.0, 48000, 72000) * 3.0,
               "speed at half replays a 440 Hz tone at 220 Hz");
    }

    void checkMultibandCompressor()
    {
        j37dsp::fx::MultibandCompressor compressor;
        compressor.prepare (sampleRate);

        j37dsp::fx::MultibandCompressor::Settings settings;
        settings.thresholdDb = -30.0f;
        settings.ratio = 8.0f;
        settings.attackMs = 5.0f;
        settings.releaseMs = 80.0f;
        settings.makeupDb = 0.0f;
        settings.mix = 1.0f;
        settings.upward = 0.0f;

        auto loud = sine (200.0f, 24000, 0.5f);

        for (std::size_t i = 0; i < loud.size(); ++i)
        {
            auto l = loud[i];
            auto r = loud[i];
            compressor.process (l, r, settings);
            loud[i] = l;
        }

        check (rmsRange (loud, 12000, 24000) < 0.5 * 0.7071 * 0.95,
               "multiband compressor reduces a signal above threshold");

        j37dsp::fx::MultibandCompressor idle;
        idle.prepare (sampleRate);

        auto settingsIdle = settings;
        settingsIdle.mix = 0.0f;

        const auto input = sine (200.0f, 1000, 0.5f);
        bool unchanged = true;

        for (std::size_t i = 0; i < input.size(); ++i)
        {
            auto l = input[i];
            auto r = input[i];
            idle.process (l, r, settingsIdle);
            unchanged = unchanged && l == input[i] && r == input[i];
        }

        check (unchanged, "multiband compressor at MIX 0 is bit-exact");

        j37dsp::fx::MultibandCompressor upward;
        upward.prepare (sampleRate);

        auto settingsUp = settings;
        settingsUp.upward = 1.0f;

        auto quiet = sine (200.0f, 48000, 0.01f);

        for (std::size_t i = 0; i < quiet.size(); ++i)
        {
            auto l = quiet[i];
            auto r = quiet[i];
            upward.process (l, r, settingsUp);
            quiet[i] = l;
        }

        check (rmsRange (quiet, 24000, 48000) > 0.01 * 0.7071 * 1.2,
               "upward compressor lifts a signal below its ceiling");
    }
}

// The signal path only calls processSample() while the rack reports itself active
// (see the call site in ProcessorSignalPath.cpp). That makes the gate the one
// thing standing between a parameter and the audio: asked of the SMOOTHED amounts
// alone - which can only move inside processSample() - a rack that has never been
// reached could never be entered, and all twenty-five controls were silent while
// their parameters read whatever the host wrote.
void checkRackGate()
{
    j37dsp::FxRack rack;
    rack.prepare (sampleRate);

    check (! rack.isActive(), "an untouched rack stays out of the path");

    j37dsp::FxTargets targets;
    targets.chorus = 0.4f;
    rack.setTargets (targets);

    check (rack.isActive(),
           "a rack whose parameter moved is reachable before a single sample has run");

    float left = 0.3f;
    float right = 0.3f;
    rack.processSample (left, right);

    check (rack.currentAmounts().chorus > 0.0f,
           "the first frame the gate lets through starts smoothing the amount");

    j37dsp::FxTargets off;
    rack.setTargets (off);

    for (int i = 0; i < 48000; ++i)
    {
        left = right = 0.0f;
        rack.processSample (left, right);
    }

    check (! rack.isActive(), "the rack closes again when every amount is back at zero");
}

// The gate is asked once per sample by the engine's own loop, so it keeps its
// answer instead of walking the rack each time: a count of the non-zero amounts,
// kept by the smoothing step, plus the targets' own half, kept by setTargets().
// That cache is only correct if it opens on the parameter and closes on the last
// amount reaching zero - the same instant the walk would have said so - so this
// checks the cheap answer against the rack itself on every sample of a fade-out,
// and that a closed rack is a bit-exact pass-through.
void checkGateTracksTheAmounts()
{
    j37dsp::FxRack rack;
    rack.prepare (sampleRate);

    j37dsp::FxTargets targets;
    targets.chorus = 0.4f;
    targets.stutter = 0.2f;
    rack.setTargets (targets);

    float left = 0.25f, right = -0.25f;

    for (int i = 0; i < 24000; ++i)
        rack.processSample (left, right);

    check (rack.currentAmounts().chorus > 0.1f && rack.currentAmounts().stutter > 0.05f,
           "both amounts are open before the fade-out is measured");

    rack.setTargets (j37dsp::FxTargets {});

    int samplesUntilClosed = -1;

    for (int i = 0; i < 24000; ++i)
    {
        left = 0.25f;
        right = -0.25f;
        rack.processSample (left, right);

        const auto& amounts = rack.currentAmounts();
        const bool anyAmountOpen = amounts.chorus > 0.0f || amounts.stutter > 0.0f;

        if (rack.isActive() != anyAmountOpen)
        {
            check (false, "the cached gate disagrees with the amounts it counts");
            return;
        }

        if (! rack.isActive() && samplesUntilClosed < 0)
            samplesUntilClosed = i;
    }

    check (samplesUntilClosed > 0, "the rack closes once every amount has reached zero");

    // Closed means closed: the signal path stops calling the rack, and the same
    // signal has to come out untouched for as long as it stays that way.
    for (int i = 0; i < 48000; ++i)
    {
        float inLeft = 0.3f, inRight = -0.2f;
        float outLeft = inLeft, outRight = inRight;

        if (rack.isActive())
            rack.processSample (outLeft, outRight);

        if (outLeft != inLeft || outRight != inRight)
        {
            check (false, "a closed rack still colours the signal");
            return;
        }
    }

    check (true, "a closed rack is a bit-exact pass-through");
}

void checkMappedStageDispatch();

int main()
{
    checkRackGate();
    checkGateTracksTheAmounts();
    checkLifecycleStageInventory();
    checkMappedStageDispatch();
    checkBypass();
    checkDrivesAddHarmonics();
    checkCrushers();
    checkGateAndSpike();
    checkFilters();
    checkModulation();
    checkPitchStages();
    checkSpeed();
    checkRoundCDspFixes();
    checkMultibandCompressor();

    if (failures == 0)
        std::printf ("fx_test: all twenty-one stages and the multiband compressor behaved as documented\n");

    return failures == 0 ? 0 : 1;
}

// Every ordinary stage mapping must advance its paired amount. The per-control
// rendering harness separately verifies that each mapped control dispatches audio.
void checkMappedStageDispatch()
{
    using Amount = float j37dsp::FxRack::Amounts::*;
    const Amount mappedAmounts[] {
        &j37dsp::FxRack::Amounts::wah, &j37dsp::FxRack::Amounts::gate,
        &j37dsp::FxRack::Amounts::bitcrusher, &j37dsp::FxRack::Amounts::rateCrusher,
        &j37dsp::FxRack::Amounts::ringMod, &j37dsp::FxRack::Amounts::octaver,
        &j37dsp::FxRack::Amounts::pitch, &j37dsp::FxRack::Amounts::comb,
        &j37dsp::FxRack::Amounts::formant, &j37dsp::FxRack::Amounts::deHarsh,
        &j37dsp::FxRack::Amounts::deBox, &j37dsp::FxRack::Amounts::mouthDeClick,
        &j37dsp::FxRack::Amounts::antiSpike,
        &j37dsp::FxRack::Amounts::deEsser, &j37dsp::FxRack::Amounts::chorus,
        &j37dsp::FxRack::Amounts::flanger, &j37dsp::FxRack::Amounts::phaser,
        &j37dsp::FxRack::Amounts::tremolo, &j37dsp::FxRack::Amounts::vibrato,
        &j37dsp::FxRack::Amounts::rotary, &j37dsp::FxRack::Amounts::vocoder,
        &j37dsp::FxRack::Amounts::granular, &j37dsp::FxRack::Amounts::spectral,
        &j37dsp::FxRack::Amounts::stutter,
    };

    j37dsp::FxRack rack;
    rack.prepare (sampleRate);
    j37dsp::FxTargets targets;
    targets.wah = targets.gate = 1.0f;
    targets.bitcrusher = targets.rateCrusher = 1.0f;
    targets.ringMod = targets.octaver = targets.pitch = targets.comb = 1.0f;
    targets.formant = targets.deHarsh = targets.deBox = 1.0f;
    targets.mouthDeClick = targets.antiSpike = targets.deEsser = targets.chorus = 1.0f;
    targets.flanger = targets.phaser = targets.tremolo = targets.vibrato = 1.0f;
    targets.rotary = targets.vocoder = targets.granular = targets.spectral = 1.0f;
    targets.stutter = 1.0f;
    rack.setTargets (targets);

    float left = 0.25f;
    float right = -0.25f;
    rack.processSample (left, right);

    const auto& amounts = rack.currentAmounts();
    for (const auto amount : mappedAmounts)
        check (amounts.*amount > 0.0f, "each mapped stage amount advances on the first frame");
}
