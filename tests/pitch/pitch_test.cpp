// =============================================================================
//  Regression harness for the pitch stage: the autotune's detector and shifter.
//
//  Autotune was reported as doing nothing audible. The two reasons were both
//  properties of the SIGNAL, not of the code as written, so both are measured
//  here on signal:
//
//    1. The detector counted zero crossings and called their rate a frequency.
//       On a signal with strong harmonics it locks onto whichever overtone
//       supplies the crossings, so a guitar's second harmonic reads an octave
//       high and the "correction" leaves the note exactly where it was; on NOISE
//       it reports a confident frequency that is nothing but hiss. A corrector
//       built on it therefore chased the wrong number, or a number that was not
//       a pitch at all - which is heard as "nothing happened".
//
//    2. The shifter applied its grain restart correction to BOTH read heads at
//       once, so the head that was at full window took the whole correction as a
//       step - a click, once per grain - and it restarted at a fixed offset, so
//       the two halves of the crossfade were not the same waveform. That is the
//       granular flutter the old stage had, and it is why it could not be tuned
//       by ear.
//
//  So this file asserts, on rendered audio:
//
//    * a note is detected as a note, at the right pitch, at every session rate;
//    * a strong octave partial does not move the reading an octave;
//    * noise and silence are reported as UNKNOWN rather than as a pitch;
//    * the shifter moves a tone by the ratio it is given, and the tone comes out
//      as a tone - the granular residue is bounded, not just present;
//    * at unity the shifter is as transparent as its design allows;
//    * the corrector STAGE - the audio path AUTOTUNE is built on - moves the pitch
//      by the ratio it is handed, keeps the note's duration and level, and applies
//      exactly the lookahead it reports to the host. That last one is measured on
//      an impulse, and it is the number the plugin adds to its reported latency,
//      so a stage that quietly changed it would put every other track in the
//      session a block out of place.
//
//  run.sh builds the file TWICE: once without signalsmith-stretch on the include
//  path (the fallback shape) and once with it (the shape the plugin ships).
//
//  Both structs are cut out of Source/ by tests/pitch/extract.py and #included
//  below, so this harness always measures the shipping code rather than a copy of
//  it that can drift. Every control value below is the plugin's own.
// =============================================================================

#include "shim.h"

#include <algorithm>
// <array> explicitly: the extracted structs hold their analysis window, their
// difference tables, the shifter's delay line and its two read heads as
// std::array, and whether the headers above happen to pull <array> in is a
// property of the TOOLCHAIN rather than of this harness - it did on the machine
// this was written on and did NOT on the CI runner's, where every one of those
// members came out as "field has incomplete type 'std::array<float, N>'" and the
// harness did not build at all.
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

#include "extracted_pitch.inc"
#include "DSP/PitchCorrectionRule.h"

// DywaPitchTrack (the Dynamic Wavelet Algorithm tracker, MIT) - present only in
// the comparison pass tests/pitch/run.sh builds when the CPM checkout is on the
// include path with -DJ37_HAS_DYWA=1. The shipping detector is YIN
// (Source/DSP/PitchTracker.h); this harness compares the two on the SAME
// signals so the reject/adopt decision is a number, not a claim. dywapitchtrack.c
// is compiled as its own translation unit by run.sh; this file only declares
// the calls.
#if defined (J37_HAS_DYWA)
 #include "dywapitchtrack.h"
#endif

namespace
{
constexpr double kTwoPi = 6.283185307179586;
int gFailures = 0;

void check (bool condition, const std::string& what)
{
    std::printf ("%s %s\n", condition ? "  ok  " : "FAILED", what.c_str());

    if (! condition)
        ++gFailures;
}

/** A deterministic noise source, so a failure is reproducible. */
struct Noise
{
    explicit Noise (std::uint32_t seed) : state (seed) {}

    float next() noexcept
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return static_cast<float> (static_cast<std::int32_t> (state)) / 2147483648.0f;
    }

    std::uint32_t state;
};

/** Amplitude of a sinusoid at `frequency` over a window of `signal`.

    Hann-windowed, because none of the frequencies under test lands on a window
    boundary, and an unwindowed measurement of those is off by a leak factor
    rather than by a rounding error. Normalised by the window's coherent gain, so
    the result is the amplitude of the partial itself.
*/
double toneAmplitude (const std::vector<float>& signal, std::size_t start,
                      std::size_t length, double frequency, double sampleRate)
{
    if (length < 4 || start > signal.size() || length > signal.size() - start)
        return 0.0;

    double real = 0.0, imaginary = 0.0, windowSum = 0.0;
    const auto n = static_cast<double> (length - 1);

    for (std::size_t i = 0; i < length; ++i)
    {
        const double w = 0.5 * (1.0 - std::cos (kTwoPi * static_cast<double> (i) / n));
        windowSum += w;
        const double phase = kTwoPi * frequency * static_cast<double> (i) / sampleRate;
        const double sample = static_cast<double> (signal[start + i]);
        real += w * sample * std::cos (phase);
        imaginary -= w * sample * std::sin (phase);
    }

    if (windowSum <= 0.0)
        return 0.0;

    return 2.0 * std::sqrt (real * real + imaginary * imaginary) / windowSum;
}

double rms (const std::vector<float>& signal, std::size_t start, std::size_t length)
{
    if (length == 0 || start + length > signal.size())
        return 0.0;

    double sum = 0.0;

    for (std::size_t i = 0; i < length; ++i)
    {
        const double sample = static_cast<double> (signal[start + i]);
        sum += sample * sample;
    }

    return std::sqrt (sum / static_cast<double> (length));
}

/** The frequency carrying the most energy in `[low, high]`, by a coarse scan and
    then a finer one on the winner's neighbourhood. The scan is deliberately
    crude: what the harness needs is the peak's LOCATION to within a percent, and
    a parabola on three sampled points then pins it. */
double dominantFrequency (const std::vector<float>& signal, std::size_t start,
                          std::size_t length, double sampleRate,
                          double low, double high)
{
    auto best = low;
    auto bestAmplitude = -1.0;

    const auto scan = [&] (double from, double to, int steps)
    {
        for (int i = 0; i <= steps; ++i)
        {
            const auto frequency = from + (to - from) * static_cast<double> (i) / steps;
            const auto amplitude = toneAmplitude (signal, start, length, frequency, sampleRate);

            if (amplitude > bestAmplitude)
            {
                bestAmplitude = amplitude;
                best = frequency;
            }
        }
    };

    scan (low, high, 400);
    const auto resolution = (high - low) / 100.0;
    scan (std::max (low, best - resolution), std::min (high, best + resolution), 200);
    return best;
}

/** One note through the tracker, decayed to a reading. */
struct TrackerReading
{
    float frequency = 0.0f;
    float confidence = 0.0f;
    float periodFrames = 0.0f;
};

TrackerReading readNote (double sampleRate, double frequency, double seconds,
                         double secondsOfNoise = 0.0, double partialGain = 0.0,
                         double partialFrequency = 0.0, std::uint32_t seed = 1,
                         double level = 0.5)
{
    PitchTracker tracker;
    tracker.prepare (sampleRate);

    Noise noise (seed);
    const auto frames = static_cast<int> (seconds * sampleRate);

    for (int n = 0; n < frames; ++n)
    {
        const auto t = static_cast<double> (n) / sampleRate;
        double sample = level * std::sin (kTwoPi * frequency * t);

        if (partialGain > 0.0)
            sample += level * partialGain * std::sin (kTwoPi * partialFrequency * t);

        if (secondsOfNoise > 0.0)
            sample += secondsOfNoise * noise.next();

        tracker.push (static_cast<float> (sample));
    }

    return { tracker.frequency(), tracker.confidence(), tracker.periodFrames() };
}

std::vector<float> renderShifter (double sampleRate, double inputFrequency,
                                  float ratio, int periodHint, double seconds,
                                  double level = 0.5)
{
    RealtimePitchShifter shifter;
    shifter.reset();

    const auto frames = static_cast<int> (seconds * sampleRate);
    std::vector<float> output (static_cast<std::size_t> (frames), 0.0f);

    for (int n = 0; n < frames; ++n)
    {
        const auto t = static_cast<double> (n) / sampleRate;
        const auto input = static_cast<float> (level * std::sin (kTwoPi * inputFrequency * t));
        output[static_cast<std::size_t> (n)] = shifter.process (input, ratio, periodHint);
    }

    return output;
}

/** How the shifter's own delay behaved over a render: the two things that make a
    reading of "it sounds wrong" concrete. A delay that reaches zero means a head
    read the write head - a splice running off the end of the line is the click.
    A delay that grows without bound means the stage is adding latency nobody
    asked for, which is a performer hearing themselves late. */
struct Footing
{
    float minimum = 0.0f;
    float maximum = 0.0f;
};

Footing measureFooting (double sampleRate, float ratio, int periodHint, double seconds)
{
    RealtimePitchShifter shifter;
    shifter.reset();

    Footing footing { std::numeric_limits<float>::max(), 0.0f };
    const auto frames = static_cast<int> (seconds * sampleRate);

    for (int n = 0; n < frames; ++n)
    {
        const auto t = static_cast<double> (n) / sampleRate;
        const auto input = static_cast<float> (0.5 * std::sin (kTwoPi * 220.0 * t));
        shifter.process (input, ratio, periodHint);

        // The first frames are the line filling up, before any head has been set.
        if (n < static_cast<int> (sampleRate * 0.1))
            continue;

        for (int tap = 0; tap < 2; ++tap)
        {
            const auto delay = shifter.delayOf (tap);
            footing.minimum = std::min (footing.minimum, delay);
            footing.maximum = std::max (footing.maximum, delay);
        }
    }

    return footing;
}

double cents (double measured, double expected)
{
    return 1200.0 * std::log2 (measured / expected);
}

void testTrackerFollowsNotes()
{
    std::printf ("\nthe detector reads the note that is playing\n");

    for (const auto frequency : { 55.0, 82.407, 110.0, 220.0, 440.0, 880.0 })
    {
        const auto reading = readNote (48000.0, frequency, 1.5);
        const auto error = std::abs (cents (reading.frequency, frequency));

        check (error < 3.0,
               "a " + std::to_string (frequency) + " Hz tone reads "
                   + std::to_string (reading.frequency) + " Hz ("
                   + std::to_string (error) + " cents off, confidence "
                   + std::to_string (reading.confidence) + ")");
        check (reading.confidence > 0.96f, "  ... and it is confident about it (> 0.96)");
    }
}

void testTrackerIsRateIndependent()
{
    std::printf ("\nthe reading stays in range at session and oversampled rates\n");

    for (const auto sampleRate : { 8000.0, 44100.0, 48000.0, 88200.0, 96000.0,
                                   176400.0, 192000.0, 352800.0, 384000.0,
                                   768000.0 })
    {
        for (const auto frequency : { 55.0, 220.0, 880.0 })
        {
            const auto reading = readNote (sampleRate, frequency, 1.5);
            const auto error = std::abs (cents (reading.frequency, frequency));

                check (error < 25.0,
                   std::to_string (frequency) + " Hz at "
                       + std::to_string (static_cast<int> (sampleRate)) + " Hz reads "
                       + std::to_string (reading.frequency) + " Hz ("
                       + std::to_string (static_cast<int> (error)) + " cents off)");
        }
    }
}

