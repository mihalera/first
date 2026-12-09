// =============================================================================
//  The harmonic analyser: live readout of a nonlinear stage.
//
//  Moved out of PluginProcessor.h, where it was the display's numbers, measured
//  on the shaper's own input and output. The conventions of Source/DSP/ are
//  stated in J37Math.h, and tests/dsp/check_headers_juce.sh compiles this header
//  against real JUCE along with the rest of the directory.
// =============================================================================
#pragma once

#include <algorithm>
#include <cmath>
#include <limits>

//==============================================================================
/**
    Live harmonic analysis of a nonlinear stage.

    The analogue character of this plugin lives in the harmonics its shaper adds, so rather
    than trusting the curve on paper, the stage is measured: Goertzel filters run at the 2nd
    and 3rd harmonic of a tracked fundamental and report how much energy is even (2nd)
    against odd (3rd) relative to it.

    Those two bins are enough to characterise the stage because the split they show is the
    one that matters: even content is what the bias asymmetry contributes and reads as
    warmth, odd content is what the symmetric tanh contributes and reads as edge. Measuring
    more bins would cost more for no extra insight into that balance.

    Two things make this usable as a live meter: the readout updates at a fixed rate rather
    than every sample, and it uses the shaper's own input and output, so what it reports is
    the distortion that was actually produced, not a prediction.

    Each bin keeps its own recurrence and is fed EVERY sample. A Goertzel filter is a
    recurrence over a continuous stream: feeding it one sample in sixty-eight does not
    decimate the signal, it aliases it, and three bins sharing one recurrence return the
    same magnitude whatever the signal carries. Both mistakes were here, and the readout
    showed an even/odd ratio of 1.0 for every signal because of them.

    This lives in the header rather than in an anonymous namespace in the .cpp because the
    processor holds one by value as a member, and a member's type has to be visible where
    the class is declared.
*/
struct HarmonicAnalyser
{
    void reset() noexcept
    {
        evenRatio = 0.0f;
        oddRatio = 0.0f;
        fundamentalLevel = 0.0f;
        trackedFrequency = 220.0f;
        samplesSinceCrossing = 1;
        sampleCounter = 0;
        previousPositive = true;
        previousInput = 0.0f;
        bins.reset();
    }

    /**
        Feeds one sample of the shaper's input and output.

        Return value: true once a fresh harmonic reading has been produced this call, false
        while the measurement is still accumulating or while there is too little signal to
        measure. Callers that only want the running values can use the getters instead and
        ignore the return entirely.
    */
    bool analyse (float shaperInput, float shaperOutput, float sampleRate)
    {
        if (! std::isfinite (shaperInput) || ! std::isfinite (shaperOutput)
            || ! std::isfinite (sampleRate) || sampleRate <= 0.0f)
        {
            resetMeasurementWindow();
            samplesSinceCrossing = 1;
            sampleCounter = 0;
            previousPositive = true;
            return false;
        }

        constexpr float maxInputMagnitude = 1.0e6f;
        shaperInput = std::clamp (shaperInput, -maxInputMagnitude, maxInputMagnitude);
        shaperOutput = std::clamp (shaperOutput, -maxInputMagnitude, maxInputMagnitude);
        sampleRate = std::clamp (sampleRate, 8000.0f, 768000.0f);

        // The fundamental is taken from the zero-crossing rate of the input, which is cheap
        // and needs no FFT. The estimate is heavily smoothed because it only has to be in
        // the right region for the harmonic bins to line up.
        //
        // Only RISING crossings are counted. A sine crosses zero twice per cycle, so
        // counting every polarity change measures a half period and reports twice the
        // frequency - which puts every harmonic bin an octave high and makes the even/odd
        // split meaningless.
        const auto absInput = std::abs (shaperInput);
        if (shaperInput >= 0.0f && ! previousPositive && absInput > 1.0e-4f)
        {
            // The crossing falls between the last sample and this one, so it is placed
            // inside the sample by linear interpolation: without that the period is
            // quantised to whole samples, which is a few percent of a 440 Hz cycle.
            const auto span = shaperInput - previousInput;
            const auto intoSample = span > 0.0f ? -previousInput / span : 0.0f;
            const auto period = static_cast<float> (
                                   juce::jlimit (2, juce::jmax (2, static_cast<int> (sampleRate)),
                                                 samplesSinceCrossing))
                              - 1.0f + juce::jlimit (0.0f, 1.0f, intoSample);

            const auto instantFrequency = sampleRate / juce::jmax (2.0f, period);
            trackedFrequency += (instantFrequency - trackedFrequency) * 0.05f;
            samplesSinceCrossing = 0;
        }

        previousInput = shaperInput;
        previousPositive = shaperInput >= 0.0f;
        if (samplesSinceCrossing < std::numeric_limits<int>::max())
            ++samplesSinceCrossing;

        // Only measure while there is real signal.
        if (absInput < 1.0e-3f)
        {
            fundamentalLevel += (0.0f - fundamentalLevel) * 0.05f;
            return false;
        }

        // Bound the tracked frequency to a range that is valid at any sample rate. The lower
        // edge is a musical floor and the upper edge is kept clear of Nyquist, and the
        // maximum is taken with jmax so the two can never cross over - passing inverted
        // bounds to jlimit would return an undefined value rather than the nearest limit.
        const auto maxFrequency = juce::jmax (60.0f, sampleRate * 0.45f);
        const auto frequency = juce::jlimit (30.0f, maxFrequency, trackedFrequency);
        bins.tune (frequency, sampleRate, maxFrequency);

        // Every sample goes into the recurrences; only the readout is throttled. The filter's
        // own window decides when a magnitude is fresh, so the ratios below are the last
        // completed window rather than a value from a decimated stream.
        bins.feed (shaperInput, shaperOutput);

        // Measure at a fixed RATE rather than every fixed number of samples, so the update
        // frequency of the readout is the same at 44.1 kHz and 192 kHz.
        const auto stride = juce::jmax (16, juce::roundToInt (sampleRate / 700.0f));

        if (++sampleCounter < stride)
            return true;

        sampleCounter = 0;

        const auto fundamental = juce::jmax (1.0e-6f, bins.fundamentalMagnitude());
        const auto second = bins.secondMagnitude();
        const auto third = bins.thirdMagnitude();

        // Relative to the fundamental, so the reading is meaningful at any level: this is a
        // distortion ratio, not an absolute power.
        const auto even = second / fundamental;
        const auto odd = third / fundamental;

        const auto smoothing = 0.15f;
        evenRatio += (even - evenRatio) * smoothing;
        oddRatio += (odd - oddRatio) * smoothing;
        fundamentalLevel += (fundamental - fundamentalLevel) * smoothing;

        return true;
    }

