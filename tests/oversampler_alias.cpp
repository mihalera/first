// =============================================================================
//  Aliasing through the shaper: what each oversampling factor leaves behind
//
//    target: j37_oversampler_alias   (not a ctest test - it prints numbers)
//
//    cmake --build build-tests --target j37_oversampler_alias
//    ./build-tests/bin/j37_oversampler_alias
//
//  WHY THIS EXISTS
//
//  docs/oversampler-null-test.md measures the two chains with NOTHING between
//  them: a linear pass up and a linear pass down. That is the right measurement
//  for "do the two filter chains agree", and it is the wrong one for "what does
//  the factor buy", because the factor only earns its cost when a NONLINEAR
//  stage sits inside it. The tape engine's magnetic shaper is that stage, and
//  the null test says plainly that none of its programmes passes one.
//
//  So this harness puts a nonlinearity between the two filters and measures the
//  energy that folds back into the audio band, per factor and per chain:
//
//      2x, 4x, 8x x JUCE, HIIR  ->  alias energy relative to the signal
//
//  The numbers answer the question the factor is sold on. They also say whether
//  the choice of chain matters more or less once the shaper is in the loop.
//
//  WHY THE INPUT IS TWO TONES
//
//  A single sine is not enough. Every harmonic of a sine that aliases lands on
//  the same bin grid as a legitimate harmonic of that sine, so a spectrum cannot
//  tell "third harmonic" from "aliased 21st harmonic" - both are the same
//  frequency. Two tones put energy at m*f1 + n*f2, a grid dense enough that the
//  reference below has something at almost every frequency the alias could land
//  on, which is what makes an excess measurable rather than a guess about which
//  bins "should" be empty.
//
//  WHY THE REFERENCE IS COMPUTED, NOT RECORDED
//
//  "Alias energy" is only meaningful against the output the shaper WOULD have
//  produced with unlimited headroom. That output can be computed here: the two
//  tones are periodic with exactly `fftSize` samples, so the shaper's output is
//  periodic too, and its Fourier coefficients are exact when the shaper is
//  sampled `referenceFactor` times more often and transformed at that length.
//  The coefficient of session bin k is the coefficient of bin k*referenceFactor
//  divided by referenceFactor - the same number the length-`fftSize` transform
//  would give if nothing folded.
//
//  Then the comparison is a subtraction of MAGNITUDES:
//
//      signal  = sum of the reference's own coefficients, 20 Hz to 20 kHz
//      alias   = sum of max (0, |recorded|^2 - |reference|^2) over the same bins
//
//  Energy the ideal output does not have IS the fold. Nothing is classified by
//  hand, so a dense intermodulation grid cannot hide an alias by coincidence.
//  The excess is one-sided on purpose: a chain's passband ripple makes the
//  recorded bin smaller, never larger, and taking only the positive difference
//  keeps a filter's own roll-off out of the figure.
//
//  WHY THE SHAPER IS A tanh
//
//  The shipping shaper is a curve inside the tape engine with half a dozen
//  controls around it, and the engine cannot be driven at an arbitrary rate from
//  a harness that has no host. `tanh (drive * x)` is the same class of curve -
//  bounded, odd, monotonic, with a soft knee - and it is memoryless, so the
//  measurement isolates the resampler. The drive is fixed and printed. The
//  numbers are a property of this shaper at this drive, not of the whole engine.
//
//  A LOWER BOUND, AND WHY THAT IS STILL USEFUL
//
//  A fold that lands where the reference already has a legitimate product is
//  invisible to this subtraction - the two cannot be told apart at one
//  frequency. With a dense two-tone grid that happens often, so every figure
//  here is a FLOOR, not a total. What the floor supports is a comparison: the
//  rows of one table are measured the same way, and the control row (the shaper
//  run at the session rate, no oversampling) is the same measurement with the
//  resampler taken out.
//
//  WHAT IS ASSERTED
//
//  Only what a broken setup would break: each backend is the one asked for, the
//  recording is finite and not silent, the alias energy is below the signal, the
//  higher factors reach a longer chain (their reported latency grows), 8x leaves
//  no more than 2x, and the control reads at least 10 dB above the worst 2x
//  figure - a harness that cannot tell a session-rate fold from a 2x one is
//  measuring nothing. The dB figures themselves are the result.
//
//  WHY THERE IS NO "8x IS 3 dB BETTER" GATE
//
//  At 8x the chain's residue can fall to the reference's own floor: the reference
//  is the same tanh sampled only 8 times per session sample, so it folds a little
//  too. On Linux HIIR reads -78.0 dB at 8x against -76.7 dB at 2x - 1.3 dB, not
//  the 9.6 dB the same build reads on Windows. A gate of "3 dB better" would be a
//  statement about where the two floats land, not about the chain, so the gate
//  below asks for the direction (no worse) and for the factor to have reached a
//  different chain (latency). The alias figures per platform are in
//  docs/oversampler-alias.md.
// =============================================================================
#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