void testTrackerResolvesTheTopOfItsRange()
{
    std::printf ("\nthe reading does not fold down above the search floor\n");

    // The autotune stage accepts readings from 45 to 1400 Hz and leaves
    // everything above untouched (autoTuneReadingIsUsable). The detector must
    // therefore not answer an octave-down reading for a higher note: that lands
    // INSIDE the accepted band and is corrected. With the search floor at 8
    // lags (1500 Hz) every note above it read half its frequency at full
    // confidence - 1760 Hz read 880.16 Hz at 0.94, 2000 read 1002.77 at 1.00,
    // 2350 read 1182.03 at 0.97. This is the negative control: putting 8 back
    // fails all three with a -1200 cent reading.
    for (const auto frequency : { 1568.0, 1760.0, 2000.0 })
    {
        const auto reading = readNote (48000.0, frequency, 1.5);
        const auto error = std::abs (cents (reading.frequency, frequency));

        check (error < 50.0,
               "a " + std::to_string (frequency) + " Hz tone reads "
                   + std::to_string (reading.frequency) + " Hz ("
                   + std::to_string (static_cast<int> (error))
                   + " cents off, not an octave)");
        check (reading.confidence > 0.7f, "  ... and it is confident about it");
    }
}

void testTrackerHoldsTheOctave()
{
    std::printf ("\na strong octave partial does not move the reading an octave\n");

    // A tone whose second harmonic is nearly as loud as its fundamental - the
    // reed and the guitar string the crossing counter used to read an octave
    // high. YIN's normalisation is what keeps it on the note.
    const auto reading = readNote (48000.0, 220.0, 1.5, 0.0, 0.8, 440.0);
    const auto error = std::abs (cents (reading.frequency, 220.0));

    check (error < 40.0,
           "220 Hz with an 0.8x 440 Hz partial reads " + std::to_string (reading.frequency)
               + " Hz (" + std::to_string (static_cast<int> (error)) + " cents off)");
}

void testTrackerRejectsNoise()
{
    std::printf ("\nnoise and silence are reported as unknown, not as a pitch\n");

    PitchTracker silent;
    silent.prepare (48000.0);

    for (int n = 0; n < 96000; ++n)
        silent.push (0.0f);

    check (silent.confidence() < 1.0e-3f,
           "silence reports no confidence at all (" + std::to_string (silent.confidence()) + ")");
    check (silent.frequency() == 0.0f && silent.periodFrames() == 0.0f,
           "silence clears the frequency and period reading");

    PitchTracker resetTracker;
    resetTracker.prepare (48000.0);
    for (int n = 0; n < 48000; ++n)
        resetTracker.push (static_cast<float> (0.5 * std::sin (kTwoPi * 220.0 * n / 48000.0)));
    check (resetTracker.frequency() > 0.0f && resetTracker.periodFrames() > 0.0f,
           "a pitched signal produces a reading before reset");
    resetTracker.reset();
    check (resetTracker.frequency() == 0.0f && resetTracker.periodFrames() == 0.0f
           && resetTracker.confidence() == 0.0f,
           "reset clears the frequency, period, and confidence");

    PitchTracker recoversFromInvalidSamples;
    recoversFromInvalidSamples.prepare (48000.0);
    for (int n = 0; n < 2048; ++n)
        recoversFromInvalidSamples.push (n % 2 == 0
                                             ? std::numeric_limits<float>::quiet_NaN()
                                             : std::numeric_limits<float>::infinity());
    for (int n = 0; n < 48000; ++n)
        recoversFromInvalidSamples.push (static_cast<float> (0.5 * std::sin (kTwoPi * 220.0 * n / 48000.0)));
    check (std::isfinite (recoversFromInvalidSamples.frequency())
           && std::abs (cents (recoversFromInvalidSamples.frequency(), 220.0)) < 20.0,
           "invalid samples do not prevent tracking a later clean tone");

    // Half a second of noise in, half a second of a note after it: the detector
    // has to have said nothing during the noise and to find the note after it.
    PitchTracker tracker;
    tracker.prepare (48000.0);
    Noise noise (7);

    auto worstDuringNoise = 0.0f;

    for (int n = 0; n < 192000; ++n)
    {
        const auto t = static_cast<double> (n) / 48000.0;
        const auto sample = n < 96000 ? 0.3f * noise.next()
                                      : static_cast<float> (0.5 * std::sin (kTwoPi * 330.0 * t));
        tracker.push (sample);

        if (n > 24000 && n < 96000)
            worstDuringNoise = std::max (worstDuringNoise, tracker.confidence());
    }

    check (worstDuringNoise < 0.5f,
           "white noise never reaches the correction gate (peak confidence "
               + std::to_string (worstDuringNoise) + ")");
    check (std::abs (cents (tracker.frequency(), 330.0)) < 20.0,
           "the note after the noise reads " + std::to_string (tracker.frequency()) + " Hz");
}

void testTrackerFollowsThroughNoise()
{
    std::printf ("\na note is still found when it is riding on noise\n");

    // 10 dB SNR: a breathy voice or a distorted guitar. The reading may wander,
    // the note has to stay the note.
    const auto reading = readNote (48000.0, 440.0, 1.5, 0.15, 0.0, 0.0, 3);
    const auto error = std::abs (cents (reading.frequency, 440.0));

    check (error < 40.0,
           "440 Hz at 10 dB SNR reads " + std::to_string (reading.frequency) + " Hz ("
               + std::to_string (static_cast<int> (error)) + " cents off, confidence "
               + std::to_string (reading.confidence) + ")");
}

#if defined (J37_HAS_DYWA)
// =============================================================================
//  YIN (shipping) vs DywaPitchTrack, on the same generated signals.
//
//  The roadmap row named this comparison as the trigger for ever linking a
//  second detector: "a second detector would need a harness comparison that
//  beats the printed error on the same signal set". So this pass prints both
//  errors side by side on clean tones, a strong-octave-partial tone, a tone on
//  noise, silence and white noise, and asserts only the two claims that matter
//  for the decision:
//
//    * the shipping detector's readings here are the ones the tests above
//      already pin (so the comparison is against the real YIN, not a copy);
//    * the candidate is measured honestly: where it is wrong or silent, the
//      line says so. If Dywa ever beats YIN on a signal class YIN misreads,
//      this is the harness that proves it - the numbers are printed either way.
//
//  Dywa assumes 44100 Hz internally and scales by sampleRate/44100 (its header
//  says so); it is fed the last window of the same rendered signal, slid over
//  the tail so its dynamic tracking settles the way it does in its own main.cc.
// =============================================================================
struct DywaReading
{
    double frequency = 0.0;   // 0.0 = no pitch found (Dywa's own silence answer)
};

DywaReading readNoteDywa (double sampleRate, double frequency, double seconds,
                          double secondsOfNoise = 0.0, double partialGain = 0.0,
                          double partialFrequency = 0.0, std::uint32_t seed = 1,
                          double level = 0.5)
{
    const auto frames = static_cast<int> (seconds * sampleRate);
    std::vector<double> signal (static_cast<std::size_t> (frames), 0.0);
    Noise noise (seed);

    for (int n = 0; n < frames; ++n)
    {
        const auto t = static_cast<double> (n) / sampleRate;
        double sample = level * std::sin (kTwoPi * frequency * t);

        if (partialGain > 0.0)
            sample += level * partialGain * std::sin (kTwoPi * partialFrequency * t);

        if (secondsOfNoise > 0.0)
            sample += secondsOfNoise * noise.next();

        signal[static_cast<std::size_t> (n)] = sample;
    }

    // 2 * neededsamplecount(60) is the window the author's own main.cc uses;
    // at 44100 that is 2*2048 = 4096 samples. Dywa's internal samplecount must
    // be a power of two (dywapitch_inittracking floors it), so ask for the
    // count for 45 Hz - the bottom of the autotune band - and double it the
    // same way.
    const int window = 2 * [](int minFreq) {
        int nb = 3 * 44100 / minFreq;
        int p = 1;
        while (p < nb) p <<= 1;
        return p;
    }(45);

    dywapitchtracker tracker {};
    dywapitch_inittracking (&tracker, window);

    const double scale = sampleRate / 44100.0;
    double pitch = 0.0;
    // Hop of window/4 (75 % overlap). The author's realtime demo hops by
    // window/16, and measured on these stationary tones that denser tracking
    // drifts the reading up by octaves over a 1.5 s note (440 Hz ends near
    // 1066 Hz); at window/4 the same tones read within a few cents except at
    // 880 Hz, where Dywa reads ~1027 Hz at 48 kHz. Both facts are Dywa's own
    // behaviour, printed below rather than tuned away: the comparison uses
    // the hop at which the candidate is accurate on clean tones, and still
    // loses the 880 Hz case honestly.
    const int step = window / 4;

    for (int start = 0; start + window <= frames; start += step)
    {
        pitch = dywapitch_computepitch (&tracker, signal.data() + start);
        if (pitch > 0.0)
            pitch *= scale;
    }

    // The tracker owns malloc'd buffers; free them the way any caller must.
    std::free (tracker._distances);
    std::free (tracker._mins);
    std::free (tracker._maxs);

    return { pitch };
}

void testYinVsDywa()
{
    std::printf ("\nYIN (shipping) vs DywaPitchTrack on the same signals\n");
    std::printf ("   %-22s %-26s %-26s\n", "signal", "YIN (cents off)", "Dywa (cents off)");

    struct Case
    {
        const char* name;
        double frequency;
        double noise;
        double partialGain;
        double partialFrequency;
        std::uint32_t seed;
    };

    const Case cases[] = {
        { "55 Hz clean",        55.0,   0.0,  0.0, 0.0,   1 },
        { "110 Hz clean",       110.0,  0.0,  0.0, 0.0,   1 },
        { "220 Hz clean",       220.0,  0.0,  0.0, 0.0,   1 },
        { "440 Hz clean",       440.0,  0.0,  0.0, 0.0,   1 },
        { "880 Hz clean",       880.0,  0.0,  0.0, 0.0,   1 },
        { "220 Hz +0.8x 440",   220.0,  0.0,  0.8, 440.0, 1 },
        { "440 Hz +10dB noise", 440.0,  0.15, 0.0, 0.0,   3 },
    };

    for (const auto& c : cases)
    {
        const auto yin  = readNote (48000.0, c.frequency, 1.5, c.noise, c.partialGain,
                                    c.partialFrequency, c.seed);
        const auto dywa = readNoteDywa (48000.0, c.frequency, 1.5, c.noise, c.partialGain,
                                        c.partialFrequency, c.seed);
        const auto yinCents  = yin.frequency > 0.0f ? cents (yin.frequency, c.frequency) : 0.0;
        const auto dywaCents = dywa.frequency > 0.0 ? cents (dywa.frequency, c.frequency) : 0.0;

        std::printf ("   %-22s %-26s %-26s\n", c.name,
                     (std::to_string (yin.frequency) + " Hz, "
                      + std::to_string (static_cast<int> (yinCents)) + " cents, conf "
                      + std::to_string (yin.confidence)).c_str(),
                     (std::to_string (dywa.frequency) + " Hz, "
                      + std::to_string (static_cast<int> (dywaCents)) + " cents").c_str());

        // The shipping detector is the baseline this comparison is measured
        // against: it must stay inside the tolerances the tests above pin.
        check (yin.frequency > 0.0f && std::abs (yinCents) < 50.0,
               std::string (c.name) + ": shipping YIN stays on the note");
    }

    // Silence and noise: YIN answers "unknown" (zero confidence). Dywa answers
    // 0.0 when it finds no pitch. Both answers must be a refusal, not a number
    // a corrector could chase.
    {
        const auto yinSilence = readNote (48000.0, 220.0, 1.5, 0.0, 0.0, 0.0, 1, 0.0);
        const auto dywaSilence = readNoteDywa (48000.0, 220.0, 1.5, 0.0, 0.0, 0.0, 1, 0.0);

        std::printf ("   %-22s %-26s %-26s\n", "silence",
                     (std::to_string (yinSilence.frequency) + " Hz, conf "
                      + std::to_string (yinSilence.confidence)).c_str(),
                     (std::to_string (dywaSilence.frequency) + " Hz").c_str());

        check (yinSilence.confidence < 1.0e-3f && yinSilence.frequency == 0.0f,
               "silence: shipping YIN refuses a pitch");
        check (dywaSilence.frequency == 0.0,
               "silence: Dywa also refuses a pitch (0.0)");
    }
}
#endif

