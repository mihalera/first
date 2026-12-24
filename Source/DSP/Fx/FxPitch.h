// =============================================================================
//  The pitch and time family: the shifter, the octaver built on it, the vocoder,
//  the granular processor and the speed control.
//
//  Four of the five are delay-line instruments rather than filters - they read
//  the recent past at a speed other than one sample per sample, which is what
//  changes pitch, and the art is entirely in hiding where the read catches up
//  with the write. Each class below states the trick it uses.
//
//  None of these report latency. They cannot: a granular reader's delay moves,
//  which is exactly what the plugin already says about its own granular corrector
//  (docs/signal-path.md, on the corrector's unreported period of delay). A host
//  asked to compensate a moving delay would move the whole session against it.
// =============================================================================
#pragma once

#include "FxPrimitives.h"

#include <algorithm>
#include <cstdio>
#include <array>
#include <cmath>

namespace j37dsp::fx
{

// =============================================================================
//  Pitch shifter: two taps of one delay line, half a window apart, crossfaded by
//  equal-power windows as they travel.
//
//  A tap whose delay falls by (ratio - 1) samples per sample replays the signal
//  faster and therefore higher. The tap cannot fall forever, so it is wrapped
//  around a window and crossfaded with a second tap that is doing the same thing
//  half a window out of phase - the sum is continuous because one tap is always
//  in the middle of its travel while the other is at an edge.
// =============================================================================
class PitchShifter
{
public:
    void prepare (double sampleRate) noexcept
    {
        rate = sampleRate > 0.0 ? sampleRate : 48000.0;

        const auto maximum = static_cast<int> (rate * 0.12) + 8;
        leftDelay.prepare (maximum);
        rightDelay.prepare (maximum);

        windowSamples = static_cast<float> (rate) * 0.052f;
        reset();
    }

    void reset() noexcept
    {
        leftDelay.reset();
        rightDelay.reset();
        fraction = 0.0f;
    }

    void setSemitones (float semitones) noexcept { ratio = semitonesToRatio (semitones); }

    void process (float& left, float& right) noexcept
    {
        const auto step = (1.0f - ratio) / windowSamples;

        fraction += step;

        while (fraction >= 1.0f)
            fraction -= 1.0f;

        while (fraction < 0.0f)
            fraction += 1.0f;

        const auto other = fraction >= 0.5f ? fraction - 0.5f : fraction + 0.5f;
        const auto windowLeft = equalPower (fraction);
        const auto windowRight = equalPower (other);

        leftDelay.push (left);
        rightDelay.push (right);

        const auto leftA = leftDelay.read (3.0f + fraction * windowSamples);
        const auto leftB = leftDelay.read (3.0f + other * windowSamples);
        const auto rightA = rightDelay.read (3.0f + fraction * windowSamples);
        const auto rightB = rightDelay.read (3.0f + other * windowSamples);

        left = leftA * windowLeft + leftB * windowRight;
        right = rightA * windowLeft + rightB * windowRight;
    }

    float currentRatio() const noexcept { return ratio; }

private:
    static float equalPower (float position) noexcept
    {
        const auto s = std::sin (position * 3.14159265359f);
        return s * s;
    }

    DelayLine leftDelay, rightDelay;
    double rate = 48000.0;
    float windowSamples = 2160.0f;
    float fraction = 0.0f;
    float ratio = 1.0f;
};

// =============================================================================
//  Octaver.
//
//  The classic octaver is not a pitch shifter - it is a flip-flop that divides
//  the input's period by two, which tracks monophonic playing and produces a
//  clean square-ish sub. This one is the shifter at -12 semitones with the top
//  taken off, which works polyphonically (a divider does not) at the price of the
//  shifter's own artefacts on wide material. The low-pass is not decoration: the
//  sub is there to be felt, and the shifter's grain is not.
// =============================================================================
class Octaver
{
public:
    void prepare (double sampleRate) noexcept
    {
        rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        shifter.prepare (rate);
        shifter.setSemitones (-12.0f);
        subLeft.setCutoff (900.0f, rate);
        subRight.setCutoff (900.0f, rate);
        reset();
    }

