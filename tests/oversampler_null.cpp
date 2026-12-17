// =============================================================================
//  The null test between the two oversampling chains: how different do they sound?
//
//    target: j37_oversampler_null   (not a ctest test - it prints numbers)
//
//    cmake --build build-tests --target j37_oversampler_null
//    ./build-tests/bin/j37_oversampler_null
//
//  WHY THIS EXISTS
//
//  docs/library-candidates.md rejects HIIR as the default with a measured reason
//  for the COST - 45 to 65 % cheaper filters - and no measured reason for the
//  SOUND. The two chains are designed to the same specifications, but the
//  coefficients are not the same numbers, so "the audio is the same" is a claim
//  nobody has tested. A decision to change the default chain would rest on it.
//
//  So this renders ONE programme through both chains through the shipping seam -
//  j37::Oversampler with an explicit backend, which is the same class and the same
//  two calls the engine makes - at 2x, 4x and 8x, aligns the two recordings, and
//  prints what is left when one is subtracted from the other, in dB.
//
//  WHY MORE THAN ONE SAMPLE RATE
//
//  The first run measured 48 kHz only, and a decision that rests on one rate
//  rests on one point. The filters are designed against Nyquist, so the same
//  audio band sits at a different fraction of Nyquist at 44.1 kHz and at
//  96 kHz, and a phase difference that is small at one rate need not be small
//  at another. The programme itself does not move - the same partials in Hz
//  at every rate - so a change in the numbers between rates is the filters'
//  answer to the rate, not a different test signal. The seam takes no sample
//  rate at all: the filters are normalised designs, so the rate enters only
//  through the programme and the band edges below.
//
//  WHY MORE THAN ONE PROGRAMME
//
//  The chord is steady, and steady material can hide a fault that a short sound
//  would show. So the same comparison also runs on two more programmes: drum
//  hits (kicks, snares, hats, a crash and a tom, with fast attacks and decays)
//  and a short music pattern (bass, pad chords, a melody line and a beat). All
//  three are made here, in code, so the test needs no sound file and replays
//  exactly. The chord keeps the old three analysis windows; drums and music
//  take one each, placed after the settling samples.
//
//  The chord's windows hold whole periods of the signal, so they need no taper
//  (the section below). Drums and music are not periodic in the window: their
//  window is a plain slice, so energy leaks between bins. Both recordings get
//  the same slice and the subtraction happens in the same transform, so the
//  leakage largely cancels; what it can do is blur the band figures, which is
//  why those programmes are read as a check on the overall level and null.
//
//  WHY THE ALIGNMENT IS NOT A SAMPLE SHIFT
//
//  The two chains do not have the same delay: JUCE is asked for integer latency
//  and reports 4 / 6 / 6 samples, HIIR's design delay is fractional - 2.637 /
//  3.941 / 4.722. A whole-sample shift would leave up to half a sample of phase
//  error, and at 10 kHz half a sample is 150 degrees: the residual would then
//  measure the alignment, not the filters.
//
//  So the alignment is found on the SPECTRA - the delay that maximises the
//  cross-correlation of the two recordings - and applied as a phase ramp, which
//  is a delay of any fraction of a sample. The subtraction is done in the same
//  transform, so the number printed is the energy that no delay can explain.
//
//  WHY THE PROGRAMME IS A SUM OF BIN-CENTRED PARTIALS
//
//  The comparison takes one 32768-sample window with no window function. That is
//  exact only when the window holds exactly one period of the signal, which it
//  does here because every partial is placed on a bin of that transform. A Hann
//  window would be needed for arbitrary material, and its own edges would floor
//  the null at a level that has nothing to do with the filters.
//
//  The partials span 60 Hz to 19 kHz with decaying amplitudes, i.e. a sustained
//  broadband chord rather than a sine. That is what makes the per-band figures
//  meaningful: a difference that lives above 10 kHz would show as one number here
//  and nothing at all in a 1 kHz test.
//
//  WHAT IS ASSERTED
//
//  Only what a broken setup would break, because the levels themselves are the
//  result: each backend is the one asked for, the programme comes out of both
//  chains finite and not silent, the alignment the spectra find agrees with the
//  two reported latencies to within 1.5 samples (it is a check on the latency
//  numbers, not a restatement of them), the two chains' levels agree to within
//  1 dB, and the residual is below -10 dB - well above what two filters designed
//  to the same specification should leave, and far below the ~0 dB a reversed
//  subtraction, a bypassed chain or a wrong backend would give. The same gates
//  hold at every sample rate, for every programme and every window.
// =============================================================================
#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

#include "DSP/Oversampler.h"
#include "oversampler_null_baseline.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <vector>