void testShifterMovesThePitch()
{
    std::printf ("\nthe shifter moves a tone by the ratio it is given\n");

    for (const auto ratio : { 1.029302f, 0.971532f, 1.059463f })
    {
        const auto input = 220.0;
        const auto expected = input * ratio;
        const auto hint = static_cast<int> (std::lround (48000.0 / input));
        const auto rendered = renderShifter (48000.0, input, ratio, hint, 2.0);

        const auto window = static_cast<std::size_t> (48000.0);
        const auto start = rendered.size() - window;
        const auto measured = dominantFrequency (rendered, start, window, 48000.0,
                                                 expected * 0.9, expected * 1.1);
        const auto error = std::abs (cents (measured, expected));

        check (error < 20.0,
               "a 220 Hz tone at ratio " + std::to_string (ratio) + " reads "
                   + std::to_string (measured) + " Hz (expected "
                   + std::to_string (expected) + ", "
                   + std::to_string (static_cast<int> (error)) + " cents off)");
    }
}

void testSpliceResidueIsBounded()
{
    std::printf ("\nthe shifted tone comes out as a tone, not as grains\n");

    const auto input = 220.0;
    const auto ratio = 1.029302f;
    const auto expected = input * ratio;
    const auto hint = static_cast<int> (std::lround (48000.0 / input));
    const auto rendered = renderShifter (48000.0, input, ratio, hint, 2.0);

    const auto window = static_cast<std::size_t> (48000.0);
    const auto start = rendered.size() - window;
    const auto total = rms (rendered, start, window);
    const auto carrier = toneAmplitude (rendered, start, window, expected, 48000.0) / std::sqrt (2.0);

    // Whatever is in the output that is not the shifted tone is the granular
    // residue: grain-rate amplitude modulation, sidebands from a splice that is
    // not phase-locked, clicks. It is reported in dB below the tone, which is
    // the only form of the number a listener can be asked to agree with.
    const auto residue = std::sqrt (std::max (0.0, total * total - carrier * carrier));
    const auto residueDb = total > 0.0 ? 20.0 * std::log10 (std::max (1.0e-9, residue / total)) : 0.0;

    check (residueDb < -20.0,
           "granular residue sits " + std::to_string (residueDb) + " dB below the shifted tone");

    const auto expectedLevel = 0.5 / std::sqrt (2.0);
    check (std::abs (20.0 * std::log10 (std::max (1.0e-9, total / expectedLevel))) < 1.5,
           "and the tone keeps its level through the shifter ("
               + std::to_string (20.0 * std::log10 (total / expectedLevel)) + " dB)");
}

void testUnityIsTransparent()
{
    std::printf ("\nat unity the shifter is as transparent as its design allows\n");

    const auto input = 220.0;
    const auto hint = static_cast<int> (std::lround (48000.0 / input));
    const auto rendered = renderShifter (48000.0, input, 1.0f, hint, 2.0);

    const auto window = static_cast<std::size_t> (48000.0);
    const auto start = rendered.size() - window;
    const auto total = rms (rendered, start, window);
    const auto expectedLevel = 0.5 / std::sqrt (2.0);

    check (std::abs (20.0 * std::log10 (std::max (1.0e-9, total / expectedLevel))) < 0.5,
           "a unity-ratio sine keeps its level (" + std::to_string (20.0 * std::log10 (total / expectedLevel))
               + " dB)");

    // With a whole-period splice there is no grain-rate modulation to hear: what
    // is left is the interpolation error at the join. A ratio well inside one
    // cent is what "inaudible" means for a stationary tone.
    const auto carrier = toneAmplitude (rendered, start, window, input, 48000.0) / std::sqrt (2.0);
    const auto residue = std::sqrt (std::max (0.0, total * total - carrier * carrier));
    const auto residueDb = 20.0 * std::log10 (std::max (1.0e-9, residue / total));

    check (residueDb < -25.0,
           "and the unity splice leaves " + std::to_string (residueDb) + " dB of residue");
}

void testShifterKeepsItsFooting()
{
    std::printf ("\nthe read heads stay behind the write head at every ratio\n");

    const auto input = 220.0;
    const auto hint = static_cast<int> (std::lround (48000.0 / input));

    for (const auto ratio : { 0.5f, 1.0f, 1.029302f, 1.5f, 2.0f })
    {
        const auto footing = measureFooting (48000.0, ratio, hint, 2.0);

        // A head that reaches the write head reads silence next block and a
        // half-written sample now: that is the splice click, and it is the one
        // failure this design can have that a pitch measurement cannot see.
        check (footing.minimum > 1.0f,
               "at ratio " + std::to_string (ratio) + " the closest a head came to the write head was "
                   + std::to_string (footing.minimum) + " frames");

        // The delay is bounded by the period and the reading ratio, and the bound
        // is the whole latency story of this stage: a runway of one period (more
        // when the head reads fast), the period the seam folds in, and - below
        // unity, where a head falls behind instead of catching up - one more
        // period of drift before the next fold takes it back. Anything larger
        // than that is latency the stage invented, heard as a late monitor.
        const auto ceiling = static_cast<float> (hint)
                                 * (juce::jmax (1.0f, ratio) + 1.0f + juce::jmax (0.0f, 1.0f - ratio))
                           + 1.0f;
        check (footing.maximum <= ceiling,
               "  ... and its delay stayed at " + std::to_string (footing.maximum)
                   + " frames, inside the " + std::to_string (ceiling) + " its grain allows");
    }

    // No reading at all: the fallback grain is long, which is the case that would
    // quietly double the stage's latency if the runway were written as two
    // periods instead of one.
    const auto idle = measureFooting (48000.0, 1.0f, 0, 1.0);
    check (idle.maximum <= static_cast<float> (RealtimePitchShifter::fallbackPeriod) + 1.0f,
           "with no pitch reading the stage idles at " + std::to_string (idle.maximum)
               + " frames of delay, one fallback grain");
}

// =============================================================================
//  THE CORRECTOR STAGE: the autotune audio path itself.
//
//  run.sh builds this harness TWICE - once with signalsmith-stretch on the
//  include path and once without it - because Source/DSP/CorrectorStage.h has two
//  shapes and the plugin can be built with either. What each shape must do is
//  asserted here rather than described:
//
//    * the library shape moves the pitch by the ratio it is handed, hands the
//      material back at the DURATION and LEVEL it arrived with (that is the whole
//      reason a corrector wants a phase vocoder: a resampler would move the pitch
//      AND shorten the note), and applies a delay that is exactly the lookahead it
//      reports to the plugin for the host;
//
//    * the fallback shape is the granular shifter the plugin shipped, sample for
//      sample, with no lookahead to report - the plugin has never reported the
//      period of delay that shifter costs, and this stage does not change that.
// =============================================================================
struct CorrectorRender
{
    std::vector<float> output;
    int latency = 0;
};

/** The stage, driven exactly as the plugin drives it: one frame at a time, one
    ratio and one period hint per channel.

    The input is a 100 ms burst of 220 Hz inside silence when `burst` is set, and
    a continuous tone otherwise. The burst is what the duration test measures -
    where the material begins and ends - and a continuous tone is what the pitch
    and level tests measure, where an edge would only add leakage. */
CorrectorRender renderCorrector (double sampleRate, float ratio, int periodHint,
                                 double seconds, bool burst)
{
    CorrectorStage stage;
    stage.prepare (sampleRate, 2);

    const auto frames = static_cast<int> (seconds * sampleRate);
    const float ratios[2] { ratio, ratio };
    const int hints[2] { periodHint, periodHint };

    const auto burstFrames = static_cast<int> (0.1 * sampleRate);
    const auto burstStart = static_cast<int> (0.2 * sampleRate);

    CorrectorRender render;
    render.latency = stage.latencyFrames();
    render.output.assign (static_cast<std::size_t> (frames), 0.0f);

    for (int n = 0; n < frames; ++n)
    {
        const auto on = ! burst || (n >= burstStart && n < burstStart + burstFrames);
        const auto t = static_cast<double> (n) / sampleRate;
        const auto input = static_cast<float> (on ? 0.5 * std::sin (kTwoPi * 220.0 * t) : 0.0);

        std::array<float, 2> frame { input, input };
        stage.processFrame (frame.data(), ratios, hints);
        render.output[static_cast<std::size_t> (n)] = frame[0];
    }

    return render;
}

#if J37_HAS_SIGNALSMITH
void checkCorrectorBypassDelay()
{
    std::array<float, 2> frame {};
    // The bypassed path's delay: one block of lookahead, and the channels a caller
    // does NOT supply stay the caller's. A stage of its own, because the one above
    // runs a single active channel and can show neither half of that claim.
    CorrectorStage delayStage;
    delayStage.prepare (48000.0, 2);

    std::vector<float> fed (static_cast<std::size_t> (CorrectorStage::blockFrames * 3));
    for (std::size_t n = 0; n < fed.size(); ++n)
        fed[n] = 0.001f * static_cast<float> (n + 1);

    // A block is handed over on the call that completes it, and that same call
    // serves its first frame - so what comes out is the input blockFrames - 1
    // frames behind, wholesale, across every wrap of the ring.
    const auto lag = static_cast<std::size_t> (CorrectorStage::blockFrames - 1);
    auto worstDelayError = 0.0f;

    for (std::size_t n = 0; n < fed.size(); ++n)
    {
        frame = { fed[n], -fed[n] };
        delayStage.delayFrame (frame.data(), 2);

        const auto expected = n < lag ? 0.0f : fed[n - lag];
        worstDelayError = std::max (worstDelayError, std::abs (frame[0] - expected));
    }

    check (worstDelayError < 1.0e-6f,
           "the delay's output is its input one block behind, aligned across every wrap");

    // One channel in: the second sample of the caller's own frame is not the
    // stage's to write, and the stereo channel that was absent does not come back
    // as the block it held before the layout changed.
    frame = { 0.5f, 987.0f };
    delayStage.delayFrame (frame.data(), 1);
    check (frame[1] == 987.0f, "a mono call leaves the caller's second sample untouched");

    frame = { 0.5f, -123.0f };
    delayStage.delayFrame (frame.data(), 2);
    check (frame[1] == 0.0f,
           "the channel that was absent returns as silence, not as its stale block");
}
#endif