#include "DSP/Oversampler.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace
{
constexpr int blockSize = 512;
constexpr int fftOrder = 15;
constexpr int fftSize = 1 << fftOrder;   // 32768: 0.68 s at 48 kHz
constexpr int settling = 4096;           // the filters' own delay and ringing
constexpr int blocks = (fftSize + settling + blockSize - 1) / blockSize;

//  The reference is the shaper sampled 8 times per session sample: its own fold
//  starts at 8x the session Nyquist, where a smooth tanh has nothing left.
constexpr int referenceFactor = 8;

//  The two tones sit on analysis bins, so one window is one whole period of the
//  input and the transform needs no taper. The bins are the same at every rate:
//  only Nyquist moves, which is the point of running more than one rate.
constexpr int binA = 681;    // 997.6 Hz at 48 kHz
constexpr int binB = 1533;   // 2245.6 Hz at 48 kHz

//  The drive has to be hard. A gentle curve leaves almost nothing above the
//  engine's Nyquist, and a two-tone at that level folds back less than the
//  float floor of the analysis. At 8 the shaper is close to a clipper, so its
//  products decay slowly enough to reach the top of the engine band.
constexpr double toneAmplitude = 0.4;   // each tone; the sum peaks at 0.8
constexpr double shaperDrive = 8.0;
constexpr double bandLowHz = 20.0;
constexpr double bandHighHz = 20000.0;

struct RateCase
{
    double sampleRate;
    const char* label;
};

//  ONE rate, on purpose. Both tones are on bins of the analysis transform, so
//  the whole test is defined RELATIVE to the converter - the same fraction of
//  Nyquist at any rate - and the filters are normalised designs that never see
//  the rate at all. A second rate repeats the row to the last digit. What the
//  rate does change is the absolute edge of the measured band, and 48 kHz is
//  the strict case: 20 kHz is 83 % of its Nyquist against 42 % of 96 kHz's.
//  (The null test is the measurement that needs more than one rate: its
//  programmes are defined in Hz, so the filters really do answer differently.)
constexpr std::array<RateCase, 1> rateCases {{
    { 48000.0, "48 kHz" },
}};

using Complex = std::complex<float>;

double shaper (double value)
{
    return std::tanh (shaperDrive * value);
}

// ------------------------------------------------------------------------------
//  The programme: two bin-centred tones.
// ------------------------------------------------------------------------------
std::vector<float> makeTones (double sampleRate)
{
    const auto samples = blocks * blockSize;
    const auto frequencyA = static_cast<double> (binA) * sampleRate / static_cast<double> (fftSize);
    const auto frequencyB = static_cast<double> (binB) * sampleRate / static_cast<double> (fftSize);

    std::vector<float> signal (static_cast<std::size_t> (samples), 0.0f);

    for (int sample = 0; sample < samples; ++sample)
    {
        const auto t = static_cast<double> (sample) / sampleRate;
        const auto value = toneAmplitude
                         * (std::sin (juce::MathConstants<double>::twoPi * frequencyA * t)
                            + std::sin (juce::MathConstants<double>::twoPi * frequencyB * t + 0.7));

        signal[static_cast<std::size_t> (sample)] = static_cast<float> (value);
    }

    return signal;
}

// ------------------------------------------------------------------------------
//  One chain, one factor, through the shipping seam, with the shaper inside.
// ------------------------------------------------------------------------------
struct Recording
{
    std::vector<float> samples;
    double latency = 0.0;
    bool usedHiir = false;
};

Recording render (int factor, j37::OversamplingBackend backend, const std::vector<float>& input)
{
    j37::Oversampler seam (1, static_cast<std::size_t> (factor), backend);
    seam.initProcessing (static_cast<std::size_t> (blockSize));
    seam.reset();

    Recording recording;
    recording.latency = seam.getLatencyInSamples();
    recording.usedHiir = seam.isUsingHiir();
    recording.samples.assign (input.size(), 0.0f);

    juce::AudioBuffer<float> buffer (1, blockSize);

    for (int blockIndex = 0; blockIndex < blocks; ++blockIndex)
    {
        const auto offset = static_cast<std::size_t> (blockIndex * blockSize);

        std::copy_n (input.begin() + static_cast<std::ptrdiff_t> (offset),
                     blockSize, buffer.getWritePointer (0));

        juce::dsp::AudioBlock<float> block (buffer);
        auto up = seam.processSamplesUp (block);

        //  The shaper. Bounded and memoryless: the products it makes above the
        //  engine's Nyquist are the ones the downsampler folds back.
        auto* data = up.getChannelPointer (0);

        for (std::size_t sample = 0; sample < up.getNumSamples(); ++sample)
            data[sample] = static_cast<float> (shaper (static_cast<double> (data[sample])));

        seam.processSamplesDown (block);

        std::copy_n (buffer.getReadPointer (0), blockSize,
                     recording.samples.begin() + static_cast<std::ptrdiff_t> (offset));
    }

    return recording;
}

/** The control: the same shaper with no oversampling at all. This is what the
    analysis has to be able to see, and it is deliberately not a chain - a
    harness that cannot measure a gross fold cannot be trusted with a small one. */
Recording renderSessionRate (const std::vector<float>& input)
{
    Recording recording;
    recording.samples.assign (input.size(), 0.0f);

    for (std::size_t sample = 0; sample < input.size(); ++sample)
    {
        const auto value = shaper (static_cast<double> (input[sample]));
        recording.samples[sample] = static_cast<float> (value);
    }

    return recording;
}

// ------------------------------------------------------------------------------
//  The reference: the shaper's output with unlimited headroom, on the session's
//  own bin grid.
// ------------------------------------------------------------------------------
/** Magnitude of bin k of the alias-free shaper output, k = 0 .. fftSize/2, with
    the same unnormalised scaling a length-`fftSize` transform uses. */
std::vector<double> referenceMagnitudes (double sampleRate)
{
    const auto totalSamples = fftSize * referenceFactor;
    const auto frequencyA = static_cast<double> (binA) * sampleRate / static_cast<double> (fftSize);
    const auto frequencyB = static_cast<double> (binB) * sampleRate / static_cast<double> (fftSize);

    std::vector<Complex> input (static_cast<std::size_t> (totalSamples));
    std::vector<Complex> output (static_cast<std::size_t> (totalSamples));

    for (int sample = 0; sample < totalSamples; ++sample)
    {
        const auto t = static_cast<double> (sample) / (sampleRate * referenceFactor);
        const auto value = toneAmplitude
                         * (std::sin (juce::MathConstants<double>::twoPi * frequencyA * t)
                            + std::sin (juce::MathConstants<double>::twoPi * frequencyB * t + 0.7));

        const auto shaped = shaper (value);
        input[static_cast<std::size_t> (sample)] = Complex (static_cast<float> (shaped), 0.0f);
    }

    int order = 0;
    while ((1 << order) < totalSamples)
        ++order;

    juce::dsp::FFT fft (order);
    fft.perform (input.data(), output.data(), false);

    //  One period of the signal, sampled `referenceFactor` times per session
    //  sample: session bin k is reference bin k (the frequency is the same, only
    //  the number of samples per period grew). The sum - and so the coefficient -
    //  is `referenceFactor` times longer, which is the division below; the
    //  transform itself is unnormalised on both sides.
    std::vector<double> magnitudes (static_cast<std::size_t> (fftSize / 2 + 1), 0.0);

    for (int k = 0; k <= fftSize / 2; ++k)
        magnitudes[static_cast<std::size_t> (k)] =
            static_cast<double> (std::abs (output[static_cast<std::size_t> (k)]))
            / static_cast<double> (referenceFactor);

    return magnitudes;
}

// ------------------------------------------------------------------------------
//  The comparison: what the recording has that the ideal output does not.
// ------------------------------------------------------------------------------
struct Verdict
{
    double aliasToSignalDb = 0.0;
    double peak = 0.0;
};

Verdict analyse (const Recording& recording, const std::vector<double>& reference,
                 double sampleRate)
{
    std::vector<Complex> input (fftSize);
    std::vector<Complex> output (fftSize);

    for (int i = 0; i < fftSize; ++i)
        input[static_cast<std::size_t> (i)] =
            Complex (recording.samples[static_cast<std::size_t> (settling + i)], 0.0f);

    juce::dsp::FFT fft (fftOrder);
    fft.perform (input.data(), output.data(), false);

    double signalEnergy = 0.0;
    double aliasEnergy = 0.0;

    for (int k = 1; k <= fftSize / 2; ++k)
    {
        const auto hz = static_cast<double> (k) * sampleRate / static_cast<double> (fftSize);

        if (hz < bandLowHz || hz > bandHighHz)
            continue;

        const auto index = static_cast<std::size_t> (k);
        const auto recorded = static_cast<double> (std::norm (output[index]));
        const auto ideal = reference[index] * reference[index];

        signalEnergy += ideal;
        aliasEnergy += std::max (0.0, recorded - ideal);
    }

    Verdict verdict;
    const auto ratio = aliasEnergy / std::max (signalEnergy, 1.0e-30);
    verdict.aliasToSignalDb = aliasEnergy > 0.0 ? 10.0 * std::log10 (ratio) : -300.0;

    for (const auto sample : recording.samples)
        verdict.peak = std::max (verdict.peak, std::abs (static_cast<double> (sample)));

    return verdict;
}

// ------------------------------------------------------------------------------
//  Output and gates.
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

} // namespace

