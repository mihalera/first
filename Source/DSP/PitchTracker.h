// =============================================================================
//  The pitch tracker: the note the autotune stage corrects towards, by YIN.
//
//  Driven on signal by tests/pitch/pitch_test.cpp, which includes this header
//  rather than a copy cut out of PluginProcessor.h, and instantiated by
//  tests/dsp/check_headers_juce.sh against real JUCE. The conventions of
//  Source/DSP/ are stated in J37Math.h.
// =============================================================================
#pragma once

#include <array>
#include <cmath>
#include <cstddef>

//==============================================================================
/**
    The pitch the autotune stage corrects towards, measured by YIN.

    What this replaces counted ZERO CROSSINGS of the input and inferred a
    frequency from their rate. That is a rate detector, not a pitch detector: on
    a signal with strong harmonics it locks onto whichever overtone supplies the
    crossings (a guitar's second harmonic reads an octave high, which is how a
    "corrector" can leave a note exactly where it was), and on NOISE - which has
    as many crossings as it has samples - it reports a confident frequency that
    is nothing but hiss, so the correction chased the noise floor instead of the
    note. Both of those were reported, in one sentence, as "autotune does
    nothing": it moved the pitch towards the wrong number, or towards a number
    that was not a pitch at all.

    YIN is a PERIOD detector, and it answers both: it looks for the lag at which
    the waveform best predicts itself (the difference function), normalises that
    difference by the mean difference over every shorter lag - which is what
    removes the octave errors a bare autocorrelation makes - and reports the
    first lag that falls under a threshold, with a confidence of one minus the
    normalised difference there. A noise floor has no such lag and reports no
    confidence, and the caller reads that as leave this alone.

    The analysis runs at the nearest supported integer decimation to 12 kHz.
    Rounding makes the actual rate vary slightly with the input rate, so the
    effective pitch limits are tested over session and oversampled rates; the
    tracker does not claim an identical analysis rate for every host rate.

    The WINDOW and the REFRESH are stated in SECONDS, not in frames, because
    they are what the correction's timing is made of: 42.7 ms of window and
    21.3 ms between analyses are those numbers at the 12 kHz target, and a
    session that analyses at 11.025 kHz would otherwise get a longer window and
    a longer refresh for no reason but its decimation. The frames are therefore
    derived from the seconds in prepare(). The estimate is refreshed every
    21.3 ms - fast enough to follow a note and slow enough that the difference
    function is a few percent of one core - and it is only ever paid while the
    stage is switched on.
*/
struct PitchTracker
{
    // 42.7 ms of window gives the difference function 21.3 ms of overlap for
    // lags up to 21.3 ms: 47 Hz at the 12 kHz analysis rate, and the same 47 Hz
    // at any rate once the frames follow the seconds.
    static constexpr double windowSeconds = 512.0 / 12000.0;
    static constexpr double refreshSeconds = 256.0 / 12000.0;
    // The buffers are sized for the highest analysis rate prepare() can produce.
    // That is not the 12 kHz target: the decimation is an integer divider, so a
    // session rate just under 1.5x the target analyses with no decimation at all
    // and lands at about 1.5x the target - 1.5x this window and this refresh.
    static constexpr int maxAnalysisFrames = 768;
    static constexpr int maxRefreshFrames = 384;
    // THE SEARCH FLOOR is the shortest lag the difference function is asked
    // about, and therefore the top of the range the tracker can resolve:
    // 3000 Hz at the 12 kHz analysis rate. It is 4 rather than 8 because 8
    // folded every note above 1500 Hz down an octave and reported it with the
    // confidence of a real reading - a 1760 Hz tone read 880.16 Hz at 0.94
    // confidence, 2000 Hz read 1002.77 at 1.00 and 2350 Hz read 1182.03 at
    // 0.97. Those readings land INSIDE the band the autotune stage accepts
    // (45 to 1400 Hz, see autoTuneReadingIsUsable), so the corrector pulled
    // material it exists to leave alone. At 4 those three read 1769, 2022 and
    // 2392 Hz, and every reading from 55 Hz to 880 Hz is unchanged to the last
    // printed cent at 44.1, 48, 96 and 192 kHz, harmonic cases included -
    // tests/pitch pins both halves of that.
    static constexpr int minTau = 4;
    static constexpr float analysisTargetRate = 12000.0f;
    static constexpr float threshold = 0.15f;
    static constexpr float silentRms = 1.0e-4f;
    static constexpr float octaveGuardLog2 = 0.15f;