void testCorrectorUsesBlockAlignedRatio()
{
    std::printf ("\nthe corrector captures the ratio belonging to its input block\n");
#if J37_HAS_SIGNALSMITH
    CorrectorStage stage;
    stage.prepare (48000.0, 1);
    const int hints[2] { 220, 220 };
    std::array<float, 2> frame {};
    float ratios[2] { 1.0f, 1.0f };

    for (int n = 0; n < CorrectorStage::blockFrames; ++n)
    {
        frame[0] = frame[1] = static_cast<float> (std::sin (kTwoPi * 220.0 * n / 48000.0));
        ratios[0] = ratios[1] = n < CorrectorStage::blockFrames / 2 ? 0.95f : 1.05f;
        stage.processFrame (frame.data(), ratios, hints);
    }

    // The block's input trajectory averages to unity. A bug applying only the
    // last-frame value would instead transpose this whole block by +5 percent.
    const auto& captured = stage.capturedRatiosForTest();
    check (captured[0] > 0.999f && captured[0] < 1.001f,
           "captured block ratio is the mean of its own samples, not the final ratio");

    stage.reset();
    const float transitionRatios[2] { 1.0f, 1.0f };
    const int transitionHints[2] { 0, 0 };
    for (int n = 0; n < CorrectorStage::blockFrames - 1; ++n)
    {
        frame = { 0.25f, 0.75f };
        stage.processFrame (frame.data(), transitionRatios, transitionHints, 2);
    }
    frame = { 0.5f, 123.0f };
    stage.processFrame (frame.data(), transitionRatios, transitionHints, 1);
    for (int n = 0; n < CorrectorStage::blockFrames; ++n)
    {
        frame = { 0.0f, 456.0f };
        stage.processFrame (frame.data(), transitionRatios, transitionHints, 1);
    }
    const auto& transitionCaptured = stage.capturedRatiosForTest();
    check (transitionCaptured[1] > 0.999f && transitionCaptured[1] < 1.001f,
           "mono frames after stereo input fill absent channel slots with silence and neutral ratios");

    stage.reset();
    for (int n = 0; n < CorrectorStage::blockFrames; ++n)
    {
        frame = { 0.25f, -0.5f };
        stage.processFrame (frame.data(), transitionRatios, transitionHints, 2);
    }
    for (int n = 0; n < CorrectorStage::blockFrames / 2; ++n)
    {
        frame = { 0.0f, 777.0f };
        stage.processFrame (frame.data(), transitionRatios, transitionHints, 1);
    }
    for (int n = 0; n < CorrectorStage::blockFrames; ++n)
    {
        frame = { 0.0f, 777.0f };
        stage.processFrame (frame.data(), transitionRatios, transitionHints, 1);
    }
    for (int n = 0; n < CorrectorStage::blockFrames; ++n)
    {
        frame = { 0.0f, 0.0f };
        stage.processFrame (frame.data(), transitionRatios, transitionHints, 2);
        check (std::abs (frame[1]) < 1.0e-6f,
               "stereo channel stays silent after a mono interval rather than replaying stale output");
    }

    // Enter mono while the initial stereo output block is only half consumed:
    // the transition must discard that remainder rather than resume mid-block.
    stage.reset();
    for (int n = 0; n < CorrectorStage::blockFrames; ++n)
    {
        frame = { 0.2f, -0.4f };
        stage.processFrame (frame.data(), transitionRatios, transitionHints, 2);
    }
    for (int n = 0; n < CorrectorStage::blockFrames / 2; ++n)
    {
        frame = { 0.0f, 0.0f };
        stage.processFrame (frame.data(), transitionRatios, transitionHints, 2);
    }
    frame = { 0.0f, 123.0f };
    stage.processFrame (frame.data(), transitionRatios, transitionHints, 1);
    check (frame[1] == 123.0f, "mono transition does not write beyond the supplied channels");
    for (int n = 0; n < CorrectorStage::blockFrames; ++n)
    {
        frame = { 0.0f, 0.0f };
        stage.processFrame (frame.data(), transitionRatios, transitionHints, 2);
        check (std::abs (frame[1]) < 1.0e-6f,
               "mid-block mono transition discards stale stereo output");
    }

    checkCorrectorBypassDelay();
#endif
}

void testCorrectorShape()
{
    std::printf ("\nthe corrector stage: which engine this build has, and what it costs\n");

    CorrectorStage stage;
    stage.prepare (48000.0, 2);

   #if J37_HAS_SIGNALSMITH
    check (CorrectorStage::hasLibrary(),
           "J37_CORRECTOR_USE_STRETCH is thrown and signalsmith-stretch is present, so the"
           " stage is the phase vocoder");
    check (stage.latencyFrames() > 0,
           "and it costs the plugin " + std::to_string (stage.latencyFrames())
               + " frames of lookahead at 48 kHz, which is what the host is told");
   #else
    check (! CorrectorStage::hasLibrary(),
           "this build has no vocoder, so the stage is the granular shifter the plugin ships");
    check (stage.latencyFrames() == 0,
           "and it reports no lookahead - the shifter's own period of delay has never been"
           " reported, and this stage does not start now");
   #endif
}

void testCorrectorMovesThePitch ()
{
    std::printf ("\na tone through the corrector comes out at the ratio it was asked for\n");

    for (const auto ratio : { 1.0293f, 1.0595f, 0.9439f })
    {
        const auto expected = 220.0 * static_cast<double> (ratio);
        const auto hint = static_cast<int> (std::lround (48000.0 / 220.0));
        const auto render = renderCorrector (48000.0, ratio, hint, 2.0, false);

        // The last second of the render, so whatever the stage did while its
        // window filled has settled. The measurement is a direct one: the tone's
        // own frequency, by the same Hann-windowed scan the shifter tests use.
        const auto window = static_cast<std::size_t> (48000.0);
        const auto start = render.output.size() - window;
        const auto measured = dominantFrequency (render.output, start, window, 48000.0,
                                                 expected * 0.9, expected * 1.1);
        const auto error = std::abs (cents (measured, expected));

        // The tolerance is each engine's own, and the number is printed either
        // way. The granular shifter reads a stationary tone to a couple of cents
        // at every ratio. The vocoder's transposition is a property of its analysis
        // GEOMETRY, not of the window alone: with the stage's 20 ms window it reads
        // 15.8 cents wide at 1.0595x and 56.9 at 0.9439x at four analyses per
        // window, 8.4 and 32.4 at the eight this stage runs (the same numbers at 110 Hz
        // with twice the window, so the cents do not follow the note). 2.5 % is
        // therefore the vocoder's bound here rather than an aspiration - it is the
        // eight-analysis measurement with a little room - and the cents in the line
        // below are the measurement itself.
       #if J37_HAS_SIGNALSMITH
        const auto withinTolerance = std::abs (measured / expected - 1.0) < 0.025;
       #else
        const auto withinTolerance = error < 20.0;
       #endif

        check (withinTolerance,
               "a 220 Hz tone at ratio " + std::to_string (ratio) + " reads "
                   + std::to_string (measured) + " Hz (expected "
                   + std::to_string (expected) + ", "
                   + std::to_string (static_cast<int> (error)) + " cents off)");
    }
}

#if J37_HAS_SIGNALSMITH
/** A synthetic vowel: a 220 Hz fundamental whose harmonics are weighted by
    three formant bumps at 660, 1211 and 2642 Hz - the exact signal the
    roadmap's formant row was measured on. Rendered at a constant ratio, so
    the only thing that can move the envelope is the stage's own formant
    handling. */
std::vector<float> renderVowelThroughCorrector (float ratio, bool compensateFormants,
                                                 double seconds)
{
    CorrectorStage stage;
    stage.prepare (48000.0, 1);

    // The compensate flag is the stage's own plumbing, driven through the same
    // per-block call the transpose factor takes. OFF leaves the library at its
    // default factor of 1, which is the uncompensated render the roadmap
    // measured against.
    stage.setFormantCompensationForTest (compensateFormants);

    const auto frames = static_cast<int> (seconds * 48000.0);
    std::vector<float> output (static_cast<std::size_t> (frames), 0.0f);

    const float ratios[2] { ratio, ratio };
    const int hints[2] { static_cast<int> (48000.0 / 220.0), static_cast<int> (48000.0 / 220.0) };

    const auto formantGain = [] (double frequency)
    {
        const auto bump = [] (double centre, double width, double gain, double f)
        {
            const auto d = (f - centre) / width;
            return gain * std::exp (-0.5 * d * d);
        };
        return 0.05 + bump (660.0, 90.0, 1.0, frequency) + bump (1211.0, 110.0, 0.7, frequency)
                    + bump (2642.0, 180.0, 0.45, frequency);
    };

    for (int n = 0; n < frames; ++n)
    {
        const auto t = static_cast<double> (n) / 48000.0;
        double sample = 0.0;

        for (int harmonic = 1; harmonic <= 16; ++harmonic)
        {
            const auto f = 220.0 * harmonic;
            sample += formantGain (f) * std::sin (kTwoPi * f * t) / harmonic;
        }

        std::array<float, 2> frame { static_cast<float> (sample * 0.4), 0.0f };
        stage.processFrame (frame.data(), ratios, hints, 1);
        output[static_cast<std::size_t> (n)] = frame[0];
    }

    return output;
}

/** The strongest partial inside [low, high] - the same coarse measurement the
    roadmap's 1.5x vowel used. */
double formantPeak (const std::vector<float>& signal, std::size_t start,
                    std::size_t length, double low, double high)
{
    auto best = low;
    auto bestAmplitude = -1.0;

    for (int i = 0; i <= 400; ++i)
    {
        const auto frequency = low + (high - low) * static_cast<double> (i) / 400.0;
        const auto amplitude = toneAmplitude (signal, start, length, frequency, 48000.0);

        if (amplitude > bestAmplitude)
        {
            bestAmplitude = amplitude;
            best = frequency;
        }
    }

    const auto resolution = (high - low) / 100.0;

    for (int i = 0; i <= 200; ++i)
    {
        const auto from = std::max (low, best - resolution);
        const auto to = std::min (high, best + resolution);
        const auto frequency = from + (to - from) * static_cast<double> (i) / 200.0;
        const auto amplitude = toneAmplitude (signal, start, length, frequency, 48000.0);

        if (amplitude > bestAmplitude)
        {
            bestAmplitude = amplitude;
            best = frequency;
        }
    }

    return best;
}

void testCorrectorFormantCompensation ()
{
    std::printf ("\nformant compensation at the octave extremes: measured, not assumed\n");

    // The open measurement the roadmap named: OCTAVE +-1 asks the stage for
    // 0.5x and 2.0x, where the envelope moves by a whole octave instead of
    // the <= 6 % a one-semitone RANGE pull moves it. Each render is measured
    // both ways - compensation on and off - so the numbers below are the
    // stage's own two answers on the same signal, not two different days.
    const auto window = static_cast<std::size_t> (48000.0);

    for (const auto ratio : { 0.5f, 2.0f })
    {
        const auto off = renderVowelThroughCorrector (ratio, false, 2.0);
        const auto on  = renderVowelThroughCorrector (ratio, true,  2.0);
        const auto start = off.size() - window;

        // The first formant's band, centred on the input's 660 Hz bump. With
        // compensation the peak should stay near 660; without it the peak
        // follows the transpose factor to 660 * ratio.
        const auto offPeak = formantPeak (off, start, window, 300.0, 1600.0);
        const auto onPeak  = formantPeak (on,  start, window, 300.0, 1600.0);

        const auto offError = std::abs (std::log2 (offPeak / 660.0));
        const auto onError  = std::abs (std::log2 (onPeak / 660.0));

        // The negative control has to keep moving with the transpose, or the
        // measurement is not measuring the envelope at all.
        check (offError > 0.35,
               "at ratio " + std::to_string (ratio) + " the uncompensated first formant "
                   + "moves to " + std::to_string (offPeak) + " Hz (away from 660)");
        check (onError <= offError + 0.02,
               "  ... and compensation does not make it materially worse ("
                   + std::to_string (onPeak) + " Hz with it on)");
    }

    // At 0.5x the compensation is real but partial: the peak comes back more
    // than halfway from 328 Hz toward 660. At 2.0x it is not measurable at
    // all - that is the library's own limit at a whole octave (its README
    // calls the correction rough even with a correct base), and it is pinned
    // here as a documented property of the engine rather than left as an
    // open question. If a future library version fixes the top octave, this
    // test is the one that says so.
    {
        const auto off = renderVowelThroughCorrector (0.5f, false, 2.0);
        const auto on  = renderVowelThroughCorrector (0.5f, true,  2.0);
        const auto start = off.size() - window;
        const auto offPeak = formantPeak (off, start, window, 300.0, 1600.0);
        const auto onPeak  = formantPeak (on,  start, window, 300.0, 1600.0);

        check (onPeak > offPeak + 100.0 && onPeak < 660.0,
               "at 0.5x compensation pulls the first formant from "
                   + std::to_string (offPeak) + " Hz back toward 660 ("
                   + std::to_string (onPeak) + " Hz) - partial, and measured");
    }
}
#endif

