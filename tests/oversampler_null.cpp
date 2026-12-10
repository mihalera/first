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
//  hold at every sample rate.
// =============================================================================
#include <JuceHeader.h>

#include "DSP/Oversampler.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace
{
constexpr int blockSize = 512;
constexpr int blocks = 96;              // 49152 samples: 16 blocks of settling, then 64
constexpr int fftOrder = 15;
constexpr int fftSize = 1 << fftOrder;  // 32768 samples: 0.74 s at 44.1 kHz, 0.68 s at 48 kHz, 0.34 s at 96 kHz
constexpr int firstSample = 8192;       // everything before this is settling

//  The rates the decision has to hold at. 44.1 kHz puts the top partial near
//  Nyquist, 96 kHz puts the whole programme well below it - the two ends of
//  the range a session can actually be in, with 48 kHz between them.
struct RateCase
{
    double sampleRate;
    const char* label;
};

constexpr std::array<RateCase, 3> rateCases {{
    { 44100.0, "44.1 kHz" },
    { 48000.0, "48 kHz" },
    { 96000.0, "96 kHz" },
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

Programme makeProgramme (double sampleRate)
{
    Programme programme;

    const auto samples = blocks * blockSize;
    programme.left.assign (static_cast<std::size_t> (samples), 0.0f);
    programme.right.assign (static_cast<std::size_t> (samples), 0.0f);

    std::uint32_t state = 0x37a1b2c3u;
    const auto nextRandom = [&state]
    {
        state = state * 1664525u + 1013904223u;
        return static_cast<double> (state >> 8) / static_cast<double> (1u << 24);
    };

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
        phase[static_cast<std::size_t> (i)] = juce::MathConstants<double>::twoPi * nextRandom();
    }

    double energy = 0.0;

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
        energy += left * left + right * right;
    }

    const auto rms = std::sqrt (energy / static_cast<double> (2 * samples));
    const auto scale = std::pow (10.0, programmeRmsDb / 20.0) / rms;

    for (auto& value : programme.left)
        value = static_cast<float> (static_cast<double> (value) * scale);

    for (auto& value : programme.right)
        value = static_cast<float> (static_cast<double> (value) * scale);

    return programme;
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
std::vector<Complex> transform (const std::vector<float>& signal)
{
    std::vector<Complex> input (fftSize);
    std::vector<Complex> output (fftSize);

    for (int i = 0; i < fftSize; ++i)
        input[static_cast<std::size_t> (i)] = Complex (signal[static_cast<std::size_t> (firstSample + i)], 0.0f);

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

Result compare (const Recording& juce, const Recording& hiir, double sampleRate)
{
    const std::array<std::vector<Complex>, 2> juceBins {
        transform (juce.left), transform (juce.right) };
    const std::array<std::vector<Complex>, 2> hiirBins {
        transform (hiir.left), transform (hiir.right) };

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
} // namespace

int main()
{
    std::printf ("oversampling null test: one programme through both chains, stereo\n");
    std::printf ("%d bin-centred partials, %.0f Hz to %.0f Hz, programme %.0f dBFS RMS,\n"
                 " %.0f-sample window\n",
                 partialCount, lowestPartial, highestPartial, programmeRmsDb,
                 static_cast<double> (fftSize));

    for (const auto& rateCase : rateCases)
    {
        const auto sampleRate = rateCase.sampleRate;

        std::printf ("\n%s (%.2f s window)\n",
                     rateCase.label,
                     static_cast<double> (fftSize) / sampleRate);

        const auto programme = makeProgramme (sampleRate);

        //  The analysis against itself: a chain compared with the recording it
        //  just made must null completely at zero delay. If it does not, every
        //  number below is measuring the harness rather than the filters.
        {
            const auto reference = render (2, j37::OversamplingBackend::juce, programme);
            const auto self = compare (reference, reference, sampleRate);
            require (self.residualDb < -80.0, "the analysis cannot null a recording against itself");
            require (std::abs (self.alignment) < 0.01, "a self-comparison found a delay");
        }

        std::printf ("  %-4s %10s %10s %10s %9s %9s\n",
                     "rate", "JUCE lat", "HIIR lat", "alignment", "level", "null");
        std::printf ("  (level is JUCE minus HIIR; null is what no delay can explain)\n\n");

        for (const auto factor : { 2, 4, 8 })
        {
            const auto juce = render (factor, j37::OversamplingBackend::juce, programme);
            const auto hiir = render (factor, j37::OversamplingBackend::hiir, programme);

            require (! juce.usedHiir, "the explicit JUCE backend built the HIIR chain");
            require (hiir.usedHiir, "the explicit HIIR backend did not build the HIIR chain");

            require (allFinite (juce.left) && allFinite (juce.right) && allFinite (hiir.left)
                     && allFinite (hiir.right),
                     "a chain produced a non-finite sample");
            require (peakOf (juce.left) > 0.0 && peakOf (hiir.left) > 0.0,
                     "a chain produced silence");

            const auto result = compare (juce, hiir, sampleRate);

            std::printf ("  %-4s %10.3f %10.3f %10.3f %9.2f %9.1f\n",
                         factor == 2 ? "2x" : factor == 4 ? "4x" : "8x",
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
                require (result.bandResidualDb[band] < 0.0,
                         "a band's difference is larger than the signal in it");
                require (std::abs (result.bandLevelDb[band]) < 6.0,
                         "a band's level differs by more than 6 dB");
            }
        }
    }

    if (failures == 0)
        std::printf ("\nall chains matched: the two backends differ only below the figures above\n");
    else
        std::printf ("\n%d check(s) failed\n", failures);

    return failures == 0 ? 0 : 1;
}