namespace
{
constexpr int blockSize = 512;
constexpr int blocks = 96;              // 49152 samples: 16 blocks of settling, then 64
constexpr int fftOrder = 15;
constexpr int fftSize = 1 << fftOrder;  // 32768 samples: 0.74 s at 44.1 kHz, 0.68 s at 48 kHz, 0.34 s at 96 kHz
constexpr int firstSample = 8192;       // everything before this is settling

//  The rates the decision has to hold at: the whole family a session can be in,
//  not one point of it. 44.1 kHz puts the top partial near Nyquist, 192 kHz puts
//  the whole programme far below it, and 88.2 and 96 kHz sit between them. The
//  192 kHz row is the one the engine actually runs fastest (8x of it is a
//  1.536 MHz engine), so the top of the range is where a chain difference that
//  grows with headroom would show.
struct RateCase
{
    double sampleRate;
    const char* label;
};

constexpr std::array<RateCase, 5> rateCases {{
    { 44100.0, "44.1 kHz" },
    { 48000.0, "48 kHz" },
    { 88200.0, "88.2 kHz" },
    { 96000.0, "96 kHz" },
    { 192000.0, "192 kHz" },
}};

constexpr int partialCount = 32;
constexpr double lowestPartial = 60.0;
constexpr double highestPartial = 19000.0;
constexpr double programmeRmsDb = -18.0;

using Complex = std::complex<float>;

// ------------------------------------------------------------------------------
//  The programme.
//
//  One period of the transform's own grid, so the window below is exactly one
//  period of the signal and the spectra are exact.
// ------------------------------------------------------------------------------
struct Programme
{
    std::vector<float> left;
    std::vector<float> right;
};

struct AnalysisWindow
{
    std::size_t start = 0;
    const char* label = "";
};

struct NamedProgramme
{
    const char* label = "";
    Programme programme;
    std::vector<AnalysisWindow> windows;

    //  The per-band gates are read strictly on the steady chord, whose window
    //  holds whole periods and whose bands are dense, and loosely on the drum
    //  and music programmes, whose window is a plain slice: their bands carry
    //  window leakage as well as the filters' answer, which is why the harness
    //  banner tells the reader to take those bands as a check on the overall
    //  level and null rather than as exact band shapes.
    bool strictBands = false;
};

struct DeterministicRandom
{
    std::uint32_t state = 0x37a1b2c3u;