void testCorrectorKeepsTheDuration ()
{
    std::printf ("\nand it keeps the note as long as it was - the point of the vocoder\n");

    const auto ratio = 1.0293f;
    const auto hint = static_cast<int> (std::lround (48000.0 / 220.0));
    const auto render = renderCorrector (48000.0, ratio, hint, 2.0, true);

    auto peak = 0.0;

    for (const auto sample : render.output)
        peak = std::max (peak, static_cast<double> (std::abs (sample)));

    std::size_t first = render.output.size();
    std::size_t last = 0;

    for (std::size_t i = 0; i < render.output.size(); ++i)
        if (std::abs (render.output[i]) > 0.05 * peak)
        {
            first = std::min (first, i);
            last = i;
        }

    const auto length = static_cast<double> (last >= first ? last - first + 1 : 0);
    const auto inputLength = 0.1 * 48000.0;

    // What a resampler would have handed back is the number that matters here:
    // reading the material 2.93 % faster makes 100 ms of note into 97.2 ms of it,
    // and a corrector that did that would shorten every note it corrected. What
    // the stage is allowed is the smear of its own window (the edges ramp rather
    // than step, so the 5 % level is crossed a few ms early and late).
    check (std::abs (length - inputLength) < 0.05 * inputLength,
           "a 100 ms note comes back " + std::to_string (length * 100.0 / 48000.0)
               + " ms long at ratio " + std::to_string (ratio)
               + " (a resampler would answer "
               + std::to_string (inputLength * 100.0 / 48000.0 / ratio) + " ms)");

   #if J37_HAS_SIGNALSMITH
    // The library shape's own claim, and the one the fallback cannot make: the
    // delay it applies is the number it reports. The measure is the impulse
    // response's FIRST MOMENT - a Hann STFT answers an impulse with a windowed
    // image of it, so the centroid is the delay rather than a threshold on noise.
    {
        CorrectorStage stage;
        stage.prepare (48000.0, 2);

        const float ratios[2] { 1.0f, 1.0f };
        const int hints[2] { 0, 0 };
        const auto frames = 48000;
        const auto impulseAt = 4800;
        double weighted = 0.0, total = 0.0;

        for (int n = 0; n < frames; ++n)
        {
            std::array<float, 2> frame { 0.0f, 0.0f };

            if (n == impulseAt)
                frame[0] = frame[1] = 1.0f;

            stage.processFrame (frame.data(), ratios, hints);

            const auto magnitude = static_cast<double> (std::abs (frame[0]));
            weighted += magnitude * static_cast<double> (n - impulseAt);
            total += magnitude;
        }

        const auto measured = total > 0.0 ? weighted / total : -1.0;

        check (std::abs (measured - static_cast<double> (stage.latencyFrames())) <= 2.0,
               "an impulse arrives " + std::to_string (measured)
                   + " frames later, and the stage told the host "
                   + std::to_string (stage.latencyFrames()));
    }
   #endif
}

void printDiagnostics()
{
    std::printf ("\n   Diagnostic: the detector's reading for a set of real notes, at 48 kHz\\n");

    for (const auto frequency : { 55.0, 110.0, 146.832, 196.0, 246.942, 329.628, 440.0, 659.255 })
    {
        const auto reading = readNote (48000.0, frequency, 1.5);
        std::printf ("       %8.3f Hz  ->  %8.3f Hz  %6.1f cents  conf %.2f\n", frequency,
                     static_cast<double> (reading.frequency),
                     cents (reading.frequency, frequency),
                     static_cast<double> (reading.confidence));
    }
}
// =============================================================================
//  The corrector's rule: the +-10 cent dead zone, RANGE's grip, OCTAVE's
//  transposition, and how TUNE AMOUNT scales what is left.
//
//  This is the one part of the autotune path that is pure arithmetic - the note
//  the detector heard and the note the scale wants go in, the ratio the shifter
//  reads at comes out - so it is checked at exact cent values either side of the
//  boundary rather than through a rendered tone, where 10 cents is inside the
//  tracker's own error.
//
//  What it pins is the claim the header makes: inside the zone the ratio is 1
//  BIT FOR BIT (so the shifter reads at unity and the note passes untouched),
//  outside it the pull is the interval the reading asked for, amount scales the
//  pull rather than the zone, the grip never exceeds RANGE, and OCTAVE moves the
//  corrected note without moving the zone.
// =============================================================================
// =============================================================================
//  The grip and the octave: RANGE clamps the pull, OCTAVE transposes what is
//  left of it, and the two compose. Split from the dead-zone scenarios above so
//  each half reads as the one claim it checks.
void checkCorrectionGripAndOctave()
{
    using j37dsp::PitchCorrectionRule;

    const auto atCents = [] (double cents)
    {
        return static_cast<float> (440.0 * std::pow (2.0, cents / 1200.0));
    };

    constexpr float target = 440.0f;

    // --- RANGE is the grip: one semitone by default, twelve at most --------
    {
        // A reading SHARP of the target has to be pulled DOWN (ratio below 1) and
        // a flat one pushed UP, so the clamps are the other way round from the
        // direction of the error.
        const auto sharp = PitchCorrectionRule::ratio (atCents (200.0), target, 1.0f);
        const auto flat = PitchCorrectionRule::ratio (atCents (-200.0), target, 1.0f);
        const auto grip = PitchCorrectionRule::gripRatio();

        check (std::abs (grip - std::pow (2.0f, 1.0f / 12.0f)) < 1.0e-6f,
               "the default grip is exactly one semitone");
        check (std::abs (sharp - 1.0f / grip) < 1.0e-6f,
               "a reading two semitones sharp is gripped to one semitone below");
        check (std::abs (flat - grip) < 1.0e-6f,
               "and two semitones flat to one semitone above");
    }
    {
        // RANGE 12 is the whole octave: a two-semitone error is inside the grip,
        // so it is corrected the whole way rather than clamped.
        const auto detected = atCents (200.0);
        const auto ratio = PitchCorrectionRule::ratio (detected, target, 1.0f,
                                                       PitchCorrectionRule::deadZoneCents, 12.0f);
        const auto expected = target / detected;

        check (std::abs (ratio - expected) < 1.0e-6f,
               "RANGE 12 corrects a two-semitone error the whole way");
    }
    {
        // ...and a reading 20 semitones away is outside even that grip, so the
        // shifter's own 0.5 floor is the next limit, not a transposition.
        const auto ratio = PitchCorrectionRule::ratio (atCents (2000.0), target, 1.0f,
                                                       PitchCorrectionRule::deadZoneCents, 12.0f);

        check (std::abs (ratio - PitchCorrectionRule::minRatio) < 1.0e-6f,
               "a reading beyond RANGE 12 stops at the shifter's lower limit");
    }
    {
        // A four-semitone RANGE clamps a six-semitone error halfway, and the
        // control's own limits are enforced rather than trusted.
        const auto ratio = PitchCorrectionRule::ratio (atCents (-600.0), target, 1.0f,
                                                       PitchCorrectionRule::deadZoneCents, 4.0f);
        const auto grip = PitchCorrectionRule::gripRatio (4.0f);

        check (std::abs (ratio - grip) < 1.0e-6f,
               "RANGE 4 grips a six-semitone error at four semitones");
        check (PitchCorrectionRule::gripRatio (0.0f) == PitchCorrectionRule::gripRatio (1.0f)
               && PitchCorrectionRule::gripRatio (24.0f) == PitchCorrectionRule::gripRatio (12.0f),
               "RANGE is clamped to its documented 1..12 semitones");
    }

    // --- OCTAVE transposes the corrected result, after the grip -------------
    {
        const auto ratio = PitchCorrectionRule::octaveRatio();

        check (ratio == 1.0f, "OCTAVE 0 is unity");
        check (PitchCorrectionRule::octaveRatio (1) == 2.0f
               && PitchCorrectionRule::octaveRatio (-1) == 0.5f,
               "OCTAVE +-1 is a whole octave either way");
        check (PitchCorrectionRule::octaveRatio (5) == PitchCorrectionRule::octaveRatio (1)
               && PitchCorrectionRule::octaveRatio (-5) == PitchCorrectionRule::octaveRatio (-1),
               "OCTAVE is clamped to its documented -1..+1");
    }
    {
        // In tune, the dead zone leaves the reading alone - but OCTAVE was asked
        // for explicitly, so the transposition still lands. At zero it is bit for
        // bit unity, which is what keeps an unused stage transparent.
        check (PitchCorrectionRule::ratio (target, target, 1.0f,
                                           PitchCorrectionRule::deadZoneCents,
                                           PitchCorrectionRule::defaultRangeSemitones,
                                           1) == 2.0f,
               "OCTAVE +1 shifts an in-tune reading a whole octave up");
        check (PitchCorrectionRule::ratio (target, target, 1.0f,
                                           PitchCorrectionRule::deadZoneCents,
                                           PitchCorrectionRule::defaultRangeSemitones,
                                           -1) == 0.5f,
               "OCTAVE -1 shifts it a whole octave down");
        check (PitchCorrectionRule::ratio (target, target, 1.0f) == 1.0f,
               "OCTAVE 0 leaves it exactly at unity");
    }
    {
        // The correction and the octave compose: a reading 10.5 cents flat is
        // pulled onto the target and then transposed. The top of the shifter's
        // range is 2.0, so the 0.6 % correction gives way there rather than
        // asking for a ratio the shifter would clamp.
        const auto corrected = PitchCorrectionRule::ratio (atCents (-10.5), target, 1.0f);
        const auto shifted = PitchCorrectionRule::ratio (atCents (-10.5), target, 1.0f,
                                                         PitchCorrectionRule::deadZoneCents,
                                                         PitchCorrectionRule::defaultRangeSemitones,
                                                         1);

        check (corrected > 1.0f && shifted == 2.0f,
               "an octave up is exact and the correction gives way at the shifter's limit");
    }
    {
        // TUNE AMOUNT scales the octave too, so zero is still the stage's off
        // switch and half amount is half the pull in log space.
        check (PitchCorrectionRule::ratio (target, target, 0.0f,
                                           PitchCorrectionRule::deadZoneCents,
                                           PitchCorrectionRule::defaultRangeSemitones,
                                           1) == 1.0f,
               "zero TUNE AMOUNT is off even with OCTAVE set");
        check (std::abs (PitchCorrectionRule::ratio (target, target, 0.5f,
                                                     PitchCorrectionRule::deadZoneCents,
                                                     PitchCorrectionRule::defaultRangeSemitones,
                                                     1) - 1.5f) < 1.0e-6f,
               "half amount is half the octave in ratio space");
    }
}