    /** Prepares the decimation for a rate. Called from setOversamplingFactor,
        with the ENGINE's rate rather than the session's, because that is the rate
        the frames it is pushed arrive at. */
    void prepare (double sampleRateIn)
    {
        constexpr double defaultRate = 48000.0;
        constexpr double minimumSupportedRate = 8000.0;
        //  The highest rate the plugin can hand this detector. It is the ENGINE's
        //  rate, which is the session's times OVERSAMPLING, so 8x of a 192 kHz
        //  session is 1.536 MHz. The old 768 kHz ceiling was below that, and a
        //  rate above it fell back to 48 kHz - the decimation then averaged four
        //  engine frames instead of 128, the window became 0.33 ms instead of
        //  42.7 ms, and autotune simply stopped reading the note. 4 MHz leaves
        //  room for 8x of a 384 kHz session without making the decimation
        //  anything but an integer divider (4 MHz / 12 kHz = 333).
        constexpr double maxSupportedRate = 4000000.0;
        const auto sampleRate = std::isfinite (sampleRateIn)
                                  && sampleRateIn >= minimumSupportedRate
                                  && sampleRateIn <= maxSupportedRate
                                  ? sampleRateIn : defaultRate;
        // Round to the nearest integer divider. The actual rate therefore stays
        // close to target; the rate sweep pins the supported pitch range across
        // session and oversampled rates.
        decimation = juce::jmax (1, juce::roundToInt (sampleRate / analysisTargetRate));
        analysisRate = static_cast<float> (sampleRate) / static_cast<float> (decimation);

        maxLag = refreshFramesFor (analysisRate);
        analysisFrames = juce::jmax (analysisFramesFor (analysisRate), maxLag + 1);
        differenceFrames = analysisFrames - maxLag;
        reset();
    }

    /** The analysis window in frames at an analysis rate: the seconds above, not
        a constant frame count. Public so that AutoTuneInputDelay can derive the
        delay it applies from the same geometry the tracker actually runs. */
    static int analysisFramesFor (float analysisRateHz) noexcept
    {
        return juce::jlimit (2 * minTau, maxAnalysisFrames,
                             juce::roundToInt (windowSeconds * analysisRateHz));
    }

    /** The refresh interval in frames at an analysis rate; also the longest lag,
        which is the window's second half. */
    static int refreshFramesFor (float analysisRateHz) noexcept
    {
        return juce::jlimit (minTau, maxRefreshFrames,
                             juce::roundToInt (refreshSeconds * analysisRateHz));
    }

    void reset() noexcept
    {
        window.fill (0.0f);
        writeIndex = 0;
        sinceAnalysis = 0;
        framesSinceReset = 0;
        decimationCounter = 0;
        decimationSum = 0.0f;
        frequencyValue = 0.0f;
        periodValue = 0.0f;
        confidenceValue = 0.0f;
        lastFrequency = 0.0f;
        lastConfidence = 0.0f;
        for (auto& value : difference) value = 0.0f;
        for (auto& value : normalised) value = 0.0f;
    }

    /** One input frame of the signal to be tracked (the mono sum of the pair). */
    void push (float sample) noexcept
    {
        // The decimation is a box average: a cheap low-pass whose passband
        // covers everything the analysis cares about and whose stopband is what
        // keeps the lag search from confusing the top octave. Invalid samples
        // contribute silence rather than contaminating later analysis windows.
        decimationSum += std::isfinite (sample) ? sample : 0.0f;

        if (++decimationCounter < decimation)
            return;

        window[static_cast<std::size_t> (writeIndex)] = decimationSum
                                                       / static_cast<float> (decimation);
        decimationCounter = 0;
        decimationSum = 0.0f;
        writeIndex = (writeIndex + 1) % analysisFrames;
        ++framesSinceReset;

        if (++sinceAnalysis >= maxLag)
        {
            sinceAnalysis = 0;
            analyse();
        }
    }

    /** The detected fundamental in Hz, held between analyses. Zero until a
        reading exists. */
    float frequency() const noexcept { return frequencyValue; }

    /** The period of that fundamental in frames of the rate it was pushed at -
        what the shifter's grains are measured in. Zero with no reading. */
    float periodFrames() const noexcept { return periodValue; }

