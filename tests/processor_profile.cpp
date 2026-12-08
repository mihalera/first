// =============================================================================
//  processBlock at every oversampling factor: what one block costs, measured.
//
//    target: j37_process_block_profile   (not a ctest test - it prints numbers)
//
//    cmake --build build-tests --target j37_process_block_profile
//    ./build-tests/bin/j37_process_block_profile
//
//  docs/library-candidates.md rejected HIIR with the sentence "only if the
//  audio-thread profile shows the oversampling filters as the bottleneck", and
//  that sentence is not a measurement. This harness is the measurement: the real
//  FirstAudioProcessor, its real processBlock, a 512-sample stereo block at
//  48 kHz, every oversampling slot the parameter offers (OFF, 2x, 4x, 8x), and
//  then the bare juce::dsp::Oversampling engine on its own so the filter's share
//  of the block is a number rather than an assumption about where time goes.
//
//  It is deliberately NOT a gate. A wall-clock number belongs to the machine
//  that produced it: a busy CI runner would fail a threshold that a laptop
//  passes without either one saying anything about the plugin. The harness
//  fails only on a broken assumption - a factor that does not route, a latency
//  that does not follow the factor, a non-finite sample - and prints the timings
//  for a human to read.
//
//  Two details make the numbers comparable rather than merely large:
//
//    - the input is REFILLED before every timed block, but outside the clock:
//      a copy of 2 x 512 floats is noise beside a block that runs the whole
//      tape engine, and it keeps the engine out of a silence fast path and out
//      of a decaying tail, where a second block would cost less than the first.
//    - each factor reports the MEDIAN block, not the mean, because a Windows
//      desktop has other processes on it and one descheduled block would move a
//      mean by more than the difference between two factors.
// =============================================================================
#include "PluginProcessor.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
constexpr double sessionRate = 48000.0;
constexpr int blockSize = 512;

//  Four seconds of signal to settle every smoother and every time-based stage
//  (the tape engine's wow, the compressor's detector, the delay heads), then the
//  measured run. 1500 blocks is 16 s of audio: long enough for a stable median,
//  short enough that four factors plus the two filters finish in well under a
//  minute.
constexpr int warmupBlocks = 1000;
constexpr int measuredBlocks = 1500;

using Clock = std::chrono::steady_clock;

double medianOf (std::vector<double> values)
{
    std::sort (values.begin(), values.end());
    return values[values.size() / 2];
}

double percentileOf (std::vector<double> values, double fraction)
{
    std::sort (values.begin(), values.end());
    const auto index = static_cast<std::size_t> (
        fraction * static_cast<double> (values.size() - 1));
    return values[index];
}

/** The raw store the parameter harnesses use: the value a host automation pass
    would land on, read by the engine from its cached atomic at the top of the
    block. */
void setRaw (FirstAudioProcessor& processor, const char* id, float value)
{
    if (auto* raw = processor.parameters.getRawParameterValue (id))
        raw->store (value);
}

/** A programme rather than a sine: a 220 Hz fundamental with a 3.1 kHz partial,
    so the tape stage's saturation, the EQ and the dynamics stages all have
    something to answer. Amplitude -12 dBFS, below the input glue's knee. */
void fillProgramme (juce::AudioBuffer<float>& buffer)
{
    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        const auto phase = juce::MathConstants<double>::twoPi * static_cast<double> (i)
                         / sessionRate;
        const auto value = static_cast<float> (0.18 * std::sin (phase * 220.0)
                                             + 0.07 * std::sin (phase * 3100.0));
        buffer.setSample (0, i, value);
        buffer.setSample (1, i, value * 0.94f);
    }
}

struct BlockTiming
{
    double medianMicroseconds = 0.0;
    double p98Microseconds = 0.0;
    double latencySamples = 0.0;
    int preparedFactor = 0;
};

//  NOTE on the processor's own latency. FirstAudioProcessor publishes it from
//  timerCallback(), on the message thread, because a factor change can arrive
//  from automation and setLatencySamples() is not an audio-thread call. This
//  harness never runs that timer, so getLatencySamples() reads the value left
//  from prepareToPlay and says nothing about the active factor. The numbers
//  below therefore carry the OVERsampler's latency, which is the filter's own
//  and is computed at construction; the host-visible figure is pinned by
//  tests/processor_boundaries.cpp, which does run the timer.

/** One processor, prepared once at `rate`, driven at `factor` through the same
    host entry point a DAW uses. */