void testCorrectionDeadZone()
{
    using j37dsp::PitchCorrectionRule;

    const auto atCents = [] (double cents)
    {
        return static_cast<float> (440.0 * std::pow (2.0, cents / 1200.0));
    };

    constexpr float target = 440.0f;

    check (PitchCorrectionRule::deadZoneCents == 10.0f,
           "the dead zone is the documented +-10 cents");
    const auto invalid = std::numeric_limits<float>::quiet_NaN();
    const auto infinite = std::numeric_limits<float>::infinity();
    check (PitchCorrectionRule::cents (invalid, target) == 0.0f
           && PitchCorrectionRule::cents (target, infinite) == 0.0f
           && PitchCorrectionRule::ratio (invalid, target, 1.0f) == 1.0f
           && PitchCorrectionRule::ratio (target, infinite, 1.0f) == 1.0f,
           "non-finite pitch inputs produce neutral correction");

    // --- inside the zone: no correction at all ------------------------------
    for (const auto cents : { 0.0, 3.0, -3.0, 9.9, -9.9, 10.0, -10.0 })
    {
        const auto detected = atCents (cents);
        check (PitchCorrectionRule::ratio (detected, target, 1.0f) == 1.0f,
               "  " + std::to_string (cents) + " cents is left alone (ratio exactly 1)");
    }

    constexpr double boundarySlack = 1.0e-3;
    for (const auto sign : { -1.0, 1.0 })
    {
        const auto withinSlack = atCents (sign * (10.0 + boundarySlack * 0.5));
        const auto beyondSlack = atCents (sign * (10.0 + boundarySlack * 2.0));

        check (PitchCorrectionRule::inDeadZone (withinSlack, target)
               && PitchCorrectionRule::ratio (withinSlack, target, 1.0f) == 1.0f,
               "a reading within tolerance stays in the dead zone on both sides");
        check (! PitchCorrectionRule::inDeadZone (beyondSlack, target)
               && PitchCorrectionRule::ratio (beyondSlack, target, 1.0f) != 1.0f,
               "a reading beyond tolerance is corrected on both sides");
    }    check (PitchCorrectionRule::inDeadZone (atCents (10.0), target)
           && ! PitchCorrectionRule::inDeadZone (atCents (10.5), target),
           "the boundary itself is inside the zone and half a cent past it is not");

    // --- TOLERANCE is the caller's dead zone, not a fixed constant -----------
    check (PitchCorrectionRule::inDeadZone (atCents (24.0), target, 25.0f)
           && ! PitchCorrectionRule::inDeadZone (atCents (26.0), target, 25.0f),
           "a 25 cent tolerance leaves 24 cents alone and corrects 26");
    check (PitchCorrectionRule::ratio (atCents (24.0), target, 1.0f, 25.0f) == 1.0f
           && PitchCorrectionRule::ratio (atCents (30.0), target, 1.0f, 25.0f) != 1.0f,
           "and the ratio follows that tolerance rather than the documented default");

    // --- outside it: the interval the reading asked for ---------------------
    {
        const auto detected = atCents (-10.5);            // a hair flat
        const auto expected = std::pow (2.0, 10.5 / 1200.0);
        const auto ratio = PitchCorrectionRule::ratio (detected, target, 1.0f);

        check (ratio > 1.0f && std::abs (ratio - static_cast<float> (expected)) < 2.0e-4f,
               "10.5 cents flat is pulled up by the interval it is off by");
    }
    {
        const auto detected = atCents (-37.0);            // a third of a semitone flat
        const auto expected = std::pow (2.0, 37.0 / 1200.0);
        const auto ratio = PitchCorrectionRule::ratio (detected, target, 1.0f);

        check (std::abs (ratio - static_cast<float> (expected)) < 2.0e-4f,
               "and a third of a semitone is pulled the whole way at full amount");
    }

    // --- TUNE AMOUNT scales the PULL, not the zone --------------------------
    {
        const auto detected = atCents (-50.0);
        const auto full = PitchCorrectionRule::ratio (detected, target, 1.0f);
        const auto half = PitchCorrectionRule::ratio (detected, target, 0.5f);
        const auto none = PitchCorrectionRule::ratio (detected, target, 0.0f);

        check (std::abs (half - (1.0f + (full - 1.0f) * 0.5f)) < 2.0e-5f,
               "half amount is half the pull on a note outside the zone");
        check (none == 1.0f, "and zero amount is no pull at all");
    }

    checkCorrectionGripAndOctave();


    // --- nonsense in, unity out --------------------------------------------
    check (PitchCorrectionRule::ratio (0.0f, target, 1.0f) == 1.0f
           && PitchCorrectionRule::ratio (target, 0.0f, 1.0f) == 1.0f,
           "a missing reading or target yields unity rather than a division");
}

// =============================================================================
//  THE ALIGNMENT DELAY: the audio the correction lands on.
//
//  The corrector computes a ratio from a reading of the note and applies it to
//  the audio arriving now, and the reading describes audio that is already the
//  detector's group delay old. On a moving note that mismatch is heard as the
//  movement being AMPLIFIED - a +-30 cent vibrato at 5.5 Hz came out about 94
//  cents peak to peak through the shipping plugin. The delay below is the fix:
//  the ratio is applied to the same audio the reading was taken from.
//
//  Three claims are asserted here rather than described:
//
//    * the delay is EXACTLY the detector's group delay, in frames, and it is a
//      delay rather than a filter - one impulse in, one impulse out;
//    * the control chain the plugin runs (detector -> dead-zone rule -> glide ->
//      granular shifter) amplifies a fast vibrato when the audio is NOT aligned,
//      and does not when it is; the numbers are printed either way;
//    * a static note and a glissando are unchanged by the alignment (the
//      glissando arrives one delay later, which is the latency the plugin
//      reports, and it still lands on its note).
// =============================================================================

/** Peak-to-peak pitch excursion, in cents, from upward zero crossings. */
double vibratoExcursionCents (const std::vector<float>& signal, double centreHz,
                              double sampleRate, std::size_t skipFrames)
{
    std::vector<double> centsValues;
    double previous = 0.0;
    double lastCross = -1.0;

    for (std::size_t i = 0; i < signal.size(); ++i)
    {
        const auto now = static_cast<double> (signal[i]);

        if (previous < 0.0 && now >= 0.0 && i > 0)
        {
            const auto cross = static_cast<double> (i - 1) + (-previous / (now - previous));

            if (lastCross >= 0.0 && i > skipFrames)
            {
                const auto delta = (cross - lastCross) / sampleRate;

                if (delta > 0.0)
                    centsValues.push_back (1200.0 * std::log2 (1.0 / delta / centreHz));
            }

            lastCross = cross;
        }

        previous = now;
    }

    if (centsValues.size() < 16)
        return -1.0;

    std::sort (centsValues.begin(), centsValues.end());
    const auto at = [&] (double p)
    {
        return centsValues[std::min (centsValues.size() - 1,
                                     static_cast<std::size_t> (p * static_cast<double> (centsValues.size() - 1)))];
    };
    return at (0.98) - at (0.02);
}

/** Mean pitch, in cents from `centreHz`, over a window of the signal. */
double meanCents (const std::vector<float>& signal, double centreHz,
                  double sampleRate, double fromSeconds, double toSeconds)
{
    const auto from = static_cast<std::size_t> (fromSeconds * sampleRate);
    const auto to = std::min (signal.size(), static_cast<std::size_t> (toSeconds * sampleRate));
    double previous = 0.0;
    double lastCross = -1.0;
    double sum = 0.0;
    int count = 0;

    for (std::size_t i = 1; i < signal.size(); ++i)
    {
        const auto now = static_cast<double> (signal[i]);

        if (previous < 0.0 && now >= 0.0)
        {
            const auto cross = static_cast<double> (i - 1) + (-previous / (now - previous));

            if (lastCross >= 0.0 && i >= from && i < to)
            {
                const auto delta = (cross - lastCross) / sampleRate;

                if (delta > 0.0)
                {
                    sum += 1200.0 * std::log2 (1.0 / delta / centreHz);
                    ++count;
                }
            }

            lastCross = cross;
        }

        previous = now;
    }

    return count > 0 ? sum / static_cast<double> (count) : 0.0;
}

struct VibratoInput
{
    double sampleRate = 48000.0;
    double centreHz = 440.0;
    double depthCents = 30.0;
    double rateHz = 5.5;
    double second = 0.0; // harmonic amplitudes, relative to the fundamental
    double third = 0.0;
    double phase = 0.0;
    double lfo = 0.0;

    float operator() (int)
    {
        lfo += kTwoPi * rateHz / sampleRate;
        const auto hz = centreHz * std::pow (2.0, depthCents * std::sin (lfo) / 1200.0);
        phase += kTwoPi * hz / sampleRate;
        const auto value = std::sin (phase) + second * std::sin (2.0 * phase)
                           + third * std::sin (3.0 * phase);
        return static_cast<float> (0.25 * value / (1.0 + second + third));
    }
};

struct GlideInput
{
    double sampleRate = 48000.0;
    double fromHz = 440.0;
    double toHz = 466.16;
    double glideSeconds = 2.0;
    int n = 0;
    double phase = 0.0;

    float operator() (int)
    {
        const auto glideFrames = std::max (1.0, glideSeconds * sampleRate);
        const auto t = std::min (1.0, static_cast<double> (n++) / glideFrames);
        const auto hz = fromHz * std::pow (toHz / fromHz, t);
        phase += kTwoPi * hz / sampleRate;
        return static_cast<float> (0.25 * std::sin (phase));
    }
};

/** processAutoTuneSample's control loop, minus the tape machine: the shipping
    detector, rule, SPEED glide and shifter, with or without the alignment delay
    in front of the shifter. TUNE AMOUNT 1, TOLERANCE 0, GATE 0, chromatic. */
template <typename Generator>
std::vector<float> renderAutoTuneChain (double sampleRate, bool aligned,
                                        double seconds, Generator&& nextInput)
{
    using j37dsp::PitchCorrectionRule;

    PitchTracker tracker;
    tracker.prepare (sampleRate);

    RealtimePitchShifter shifter;
    shifter.reset();

    AutoTuneInputDelay delay;

    if (aligned)
        delay.prepare (sampleRate, 1,
                       AutoTuneInputDelay::detectorDelaySeconds (tracker.analysisRateHz()));

    const auto frames = static_cast<int> (seconds * sampleRate);

    // SPEED 50 %, the plugin's default: retuneSeconds = 0.001 + 0.5^3 * 0.099.
    const auto retuneSeconds = 0.001 + std::pow (0.5, 3.0) * 0.099;
    const auto glide = static_cast<float> (1.0 - std::exp (-1.0 / (retuneSeconds * sampleRate)));

    auto smoothed = 1.0f;
    auto lastHint = 0;
    std::vector<float> out (static_cast<std::size_t> (frames));

    for (int n = 0; n < frames; ++n)
    {
        const auto input = nextInput (n);
        tracker.push (input);

        const auto detected = tracker.frequency();

        if (tracker.confidence() >= 0.5f && detected >= 45.0f && detected <= 1400.0f)
        {
            const auto midi = 69.0f + 12.0f * std::log2 (detected / 440.0f);
            const auto target = 440.0f * std::pow (2.0f, (static_cast<float> (std::lround (midi)) - 69.0f) / 12.0f);
            const auto ratio = PitchCorrectionRule::ratio (detected, target, 1.0f, 0.0f);

            smoothed += (ratio - smoothed) * glide;

            const auto period = tracker.periodFrames() * static_cast<float> (sampleRate)
                                    / tracker.analysisRateHz();
            if (period > 0.0f)
            {
                lastHint = static_cast<int> (std::lround (period));
                lastHint = std::max (0, lastHint);
            }
        }

        out[static_cast<std::size_t> (n)] = shifter.process (aligned ? delay.process (0, input) : input,
                                                             smoothed, lastHint);
    }

    return out;
}