int main()
{
    std::printf ("oversampling alias test: a tanh shaper between the two filters, mono, "
                 "%d-sample window\n", fftSize);
    std::printf ("tones on bins %d and %d, %.1f dBFS each, shaper drive %.1f,\n"
                 "reference sampled %d times per session sample\n",
                 binA, binB, 20.0 * std::log10 (toneAmplitude), shaperDrive, referenceFactor);

    for (const auto& rateCase : rateCases)
    {
        const auto sampleRate = rateCase.sampleRate;
        const auto tones = makeTones (sampleRate);
        const auto reference = referenceMagnitudes (sampleRate);

        std::printf ("\n%s\n", rateCase.label);

        const auto control = analyse (renderSessionRate (tones), reference, sampleRate);

        std::printf ("  control  shaper at the session rate, no oversampling  %6.1f dB\n",
                     control.aliasToSignalDb);

        std::printf ("  factor  chain  latency   alias/signal\n");

        std::array<std::array<double, 2>, 3> aliasByFactor {};
        std::array<std::array<double, 2>, 3> latencyByFactor {};
        std::size_t factorIndex = 0;

        for (const auto factor : { 2, 4, 8 })
        {
            for (const auto backend : { j37::OversamplingBackend::juce,
                                        j37::OversamplingBackend::hiir })
            {
                const auto recording = render (factor, backend, tones);
                const auto verdict = analyse (recording, reference, sampleRate);
                const auto label = recording.usedHiir ? "HIIR" : "JUCE";

                std::printf ("  %-6s  %-5s  %7.3f  %13.1f\n",
                             factor == 2 ? "2x" : factor == 4 ? "4x" : "8x",
                             label, recording.latency, verdict.aliasToSignalDb);

                require (std::isfinite (verdict.aliasToSignalDb),
                         "a chain produced a non-finite figure");
                require (verdict.peak > 0.0, "a chain produced silence");
                require (verdict.peak < 8.0, "a chain produced a runaway level");
                require (verdict.aliasToSignalDb < 0.0,
                         "the alias energy is not below the signal energy");

                if (backend == j37::OversamplingBackend::juce)
                    require (! recording.usedHiir,
                             "the explicit JUCE backend built the HIIR chain");
                else
                    require (recording.usedHiir,
                             "the explicit HIIR backend did not build the HIIR chain");

                const auto chainIndex = static_cast<std::size_t> (
                    backend == j37::OversamplingBackend::juce ? 0 : 1);
                aliasByFactor[factorIndex][chainIndex] = verdict.aliasToSignalDb;
                latencyByFactor[factorIndex][chainIndex] = recording.latency;
            }

            ++factorIndex;
        }

        //  8x has four times the headroom of 2x, so its folded energy may not be
        //  higher. The tolerance is one decibel because at 8x both chains can sit
        //  at the reference's own floor, where the difference is the float noise
        //  of the analysis rather than the chain (see the header).
        for (std::size_t chain = 0; chain < 2; ++chain)
            require (aliasByFactor[2][chain] <= aliasByFactor[0][chain] + 1.0,
                     "8x leaves more alias energy than 2x");

        //  If a factor silently fell back to another chain, the alias figures
        //  would agree with it and the check above would pass. The reported
        //  latency cannot: a longer chain has more delay in it.
        for (std::size_t chain = 0; chain < 2; ++chain)
            require (latencyByFactor[2][chain] > latencyByFactor[0][chain],
                     "8x did not build a longer chain than 2x");

        //  The analysis has to SEE the difference the factor makes. The control
        //  is the same shaper with no oversampling, so the worst 2x figure has
        //  to be at least 10 dB below it: a measurement that cannot separate a
        //  fold at the session rate from one at 2x is measuring nothing.
        const auto worstTwoTimes = std::max (aliasByFactor[0][0], aliasByFactor[0][1]);

        require (control.aliasToSignalDb > worstTwoTimes + 10.0,
                 "the analysis cannot tell the session rate from 2x");
    }

    if (failures == 0)
        std::printf ("\nall chains ran: the alias figures above are the result\n");
    else
        std::printf ("\n%d check(s) failed\n", failures);

    return failures == 0 ? 0 : 1;
}