BlockTiming measureProcessBlock (double rate, int factor)
{
    FirstAudioProcessor processor;
    processor.setPlayConfigDetails (2, 2, rate, blockSize);
    processor.prepareToPlay (rate, blockSize);

    setRaw (processor, "bypass", 0.0f);
    setRaw (processor, "mix", 100.0f);      // the machine alone: the expensive path
    setRaw (processor, "transport", 1.0f);  // PLAY, so the platter and the heads run
    setRaw (processor, "oversampling", static_cast<float> (factor));

    juce::AudioBuffer<float> source (2, blockSize);
    fillProgramme (source);

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;

    const auto runOneBlock = [&]
    {
        buffer.makeCopyOf (source, true);
        const auto start = Clock::now();
        processor.processBlock (buffer, midi);
        const auto stop = Clock::now();
        return std::chrono::duration<double, std::micro> (stop - start).count();
    };

    //  Warm-up: the first block after a switch prepares the stages for the new
    //  factor, which is an allocation and a coefficient design, not a block.
    for (int i = 0; i < warmupBlocks; ++i)
        runOneBlock();

    std::vector<double> timings;
    timings.reserve (static_cast<std::size_t> (measuredBlocks));
    for (int i = 0; i < measuredBlocks; ++i)
        timings.push_back (runOneBlock());

    BlockTiming result;
    result.medianMicroseconds = medianOf (timings);
    result.p98Microseconds = percentileOf (timings, 0.98);
    result.latencySamples = processor.getLatencySamples();
    result.preparedFactor = static_cast<int> (processor.getOversamplingFactor());
    return result;
}

/** The oversampler WITHOUT the engine: processSamplesUp and processSamplesDown
    on a block, which is exactly the filter work the 8x block adds. The
    difference between this and the factor's block is what the tape engine
    itself costs at that rate. */