    void reset() noexcept
    {
        shifter.reset();
        subLeft.reset();
        subRight.reset();
    }

    void process (float& left, float& right, float amount) noexcept
    {
        const auto mix = clamp01 (amount);
        auto subLeftSample = left;
        auto subRightSample = right;

        shifter.process (subLeftSample, subRightSample);

        subLeftSample = subLeft.lowPass (subLeftSample) * 1.4f;
        subRightSample = subRight.lowPass (subRightSample) * 1.4f;

        left += subLeftSample * mix;
        right += subRightSample * mix;
    }

private:
    PitchShifter shifter;
    OnePole subLeft, subRight;
    double rate = 48000.0;
};

// =============================================================================
//  Vocoder with an internal carrier.
//
//  A channel vocoder imposes the spectral envelope of one signal onto another.
//  An insert has no second input to take that carrier from, so this one
//  synthesises it: a sawtooth at 110 Hz, shaped by the same band envelopes the
//  input produced. The result is the robotic, formant-following sound the effect
//  is used for, and the AMOUNT is how much of the vocoded signal replaces the
//  direct one.
//
//  Sixteen bands, not eight, and a gentler Q. Eight bands with a Q of 4 left gaps
//  between them - a band of the carrier's harmonics fell between two analysis
//  bands often enough that the output was mostly the makeup gain lifting whatever
//  leaked through, which is the "it just adds noise" report this answers. The
//  bands overlap now, so the envelope the input imposes is continuous.
// =============================================================================
class Vocoder
{
public:
    static constexpr int bands = 16;

    void prepare (double sampleRate) noexcept
    {
        rate = sampleRate > 0.0 ? sampleRate : 48000.0;

        // The carrier's pitch is taken from the input's own fundamental, so the
        // vocoded signal keeps the source's intonation instead of sitting on a
        // fixed 110 Hz. The tracker is a low-passed zero-crossing timer: on a
        // 400 Hz low-pass the crossings are the fundamental's, which is all a
        // carrier needs, and it costs two filters and a counter rather than an
        // autocorrelation over the whole block.
        pitchFilter.setCutoff (400.0f, rate);

        for (int band = 0; band < bands; ++band)
        {
            const auto index = static_cast<std::size_t> (band);
            const auto hertz = bandFrequency (band);

            analysisLeft[index].setCutoff (hertz, 2.0f, rate);
            analysisRight[index].setCutoff (hertz, 2.0f, rate);
            carrierBand[index].setCutoff (hertz, 2.0f, rate);
            leftEnvelope[index].setTimes (3.0f, 60.0f, rate);
            rightEnvelope[index].setTimes (3.0f, 60.0f, rate);
        }

        makeupCoefficient = 1.0f - std::exp (-1.0f / (0.020f * static_cast<float> (rate)));
        reset();
    }

    void reset() noexcept
    {
        for (int band = 0; band < bands; ++band)
        {
            const auto index = static_cast<std::size_t> (band);
            analysisLeft[index].reset();
            analysisRight[index].reset();
            carrierBand[index].reset();
            leftEnvelope[index].reset();
            rightEnvelope[index].reset();
        }

        carrierPhase = 0.0f;
        inputEnvelope = 0.0f;
        wetEnvelope = 0.0f;

        pitchFilter.reset();
        pitchPeriod = defaultPeriod();
        sinceCrossing = 0;
        previousFiltered = 0.0f;
    }