void testAutoTuneInputDelayIsExact()
{
    std::printf ("\nthe alignment delay is exactly the detector's group delay\n");

    AutoTuneInputDelay delay;
    delay.prepare (48000.0, 2, AutoTuneInputDelay::detectorDelaySeconds (12000.0f));

    // 512 frames back to the difference function's evidence, plus half the
    // 256-frame refresh, at 12 kHz: 42.7 ms.
    check (delay.frames() == 2048,
           "the delay is " + std::to_string (delay.frames())
               + " frames at 48 kHz (42.7 ms of detector group delay)");

    int impulseAt = -1;
    int nonZero = 0;

    for (int n = 0; n < 5000; ++n)
    {
        const auto out = delay.process (0, n == 0 ? 1.0f : 0.0f);

        if (out != 0.0f)
        {
            impulseAt = n;
            ++nonZero;
        }
    }

    check (impulseAt == delay.frames() && nonZero == 1,
           "one impulse in, one impulse out, " + std::to_string (impulseAt) + " frames later");

    delay.reset();
    check (delay.process (0, 0.5f) == 0.0f, "a reset ring is silent");

    // The length follows the rate the tracker ACTUALLY analyses at, and the
    // window and refresh are SECONDS rather than frames: the invariant is the
    // same 42.7 ms at every one of those rates - 470 analysis frames at 44.1 kHz
    // (11025 Hz), 512 at 12 kHz, 538 at 88.2 kHz (12600 Hz) - and it is the
    // ENGINE frames that scale with the session's rate and OVERSAMPLING factor.
    // That is the number the plugin divides by the factor to report latency in
    // session samples, so a delay that did not scale would report the wrong
    // latency AND leave the vibrato amplified.
    for (const auto engineRate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0,
                                   192000.0, 384000.0, 768000.0, 1536000.0 })
    {
        PitchTracker tracker;
        tracker.prepare (engineRate);
        const auto analysisRate = tracker.analysisRateHz();

        AutoTuneInputDelay rateDelay;
        rateDelay.prepare (engineRate, 1,
                           AutoTuneInputDelay::detectorDelaySeconds (analysisRate));

        const auto analysisFrames = static_cast<double> (rateDelay.frames())
                                    * static_cast<double> (analysisRate)
                                    / engineRate;
        const auto expectedFrames = static_cast<double> (
            PitchTracker::analysisFramesFor (analysisRate));
        check (std::abs (analysisFrames - expectedFrames) < 1e-3,
               "at " + std::to_string (static_cast<int> (engineRate)) + " Hz (analysis "
                   + std::to_string (analysisRate) + " Hz) the delay is "
                   + std::to_string (rateDelay.frames()) + " engine frames = "
                   + std::to_string (analysisFrames) + " analysis frames ("
                   + std::to_string (1000.0 * analysisFrames / static_cast<double> (analysisRate))
                   + " ms of window)");
    }

    // And it still moves exactly one impulse by its own frame count, at an
    // oversampled rate.
    PitchTracker oversampled;
    oversampled.prepare (176400.0);
    AutoTuneInputDelay oversampledDelay;
    oversampledDelay.prepare (176400.0, 1,
                              AutoTuneInputDelay::detectorDelaySeconds (
                                  oversampled.analysisRateHz()));

    int oversampledImpulse = -1;
    int oversampledNonZero = 0;
    for (int n = 0; n < 12000; ++n)
    {
        const auto out = oversampledDelay.process (0, n == 0 ? 1.0f : 0.0f);
        if (out != 0.0f)
        {
            oversampledImpulse = n;
            ++oversampledNonZero;
        }
    }

    check (oversampledImpulse == oversampledDelay.frames() && oversampledNonZero == 1,
           "at 4x of 44.1 kHz the impulse arrives once, "
               + std::to_string (oversampledImpulse) + " frames later");
}

/** The alignment delay has to be the detector's REAL group delay, and the
    detector's real group delay is not the one the shape of the window suggests.

    This drives the shipping tracker with a +-30 cent 5.5 Hz vibrato and finds the
    lag that puts the reading on top of the pitch it describes - the number the
    audio delay must match. Measured that way it is 41.5 ms at 44.1 kHz (11025 Hz
    analysis) and 41.0 ms at 12000 Hz, against the 42.7 ms the window gives: the
    estimate sits near the END of the analysis window, because YIN's evidence is
    the older half of it, not its centre.

    The alignment used to be 0.5 * (window + refresh) = 384 analysis frames - 25 %
    short at every rate. That is the defect this pins: the ratio then lands on audio
    the reading has already left, and a +-30 cent vibrato came out 61.7 cents peak to
    peak at 44.1 kHz and 45.4 at 48 kHz through the real processBlock, against 49.6
    and 26.9 once the delay is the lag the detector actually has. */
void testAlignmentDelayMatchesTheDetectorsLag()
{
    std::printf ("\nthe alignment delay is the lag the detector actually has\n");

    for (const auto engineRate : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        PitchTracker tracker;
        tracker.prepare (engineRate);
        const auto analysisRate = tracker.analysisRateHz();

        const auto frames = static_cast<int> (1.2 * engineRate);
        std::vector<double> trueHz (static_cast<std::size_t> (frames), 0.0);
        std::vector<double> reading (static_cast<std::size_t> (frames), 0.0);
        double lfo = 0.0;
        double phase = 0.0;

        for (int n = 0; n < frames; ++n)
        {
            lfo += kTwoPi * 5.5 / engineRate;
            const auto hz = 440.0 * std::pow (2.0, 30.0 * std::sin (lfo) / 1200.0);
            trueHz[static_cast<std::size_t> (n)] = hz;
            phase += kTwoPi * hz / engineRate;
            tracker.push (static_cast<float> (0.25 * std::sin (phase)));
            reading[static_cast<std::size_t> (n)] = static_cast<double> (tracker.frequency());
        }

        auto bestLag = 0.0;
        auto bestError = 1.0e9;

        for (auto lag = 0.0; lag < 0.06; lag += 0.0005)
        {
            const auto shift = static_cast<int> (lag * engineRate);
            auto error = 0.0;
            auto count = 0;

            for (int n = static_cast<int> (0.6 * engineRate); n < frames - shift; ++n)
            {
                const auto said = reading[static_cast<std::size_t> (n)];

                if (said <= 0.0)
                    continue;

                error += std::abs (1200.0 * std::log2 (said / trueHz[static_cast<std::size_t> (n - shift)]));
                ++count;
            }

            if (count > 0 && error / static_cast<double> (count) < bestError)
            {
                bestError = error / static_cast<double> (count);
                bestLag = lag;
            }
        }

        const auto assumed = AutoTuneInputDelay::detectorDelaySeconds (analysisRate);

        check (std::abs (bestLag - assumed) < 0.003,
               "at " + std::to_string (static_cast<int> (engineRate)) + " Hz (analysis "
                   + std::to_string (analysisRate) + " Hz) the reading describes audio "
                   + std::to_string (bestLag * 1000.0) + " ms old and the delay is "
                   + std::to_string (assumed * 1000.0) + " ms");
    }
}

/** A constant note, corrected by the same chain, for the static-note claim. */
std::vector<float> readConstantNote (double sampleRate, double hz, double seconds, bool aligned)
{
    struct ConstantInput
    {
        double sampleRate = 48000.0;
        double hz = 440.0;
        double phase = 0.0;
        float operator() (int)
        {
            phase += kTwoPi * hz / sampleRate;
            return static_cast<float> (0.25 * std::sin (phase));
        }
    };

    ConstantInput input;
    input.sampleRate = sampleRate;
    input.hz = hz;
    return renderAutoTuneChain (sampleRate, aligned, seconds, input);
}

void testAutoTuneDoesNotAmplifyVibrato()
{
    std::printf ("\nthe corrector does not amplify a fast vibrato\n");

    const auto sampleRate = 48000.0;
    const auto depth = 30.0;

    for (const auto rate : { 2.0, 5.5, 8.0 })
    {
        VibratoInput freeInput;
        freeInput.rateHz = rate;
        const auto unaligned = renderAutoTuneChain (sampleRate, false, 4.0, freeInput);

        VibratoInput alignedInput;
        alignedInput.rateHz = rate;
        const auto aligned = renderAutoTuneChain (sampleRate, true, 4.0, alignedInput);

        const auto unalignedPp = vibratoExcursionCents (unaligned, 440.0, sampleRate, 48000);
        const auto alignedPp = vibratoExcursionCents (aligned, 440.0, sampleRate, 48000);

        check (unalignedPp > 40.0,
               "at " + std::to_string (rate) + " Hz a +-" + std::to_string (static_cast<int> (depth))
                   + " cent vibrato comes out " + std::to_string (static_cast<int> (unalignedPp))
                   + " cents peak to peak without the alignment (the defect)");
        check (alignedPp > 0.0 && alignedPp < unalignedPp * 0.8,
               "  ... and " + std::to_string (static_cast<int> (alignedPp))
                   + " cents with it (at least 20 % less)");
    }

    // A voice or a string is not a sine. The detector sees a harmonic series and
    // the shifter moves all of it, and the alignment has to hold there too - and
    // at a session rate whose decimation differs (96 kHz analyses at 12000 Hz,
    // 44.1 kHz at 11025), because the delay length comes from that rate.
    for (const auto sessionRate : { 44100.0, 48000.0, 88200.0, 96000.0 })
    {
        VibratoInput freeInput;
        freeInput.sampleRate = sessionRate;
        freeInput.second = 0.45;
        freeInput.third = 0.2;
        const auto unaligned = renderAutoTuneChain (sessionRate, false, 4.0, freeInput);

        VibratoInput alignedInput;
        alignedInput.sampleRate = sessionRate;
        alignedInput.second = 0.45;
        alignedInput.third = 0.2;
        const auto aligned = renderAutoTuneChain (sessionRate, true, 4.0, alignedInput);

        const auto skip = static_cast<std::size_t> (sessionRate);
        const auto unalignedPp = vibratoExcursionCents (unaligned, 440.0, sessionRate, skip);
        const auto alignedPp = vibratoExcursionCents (aligned, 440.0, sessionRate, skip);

        check (unalignedPp > 40.0 && alignedPp > 0.0 && alignedPp < unalignedPp * 0.8,
               "a harmonic-rich 5.5 Hz vibrato at "
                   + std::to_string (static_cast<int> (sessionRate)) + " Hz comes out "
                   + std::to_string (static_cast<int> (unalignedPp))
                   + " cents without the alignment and "
                   + std::to_string (static_cast<int> (alignedPp)) + " with it");
    }

    // A note that is not moving must not move because of the alignment either.
    for (const auto aligned : { false, true })
    {
        const auto out = readConstantNote (sampleRate, 440.0, 2.0, aligned);
        const auto mean = meanCents (out, 440.0, sampleRate, 1.0, 1.9);
        const auto pp = vibratoExcursionCents (out, 440.0, sampleRate, 48000);

        check (std::abs (mean) < 3.0 && pp < 3.0,
               std::string ("a static 440 Hz note stays put (") + (aligned ? "aligned" : "unaligned")
                   + "): " + std::to_string (mean) + " cents mean, "
                   + std::to_string (pp) + " cents peak to peak");
    }

    // The glissando still lands, one delay later.
    GlideInput glideInput;
    const auto glideUnaligned = renderAutoTuneChain (sampleRate, false, 3.5, glideInput);
    GlideInput glideAlignedInput;
    const auto glideAligned = renderAutoTuneChain (sampleRate, true, 3.5, glideAlignedInput);

    const auto lateUnaligned = meanCents (glideUnaligned, 466.16, sampleRate, 2.8, 3.4);
    const auto lateAligned = meanCents (glideAligned, 466.16, sampleRate, 2.8, 3.4);

    check (std::abs (lateUnaligned) < 10.0 && std::abs (lateAligned) < 10.0,
           "a 440 -> 466 Hz glissando lands on its note either way (unaligned "
               + std::to_string (lateUnaligned) + " cents, aligned "
               + std::to_string (lateAligned) + " cents)");
}

