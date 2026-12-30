// =============================================================================
//  The pitch tracker: the note the autotune stage corrects towards, by YIN.
//
//  Driven on signal by tests/pitch/pitch_test.cpp, which includes this header
//  rather than a copy cut out of PluginProcessor.h, and instantiated by
//  tests/dsp/check_headers_juce.sh against real JUCE. The conventions of
//  Source/DSP/ are stated in J37Math.h.
// =============================================================================
#pragma once

#include <algorithm>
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

        // 25 Hz one-pole DC blocker before decimation/ZCR so asymmetric waves
        // or DC offsets cannot bias the difference function or zero crossings.
        dcBlockR = juce::jlimit (
            0.5f, 0.9999f,
            1.0f - (juce::MathConstants<float>::twoPi * 25.0f) / static_cast<float> (sampleRate));

        // 2-pole Butterworth anti-aliasing low-pass before decimation.
        useAntiAlias = (decimation > 1);
        if (useAntiAlias)
        {
            const double fc = std::min (0.38 * static_cast<double> (analysisRate), 4500.0);
            const double k = std::tan (static_cast<double> (juce::MathConstants<float>::pi) * fc / sampleRate);
            const double k2 = k * k;
            const double sqrt2 = 1.4142135623730950488;
            const double norm = 1.0 / (1.0 + sqrt2 * k + k2);
            aaB0 = static_cast<float> (k2 * norm);
            aaB1 = static_cast<float> (2.0 * k2 * norm);
            aaB2 = aaB0;
            aaA1 = static_cast<float> (2.0 * (k2 - 1.0) * norm);
            aaA2 = static_cast<float> ((1.0 - sqrt2 * k + k2) * norm);
        }
        else
        {
            aaB0 = 1.0f;
            aaB1 = 0.0f;
            aaB2 = 0.0f;
            aaA1 = 0.0f;
            aaA2 = 0.0f;
        }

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
        dcX = 0.0f;
        dcY = 0.0f;
        aaZ1 = 0.0f;
        aaZ2 = 0.0f;
        pendingOctaveCount = 0;
        lastZcr = 0.0f;
        lastUnvoicedSibilant = false;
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
        // Sanitize non-finite inputs, remove DC, and apply the anti-aliasing
        // Butterworth LPF before boxcar decimation so high harmonics cannot
        // alias back into the pitch band.
        const float clean = std::isfinite (sample) ? sample : 0.0f;
        const float ac = clean - dcX + dcBlockR * dcY;
        dcX = clean;
        dcY = ac;

        float filtered = ac;
        if (useAntiAlias)
        {
            filtered = aaB0 * ac + aaZ1;
            aaZ1 = aaB1 * ac - aaA1 * filtered + aaZ2;
            aaZ2 = aaB2 * ac - aaA2 * filtered;
        }

        decimationSum += filtered;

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
        pendingOctaveCount = 0;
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
            pendingOctaveCount = 0;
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

        const auto findLocalMinNear = [this] (int center, int radius) noexcept
        {
            const int lo = std::max (minTau, center - radius);
            const int hi = std::min (maxLag, center + radius);
            int bestLag = lo;
            float bestVal = normalised[static_cast<std::size_t> (lo - 1)];
            for (int t = lo + 1; t <= hi; ++t)
            {
                const float v = normalised[static_cast<std::size_t> (t - 1)];
                if (v < bestVal)
                {
                    bestVal = v;
                    bestLag = t;
                }
            }
            return bestLag;
        };

        const auto refineLag = [this] (int t, float& outMinVal) noexcept
        {
            float refined = static_cast<float> (t);
            outMinVal = normalised[static_cast<std::size_t> (t - 1)];
            if (t > minTau && t < maxLag)
            {
                const float before = normalised[static_cast<std::size_t> (t - 2)];
                const float here = normalised[static_cast<std::size_t> (t - 1)];
                const float after = normalised[static_cast<std::size_t> (t)];
                const float curv = before + after - 2.0f * here;
                if (curv > 1.0e-9f)
                {
                    const float delta = juce::jlimit (-0.5f, 0.5f, 0.5f * (before - after) / curv);
                    refined += delta;
                    outMinVal = juce::jlimit (
                        0.0f, here,
                        here - 0.125f * (after - before) * (after - before) / curv);
                }
            }
            return juce::jlimit (static_cast<float> (minTau),
                                 static_cast<float> (maxLag), refined);
        };

        // Find the global deepest minimum across [minTau, maxLag] to derive an
        // adaptive YIN threshold and reject non-periodic frames.
        int deepestTau = minTau;
        float deepestVal = normalised[static_cast<std::size_t> (minTau - 1)];
        for (int candidate = minTau + 1; candidate <= maxLag; ++candidate)
        {
            const float val = normalised[static_cast<std::size_t> (candidate - 1)];
            if (val < deepestVal)
            {
                deepestVal = val;
                deepestTau = candidate;
            }
        }

        if (deepestVal >= 0.45f)
        {
            pendingOctaveCount = 0;
            clearReading();
            return;
        }

        const float effThreshold = juce::jlimit (threshold, 0.22f, deepestVal + 0.05f);

        // The first lag under the threshold, walked to the ACTUAL local valley
        // bottom (comparing against candidate - 1, not a stale index outside the
        // loop).
        int tau = -1;
        for (int candidate = minTau; candidate <= maxLag; ++candidate)
        {
            if (normalised[static_cast<std::size_t> (candidate - 1)] < effThreshold)
            {
                while (candidate < maxLag
                       && normalised[static_cast<std::size_t> (candidate)]
                              < normalised[static_cast<std::size_t> (candidate - 1)])
                {
                    ++candidate;
                }

                tau = candidate;
                break;
            }
        }

        if (tau < 0)
            tau = deepestTau;

        // Harmonic / octave disambiguation on the CMNDF curve.
        float d1 = normalised[static_cast<std::size_t> (tau - 1)];

        // Octave-up guard: when the 2nd or 3rd harmonic dominates, d'(tau) dips
        // below threshold at T/2 or T/3, but the true period T (2*tau or 3*tau)
        // has a dramatically deeper CMNDF valley.
        if (2 * tau <= maxLag)
        {
            const int tau2 = findLocalMinNear (2 * tau, 2);
            const float d2 = normalised[static_cast<std::size_t> (tau2 - 1)];
            if (d2 < 0.50f * d1 && (d1 - d2) > 0.045f && d2 < 0.12f)
            {
                tau = tau2;
                d1 = d2;
            }
        }
        else if (3 * tau <= maxLag)
        {
            const int tau3 = findLocalMinNear (3 * tau, 2);
            const float d3 = normalised[static_cast<std::size_t> (tau3 - 1)];
            if (d3 < 0.35f * d1 && (d1 - d3) > 0.06f && d3 < 0.08f)
            {
                tau = tau3;
                d1 = d3;
            }
        }

        // Octave-down guard: if threshold selection jumped past a valid T/2 dip
        // to the double period 2T, promote back to T/2 unless we are already
        // locked near the lower octave.
        if (tau >= 2 * minTau)
        {
            const int tauHalf = findLocalMinNear (tau / 2, 1);
            const float dHalf = normalised[static_cast<std::size_t> (tauHalf - 1)];
            const float candHz = analysisRate / static_cast<float> (tauHalf);
            const float currHz = analysisRate / static_cast<float> (tau);
            const bool alreadyOnLower = (lastFrequency > 0.0f)
                                        && (std::abs (std::log2 (currHz / lastFrequency)) < 0.20f)
                                        && (std::abs (std::log2 (candHz / lastFrequency)) > 0.50f);
            if (! alreadyOnLower && dHalf < 0.16f && dHalf <= d1 + 0.025f)
            {
                tau = tauHalf;
                d1 = dHalf;
            }
        }

        float dMinInterp = d1;
        float refined = refineLag (tau, dMinInterp);

        if (! std::isfinite (refined) || refined <= 0.0f)
        {
            clearReading();
            return;
        }

        float confidence = juce::jlimit (0.0f, 1.0f, 1.0f - dMinInterp);

        // Unvoiced sibilant guard: high ZCR with weak periodicity should not
        // pull unvoiced consonants off pitch.
        if (lastZcr > 0.38f && confidence < 0.82f)
        {
            lastUnvoicedSibilant = true;
            pendingOctaveCount = 0;
            clearReading();
            return;
        }
        lastUnvoicedSibilant = false;

        float hz = analysisRate / refined;

        if (! std::isfinite (hz) || hz <= 0.0f)
        {
            clearReading();
            return;
        }

        // Fixed temporal octave continuity guard. Suppresses single-frame
        // octave flips while allowing genuine sustained octave leaps to land
        // after two consecutive frames.
        if (lastFrequency > 0.0f)
        {
            const float logRatio = std::log2 (hz / lastFrequency);
            const float absOctaveErr = std::abs (std::abs (logRatio) - 1.0f);
            if (std::isfinite (absOctaveErr) && absOctaveErr < octaveGuardLog2)
            {
                const float altHz = logRatio > 0.0f ? (hz * 0.5f) : (hz * 2.0f);
                const float minHz = analysisRate / static_cast<float> (maxLag);
                const float maxHz = analysisRate / static_cast<float> (minTau);
                if (std::isfinite (altHz) && altHz >= minHz && altHz <= maxHz)
                {
                    const int altTauGuess = juce::jlimit (
                        minTau, maxLag, juce::roundToInt (analysisRate / altHz));
                    const int altTau = findLocalMinNear (altTauGuess, 2);
                    float altD = 1.0f;
                    const float altRefined = refineLag (altTau, altD);
                    if (altD < 0.28f && altD < dMinInterp + 0.16f
                        && (confidence < lastConfidence - 0.05f || pendingOctaveCount < 2))
                    {
                        ++pendingOctaveCount;
                        hz = analysisRate / altRefined;
                        confidence = juce::jlimit (0.0f, 1.0f, 1.0f - altD);
                    }
                    else
                    {
                        pendingOctaveCount = 0;
                    }
                }
                else
                {
                    pendingOctaveCount = 0;
                }
            }
            else
            {
                pendingOctaveCount = 0;
            }
        }
        else
        {
            pendingOctaveCount = 0;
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
    int pendingOctaveCount = 0;
    float decimationSum = 0.0f;
    float dcBlockR = 0.9967f;
    float dcX = 0.0f;
    float dcY = 0.0f;
    float aaB0 = 1.0f;
    float aaB1 = 0.0f;
    float aaB2 = 0.0f;
    float aaA1 = 0.0f;
    float aaA2 = 0.0f;
    float aaZ1 = 0.0f;
    float aaZ2 = 0.0f;
    bool useAntiAlias = false;
    float analysisRate = 12000.0f;
    float frequencyValue = 0.0f;
    float periodValue = 0.0f;
    float confidenceValue = 0.0f;
    float lastFrequency = 0.0f;
    float lastConfidence = 0.0f;
    float lastZcr = 0.0f;
    bool lastUnvoicedSibilant = false;
};