    void process (float& left, float& right, float amount) noexcept
    {
        const auto mix = clamp01 (amount);

        trackPitch (0.5f * (left + right));

        // Band-limited PolyBLEP sawtooth carrier (eliminates harsh aliasing buzz).
        const auto inc = 1.0f / std::max (pitchPeriod, 1.0f);
        carrierPhase += inc;

        if (carrierPhase >= 1.0f)
            carrierPhase -= 1.0f;

        auto carrier = 2.0f * carrierPhase - 1.0f;
        if (carrierPhase < inc)
        {
            const auto t = carrierPhase / inc;
            carrier -= (t + t - t * t - 1.0f);
        }
        else if (carrierPhase > 1.0f - inc)
        {
            const auto t = (carrierPhase - 1.0f) / inc;
            carrier -= (t * t + t + t + 1.0f);
        }

        float wetLeft = 0.0f, wetRight = 0.0f;

        for (int band = 0; band < bands; ++band)
        {
            const auto index = static_cast<std::size_t> (band);

            const auto analysedLeft =
                analysisLeft[index].process (left, StateVariableFilter::Output::band);
            const auto analysedRight =
                analysisRight[index].process (right, StateVariableFilter::Output::band);

            const auto carrierBandSample =
                carrierBand[index].process (carrier, StateVariableFilter::Output::band);

            wetLeft += leftEnvelope[index].process (analysedLeft) * carrierBandSample;
            wetRight += rightEnvelope[index].process (analysedRight) * carrierBandSample;
        }

        // The makeup gain is MATCHED and gated on silence so idle input never
        // amplifies carrier residual or noise floor.
        const auto inputLevel = 0.5f * (std::abs (left) + std::abs (right));
        const auto wetLevel = 0.5f * (std::abs (wetLeft) + std::abs (wetRight));
        inputEnvelope += (inputLevel - inputEnvelope) * makeupCoefficient;
        wetEnvelope += (wetLevel - wetEnvelope) * makeupCoefficient;

        const auto silenceGate = std::clamp ((inputEnvelope - 1.5e-4f) / 1.5e-4f, 0.0f, 1.0f);
        const auto makeup = (wetEnvelope > 1.0e-5f
                                 ? std::clamp (inputEnvelope / wetEnvelope, 0.0f, 1.5f)
                                 : 0.0f)
                            * silenceGate;

        left += (wetLeft * makeup - left) * mix;
        right += (wetRight * makeup - right) * mix;
    }

private:
    static float bandFrequency (int band) noexcept
    {
        // 120 Hz to 4.8 kHz across sixteen bands: roughly a third of an octave
        // apart, which is close enough for the bands to overlap at a Q of 2.
        return 120.0f * std::pow (40.0f, static_cast<float> (band) / 15.0f);
    }

    /** Keeps `pitchPeriod` on the input's fundamental, in samples. */
    void trackPitch (float mono) noexcept
    {
        const auto filtered = pitchFilter.lowPass (mono);

        if (previousFiltered <= 0.0f && filtered > 0.0f)
        {
            if (sinceCrossing > 0)
            {
                const auto period = static_cast<float> (sinceCrossing);
                const auto hertz = static_cast<float> (rate) / period;

                // Only a plausible fundamental moves the carrier. A click, a
                // consonant or the gap between two notes would otherwise throw the
                // carrier to an arbitrary pitch for a moment, and the octave the
                // tracker settles on is exactly what is heard.
                // Per CROSSING, not per sample: this runs once per period, so a
                // per-sample time constant would take fifteen seconds to arrive. A
                // third per crossing averages jitter over a few cycles and lands on
                // a new note inside a couple of them.
                if (hertz >= 60.0f && hertz <= 400.0f)
                    pitchPeriod += 0.35f * (period - pitchPeriod);
            }

            sinceCrossing = 0;
        }

        ++sinceCrossing;
        previousFiltered = filtered;
    }

    float defaultPeriod() const noexcept { return static_cast<float> (rate) / 110.0f; }

    std::array<StateVariableFilter, bands> analysisLeft, analysisRight, carrierBand;
    std::array<EnvelopeFollower, bands> leftEnvelope, rightEnvelope;
    double rate = 48000.0;
    float carrierPhase = 0.0f;

    // The carrier's pitch tracker: a 400 Hz low-pass, the interval between its
    // positive-going zero crossings, and a 50 ms smoothing of that interval.
    OnePole pitchFilter;
    float pitchPeriod = 436.0f;
    long sinceCrossing = 0;
    float previousFiltered = 0.0f;