    /** Second-harmonic content relative to the fundamental - warmth and body. */
    float getEvenRatio() const noexcept { return evenRatio; }

    /** Third-harmonic content relative to the fundamental - edge and density. */
    float getOddRatio() const noexcept { return oddRatio; }

    /** How much level the shaper saw, so the display can dim when there is no signal. */
    float getFundamentalLevel() const noexcept { return fundamentalLevel; }

private:
    void resetMeasurementWindow() noexcept
    {
        bins.reset();
    }

    /**
        One Goertzel recurrence.

        The window length is a fixed TIME, not a fixed number of samples, so the bin width
        stays the same at every supported rate. A fixed sample count would make the window
        shrink with the sample rate - at 192 kHz 512 samples is only 2.7 ms and the bin
        width balloons to 375 Hz, which is wider than the 1 kHz gap between harmonics and
        makes the even/odd split meaningless.
    */
    struct GoertzelBin
    {
        void reset() noexcept
        {
            previous1 = 0.0f;
            previous2 = 0.0f;
            lastMagnitude = 0.0f;
            windowCounter = 0;
        }

        void tune (float frequency, float sampleRate) noexcept
        {
            if (std::abs (frequency - tunedFrequency) < 0.5f
                && std::abs (sampleRate - tunedSampleRate) < 0.5f)
                return;

            tunedFrequency = frequency;
            tunedSampleRate = sampleRate;
            coefficient = 2.0f * std::cos (juce::MathConstants<float>::twoPi * frequency / sampleRate);
            windowLength = juce::jmax (64, juce::roundToInt (0.0116 * sampleRate));
        }

        void feed (float sample) noexcept
        {
            const auto current = sample + coefficient * previous1 - previous2;
            if (! std::isfinite (current))
            {
                reset();
                return;
            }

            previous2 = previous1;
            previous1 = current;

            // The window is reset periodically rather than run forever, which keeps the
            // recurrence from accumulating numerical error over a long session.
            if (++windowCounter < windowLength)
                return;

            // Power at the bin, from the final two states of the recurrence.
            const auto power = previous1 * previous1 + previous2 * previous2
                             - coefficient * previous1 * previous2;

            previous1 = 0.0f;
            previous2 = 0.0f;
            windowCounter = 0;

            lastMagnitude =
                std::isfinite (power)
                    ? std::sqrt (static_cast<float> (juce::jmax (0.0f, power)))
                          / static_cast<float> (windowLength)
                    : 0.0f;
            lastMagnitude = juce::jlimit (0.0f, 4.0f, lastMagnitude);
        }

        float magnitude() const noexcept { return lastMagnitude; }

        float previous1 = 0.0f;
        float previous2 = 0.0f;
        float lastMagnitude = 0.0f;
        float coefficient = 0.0f;
        float tunedFrequency = -1.0f;
        float tunedSampleRate = -1.0f;
        int windowCounter = 0;
        int windowLength = 64;
    };

    /** The fundamental and the two harmonics, each with its own recurrence. */
    struct GoertzelBins
    {
        void reset() noexcept
        {
            fundamental.reset();
            second.reset();
            third.reset();
        }

        void tune (float frequency, float sampleRate, float maxFrequency) noexcept
        {
            fundamental.tune (frequency, sampleRate);
            second.tune (2.0f * frequency < maxFrequency ? 2.0f * frequency : maxFrequency,
                         sampleRate);
            third.tune (3.0f * frequency < maxFrequency ? 3.0f * frequency : maxFrequency,
                        sampleRate);
            secondActive = 2.0f * frequency < maxFrequency;
            thirdActive = 3.0f * frequency < maxFrequency;
        }

        void feed (float shaperInput, float shaperOutput) noexcept
        {
            fundamental.feed (shaperInput);
            second.feed (secondActive ? shaperOutput : 0.0f);
            third.feed (thirdActive ? shaperOutput : 0.0f);
        }

        float fundamentalMagnitude() const noexcept { return fundamental.magnitude(); }
        float secondMagnitude() const noexcept { return secondActive ? second.magnitude() : 0.0f; }
        float thirdMagnitude() const noexcept { return thirdActive ? third.magnitude() : 0.0f; }

        GoertzelBin fundamental;
        GoertzelBin second;
        GoertzelBin third;
        bool secondActive = true;
        bool thirdActive = true;
    };

    GoertzelBins bins;

    float trackedFrequency = 220.0f;
    float evenRatio = 0.0f;
    float oddRatio = 0.0f;
    float fundamentalLevel = 0.0f;
    float previousInput = 0.0f;
    int samplesSinceCrossing = 1;
    int sampleCounter = 0;
    bool previousPositive = true;
};