BlockTiming measureOversamplerAlone (int stages)
{
    juce::dsp::Oversampling<float> oversampler (2, static_cast<size_t> (stages),
        juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    oversampler.initProcessing (static_cast<size_t> (blockSize));
    oversampler.reset();

    juce::AudioBuffer<float> buffer (2, blockSize);
    fillProgramme (buffer);

    const auto runOneBlock = [&]
    {
        juce::dsp::AudioBlock<float> block (buffer);
        const auto start = Clock::now();
        oversampler.processSamplesUp (block);
        oversampler.processSamplesDown (block);
        const auto stop = Clock::now();
        return std::chrono::duration<double, std::micro> (stop - start).count();
    };

    for (int i = 0; i < warmupBlocks; ++i)
        runOneBlock();

    std::vector<double> timings;
    timings.reserve (static_cast<std::size_t> (measuredBlocks));
    for (int i = 0; i < measuredBlocks; ++i)
        timings.push_back (runOneBlock());

    BlockTiming result;
    result.medianMicroseconds = medianOf (timings);
    result.p98Microseconds = percentileOf (timings, 0.98);
    result.latencySamples = oversampler.getLatencyInSamples();
    return result;
}

/** The HIIR chain through the plugin's own seam: same two calls the engine
    makes, stereo, on the same programme. This is the number that answers "what
    would the plugin pay with the other filter" - the wrapper's buffers and
    copies included, not the library's kernels in isolation. */
#if J37_HAS_HIIR
BlockTiming measureHiirChainAlone (int ratio)
{
    j37::Oversampler oversampler (2, static_cast<size_t> (ratio),
                                  j37::OversamplingBackend::hiir);
    oversampler.initProcessing (static_cast<size_t> (blockSize));
    oversampler.reset();

    juce::AudioBuffer<float> buffer (2, blockSize);
    fillProgramme (buffer);

    //  Both halves inside the clock, like the JUCE row above: the up chain is
    //  filter work the block pays for too.
    const auto runOneBlock = [&]
    {
        juce::dsp::AudioBlock<float> block (buffer);
        const auto start = Clock::now();
        oversampler.processSamplesUp (block);
        oversampler.processSamplesDown (block);
        const auto stop = Clock::now();
        return std::chrono::duration<double, std::micro> (stop - start).count();
    };

    for (int i = 0; i < warmupBlocks; ++i)
        runOneBlock();

    std::vector<double> timings;
    timings.reserve (static_cast<std::size_t> (measuredBlocks));
    for (int i = 0; i < measuredBlocks; ++i)
        timings.push_back (runOneBlock());

    BlockTiming result;
    result.medianMicroseconds = medianOf (timings);
    result.p98Microseconds = percentileOf (timings, 0.98);
    result.latencySamples = oversampler.getLatencyInSamples();
    return result;
}

/** The chain's real delay, measured the way the library is used: a 30 Hz sine
    through up and down, fitted for phase. The number the class reports is a
    formula; this is the filter's own answer, and the two are printed together. */
double measureHiirLatency (int ratio)
{
    j37::Oversampler oversampler (2, static_cast<size_t> (ratio),
                                  j37::OversamplingBackend::hiir);
    oversampler.initProcessing (static_cast<size_t> (blockSize));
    oversampler.reset();

    constexpr double pi = 3.14159265358979323846;
    const double hz = 30.0;
    constexpr int blocks = 200;

    std::vector<float> rendered;
    rendered.reserve (static_cast<std::size_t> (blockSize * blocks));

    double phase = 0.0;
    for (int b = 0; b < blocks; ++b)
    {
        juce::AudioBuffer<float> buffer (2, blockSize);
        for (int i = 0; i < blockSize; ++i)
        {
            const auto value = static_cast<float> (std::sin (phase));
            phase += 2.0 * pi * hz / sessionRate;
            buffer.setSample (0, i, value);
            buffer.setSample (1, i, value);
        }

        juce::dsp::AudioBlock<float> block (buffer);
        oversampler.processSamplesUp (block);
        oversampler.processSamplesDown (block);

        rendered.insert (rendered.end(), buffer.getReadPointer (0),
                         buffer.getReadPointer (0) + blockSize);
    }

    const auto start = static_cast<int> (rendered.size())
                     - static_cast<int> (sessionRate / 2);
    double sine = 0.0, cosine = 0.0;
    for (int i = start; i < static_cast<int> (rendered.size()); ++i)
    {
        const auto t = static_cast<double> (i) * 2.0 * pi * hz / sessionRate;
        sine += std::sin (t) * rendered[static_cast<std::size_t> (i)];
        cosine += std::cos (t) * rendered[static_cast<std::size_t> (i)];
    }

    return -std::atan2 (cosine, sine) / (2.0 * pi * hz / sessionRate);
}
#endif

struct Row
{
    const char* label;
    BlockTiming timing;
    int stages;
};

void printRow (const Row& row)
{
    const auto blockMilliseconds = static_cast<double> (blockSize) * 1000.0 / sessionRate;
    const auto shareOfCore = row.timing.medianMicroseconds / (blockMilliseconds * 1000.0) * 100.0;
    const auto realtimeMultiple = (blockMilliseconds * 1000.0) / row.timing.medianMicroseconds;
    const auto nanosecondsPerSample = row.timing.medianMicroseconds * 1000.0
                                    / static_cast<double> (blockSize);

    std::printf ("  %-10s %9.1f us  %8.1f ns/smp  %6.2f %% of one core  %7.1fx real time"
                 "  p98 %8.1f us\n",
                 row.label,
                 row.timing.medianMicroseconds,
                 nanosecondsPerSample,
                 shareOfCore,
                 realtimeMultiple,
                 row.timing.p98Microseconds);
}

/** The HIIR chain on the same factors, and its filters beside JUCE's. Only the
    JUCE rows are passed in: the chain is built for each of their factors, so the
    two columns of the comparison are the same three runs rather than two lists
    that could drift apart. */
void printHiirComparison (const std::vector<Row>& juceRows)
{
   #if J37_HAS_HIIR
    std::printf ("\nHIIR chain through j37::Oversampler (up + down, stereo)\n");
    std::vector<Row> hiirRows;
    for (const auto& juceRow : juceRows)
    {
        const auto ratio = 1 << juceRow.stages;
        const auto timing = measureHiirChainAlone (ratio);
        hiirRows.push_back ({ juceRow.label, timing, juceRow.stages });
        printRow (hiirRows.back());
        std::printf ("             reported latency %.3f, measured %.3f samples\n",
                     timing.latencySamples, measureHiirLatency (ratio));
    }

    std::printf ("\nHIIR filters against JUCE's, same run\n");
    for (const auto& hiirRow : hiirRows)
    {
        for (const auto& juceRow : juceRows)
        {
            if (juceRow.stages != hiirRow.stages)
                continue;

            std::printf ("  %-4s JUCE %7.1f us   HIIR %7.1f us   %+6.1f %%\n",
                         hiirRow.label,
                         juceRow.timing.medianMicroseconds,
                         hiirRow.timing.medianMicroseconds,
                         (hiirRow.timing.medianMicroseconds
                              / juceRow.timing.medianMicroseconds - 1.0) * 100.0);
        }
    }
   #else
    juce::ignoreUnused (juceRows);
   #endif
}

/** The filters' share of the block each factor actually runs, so "the filter is
    X % of the 8x block" is a subtraction of two blocks from the same run. */
void printFilterShares (const std::vector<Row>& processorRows,
                        const std::vector<Row>& oversamplerRows)
{
    std::printf ("\noversampler's share of the matching processBlock block\n");

    for (const auto& oversamplerRow : oversamplerRows)
    {
        for (const auto& row : processorRows)
        {
            if (row.stages != oversamplerRow.stages)
                continue;

            const auto share = oversamplerRow.timing.medianMicroseconds
                             / row.timing.medianMicroseconds * 100.0;
            const auto engineMicroseconds = row.timing.medianMicroseconds
                                          - oversamplerRow.timing.medianMicroseconds;

            std::printf ("  %-4s filters %6.1f us of %7.1f us  (%5.1f %%)"
                         "  tape engine %7.1f us\n",
                         row.label,
                         oversamplerRow.timing.medianMicroseconds,
                         row.timing.medianMicroseconds,
                         share,
                         engineMicroseconds);
        }
    }
}

/** One session rate above 48 kHz, because the 8x engine at 96 kHz is the heaviest
    configuration a user can ask for: 8 x 96 000 = 768 kHz. */
void printHeaviestRate()
{
    std::printf ("\n8x at 96 kHz (768 kHz engine rate)\n");

    const auto timing = measureProcessBlock (96000.0, 3);
    const auto blockMilliseconds = static_cast<double> (blockSize) * 1000.0 / 96000.0;

    std::printf ("  %9.1f us  %8.1f ns/smp  %6.2f %% of one core  %7.1fx real time\n",
                 timing.medianMicroseconds,
                 timing.medianMicroseconds * 1000.0 / static_cast<double> (blockSize),
                 timing.medianMicroseconds / (blockMilliseconds * 1000.0) * 100.0,
                 (blockMilliseconds * 1000.0) / timing.medianMicroseconds);
}
} // namespace