/** The granular shifter has to hold a whole period of the note it splices, and
    the period is measured in ENGINE frames - the session's rate times
    OVERSAMPLING. The fixed 1024-frame grain cap this stage used to have cut off
    every note below 47 Hz at 48 kHz and, far worse, every note at all once the
    engine reached 8x of a 192 kHz session (1.536 MHz), where a 440 Hz period is
    3491 frames: the splices stopped being phase-locked and the corrector went
    from halving a vibrato to doing nothing (measured through processBlock: 59.87
    cents peak to peak against 30-31 corrected at lower engine rates). */
void testShifterHoldsTheEngineRatesPeriod()
{
    std::printf ("\nthe shifter phase-locks at every engine rate autotune runs at\n");

    for (const auto engineRate : { 48000.0, 192000.0, 384000.0, 768000.0, 1536000.0 })
    {
        RealtimePitchShifter shifter;
        shifter.prepare (static_cast<int> (std::ceil (engineRate / 45.0)));

        const auto periodHint = static_cast<int> (std::lround (engineRate / 440.0));
        const auto seconds = 0.5;
        const auto frames = static_cast<int> (seconds * engineRate);
        std::vector<float> output (static_cast<std::size_t> (frames), 0.0f);

        for (int n = 0; n < frames; ++n)
        {
            const auto t = static_cast<double> (n) / engineRate;
            output[static_cast<std::size_t> (n)] = shifter.process (
                static_cast<float> (0.4 * std::sin (kTwoPi * 440.0 * t)), 1.0f, periodHint);
        }

        const auto cents = meanCents (output, 440.0, engineRate, 0.1, 0.45);
        const auto hintFits = periodHint <= shifter.maxPeriod;

        check (hintFits && std::abs (cents) < 5.0,
               "engine " + std::to_string (static_cast<int> (engineRate)) + " Hz: a 440 Hz period is "
                   + std::to_string (periodHint) + " frames and comes out "
                   + std::to_string (cents) + " cents off");
    }
}

/** A factor change selects another oversampling slot, whose alignment ring is
    empty. Copied from the old slot it must hand the corrector the history it
    owed - the same 32 ms of audio at the new engine rate - instead of the window
    of zeros that muted the stage for 33-37 ms at every switch. */
void testAutoTuneDelaySurvivesAFactorSwitch()
{
    std::printf ("\nthe alignment delay is carried across an oversampling switch\n");

    AutoTuneInputDelay at48k;
    at48k.prepare (48000.0, 1, AutoTuneInputDelay::detectorDelaySeconds (12000.0f));

    AutoTuneInputDelay at192k;
    at192k.prepare (192000.0, 1, AutoTuneInputDelay::detectorDelaySeconds (12000.0f));

    check (at48k.frames() == 2048 && at192k.frames() == 8192,
           "the rings are " + std::to_string (at48k.frames()) + " and "
               + std::to_string (at192k.frames()) + " frames (42.7 ms at each rate)");

    //  Fill the 48 kHz ring with a 440 Hz tone whose last sample is `now` = 0.
    const auto toneAt = [] (double t) { return static_cast<float> (0.4 * std::sin (kTwoPi * 440.0 * t)); };

    for (int n = -2 * at48k.frames(); n <= 0; ++n)
        at48k.process (0, toneAt (static_cast<double> (n) / 48000.0));

    at192k.primeFrom (at48k, 1);

    //  Now run the new ring at 192 kHz, the same tone continuing, and compare the
    //  output with the delay it promises: sample n of the output is the tone at
    //  (n - frames) / rate.
    std::vector<float> output (static_cast<std::size_t> (at192k.frames()), 0.0f);
    double errorSquares = 0.0;
    int silent = 0, longestSilence = 0;

    for (int n = 0; n < at192k.frames(); ++n)
    {
        const auto input = toneAt (static_cast<double> (n) / 192000.0);
        const auto out = at192k.process (0, input);
        output[static_cast<std::size_t> (n)] = out;

        const auto expected = toneAt (static_cast<double> (n - at192k.frames()) / 192000.0);
        errorSquares += static_cast<double> (out - expected) * (out - expected);

        silent = std::abs (out) < 1.0e-4f ? silent + 1 : 0;
        longestSilence = std::max (longestSilence, silent);
    }

    const auto rmsError = std::sqrt (errorSquares / static_cast<double> (output.size()));
    const auto cents = meanCents (output, 440.0, 192000.0, 0.0, 0.03);

    check (longestSilence < 64,
           "the primed ring hands back audio from its first frame (longest silent run "
               + std::to_string (longestSilence) + " frames)");
    check (rmsError < 0.01,
           "the resampled history matches the tone delayed by " + std::to_string (at192k.frames())
               + " frames (RMS error " + std::to_string (rmsError) + ")");
    check (std::abs (cents) < 2.0, "the primed audio is still 440 Hz ("
                                       + std::to_string (cents) + " cents)");
}

void testTrackerRobustnessUpgrades()
{
    std::printf ("\ndominant 2nd harmonic, aliasing highs, DC offset, and octave continuity\n");

    // 1. Dominant 2nd harmonic (1.4x 220 Hz + 0.7x 330 Hz over 110 Hz fundamental)
    {
        PitchTracker tracker;
        tracker.prepare (48000.0);
        for (int n = 0; n < 72000; ++n)
        {
            const double t = static_cast<double> (n) / 48000.0;
            const double s = 0.25 * std::sin (kTwoPi * 110.0 * t)
                             + 0.35 * std::sin (kTwoPi * 220.0 * t)
                             + 0.175 * std::sin (kTwoPi * 330.0 * t);
            tracker.push (static_cast<float> (s));
        }
        const double err = std::abs (cents (tracker.frequency(), 110.0));
        check (err < 10.0 && tracker.confidence() > 0.8f,
               "110 Hz with 1.4x 2nd & 0.7x 3rd harmonic reads "
                   + std::to_string (tracker.frequency()) + " Hz ("
                   + std::to_string (err) + " cents off, conf "
                   + std::to_string (tracker.confidence()) + ")");
    }

    // 2. High-frequency aliasing rejection (220 Hz + 8500 Hz + 11000 Hz)
    {
        PitchTracker tracker;
        tracker.prepare (48000.0);
        for (int n = 0; n < 72000; ++n)
        {
            const double t = static_cast<double> (n) / 48000.0;
            const double s = 0.4 * std::sin (kTwoPi * 220.0 * t)
                             + 0.3 * std::sin (kTwoPi * 8500.0 * t)
                             + 0.3 * std::sin (kTwoPi * 11000.0 * t);
            tracker.push (static_cast<float> (s));
        }
        const double err = std::abs (cents (tracker.frequency(), 220.0));
        check (err < 8.0 && tracker.isVoiced(),
               "220 Hz with 8.5k/11k Hz aliasing tones reads "
                   + std::to_string (tracker.frequency()) + " Hz ("
                   + std::to_string (err) + " cents off, conf "
                   + std::to_string (tracker.confidence()) + ")");
    }

    // 3. DC offset immunity (+0.35 DC on 220 Hz sine)
    {
        PitchTracker tracker;
        tracker.prepare (48000.0);
        for (int n = 0; n < 72000; ++n)
        {
            const double t = static_cast<double> (n) / 48000.0;
            const double s = 0.35 + 0.35 * std::sin (kTwoPi * 220.0 * t);
            tracker.push (static_cast<float> (s));
        }
        const double err = std::abs (cents (tracker.frequency(), 220.0));
        check (err < 3.0 && tracker.isVoiced(),
               "220 Hz with +0.35 DC offset reads "
                   + std::to_string (tracker.frequency()) + " Hz ("
                   + std::to_string (err) + " cents off, conf "
                   + std::to_string (tracker.confidence()) + ")");
    }

    // 4. Octave-guard continuity: single 21 ms glitch holds 220 Hz, sustained 150 ms leap lands on 440 Hz
    {
        PitchTracker tracker;
        tracker.prepare (48000.0);
        double phase = 0.0;
        const auto pushTone = [&] (int frames, double fundAmp, double harmAmp)
        {
            for (int i = 0; i < frames; ++i)
            {
                phase += kTwoPi * 220.0 / 48000.0;
                const double s = fundAmp * std::sin (phase) + harmAmp * std::sin (2.0 * phase);
                tracker.push (static_cast<float> (s));
            }
        };
        pushTone (12000, 0.5, 0.0); // steady 220 Hz (250 ms)
        pushTone (1024, 0.0, 0.5);  // single-refresh 440 Hz glitch (~21.3 ms)
        const double afterGlitchHz = tracker.frequency();
        check (std::abs (cents (afterGlitchHz, 220.0)) < 25.0,
               "single-refresh octave glitch holds 220 Hz (read "
                   + std::to_string (afterGlitchHz) + " Hz)");

        pushTone (7200, 0.0, 0.5);  // sustained 150 ms leap to 440 Hz
        const double afterLeapHz = tracker.frequency();
        check (std::abs (cents (afterLeapHz, 440.0)) < 15.0,
               "sustained 150 ms leap lands on 440 Hz (read "
                   + std::to_string (afterLeapHz) + " Hz)");
    }
}

} // namespace

int main()
{
    std::printf ("pitch stage harness (autotune detector and shifter)\n");

    testTrackerFollowsNotes();
    testTrackerIsRateIndependent();
    testTrackerResolvesTheTopOfItsRange();
    testTrackerHoldsTheOctave();
    testTrackerRobustnessUpgrades();
    testTrackerRejectsNoise();
    testTrackerFollowsThroughNoise();
    testShifterMovesThePitch();
    testSpliceResidueIsBounded();
    testUnityIsTransparent();
    testShifterKeepsItsFooting();
    testCorrectionDeadZone();
    testCorrectorUsesBlockAlignedRatio();
    testCorrectorShape();
    testCorrectorMovesThePitch();
    testCorrectorKeepsTheDuration();
#if J37_HAS_SIGNALSMITH
    testCorrectorFormantCompensation();
#endif
#if defined (J37_HAS_DYWA)
    testYinVsDywa();
#endif
    testAutoTuneInputDelayIsExact();
    testAlignmentDelayMatchesTheDetectorsLag();
    testAutoTuneDelaySurvivesAFactorSwitch();
    testShifterHoldsTheEngineRatesPeriod();
    testAutoTuneDoesNotAmplifyVibrato();
    printDiagnostics();

    std::printf ("\n%s (%d failure%s)\n", gFailures == 0 ? "PITCH CHECK PASSED" : "FAILURES PRESENT",
                 gFailures, gFailures == 1 ? "" : "s");
    return gFailures == 0 ? 0 : 1;
}