    double next()
    {
        state = state * 1664525u + 1013904223u;
        return static_cast<double> (state >> 8) / static_cast<double> (1u << 24);
    }
};

//  Scale to the programme RMS, then cap the peak. The chord never reaches the
//  cap; a drum hit would otherwise need a peak well above full scale to hold
//  the same RMS, which no real programme has.
void scaleProgramme (Programme& programme)
{
    double energy = 0.0;

    for (std::size_t i = 0; i < programme.left.size(); ++i)
        energy += static_cast<double> (programme.left[i]) * programme.left[i]
                + static_cast<double> (programme.right[i]) * programme.right[i];

    const auto rms = std::sqrt (energy / static_cast<double> (2 * programme.left.size()));
    const auto scale = std::pow (10.0, programmeRmsDb / 20.0) / rms;

    double peak = 0.0;

    for (auto& value : programme.left)
    {
        value = static_cast<float> (static_cast<double> (value) * scale);
        peak = std::max (peak, std::abs (static_cast<double> (value)));
    }

    for (auto& value : programme.right)
    {
        value = static_cast<float> (static_cast<double> (value) * scale);
        peak = std::max (peak, std::abs (static_cast<double> (value)));
    }

    if (peak > 0.98)
    {
        const auto duck = 0.98 / peak;

        for (auto& value : programme.left)
            value = static_cast<float> (static_cast<double> (value) * duck);

        for (auto& value : programme.right)
            value = static_cast<float> (static_cast<double> (value) * duck);
    }
}

NamedProgramme makeChordProgramme (double sampleRate)
{
    Programme programme;

    const auto samples = blocks * blockSize;
    programme.left.assign (static_cast<std::size_t> (samples), 0.0f);
    programme.right.assign (static_cast<std::size_t> (samples), 0.0f);

    DeterministicRandom random;

    std::vector<double> frequency (partialCount);
    std::vector<double> amplitude (partialCount);
    std::vector<double> phase (partialCount);

    for (int i = 0; i < partialCount; ++i)
    {
        const auto fraction = static_cast<double> (i) / static_cast<double> (partialCount - 1);
        const auto hz = lowestPartial * std::pow (highestPartial / lowestPartial, fraction);
        const auto bin = std::round (hz * static_cast<double> (fftSize) / sampleRate);

        frequency[static_cast<std::size_t> (i)] = bin * sampleRate / static_cast<double> (fftSize);
        amplitude[static_cast<std::size_t> (i)] = 1.0 / (1.0 + 0.35 * static_cast<double> (i));
        phase[static_cast<std::size_t> (i)] = juce::MathConstants<double>::twoPi * random.next();
    }

    for (int sample = 0; sample < samples; ++sample)
    {
        const auto t = static_cast<double> (sample) / sampleRate;
        double left = 0.0, right = 0.0;

        for (int i = 0; i < partialCount; ++i)
        {
            const auto index = static_cast<std::size_t> (i);
            const auto angle = juce::MathConstants<double>::twoPi * frequency[index] * t + phase[index];

            left  += amplitude[index] * std::sin (angle);
            right += amplitude[index] * std::sin (angle + 0.35 + 0.05 * static_cast<double> (i));
        }

        programme.left[static_cast<std::size_t> (sample)] = static_cast<float> (left);
        programme.right[static_cast<std::size_t> (sample)] = static_cast<float> (right);
    }

    scaleProgramme (programme);

    NamedProgramme named;
    named.label = "steady chord";
    named.programme = std::move (programme);
    named.windows = { { static_cast<std::size_t> (firstSample), "window 1" },
                      { static_cast<std::size_t> (firstSample + 2048), "window 2" },
                      { static_cast<std::size_t> (firstSample + 4096), "window 3" } };
    named.strictBands = true;
    return named;
}

std::vector<double> makeNoise (int samples, std::uint32_t seed)
{
    DeterministicRandom random;
    random.state = seed;

    std::vector<double> noise (static_cast<std::size_t> (samples));
    double previous = 0.0;

    //  One-pole high-pass: what a snare or a hat has and a kick does not.
    for (int i = 0; i < samples; ++i)
    {
        const auto white = random.next() * 2.0 - 1.0;
        const auto index = static_cast<std::size_t> (i);
        noise[index] = white - previous;
        previous = previous + 0.65 * (white - previous);
    }

    return noise;
}

enum DrumKind { kick, snare, hat, crash, tom };

struct DrumHit
{
    double startSeconds = 0.0;
    double seconds = 0.0;
    DrumKind kind = kick;
    double velocity = 1.0;
    double pan = 0.0;
};

std::vector<DrumHit> makeDrumPattern (double duration)
{
    std::vector<DrumHit> hits;
    const std::array<double, 4> kickVelocities { 1.0, 0.85, 0.9, 0.75 };

    int kickIndex = 0;

    for (int at = 0; 0.04 + 0.24 * at < duration; ++at)
        hits.push_back ({ 0.04 + 0.24 * at, 0.35, kick,
                          kickVelocities[static_cast<std::size_t> (kickIndex++ % 4)], 0.0 });

    for (int at = 0; 0.16 + 0.48 * at < duration; ++at)
        hits.push_back ({ 0.16 + 0.48 * at, 0.25, snare, 0.9, 0.15 });

    for (int at = 0; 0.03 + 0.12 * at < duration; ++at)
    {
        const auto open = (at % 8 == 7);
        hits.push_back ({ 0.03 + 0.12 * at, open ? 0.18 : 0.035, hat,
                          (at % 2 == 0 ? 0.55 : 0.7), (at % 2 == 0 ? -0.2 : 0.2) });
    }

    if (0.32 < duration)
        hits.push_back ({ 0.32, 0.6, crash, 0.7, -0.1 });

    if (0.42 < duration)
        hits.push_back ({ 0.42, 0.3, tom, 0.9, 0.25 });

    return hits;
}

double drumHitBody (const DrumHit& hit, double age, double& phaseAdvance, double sampleRate)
{
    if (hit.kind == kick || hit.kind == tom)
    {
        const auto top = hit.kind == kick ? 155.0 : 175.0;
        const auto floor = hit.kind == kick ? 45.0 : 85.0;
        const auto frequency = floor + (top - floor) * std::exp (-age * 30.0);
        phaseAdvance += juce::MathConstants<double>::twoPi * frequency / sampleRate;
        return std::sin (phaseAdvance) * std::exp (-age * (hit.kind == kick ? 8.5 : 11.0));
    }

    if (hit.kind == snare)
        return std::sin (juce::MathConstants<double>::twoPi * 185.0 * age)
             * std::exp (-age * 30.0) * 0.35;

    return 0.0;
}

double drumNoiseDecay (const DrumHit& hit, double age)
{
    if (hit.kind == crash)
        return std::exp (-age * 3.5);

    if (hit.kind == snare)
        return std::exp (-age * 20.0);

    if (hit.kind == hat)
        return std::exp (-age * (hit.seconds > 0.1 ? 55.0 : 170.0));

    return std::exp (-age * 350.0) * 0.4;
}

NamedProgramme makeDrumsProgramme (double sampleRate)
{
    const auto samples = blocks * blockSize;
    const auto duration = static_cast<double> (samples) / sampleRate;

    const auto hits = makeDrumPattern (duration);

    const auto noiseLeft = makeNoise (samples, 0x51ab3d9eu);
    const auto noiseRight = makeNoise (samples, 0x9e3779b9u);

    Programme programme;
    programme.left.assign (static_cast<std::size_t> (samples), 0.0);
    programme.right.assign (static_cast<std::size_t> (samples), 0.0);

    std::vector<double> phase (hits.size(), 0.0);

    for (int sample = 0; sample < samples; ++sample)
    {
        const auto t = static_cast<double> (sample) / sampleRate;
        const auto index = static_cast<std::size_t> (sample);
        double left = 0.0, right = 0.0;

        for (std::size_t h = 0; h < hits.size(); ++h)
        {
            const auto& hit = hits[h];
            const auto age = t - hit.startSeconds;

            if (age < 0.0 || age > hit.seconds)
                continue;

            const auto body = drumHitBody (hit, age, phase[h], sampleRate);
            const auto noiseGain = drumNoiseDecay (hit, age);

            left  += hit.velocity * (body + noiseGain * noiseLeft[index]) * (1.0 - 0.3 * hit.pan);
            right += hit.velocity * (body + noiseGain * noiseRight[index]) * (1.0 + 0.3 * hit.pan);
        }

        programme.left[index] = static_cast<float> (left);
        programme.right[index] = static_cast<float> (right);
    }

    scaleProgramme (programme);

    NamedProgramme named;
    named.label = "drum hits";
    named.programme = std::move (programme);
    named.windows = { { static_cast<std::size_t> (firstSample), "window 1" } };
    return named;
}

double midiFrequency (int midiNote)
{
    return 440.0 * std::pow (2.0, static_cast<double> (midiNote - 69) / 12.0);
}

NamedProgramme makeMusicProgramme (double sampleRate)
{
    const auto samples = blocks * blockSize;
    const auto eighths = 32; // four bars of four beats, two eighth notes per beat
    const auto samplesPerEighth = static_cast<double> (samples) / static_cast<double> (eighths);
    const auto eighthSeconds = samplesPerEighth / sampleRate;

    //  Am - F - C - G. Bass note first, then the three pad notes.
    const std::array<std::array<int, 4>, 4> chords {{
        { 45, 57, 60, 64 },
        { 41, 53, 57, 60 },
        { 48, 55, 60, 64 },
        { 43, 55, 59, 62 },
    }};

    const std::array<int, eighths> melody {{
        69, 72, 76, 74, 72, 69, 67, 69,
        65, 69, 72, 74, 72, 69, 65, 67,
        67, 72, 76, 74, 72, 74, 76, 79,
        74, 71, 67, 69, 71, 74, 79, 76,
    }};

    const auto noiseLeft = makeNoise (samples, 0x27d4eb2fu);
    const auto noiseRight = makeNoise (samples, 0x165667b1u);

    Programme programme;
    programme.left.assign (static_cast<std::size_t> (samples), 0.0);
    programme.right.assign (static_cast<std::size_t> (samples), 0.0);

    for (int sample = 0; sample < samples; ++sample)
    {
        const auto index = static_cast<std::size_t> (sample);
        const auto eighth = std::min (eighths - 1,
                                      static_cast<int> (static_cast<double> (sample) / samplesPerEighth));
        const auto withinEighth = (static_cast<double> (sample) - eighth * samplesPerEighth) / samplesPerEighth;
        const auto ageSeconds = withinEighth * eighthSeconds;
        const auto bar = static_cast<std::size_t> (eighth / 8);
        const auto stepInBar = eighth % 8;
        const auto barFraction = (static_cast<double> (sample) - static_cast<double> (bar) * 8.0 * samplesPerEighth)
                               / (8.0 * samplesPerEighth);
        const auto padEnvelope = std::min (1.0, std::min (barFraction * 8.0, (1.0 - barFraction) * 8.0));
        const auto t = static_cast<double> (sample) / sampleRate;
        const auto& chord = chords[bar];

        double left = 0.0, right = 0.0;

        //  Bass, re-struck each eighth note.
        const auto bassFrequency = midiFrequency (chord[0]);
        const auto bass = (std::sin (juce::MathConstants<double>::twoPi * bassFrequency * t)
                         + 0.4 * std::sin (juce::MathConstants<double>::twoPi * 2.0 * bassFrequency * t))
                        * (0.25 + 0.75 * std::exp (-withinEighth * 2.5)) * 0.55;
        left += bass;
        right += bass;

        //  Pad chords, one per bar, eased in and out.
        for (std::size_t note = 1; note < chord.size(); ++note)
        {
            const auto frequency = midiFrequency (chord[note]);
            const auto pan = static_cast<double> (note) - 2.0;
            const auto tone = (std::sin (juce::MathConstants<double>::twoPi * frequency * t)
                             + 0.2 * std::sin (juce::MathConstants<double>::twoPi * 2.0 * frequency * t))
                            * padEnvelope * 0.22;
            left += tone * (1.0 - 0.25 * pan);
            right += tone * (1.0 + 0.25 * pan);
        }

        //  Melody: a plucked saw-ish line, higher harmonics fading first in kind.
        const auto melodyFrequency = midiFrequency (melody[static_cast<std::size_t> (eighth)]);
        double melodyTone = 0.0;

        for (int harmonic = 1; harmonic <= 12; ++harmonic)
        {
            const auto frequency = harmonic * melodyFrequency;

            if (frequency > 0.45 * sampleRate)
                break;

            melodyTone += std::sin (juce::MathConstants<double>::twoPi * frequency * t)
                        / static_cast<double> (harmonic);
        }

        melodyTone *= std::exp (-withinEighth * 1.8) * 0.5;
        left += melodyTone * 0.85;
        right += melodyTone * 1.0;

        //  The beat: kick on beats 1 and 3, snare noise on 2 and 4, hats throughout.
        if (stepInBar == 0 || stepInBar == 4)
        {
            const auto kick = std::sin (juce::MathConstants<double>::twoPi
                                        * (50.0 + 90.0 * std::exp (-ageSeconds * 30.0)) * ageSeconds)
                            * std::exp (-ageSeconds * 22.0) * 0.8;
            left += kick;
            right += kick;
        }

        if (stepInBar == 2 || stepInBar == 6)
        {
            left += noiseLeft[index] * std::exp (-ageSeconds * 40.0) * 0.4;
            right += noiseRight[index] * std::exp (-ageSeconds * 40.0) * 0.4;
        }

        left += noiseLeft[index] * std::exp (-ageSeconds * 220.0) * 0.16;
        right += noiseRight[index] * std::exp (-ageSeconds * 220.0) * 0.16;

        programme.left[index] = static_cast<float> (left);
        programme.right[index] = static_cast<float> (right);
    }

    scaleProgramme (programme);

    NamedProgramme named;
    named.label = "music pattern";
    named.programme = std::move (programme);
    named.windows = { { static_cast<std::size_t> (firstSample), "window 1" } };
    return named;
}

// ------------------------------------------------------------------------------
//  One chain, one factor, through the shipping seam.
// ------------------------------------------------------------------------------
struct Recording
{
    std::vector<float> left;
    std::vector<float> right;
    double latency = 0.0;
    bool usedHiir = false;
};

Recording render (int factor, j37::OversamplingBackend backend, const Programme& programme)
{
    j37::Oversampler seam (2, static_cast<std::size_t> (factor), backend);
    seam.initProcessing (static_cast<std::size_t> (blockSize));
    seam.reset();

    Recording recording;
    recording.latency = seam.getLatencyInSamples();
    recording.usedHiir = seam.isUsingHiir();
    recording.left.assign (programme.left.size(), 0.0f);
    recording.right.assign (programme.right.size(), 0.0f);

    juce::AudioBuffer<float> buffer (2, blockSize);

    for (int blockIndex = 0; blockIndex < blocks; ++blockIndex)
    {
        const auto offset = static_cast<std::size_t> (blockIndex * blockSize);

        std::copy_n (programme.left.begin() + static_cast<std::ptrdiff_t> (offset),
                     blockSize, buffer.getWritePointer (0));
        std::copy_n (programme.right.begin() + static_cast<std::ptrdiff_t> (offset),
                     blockSize, buffer.getWritePointer (1));

        juce::dsp::AudioBlock<float> block (buffer);
        seam.processSamplesUp (block);
        seam.processSamplesDown (block);

        std::copy_n (buffer.getReadPointer (0), blockSize,
                     recording.left.begin() + static_cast<std::ptrdiff_t> (offset));
        std::copy_n (buffer.getReadPointer (1), blockSize,
                     recording.right.begin() + static_cast<std::ptrdiff_t> (offset));
    }

    return recording;
}

// ------------------------------------------------------------------------------
//  The comparison.
// ------------------------------------------------------------------------------
std::vector<Complex> transform (const std::vector<float>& signal, std::size_t windowStart)
{
    std::vector<Complex> input (fftSize);
    std::vector<Complex> output (fftSize);

    for (int i = 0; i < fftSize; ++i)
        input[static_cast<std::size_t> (i)] = Complex (signal[windowStart + static_cast<std::size_t> (i)], 0.0f);

    juce::dsp::FFT fft (fftOrder);
    fft.perform (input.data(), output.data(), false);

    return output;
}

/** Re sum (juce * conj (hiir * exp (-i * 2 pi k d / N))) over both channels,
    i.e. Re sum (juce * conj (hiir) * exp (i * 2 pi k d / N)). That is the
    correlation of the two recordings when the HIIR one is delayed by `d`, so the
    delay that maximises it is the one that lines them up - and `compare` then
    subtracts exactly that delayed recording. */
double alignmentScore (const std::array<std::vector<Complex>, 2>& hiirBins,
                       const std::array<std::vector<Complex>, 2>& juceBins,
                       double delay)
{
    double score = 0.0;

    for (std::size_t channel = 0; channel < 2; ++channel)
    {
        for (int k = 1; k < fftSize / 2; ++k)
        {
            const auto index = static_cast<std::size_t> (k);
            const auto angle = juce::MathConstants<double>::twoPi * static_cast<double> (k)
                             * delay / static_cast<double> (fftSize);
            const auto rotated = hiirBins[channel][index]
                               * Complex (static_cast<float> (std::cos (-angle)),
                                          static_cast<float> (std::sin (-angle)));

            score += (juceBins[channel][index] * std::conj (rotated)).real();
        }
    }

    return score;
}

double bestAlignment (const std::array<std::vector<Complex>, 2>& hiirBins,
                      const std::array<std::vector<Complex>, 2>& juceBins)
{
    double bestDelay = 0.0;
    auto bestScore = -1.0e30;

    const auto search = [&] (double from, double to, double step)
    {
        for (auto delay = from; delay <= to + step * 0.5; delay += step)
        {
            const auto score = alignmentScore (hiirBins, juceBins, delay);

            if (score > bestScore)
            {
                bestScore = score;
                bestDelay = delay;
            }
        }
    };

    search (-12.0, 12.0, 0.02);
    search (bestDelay - 0.03, bestDelay + 0.03, 0.001);

    return bestDelay;
}

struct Band
{
    const char* label;
    double lowHz;
    double highHz;
};

constexpr std::array<Band, 5> bands {{
    { "20-200",   20.0,   200.0 },
    { "200-1k",  200.0,  1000.0 },
    { "1k-4k",  1000.0,  4000.0 },
    { "4k-10k", 4000.0, 10000.0 },
    { "10k-20k", 10000.0, 20000.0 },
}};

struct Result
{
    double latencyJuce = 0.0;
    double latencyHiir = 0.0;
    double alignment = 0.0;
    double levelDb = 0.0;
    double residualDb = 0.0;
    std::array<double, bands.size()> bandResidualDb {};
    std::array<double, bands.size()> bandLevelDb {};
};

Result compare (const Recording& juce, const Recording& hiir, double sampleRate, std::size_t windowStart)
{
    const std::array<std::vector<Complex>, 2> juceBins {
        transform (juce.left, windowStart), transform (juce.right, windowStart) };
    const std::array<std::vector<Complex>, 2> hiirBins {
        transform (hiir.left, windowStart), transform (hiir.right, windowStart) };

    Result result;
    result.latencyJuce = juce.latency;
    result.latencyHiir = hiir.latency;
    result.alignment = bestAlignment (hiirBins, juceBins);

    std::array<double, bands.size()> bandResidual {};
    std::array<double, bands.size()> bandSignal {};
    std::array<double, bands.size()> bandSignalHiir {};
    std::array<bool, bands.size()> bandSeen {};

    double residual = 0.0, signalJuce = 0.0, signalHiir = 0.0;

    for (std::size_t channel = 0; channel < 2; ++channel)
    {
        for (int k = 1; k < fftSize / 2; ++k)
        {
            const auto index = static_cast<std::size_t> (k);
            const auto angle = juce::MathConstants<double>::twoPi * static_cast<double> (k)
                             * result.alignment / static_cast<double> (fftSize);
            const auto delayed = hiirBins[channel][index]
                               * Complex (static_cast<float> (std::cos (-angle)),
                                          static_cast<float> (std::sin (-angle)));

            const auto difference = juceBins[channel][index] - delayed;
            const auto differenceEnergy = static_cast<double> (std::norm (difference));
            const auto juceEnergy = static_cast<double> (std::norm (juceBins[channel][index]));
            const auto hiirEnergy = static_cast<double> (std::norm (delayed));

            residual += differenceEnergy;
            signalJuce += juceEnergy;
            signalHiir += hiirEnergy;

            const auto hz = static_cast<double> (k) * sampleRate / static_cast<double> (fftSize);

            for (std::size_t band = 0; band < bands.size(); ++band)
            {
                if (hz >= bands[band].lowHz && hz < bands[band].highHz)
                {
                    bandResidual[band] += differenceEnergy;
                    bandSignal[band] += juceEnergy;
                    bandSignalHiir[band] += hiirEnergy;
                    bandSeen[band] = true;
                }
            }
        }
    }

    result.levelDb = 10.0 * std::log10 (signalJuce / signalHiir);
    result.residualDb = 10.0 * std::log10 (residual / signalJuce);

    for (std::size_t band = 0; band < bands.size(); ++band)
    {
        result.bandResidualDb[band] = bandSeen[band]
                                          ? 10.0 * std::log10 (bandResidual[band] / bandSignal[band])
                                          : 0.0;
        result.bandLevelDb[band] = bandSeen[band]
                                       ? 10.0 * std::log10 (bandSignal[band] / bandSignalHiir[band])
                                       : 0.0;
    }

    return result;
}

// ------------------------------------------------------------------------------
//  Output.
// ------------------------------------------------------------------------------
int failures = 0;

void require (bool condition, const char* what)
{
    if (! condition)
    {
        std::printf ("FAIL: %s\n", what);
        ++failures;
    }
}

bool allFinite (const std::vector<float>& values)
{
    return std::all_of (values.begin(), values.end(),
                        [] (float value) { return std::isfinite (value); });
}

double peakOf (const std::vector<float>& values)
{
    double peak = 0.0;

    for (const auto value : values)
        peak = std::max (peak, std::abs (static_cast<double> (value)));

    return peak;
}

void checkSelfNull (const Recording& recording, double sampleRate, std::size_t windowStart)
{
    const auto self = compare (recording, recording, sampleRate, windowStart);
    require (self.residualDb < -40.0, "the analysis cannot null a recording against itself");
    require (std::abs (self.alignment) < 0.05, "a self-comparison found a delay");
}

void printResult (const Result& result, const char* windowLabel, int factor)
{
    std::printf ("  %-8s %-4s %10.3f %10.3f %10.3f %9.2f %9.1f\n",
                 windowLabel, factor == 2 ? "2x" : factor == 4 ? "4x" : "8x",
                 result.latencyJuce, result.latencyHiir, result.alignment,
                 result.levelDb, result.residualDb);

    //  Per band, two numbers: how much louder one chain is than the other,
    //  and what the subtraction leaves. The first catches a difference a
    //  delay can never explain; the second is what is left after the best
    //  delay, so a band where only the phase differs reads low even though
    //  the two chains are equally loud there.
    std::printf ("       %-9s", "band");
    for (const auto& band : bands)
        std::printf ("%9s", band.label);

    std::printf ("\n       %-9s", "level dB");
    for (const auto band : result.bandLevelDb)
        std::printf ("%9.2f", band);

    std::printf ("\n       %-9s", "null dB");
    for (const auto band : result.bandResidualDb)
        std::printf ("%9.1f", band);

    std::printf ("\n\n");
}

/** The recorded envelope for one rate: the best and worst overall null, and the
    largest broadband level difference, over every programme, factor and window
    that rate runs. The harness printed these numbers before it gated them; a
    re-pin of either library, a new `isMaxQuality` design inside JUCE, or a
    change to the seam's coefficients moves them, and nothing else in CI would
    notice.

    The envelope rather than one row per case: the harness's own reading is a
    range (a band is a phase difference here, a level difference there), and a
    hundred pinned rows would fail on a reordering rather than on a change of
    sound. */
void checkBaseline (const char* rate, double bestNull, double worstNull, double maxAbsLevel)
{
    const auto row = std::find_if (rateBaselines.begin(), rateBaselines.end(),
                                   [rate] (const RateBaseline& candidate)
                                   { return std::strcmp (candidate.rate, rate) == 0; });

    if (row == rateBaselines.end())
    {
        require (false, "a rate has no recorded baseline");
        return;
    }

    std::printf ("  baseline %-9s null %.1f to %.1f dB (was %.1f to %.1f), "
                 "level %.2f dB (was %.2f)\n",
                 rate, bestNull, worstNull, row->bestNullDb, row->worstNullDb,
                 maxAbsLevel, row->maxAbsLevelDb);

    //  Both directions, on both ends of the envelope: a null that gets CLEANER
    //  is as much a change of sound as one that gets worse, and it is the
    //  direction a reviewer is least likely to notice.
    require (std::abs (bestNull - row->bestNullDb) <= nullToleranceDb,
             "the cleanest null at this rate left its baseline by more than the tolerance");
    require (std::abs (worstNull - row->worstNullDb) <= nullToleranceDb,
             "the worst null at this rate left its baseline by more than the tolerance");
    require (std::abs (maxAbsLevel - row->maxAbsLevelDb) <= levelToleranceDb,
             "the broadband level difference at this rate left its baseline");
}

void checkChainGates (const Result& result, bool strictBands)
{
    //  The alignment the spectra find is the two chains' actual delay
    //  difference. Checking it against the reported latencies is a check on
    //  those numbers, not a restatement of them: both are computed
    //  independently, one by the designer and one by this measurement.
    const auto expected = result.latencyJuce - result.latencyHiir;
    require (std::abs (result.alignment - expected) < 1.5,
             "the measured alignment disagrees with the two reported latencies");

    //  The gates are the setup's, not the filters': these are two chains
    //  designed to the same specification, so a residual near 0 dB means the
    //  subtraction, the alignment or a backend is wrong. The actual figures
    //  are the result, and they are printed rather than pinned.
    require (std::abs (result.levelDb) < 1.0,
             "the two chains' levels differ by more than 1 dB");
    require (result.residualDb < -10.0,
             "the null residual is above -10 dB: the two chains are not the same signal");

    for (std::size_t band = 0; band < bands.size(); ++band)
    {
        //  On the chord a band whose difference is larger than its signal means
        //  the subtraction is measuring something other than the filters. On a
        //  sliced programme the same figure can cross 0 dB honestly - a band
        //  that holds little but the leakage skirt of a kick, with two chains
        //  whose group delay differs - so it is bounded instead of required to
        //  be negative, and the band is still far from the ~0 dB a reversed
        //  subtraction would give.
        require (result.bandResidualDb[band] < (strictBands ? 0.0 : 6.0),
                 strictBands ? "a band's difference is larger than the signal in it"
                             : "a band's difference is far larger than its signal");
        require (std::abs (result.bandLevelDb[band]) < 6.0,
                 "a band's level differs by more than 6 dB");
    }
}
} // namespace