    /** The matched makeup gain's two poles: ~20 ms, which follows a phrase rather
        than a cycle. Solved in prepare() from the engine rate, like every other
        time constant on this path. */
    float makeupCoefficient = 0.001f;
    float inputEnvelope = 0.0f;
    float wetEnvelope = 0.0f;
};

// =============================================================================
//  Granular processor.
//
//  Four overlapping grains read from a shared history at a random offset, each
//  windowed by a raised cosine so it fades in and out rather than clicking. The
//  AMOUNT sets the grain rate: a sparse cloud at the bottom of the knob, a
//  continuous texture at the top. The offsets are drawn from a small LCG rather
//  than std::rand, which takes a global lock on some implementations and has no
//  business on this thread.
// =============================================================================
class Granular
{
public:
    static constexpr int voices = 4;

    void prepare (double sampleRate) noexcept
    {
        rate = sampleRate > 0.0 ? sampleRate : 48000.0;

        const auto maximum = static_cast<int> (rate * 0.3) + 8;
        leftDelay.prepare (maximum);
        rightDelay.prepare (maximum);

        grainLength = static_cast<int> (rate * 0.07);
        reset();
    }

    void reset() noexcept
    {
        leftDelay.reset();
        rightDelay.reset();

        for (auto& voice : voicesLeft)
        {
            voice.position = 0.0f;
            voice.age = 0;
            voice.length = 0;
        }

        for (auto& voice : voicesRight)
        {
            voice.position = 0.0f;
            voice.age = 0;
            voice.length = 0;
        }

        untilNextGrain = 0.0f;
        randomState = 0x9e3779b9u;
    }

    void process (float& left, float& right, float amount) noexcept
    {
        const auto density = clamp01 (amount);
        const auto grainsPerSecond = 8.0f + 40.0f * density;

        leftDelay.push (left);
        rightDelay.push (right);

        float wetLeft = 0.0f, wetRight = 0.0f;

        for (auto& voice : voicesLeft)
            wetLeft += renderVoice (voice, leftDelay);

        for (auto& voice : voicesRight)
            wetRight += renderVoice (voice, rightDelay);

        untilNextGrain -= 1.0f;

        if (untilNextGrain <= 0.0f)
        {
            untilNextGrain = static_cast<float> (rate) / grainsPerSecond;
            spawnGrain();
        }

        left += (wetLeft * 0.7f - left) * density;
        right += (wetRight * 0.7f - right) * density;
    }

private:
    struct Voice
    {
        float position = 0.0f;
        int age = 0;
        int length = 0;
    };

    float renderVoice (Voice& voice, DelayLine& delay) noexcept
    {
        if (voice.length <= 0 || voice.age >= voice.length)
            return 0.0f;

        const auto window = 0.5f - 0.5f * std::cos (twoPi * static_cast<float> (voice.age)
                                                    / static_cast<float> (voice.length));

        const auto sample = delay.read (voice.position) * window;

        ++voice.age;

        // Constant delay in a ring buffer replays history at 1x forward pitch
        // (decrementing by 1.0 every sample ran at 2x chipmunk speed and crashed
        // into the live write head!).
        if (voice.position < 4.0f)
            voice.position = 4.0f;

        return sample;
    }

    void spawnGrain() noexcept
    {
        const auto maxDelay = std::max (8.0f, static_cast<float> (leftDelay.maximumDelay() - 4));
        const auto rawOffset = randomUnit() * static_cast<float> (rate) * 0.2f + 4.0f;
        const auto offset = std::clamp (rawOffset, 4.0f, maxDelay);
        //  The cast is on the INTEGER, so the multiply happens in float: the
        //  implicit int -> float here was -Wimplicit-int-float-conversion, and a
        //  grain length above 2^24 would silently round.
        const auto length = static_cast<int> (static_cast<float> (grainLength)
                                              * (0.6f + 0.8f * randomUnit()));

        for (auto& voice : voicesLeft)
        {
            if (voice.length <= 0 || voice.age >= voice.length)
            {
                voice.position = offset;
                voice.age = 0;
                voice.length = length;
                break;
            }
        }

        for (auto& voice : voicesRight)
        {
            if (voice.length <= 0 || voice.age >= voice.length)
            {
                voice.position = offset;
                voice.age = 0;
                voice.length = length;
                break;
            }
        }
    }