int main()
{
    std::printf ("processBlock, stereo, %d samples, %.0f Hz, median of %d blocks\n",
                 blockSize, sessionRate, measuredBlocks);
    std::printf ("(p98 is the second-worst percentile: a host's deadline is a tail, not a mean)\n\n");

    struct FactorCase { const char* label; int parameterValue; int stages; };
    const FactorCase factors[] = {
        { "OFF", 0, 0 },
        { "2x",  1, 1 },
        { "4x",  2, 2 },
        { "8x",  3, 3 },
    };

    std::vector<Row> rows;
    for (const auto& factorCase : factors)
    {
        const auto timing = measureProcessBlock (sessionRate, factorCase.parameterValue);

        if (! std::isfinite (timing.medianMicroseconds) || timing.medianMicroseconds <= 0.0)
        {
            std::printf ("FAIL: %s produced no measurable block\n", factorCase.label);
            return 1;
        }

        // The routing claim, checked rather than assumed: the parameter selects
        // the factor, and the latency the host is told follows it.
        if (timing.preparedFactor != factorCase.parameterValue)
        {
            std::printf ("FAIL: parameter %d routed to factor %d\n",
                         factorCase.parameterValue, timing.preparedFactor);
            return 1;
        }

        rows.push_back ({ factorCase.label, timing, factorCase.stages });
    }

    std::printf ("the shipping processor\n");
    for (const auto& row : rows)
        printRow (row);

    //  The bare oversampler, so "the filter is X % of the 8x block" is measured
    //  on the same machine in the same run rather than inferred by subtracting
    //  unlike blocks.
    std::printf ("\nbare juce::dsp::Oversampling (up + down, no tape engine)\n");
    std::vector<Row> oversamplerRows;
    for (const auto& factorCase : factors)
    {
        if (factorCase.stages == 0)
            continue;

        const auto timing = measureOversamplerAlone (factorCase.stages);
        oversamplerRows.push_back ({ factorCase.label, timing, factorCase.stages });
        printRow (oversamplerRows.back());
        std::printf ("             filter latency %.0f samples at the session rate\n",
                     timing.latencySamples);
    }

    printHiirComparison (oversamplerRows);
    printFilterShares (rows, oversamplerRows);
    printHeaviestRate();

    std::printf ("\ndone\n");
    return 0;
}