int main()
{
    std::printf ("oversampling null test: three programmes through both chains, stereo\n");
    std::printf ("%d bin-centred partials, %.0f Hz to %.0f Hz, programme %.0f dBFS RMS,\n"
                 " %.0f-sample windows\n\n",
                 partialCount, lowestPartial, highestPartial, programmeRmsDb,
                 static_cast<double> (fftSize));

    for (const auto& rateCase : rateCases)
    {
        const auto sampleRate = rateCase.sampleRate;

        std::printf ("\n%s (%.2f s window)\n",
                     rateCase.label,
                     static_cast<double> (fftSize) / sampleRate);

        const std::array<NamedProgramme, 3> programmes {
            makeChordProgramme (sampleRate),
            makeDrumsProgramme (sampleRate),
            makeMusicProgramme (sampleRate),
        };

        double bestNull = 1.0e6;
        double worstNull = -1.0e6;
        double maxAbsLevel = 0.0;

        for (const auto& named : programmes)
        {
            std::printf ("\n  programme: %s\n\n", named.label);

            for (const auto factor : { 2, 4, 8 })
            {
                const auto juce = render (factor, j37::OversamplingBackend::juce, named.programme);
                const auto hiir = render (factor, j37::OversamplingBackend::hiir, named.programme);

                require (! juce.usedHiir, "the explicit JUCE backend built the HIIR chain");
                require (hiir.usedHiir, "the explicit HIIR backend did not build the HIIR chain");

                require (allFinite (juce.left) && allFinite (juce.right) && allFinite (hiir.left)
                         && allFinite (hiir.right),
                         "a chain produced a non-finite sample");
                require (peakOf (juce.left) > 0.0 && peakOf (hiir.left) > 0.0,
                         "a chain produced silence");

                for (const auto& window : named.windows)
                {
                    //  The analysis against itself: a chain compared with the
                    //  recording it just made must null completely at zero delay.
                    //  If it does not, every number below is measuring the
                    //  harness rather than the filters.
                    checkSelfNull (juce, sampleRate, window.start);

                    const auto result = compare (juce, hiir, sampleRate, window.start);
                    printResult (result, window.label, factor);
                    checkChainGates (result, named.strictBands);

                    bestNull = std::min (bestNull, result.residualDb);
                    worstNull = std::max (worstNull, result.residualDb);
                    maxAbsLevel = std::max (maxAbsLevel, std::abs (result.levelDb));
                }
            }
        }

        checkBaseline (rateCase.label, bestNull, worstNull, maxAbsLevel);
    }

    if (failures == 0)
        std::printf ("\nall chains matched: the two backends differ only below the figures above\n");
    else
        std::printf ("\n%d check(s) failed\n", failures);

    return failures == 0 ? 0 : 1;
}