    float randomUnit() noexcept
    {
        randomState = randomState * 1664525u + 1013904223u;
        return static_cast<float> (randomState >> 8) / 16777216.0f;
    }

    std::array<Voice, voices> voicesLeft {}, voicesRight {};
    DelayLine leftDelay, rightDelay;
    double rate = 48000.0;
    int grainLength = 3360;
    float untilNextGrain = 0.0f;
    unsigned randomState = 0x9e3779b9u;
};

// =============================================================================
//  Speed: half, normal or double, with the pitch following the tape.
//
//  A read pointer that advances at 0.5 or 2.0 samples per sample changes both the
//  speed and the pitch at once - which is what a tape does when the capstan is
//  switched, and what this effect is. The knob is a three-position control
//  because that is what the effect is: below a quarter it is half speed, above
//  three quarters it is double, and anywhere else it is 1x, which is a bit-exact
//  pass-through.
//
//  At 1x the read pointer is not used at all: the stage returns its input, so an
//  unchanged setting costs nothing and cannot colour the signal.
// =============================================================================
class Speed
{
public:
    void prepare (double sampleRate) noexcept
    {
        rate = sampleRate > 0.0 ? sampleRate : 48000.0;

        const auto maximum = static_cast<int> (rate * 0.75) + 16;
        leftDelay.prepare (maximum);
        rightDelay.prepare (maximum);
        aaLeft.setCutoff (static_cast<float> (rate * 0.22), rate);
        aaRight.setCutoff (static_cast<float> (rate * 0.22), rate);
        windowSamples = static_cast<float> (rate * 0.08);

        reset();
    }

    void reset() noexcept
    {
        leftDelay.reset();
        rightDelay.reset();
        aaLeft.reset();
        aaRight.reset();
        fraction = 0.0f;
    }

    void process (float& left, float& right, float amount) noexcept
    {
        const auto control = clamp01 (amount);
        const auto selected = control < 0.25f ? 0.5f : (control > 0.75f ? 2.0f : 1.0f);

        if (! (control < 0.25f) && ! (control > 0.75f))
        {
            fraction = 0.0f;
            return;
        }

        // Anti-alias low-pass before 2x playback so upper octave does not fold back.
        const auto inL = selected > 1.5f ? aaLeft.lowPass (left) : left;
        const auto inR = selected > 1.5f ? aaRight.lowPass (right) : right;

        leftDelay.push (inL);
        rightDelay.push (inR);

        // Smooth dual-tap sin^2 crossfade eliminates wrap splice clicks completely.
        const auto step = (1.0f - selected) / std::max (16.0f, windowSamples);
        fraction += step;
        while (fraction >= 1.0f)
            fraction -= 1.0f;
        while (fraction < 0.0f)
            fraction += 1.0f;

        const auto other = fraction >= 0.5f ? fraction - 0.5f : fraction + 0.5f;
        const auto sA = std::sin (fraction * 3.14159265359f);
        const auto sB = std::sin (other * 3.14159265359f);
        const auto wA = sA * sA;
        const auto wB = sB * sB;

        const auto dA = 4.0f + fraction * windowSamples;
        const auto dB = 4.0f + other * windowSamples;

        left = leftDelay.read (dA) * wA + leftDelay.read (dB) * wB;
        right = rightDelay.read (dA) * wA + rightDelay.read (dB) * wB;
    }

private:
    DelayLine leftDelay, rightDelay;
    OnePole aaLeft, aaRight;
    double rate = 48000.0;
    float windowSamples = 3840.0f;
    float fraction = 0.0f;
};

} // namespace j37dsp::fx