    /** One minus the normalised difference at the chosen lag: 1 is a perfectly
        periodic signal, 0 is noise or silence. */
    float confidence() const noexcept { return confidenceValue; }

    /** The decimated rate the lag search runs at. The caller needs it because
        `periodFrames()` is measured in frames of THIS rate, while the shifter it
        drives runs at the session rate: one is a multiple of the other. */
    float analysisRateHz() const noexcept { return analysisRate; }

    /** True when the last analysis found a confident, voiced pitch (not gated
        by the unvoiced sibilant guard). */
    bool isVoiced() const noexcept
    {
        return frequencyValue > 0.0f && confidenceValue >= 0.70f && ! lastUnvoicedSibilant;
    }

    float lastZeroCrossingRate() const noexcept { return lastZcr; }

private:
    void clearReading() noexcept
    {
        frequencyValue = 0.0f;
        periodValue = 0.0f;
        confidenceValue = 0.0f;
        lastFrequency = 0.0f;
        lastConfidence = 0.0f;
    }

    void analyse() noexcept
    {
        // A reading needs a full window behind it: until that many decimated
        // frames have gone in, part of what the difference function reads is
        // still zeros, and a difference against zeros reads as a very confident
        // pitch at the length of the gap.
        if (framesSinceReset < analysisFrames)
        {
            clearReading();
            return;
        }

        const auto at = [this] (int index) noexcept
        {
            return window[static_cast<std::size_t> ((writeIndex + index) % analysisFrames)];
        };

        auto energy = 0.0f;
        for (int frame = 0; frame < differenceFrames; ++frame)
        {
            const auto value = at (frame);
            energy += value * value;
        }

        if (std::sqrt (std::max (0.0f, energy) / static_cast<float> (differenceFrames)) < silentRms)
        {
            lastZcr = 0.0f;
            lastUnvoicedSibilant = false;
            clearReading();
            return;
        }

        // Normalized zero-crossing rate over the analysis window to distinguish
        // unvoiced sibilants (/s/, /sh/, /f/) from voiced pitch periods.
        int crossings = 0;
        float prevSample = at (0);
        for (int frame = 1; frame < differenceFrames; ++frame)
        {
            const float curSample = at (frame);
            if ((prevSample < 0.0f && curSample >= 0.0f)
                || (prevSample >= 0.0f && curSample < 0.0f))
            {
                ++crossings;
            }
            prevSample = curSample;
        }
        lastZcr = static_cast<float> (crossings) / static_cast<float> (std::max (1, differenceFrames));

        // The difference function, over every lag the normalisation needs - 
        // including the very short ones, because it is the MEAN over all shorter
        // lags that makes the normalisation mean what it means.
        for (int tau = 1; tau <= maxLag; ++tau)
        {
            auto sum = 0.0f;
            for (int frame = 0; frame < differenceFrames; ++frame)
            {
                const auto delta = at (frame) - at (frame + tau);
                sum += delta * delta;
            }

            difference[static_cast<std::size_t> (tau - 1)] = sum;
        }

        // Cumulative mean normalisation: d'(tau) = d(tau) * tau / sum(d(1..tau)).
        auto running = 0.0f;
        for (int tau = 1; tau <= maxLag; ++tau)
        {
            const auto index = static_cast<std::size_t> (tau - 1);
            running += difference[index];
            normalised[index] = running > 0.0f
                                    ? difference[index] * static_cast<float> (tau) / running
                                    : 1.0f;
        }

        // The first lag under the threshold, walked on to its own minimum: that
        // is YIN's rule, and the walking is what keeps the estimate on the true
        // period rather than on the first lag that squeaked under the line.
        auto tau = -1;

        for (int candidate = minTau; candidate <= maxLag; ++candidate)
        {
            const auto index = static_cast<std::size_t> (candidate - 1);

            if (normalised[index] < threshold)
            {
                while (candidate < maxLag
                       && normalised[static_cast<std::size_t> (candidate)] < normalised[index])
                    ++candidate;

                tau = candidate;
                break;
            }
        }

        auto confidence = 0.0f;

        if (tau < 0)
        {
            // Nothing under the threshold: the deepest minimum is the only
            // candidate left, and it is only a pitch if it is deep at all.
            auto deepest = minTau;

            for (int candidate = minTau; candidate <= maxLag; ++candidate)
                if (normalised[static_cast<std::size_t> (candidate - 1)]
                        < normalised[static_cast<std::size_t> (deepest - 1)])
                    deepest = candidate;

            if (normalised[static_cast<std::size_t> (deepest - 1)] < 0.5f)
                tau = deepest;
        }

        if (tau < 0)
        {
            clearReading();
            return;
        }

        confidence = juce::jlimit (0.0f, 1.0f, 1.0f - normalised[static_cast<std::size_t> (tau - 1)]);

        // Unvoiced sibilant guard: high ZCR with weak periodicity should not
        // pull unvoiced consonants off pitch.
        if (lastZcr > 0.38f && confidence < 0.82f)
        {
            lastUnvoicedSibilant = true;
            clearReading();
            return;
        }
        lastUnvoicedSibilant = false;

        // Parabolic interpolation between the chosen lag and its neighbours, on
        // the NORMALISED difference: the refinement is what makes the estimate
        // accurate enough to hear, and using d' rather than d keeps it on the
        // same curve the choice was made on.
        auto refined = static_cast<float> (tau);

        if (tau > minTau && tau < maxLag)
        {
            const auto before = normalised[static_cast<std::size_t> (tau - 2)];
            const auto here = normalised[static_cast<std::size_t> (tau - 1)];
            const auto after = normalised[static_cast<std::size_t> (tau)];
            const auto denominator = 2.0f * (2.0f * here - before - after);

            if (std::abs (denominator) > 1.0e-9f)
                refined += (after - before) / denominator;
        }

        if (! std::isfinite (refined) || refined <= 0.0f)
        {
            clearReading();
            return;
        }

        refined = juce::jlimit (static_cast<float> (minTau),
                                static_cast<float> (maxLag), refined);
        auto hz = analysisRate / refined;

        if (! std::isfinite (hz) || hz <= 0.0f)
        {
            clearReading();
            return;
        }

        // The octave guard. A period detector's one characteristic failure is a
        // strong second harmonic reading an octave high, and it is recognisable:
        // the reading is near-exactly an octave away AND less confident than the
        // note it is replacing. Staying on the note the voice was singing is
        // right in that case, and one refresh of latency on a genuine octave jump
        // is not something a corrector can be heard to have.
        if (lastFrequency > 0.0f && confidence < lastConfidence - 0.2f)
        {
            auto best = hz;
            auto bestError = std::abs (std::log2 (hz / lastFrequency));

            for (const auto candidate : { hz * 0.5f, hz * 2.0f })
            {
                if (! std::isfinite (candidate) || candidate <= 0.0f
                    || candidate < analysisRate / static_cast<float> (maxLag)
                    || candidate > analysisRate / static_cast<float> (minTau))
                    continue;

                const auto error = std::abs (std::log2 (candidate / lastFrequency));

                // Only an octave move is a candidate, and only if it actually
                // lands closer to what was last heard - so a genuine leap to a
                // fifth is left alone, and a wrong octave is not.
                if (std::isfinite (error)
                    && std::abs (error - 1.0f) < octaveGuardLog2 && error < bestError)
                {
                    best = candidate;
                    bestError = error;
                }
            }

            hz = best;
        }

        if (! std::isfinite (hz) || hz <= 0.0f
            || ! std::isfinite (analysisRate / hz))
        {
            clearReading();
            return;
        }

        frequencyValue = hz;
        periodValue = analysisRate > 0.0f ? analysisRate / hz : 0.0f;
        confidenceValue = confidence;
        lastFrequency = hz;
        lastConfidence = confidence;
    }

    std::array<float, maxAnalysisFrames> window {};
    std::array<float, maxRefreshFrames> difference {};
    std::array<float, maxRefreshFrames> normalised {};
    int analysisFrames = 512;
    int maxLag = 256;
    int differenceFrames = 256;
    int writeIndex = 0;
    int sinceAnalysis = 0;
    int framesSinceReset = 0;
    int decimation = 4;
    int decimationCounter = 0;
    float decimationSum = 0.0f;
    float analysisRate = 12000.0f;
    float frequencyValue = 0.0f;
    float periodValue = 0.0f;
    float confidenceValue = 0.0f;
    float lastFrequency = 0.0f;
    float lastConfidence = 0.0f;
    float lastZcr = 0.0f;
    bool lastUnvoicedSibilant = false;
};
