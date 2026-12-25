// =============================================================================
//  processBlock and per-module Stage 0 quantitative baseline harness.
//
//    target: j37_process_block_profile   (not a ctest test - prints numbers)
//
//    cmake --build build-tests --config Release --target j37_process_block_profile
//    ./build-tests/bin/j37_process_block_profile
//    ./build-tests/bin/j37_process_block_profile --sweep
//    ./build-tests/bin/j37_process_block_profile --rate 96000 --block 256
//
//  Measures:
//    - Full FirstAudioProcessor processBlock timings (mean, median, p95, p99)
//    - Bare JUCE and HIIR oversampler chains (up + down, stereo)
//    - Rate x block sweeps (44.1-192 kHz x 64-1024) in --sweep mode
//    - Per-module isolated V1 DSP timings and impulse lag vs declared latency
//    - Denormal-decay silent-tail timings (ParametricEq, DattorroRoom, processor)
//    - Rapid GraphSwapController swap stress test
//    - Audio-thread allocation / free counts via thread-local new/delete hooks
//    - Peak process RSS (PeakWorkingSetSize on Windows, ru_maxrss on POSIX)
// =============================================================================
#include "PluginProcessor.h"
#include "DSP/AntiResonantProcessor.h"
#include "DSP/ClipperProcessor.h"
#include "DSP/Fx/FxDynamics.h"
#include "DSP/GateProcessor.h"
#include "DSP/LimiterProcessor.h"
#include "DSP/MultibandDynamics.h"
#include "DSP/ParametricEq.h"
#include "DSP/RiderProcessor.h"
#include "DSP/SaturationModuleStage.h"
#include "DSP/StandardCompressor.h"
#include "DSP/TransientShaper.h"
#include "Graph/ChainNode.h"
#include "Graph/GraphSwapController.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <numeric>
#include <string>
#include <vector>

#if defined (_WIN32)
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <psapi.h>
 #ifdef _MSC_VER
  #pragma comment(lib, "psapi.lib")
 #endif
#else
 #include <sys/resource.h>
#endif

namespace
{
thread_local bool gTrackAudioAllocs = false;
thread_local std::uint64_t gAudioAllocCount = 0;
thread_local std::uint64_t gAudioFreeCount = 0;

void resetAllocCounters() noexcept
{
    gAudioAllocCount = 0;
    gAudioFreeCount = 0;
}

struct AllocScope
{
    AllocScope() noexcept { gTrackAudioAllocs = true; }
    ~AllocScope() noexcept { gTrackAudioAllocs = false; }
    AllocScope (const AllocScope&) = delete;
    AllocScope& operator= (const AllocScope&) = delete;
};
} // namespace

void* operator new (std::size_t size)
{
    if (gTrackAudioAllocs)
        ++gAudioAllocCount;
    if (size == 0)
        size = 1;
    if (void* ptr = std::malloc (size))
        return ptr;
    throw std::bad_alloc();
}

void* operator new[] (std::size_t size)
{
    if (gTrackAudioAllocs)
        ++gAudioAllocCount;
    if (size == 0)
        size = 1;
    if (void* ptr = std::malloc (size))
        return ptr;
    throw std::bad_alloc();
}

void operator delete (void* ptr) noexcept
{
    if (gTrackAudioAllocs && ptr != nullptr)
        ++gAudioFreeCount;
    std::free (ptr);
}

void operator delete[] (void* ptr) noexcept
{
    if (gTrackAudioAllocs && ptr != nullptr)
        ++gAudioFreeCount;
    std::free (ptr);
}

void operator delete (void* ptr, std::size_t) noexcept
{
    if (gTrackAudioAllocs && ptr != nullptr)
        ++gAudioFreeCount;
    std::free (ptr);
}

void operator delete[] (void* ptr, std::size_t) noexcept
{
    if (gTrackAudioAllocs && ptr != nullptr)
        ++gAudioFreeCount;
    std::free (ptr);
}

namespace
{
constexpr double defaultSessionRate = 48000.0;
constexpr int defaultBlockSize = 512;
constexpr int defaultWarmupBlocks = 1000;
constexpr int defaultMeasuredBlocks = 1500;
constexpr int sweepWarmupBlocks = 200;
constexpr int sweepMeasuredBlocks = 400;

using Clock = std::chrono::steady_clock;

double getPeakRssMegabytes() noexcept
{
#if defined (_WIN32)
    PROCESS_MEMORY_COUNTERS pmc {};
    if (GetProcessMemoryInfo (GetCurrentProcess(), &pmc, sizeof (pmc)))
        return static_cast<double> (pmc.PeakWorkingSetSize) / (1024.0 * 1024.0);
    return 0.0;
#else
    struct rusage usage {};
    if (getrusage (RUSAGE_SELF, &usage) == 0)
    {
       #if defined (__APPLE__)
        return static_cast<double> (usage.ru_maxrss) / (1024.0 * 1024.0);
       #else
        return static_cast<double> (usage.ru_maxrss) / 1024.0;
       #endif
    }
    return 0.0;
#endif
}

double meanOf (const std::vector<double>& values) noexcept
{
    if (values.empty())
        return 0.0;
    const double sum = std::accumulate (values.begin(), values.end(), 0.0);
    return sum / static_cast<double> (values.size());
}

double percentileSorted (const std::vector<double>& sorted, double fraction) noexcept
{
    if (sorted.empty())
        return 0.0;
    const auto idx = static_cast<std::size_t> (
        fraction * static_cast<double> (sorted.size() - 1));
    return sorted[idx];
}

void setRaw (FirstAudioProcessor& processor, const char* id, float value)
{
    if (auto* raw = processor.parameters.getRawParameterValue (id))
        raw->store (value);
}

void fillProgramme (juce::AudioBuffer<float>& buffer, double rate)
{
    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        const auto phase = juce::MathConstants<double>::twoPi * static_cast<double> (i) / rate;
        const auto value = static_cast<float> (0.18 * std::sin (phase * 220.0)
                                               + 0.07 * std::sin (phase * 3100.0));
        buffer.setSample (0, i, value);
        if (buffer.getNumChannels() > 1)
            buffer.setSample (1, i, value * 0.94f);
    }
}

struct BlockTiming
{
    double meanMicroseconds = 0.0;
    double medianMicroseconds = 0.0;
    double p95Microseconds = 0.0;
    double p99Microseconds = 0.0;
    double latencySamples = 0.0;
    int preparedFactor = 0;
    std::uint64_t allocCount = 0;
    std::uint64_t freeCount = 0;
};

template <typename Fn>
BlockTiming runTimedLoop (int warmup, int measured, Fn&& fn)
{
    for (int i = 0; i < warmup; ++i)
        (void) fn();

    std::vector<double> timings;
    timings.reserve (static_cast<std::size_t> (measured));

    resetAllocCounters();
    {
        AllocScope scope;
        for (int i = 0; i < measured; ++i)
            timings.push_back (fn());
    }

    BlockTiming result;
    result.allocCount = gAudioAllocCount;
    result.freeCount = gAudioFreeCount;
    result.meanMicroseconds = meanOf (timings);
    std::sort (timings.begin(), timings.end());
    result.medianMicroseconds = percentileSorted (timings, 0.50);
    result.p95Microseconds = percentileSorted (timings, 0.95);
    result.p99Microseconds = percentileSorted (timings, 0.99);
    return result;
}

template <typename Fn>
BlockTiming runTimedLoopRefilled (const juce::AudioBuffer<float>& source,
                                  juce::AudioBuffer<float>& work,
                                  int warmup, int measured, Fn&& fn)
{
    for (int i = 0; i < warmup; ++i)
    {
        work.makeCopyOf (source, true);
        fn (work);
    }

    std::vector<double> timings;
    timings.reserve (static_cast<std::size_t> (measured));
    std::uint64_t allocs = 0;
    std::uint64_t frees = 0;

    for (int i = 0; i < measured; ++i)
    {
        work.makeCopyOf (source, true);
        resetAllocCounters();
        double elapsedUs = 0.0;
        {
            AllocScope scope;
            const auto start = Clock::now();
            fn (work);
            const auto stop = Clock::now();
            elapsedUs = std::chrono::duration<double, std::micro> (stop - start).count();
        }
        allocs += gAudioAllocCount;
        frees += gAudioFreeCount;
        timings.push_back (elapsedUs);
    }

    BlockTiming result;
    result.allocCount = allocs;
    result.freeCount = frees;
    result.meanMicroseconds = meanOf (timings);
    std::sort (timings.begin(), timings.end());
    result.medianMicroseconds = percentileSorted (timings, 0.50);
    result.p95Microseconds = percentileSorted (timings, 0.95);
    result.p99Microseconds = percentileSorted (timings, 0.99);
    return result;
}

BlockTiming measureProcessBlock (double rate, int blockSize, int factor,
                                 int warmup = defaultWarmupBlocks,
                                 int measured = defaultMeasuredBlocks)
{
    FirstAudioProcessor processor;
    processor.setPlayConfigDetails (2, 2, rate, blockSize);
    processor.prepareToPlay (rate, blockSize);

    setRaw (processor, "bypass", 0.0f);
    setRaw (processor, "mix", 100.0f);
    setRaw (processor, "transport", 1.0f);
    setRaw (processor, "oversampling", static_cast<float> (factor));

    juce::AudioBuffer<float> source (2, blockSize);
    fillProgramme (source, rate);
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;

    auto result = runTimedLoopRefilled (source, buffer, warmup, measured,
                                        [&] (juce::AudioBuffer<float>& buf)
                                        {
                                            processor.processBlock (buf, midi);
                                        });
    result.latencySamples = processor.getLatencySamples();
    result.preparedFactor = static_cast<int> (processor.getOversamplingFactor());
    return result;
}

BlockTiming measureOversamplerAlone (double rate, int blockSize, int stages,
                                     int warmup = defaultWarmupBlocks,
                                     int measured = defaultMeasuredBlocks)
{
    juce::dsp::Oversampling<float> oversampler (
        2, static_cast<size_t> (stages),
        juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    oversampler.initProcessing (static_cast<size_t> (blockSize));
    oversampler.reset();

    juce::AudioBuffer<float> buffer (2, blockSize);
    fillProgramme (buffer, rate);

    auto result = runTimedLoop (warmup, measured, [&]
    {
        juce::dsp::AudioBlock<float> block (buffer);
        const auto start = Clock::now();
        oversampler.processSamplesUp (block);
        oversampler.processSamplesDown (block);
        const auto stop = Clock::now();
        return std::chrono::duration<double, std::micro> (stop - start).count();
    });
    result.latencySamples = oversampler.getLatencyInSamples();
    return result;
}

#if J37_HAS_HIIR
BlockTiming measureHiirChainAlone (double rate, int blockSize, int ratio,
                                   int warmup = defaultWarmupBlocks,
                                   int measured = defaultMeasuredBlocks)
{
    j37::Oversampler oversampler (2, static_cast<size_t> (ratio),
                                  j37::OversamplingBackend::hiir);
    oversampler.initProcessing (static_cast<size_t> (blockSize));
    oversampler.reset();

    juce::AudioBuffer<float> buffer (2, blockSize);
    fillProgramme (buffer, rate);

    auto result = runTimedLoop (warmup, measured, [&]
    {
        juce::dsp::AudioBlock<float> block (buffer);
        const auto start = Clock::now();
        oversampler.processSamplesUp (block);
        oversampler.processSamplesDown (block);
        const auto stop = Clock::now();
        return std::chrono::duration<double, std::micro> (stop - start).count();
    });
    result.latencySamples = oversampler.getLatencyInSamples();
    return result;
}

double measureHiirLatency (double rate, int blockSize, int ratio)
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
            phase += 2.0 * pi * hz / rate;
            buffer.setSample (0, i, value);
            buffer.setSample (1, i, value);
        }

        juce::dsp::AudioBlock<float> block (buffer);
        oversampler.processSamplesUp (block);
        oversampler.processSamplesDown (block);

        rendered.insert (rendered.end(), buffer.getReadPointer (0),
                         buffer.getReadPointer (0) + blockSize);
    }

    const auto start = static_cast<int> (rendered.size()) - static_cast<int> (rate / 2);
    double sine = 0.0, cosine = 0.0;
    for (int i = start; i < static_cast<int> (rendered.size()); ++i)
    {
        const auto t = static_cast<double> (i) * 2.0 * pi * hz / rate;
        sine += std::sin (t) * rendered[static_cast<std::size_t> (i)];
        cosine += std::cos (t) * rendered[static_cast<std::size_t> (i)];
    }

    return -std::atan2 (cosine, sine) / (2.0 * pi * hz / rate);
}
#endif

struct Row
{
    const char* label;
    BlockTiming timing;
    int stages;
};

void printRow (const Row& row, double rate, int blockSize)
{
    const auto blockMs = static_cast<double> (blockSize) * 1000.0 / rate;
    const auto budgetUs = blockMs * 1000.0;
    const auto shareMean = row.timing.meanMicroseconds / budgetUs * 100.0;
    const auto shareP99 = row.timing.p99Microseconds / budgetUs * 100.0;
    const auto rtMult = budgetUs / std::max (1.0e-6, row.timing.medianMicroseconds);
    const auto nsPerSample = row.timing.medianMicroseconds * 1000.0
                             / static_cast<double> (blockSize);

    std::printf ("  %-24s mean %7.1f  med %7.1f  p95 %7.1f  p99 %7.1f us"
                 "  (%5.2f%% / %5.2f%% core, %6.1fx RT, %6.1f ns/smp, alloc %llu/%llu)\n",
                 row.label,
                 row.timing.meanMicroseconds,
                 row.timing.medianMicroseconds,
                 row.timing.p95Microseconds,
                 row.timing.p99Microseconds,
                 shareMean,
                 shareP99,
                 rtMult,
                 nsPerSample,
                 static_cast<unsigned long long> (row.timing.allocCount),
                 static_cast<unsigned long long> (row.timing.freeCount));
}

template <typename Fn>
int measureImpulseLag (int totalSamples, int blockSize, Fn&& processBlockFn)
{
    int peakIdx = 0;
    float peakVal = 0.0f;
    bool sent = false;
    juce::AudioBuffer<float> buf (2, blockSize);
    for (int pos = 0; pos < totalSamples; pos += blockSize)
    {
        buf.clear();
        if (! sent)
        {
            buf.setSample (0, 0, 1.0f);
            buf.setSample (1, 0, 1.0f);
            sent = true;
        }
        processBlockFn (buf);
        for (int i = 0; i < blockSize; ++i)
        {
            const float v = std::max (std::abs (buf.getSample (0, i)),
                                      std::abs (buf.getSample (1, i)));
            if (v > peakVal)
            {
                peakVal = v;
                peakIdx = pos + i;
            }
        }
    }
    return peakIdx;
}

void printHiirComparison (const std::vector<Row>& juceRows, double rate, int blockSize)
{
   #if J37_HAS_HIIR
    std::printf ("\nHIIR chain through j37::Oversampler (up + down, stereo)\n");
    std::vector<Row> hiirRows;
    for (const auto& juceRow : juceRows)
    {
        const auto ratio = 1 << juceRow.stages;
        const auto timing = measureHiirChainAlone (rate, blockSize, ratio);
        hiirRows.push_back ({ juceRow.label, timing, juceRow.stages });
        printRow (hiirRows.back(), rate, blockSize);
        std::printf ("                           reported latency %.3f, measured %.3f samples\n",
                     timing.latencySamples, measureHiirLatency (rate, blockSize, ratio));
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
    juce::ignoreUnused (juceRows, rate, blockSize);
   #endif
}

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
            const auto engineUs = row.timing.medianMicroseconds
                                - oversamplerRow.timing.medianMicroseconds;

            std::printf ("  %-4s filters %6.1f us of %7.1f us  (%5.1f %%)"
                         "  tape engine %7.1f us\n",
                         row.label,
                         oversamplerRow.timing.medianMicroseconds,
                         row.timing.medianMicroseconds,
                         share,
                         engineUs);
        }
    }
}

void printModuleRow (const char* label, const BlockTiming& t, double rate, int blockSize,
                     int declaredLag, int measuredLag)
{
    const auto budgetUs = static_cast<double> (blockSize) * 1.0e6 / rate;
    const auto pctMean = t.meanMicroseconds / budgetUs * 100.0;
    const auto pctP99 = t.p99Microseconds / budgetUs * 100.0;
    std::printf ("  %-24s mean %6.2f  med %6.2f  p95 %6.2f  p99 %6.2f us"
                 "  (%5.2f%% / %5.2f%%)  alloc %llu/%llu  lag %d/%d smp\n",
                 label,
                 t.meanMicroseconds,
                 t.medianMicroseconds,
                 t.p95Microseconds,
                 t.p99Microseconds,
                 pctMean,
                 pctP99,
                 static_cast<unsigned long long> (t.allocCount),
                 static_cast<unsigned long long> (t.freeCount),
                 measuredLag,
                 declaredLag);
}

class DummyNode final : public mibox::ChainNode
{
public:
    void prepare (double, int, int) override {}
    void reset() noexcept override {}
    void process (mibox::ProcessContext& ctx) noexcept override
    {
        auto* p = ctx.audio.getWritePointer (0);
        p[0] = p[0];
    }
};

void runSweep()
{
    constexpr double sweepRate = 48000.0;
    constexpr int sweepBlock = 256;

    std::printf ("=== STAGE 0 BASELINE SWEEP ===\n\n");

    // 1. Rate x block sweep on FirstAudioProcessor (oversampling OFF)
    const double rates[] = { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 };
    const int blocks[] = { 64, 256, 512, 1024 };

    std::printf ("1. FirstAudioProcessor rate x block sweep (oversampling OFF, mix 100%%, stereo)\n");
    for (double r : rates)
    {
        for (int b : blocks)
        {
            const auto t = measureProcessBlock (r, b, 0, sweepWarmupBlocks, sweepMeasuredBlocks);
            char label[64];
            std::snprintf (label, sizeof (label), "%.1f kHz / %d", r * 0.001, b);
            printRow ({ label, t, 0 }, r, b);
        }
    }

    // 2. Processor impulse lag across oversampling factors at 48 kHz / 256
    std::printf ("\n2. FirstAudioProcessor impulse lag vs getLatencySamples() (48 kHz / 256)\n");
    const struct { const char* name; int param; } osFactors[] = {
        { "OFF", 0 }, { "2x", 1 }, { "4x", 2 }, { "8x", 3 }
    };
    for (const auto& f : osFactors)
    {
        FirstAudioProcessor proc;
        proc.setChainState (mibox::makeEmptyChainState());
        setRaw (proc, "bypass", 0.0f);
        setRaw (proc, "mix", 100.0f);
        setRaw (proc, "transport", 1.0f);
        setRaw (proc, "oversampling", static_cast<float> (f.param));
        proc.setPlayConfigDetails (2, 2, sweepRate, sweepBlock);
        proc.prepareToPlay (sweepRate, sweepBlock);
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> prime (2, sweepBlock);
        prime.clear();
        proc.processBlock (prime, midi);
        const int lag = measureImpulseLag (4096, sweepBlock, [&] (juce::AudioBuffer<float>& buf)
        {
            proc.processBlock (buf, midi);
        });
        std::printf ("  %-4s reported %d (req %d) smp, measured peak lag %d smp\n",
                     f.name, proc.getLatencySamples(), proc.getRequestedLatencySamples(), lag);
    }

    // 3. Per-module isolated V1 benchmarks at 48 kHz / 256
    std::printf ("\n3. Per-module isolated V1 benchmarks (48 kHz / 256, stereo)\n");
    juce::AudioBuffer<float> source (2, sweepBlock);
    fillProgramme (source, sweepRate);
    juce::AudioBuffer<float> work (2, sweepBlock);

    // 3a. ParametricEq (12 bands enabled, 4 dynamic)
    {
        mibox::ParametricEq eq;
        eq.prepare (sweepRate);
        auto p = mibox::ParametricEqParams::makeDefault();
        p.activeBands = 12;
        const float freqs[12] = { 35.0f, 80.0f, 160.0f, 320.0f, 640.0f, 1200.0f,
                                  2400.0f, 4000.0f, 6500.0f, 9500.0f, 13000.0f, 17500.0f };
        for (std::size_t i = 0; i < 12; ++i)
        {
            p.bands[i].enabled = true;
            p.bands[i].freqHz = freqs[i];
            p.bands[i].gainDb = (i % 2 == 0) ? 2.5f : -2.0f;
            p.bands[i].q = 1.2f;
            if (i >= 2 && i <= 5)
            {
                p.bands[i].dynRangeDb = -6.0f;
                p.bands[i].dynThresholdDb = -24.0f;
            }
        }
        eq.setParams (p, true);
        const auto t = runTimedLoopRefilled (source, work, sweepWarmupBlocks, sweepMeasuredBlocks,
            [&] (juce::AudioBuffer<float>& buf)
            {
                float* ptrs[2] = { buf.getWritePointer (0), buf.getWritePointer (1) };
                eq.processBlock (ptrs, 2, sweepBlock);
            });
        eq.reset();
        const int lag = measureImpulseLag (1024, sweepBlock, [&] (juce::AudioBuffer<float>& buf)
        {
            float* ptrs[2] = { buf.getWritePointer (0), buf.getWritePointer (1) };
            eq.processBlock (ptrs, 2, sweepBlock);
        });
        printModuleRow ("ParametricEq (12b/4dyn)", t, sweepRate, sweepBlock, 0, lag);
    }

    // 3b. StandardCompressor (stereo-linked)
    {
        StandardCompressor compL;
        const auto coeffs = StandardCompressor::makeCoefficients (
            static_cast<float> (sweepRate), 10.0f, 100.0f);
        const auto t = runTimedLoopRefilled (source, work, sweepWarmupBlocks, sweepMeasuredBlocks,
            [&] (juce::AudioBuffer<float>& buf)
            {
                auto* l = buf.getWritePointer (0);
                auto* r = buf.getWritePointer (1);
                for (int i = 0; i < sweepBlock; ++i)
                {
                    const float side = std::max (std::abs (l[i]), std::abs (r[i]));
                    (void) compL.process (side, -18.0f, 4.0f, 6.0f, 0.0f, coeffs);
                    l[i] *= compL.gain;
                    r[i] *= compL.gain;
                }
            });
        compL.reset();
        const int lag = measureImpulseLag (1024, sweepBlock, [&] (juce::AudioBuffer<float>& buf)
        {
            auto* l = buf.getWritePointer (0);
            auto* r = buf.getWritePointer (1);
            for (int i = 0; i < sweepBlock; ++i)
            {
                const float side = std::max (std::abs (l[i]), std::abs (r[i]));
                (void) compL.process (side, -18.0f, 4.0f, 6.0f, 0.0f, coeffs);
                l[i] *= compL.gain;
                r[i] *= compL.gain;
            }
        });
        printModuleRow ("StandardCompressor", t, sweepRate, sweepBlock, 0, lag);
    }

    // 3c. LimiterProcessor (0 ms and 5 ms True Peak)
    for (int modeIdx = 0; modeIdx < 2; ++modeIdx)
    {
        j37dsp::LimiterProcessor lim;
        lim.prepare (sweepRate);
        j37dsp::LimiterProcessor::Settings s;
        s.inputGainDb = 6.0f;
        s.ceilingDb = -0.3f;
        s.lookaheadMs = (modeIdx == 0) ? 0.0f : 5.0f;
        s.mode = j37dsp::LimiterProcessor::Mode::truePeak;
        const auto c = j37dsp::LimiterProcessor::computeBlockCoeffs (sweepRate, s);
        const auto t = runTimedLoopRefilled (source, work, sweepWarmupBlocks, sweepMeasuredBlocks,
            [&] (juce::AudioBuffer<float>& buf)
            {
                auto* l = buf.getWritePointer (0);
                auto* r = buf.getWritePointer (1);
                for (int i = 0; i < sweepBlock; ++i)
                    lim.processFrame (l[i], r[i], 2, s, 1.0f, c);
            });
        lim.reset();
        const int lag = measureImpulseLag (1024, sweepBlock, [&] (juce::AudioBuffer<float>& buf)
        {
            auto* l = buf.getWritePointer (0);
            auto* r = buf.getWritePointer (1);
            for (int i = 0; i < sweepBlock; ++i)
                lim.processFrame (l[i], r[i], 2, s, 1.0f, c);
        });
        printModuleRow (modeIdx == 0 ? "Limiter TP (0 ms)" : "Limiter TP (5 ms)",
                        t, sweepRate, sweepBlock,
                        j37dsp::LimiterProcessor::lookaheadSamplesFor (sweepRate, s.lookaheadMs),
                        lag);
    }

    // 3d. ClipperProcessor (Hard and Soft Tanh)
    for (int modeIdx = 0; modeIdx < 2; ++modeIdx)
    {
        j37dsp::ClipperProcessor clip;
        clip.prepare (sweepRate);
        j37dsp::ClipperProcessor::Settings s;
        s.driveDb = 6.0f;
        s.ceilingDb = -1.0f;
        s.softMode = (modeIdx == 1);
        s.curve = j37dsp::ClipperProcessor::SoftCurve::tanhCurve;
        const auto c = j37dsp::ClipperProcessor::computeBlockCoeffs (sweepRate, s);
        const auto t = runTimedLoopRefilled (source, work, sweepWarmupBlocks, sweepMeasuredBlocks,
            [&] (juce::AudioBuffer<float>& buf)
            {
                auto* l = buf.getWritePointer (0);
                auto* r = buf.getWritePointer (1);
                for (int i = 0; i < sweepBlock; ++i)
                    clip.processFrame (l[i], r[i], 2, s, 1.0f, c);
            });
        clip.reset();
        const int lag = measureImpulseLag (1024, sweepBlock, [&] (juce::AudioBuffer<float>& buf)
        {
            auto* l = buf.getWritePointer (0);
            auto* r = buf.getWritePointer (1);
            for (int i = 0; i < sweepBlock; ++i)
                clip.processFrame (l[i], r[i], 2, s, 1.0f, c);
        });
        printModuleRow (modeIdx == 0 ? "Clipper (Hard)" : "Clipper (Soft Tanh)",
                        t, sweepRate, sweepBlock, 0, lag);
    }

    // 3e. SaturationModuleStage (Valve)
    {
        mibox::SaturationModuleStage sat (mibox::SaturationFlavor::valve);
        sat.prepare (static_cast<float> (sweepRate));
        const auto t = runTimedLoopRefilled (source, work, sweepWarmupBlocks, sweepMeasuredBlocks,
            [&] (juce::AudioBuffer<float>& buf)
            {
                auto* l = buf.getWritePointer (0);
                auto* r = buf.getWritePointer (1);
                for (int i = 0; i < sweepBlock; ++i)
                {
                    l[i] = sat.processSample (0, l[i], 0.65f, 0.5f, 0.6f, 1.0f);
                    r[i] = sat.processSample (1, r[i], 0.65f, 0.5f, 0.6f, 1.0f);
                }
            });
        sat.reset();
        const int lag = measureImpulseLag (1024, sweepBlock, [&] (juce::AudioBuffer<float>& buf)
        {
            auto* l = buf.getWritePointer (0);
            auto* r = buf.getWritePointer (1);
            for (int i = 0; i < sweepBlock; ++i)
            {
                l[i] = sat.processSample (0, l[i], 0.65f, 0.5f, 0.6f, 1.0f);
                r[i] = sat.processSample (1, r[i], 0.65f, 0.5f, 0.6f, 1.0f);
            }
        });
        printModuleRow ("Saturation (Valve)", t, sweepRate, sweepBlock, 0, lag);
    }

    // 3f. TransientShaper
    {
        TransientShaper tsL, tsR;
        const float srF = static_cast<float> (sweepRate);
        const float fastC = 1.0f - std::exp (-1.0f / (srF * 0.002f));
        const float slowC = 1.0f - std::exp (-1.0f / (srF * 0.050f));
        const float gainC = 1.0f - std::exp (-1.0f / (srF * 0.005f));
        const auto t = runTimedLoopRefilled (source, work, sweepWarmupBlocks, sweepMeasuredBlocks,
            [&] (juce::AudioBuffer<float>& buf)
            {
                auto* l = buf.getWritePointer (0);
                auto* r = buf.getWritePointer (1);
                for (int i = 0; i < sweepBlock; ++i)
                {
                    l[i] = tsL.process (l[i], 0.5f, -0.3f, fastC, slowC, gainC);
                    r[i] = tsR.process (r[i], 0.5f, -0.3f, fastC, slowC, gainC);
                }
            });
        tsL.reset();
        tsR.reset();
        const int lag = measureImpulseLag (1024, sweepBlock, [&] (juce::AudioBuffer<float>& buf)
        {
            auto* l = buf.getWritePointer (0);
            auto* r = buf.getWritePointer (1);
            for (int i = 0; i < sweepBlock; ++i)
            {
                l[i] = tsL.process (l[i], 0.5f, -0.3f, fastC, slowC, gainC);
                r[i] = tsR.process (r[i], 0.5f, -0.3f, fastC, slowC, gainC);
            }
        });
        printModuleRow ("TransientShaper", t, sweepRate, sweepBlock, 0, lag);
    }

    // 3g. RiderProcessor (LUFS auto mode)
    {
        j37dsp::RiderProcessor rider;
        rider.prepare (sweepRate);
        j37dsp::RiderProcessor::Settings s;
        s.autoEnabled = true;
        s.mode = j37dsp::RiderProcessor::MeasureMode::lufs;
        const float alpha = j37dsp::RiderProcessor::makeAutoAlpha (static_cast<float> (sweepRate), 0.5f);
        const auto t = runTimedLoopRefilled (source, work, sweepWarmupBlocks, sweepMeasuredBlocks,
            [&] (juce::AudioBuffer<float>& buf)
            {
                auto* l = buf.getWritePointer (0);
                auto* r = buf.getWritePointer (1);
                for (int i = 0; i < sweepBlock; ++i)
                    rider.processFrame (l[i], r[i], 2, s, 1.0f, alpha);
            });
        rider.reset();
        const int lag = measureImpulseLag (1024, sweepBlock, [&] (juce::AudioBuffer<float>& buf)
        {
            auto* l = buf.getWritePointer (0);
            auto* r = buf.getWritePointer (1);
            for (int i = 0; i < sweepBlock; ++i)
                rider.processFrame (l[i], r[i], 2, s, 1.0f, alpha);
        });
        printModuleRow ("Rider (LUFS auto)", t, sweepRate, sweepBlock, 0, lag);
    }

    // 3h. FxDynamics stages
    {
        j37dsp::fx::Gate gate;
        gate.prepare (sweepRate);
        const auto t = runTimedLoopRefilled (source, work, sweepWarmupBlocks, sweepMeasuredBlocks,
            [&] (juce::AudioBuffer<float>& buf)
            {
                auto* l = buf.getWritePointer (0);
                auto* r = buf.getWritePointer (1);
                for (int i = 0; i < sweepBlock; ++i)
                    gate.process (l[i], r[i], 0.5f);
            });
        printModuleRow ("FxDynamics::Gate", t, sweepRate, sweepBlock, 0, 0);
    }
    {
        j37dsp::fx::DeEsser de;
        de.prepare (sweepRate);
        const auto t = runTimedLoopRefilled (source, work, sweepWarmupBlocks, sweepMeasuredBlocks,
            [&] (juce::AudioBuffer<float>& buf)
            {
                auto* l = buf.getWritePointer (0);
                auto* r = buf.getWritePointer (1);
                for (int i = 0; i < sweepBlock; ++i)
                    de.process (l[i], r[i], 0.6f);
            });
        printModuleRow ("FxDynamics::DeEsser", t, sweepRate, sweepBlock, 0, 0);
    }
    {
        j37dsp::fx::DeHarsh dh;
        dh.prepare (sweepRate);
        const auto t = runTimedLoopRefilled (source, work, sweepWarmupBlocks, sweepMeasuredBlocks,
            [&] (juce::AudioBuffer<float>& buf)
            {
                auto* l = buf.getWritePointer (0);
                auto* r = buf.getWritePointer (1);
                for (int i = 0; i < sweepBlock; ++i)
                    dh.process (l[i], r[i], 0.6f);
            });
        printModuleRow ("FxDynamics::DeHarsh", t, sweepRate, sweepBlock, 0, 0);
    }
    {
        j37dsp::fx::DeBox db;
        db.prepare (sweepRate);
        const auto t = runTimedLoopRefilled (source, work, sweepWarmupBlocks, sweepMeasuredBlocks,
            [&] (juce::AudioBuffer<float>& buf)
            {
                auto* l = buf.getWritePointer (0);
                auto* r = buf.getWritePointer (1);
                for (int i = 0; i < sweepBlock; ++i)
                    db.process (l[i], r[i], 0.6f);
            });
        printModuleRow ("FxDynamics::DeBox", t, sweepRate, sweepBlock, 0, 0);
    }
    {
        j37dsp::fx::MouthDeClick md;
        md.prepare (sweepRate);
        const auto t = runTimedLoopRefilled (source, work, sweepWarmupBlocks, sweepMeasuredBlocks,
            [&] (juce::AudioBuffer<float>& buf)
            {
                auto* l = buf.getWritePointer (0);
                auto* r = buf.getWritePointer (1);
                for (int i = 0; i < sweepBlock; ++i)
                    md.process (l[i], r[i], 0.6f);
            });
        printModuleRow ("FxDynamics::MouthDeClick", t, sweepRate, sweepBlock, 0, 0);
    }
    {
        j37dsp::fx::AntiSpike as;
        as.prepare (sweepRate);
        const auto t = runTimedLoopRefilled (source, work, sweepWarmupBlocks, sweepMeasuredBlocks,
            [&] (juce::AudioBuffer<float>& buf)
            {
                auto* l = buf.getWritePointer (0);
                auto* r = buf.getWritePointer (1);
                for (int i = 0; i < sweepBlock; ++i)
                    as.process (l[i], r[i], 0.6f);
            });
        printModuleRow ("FxDynamics::AntiSpike", t, sweepRate, sweepBlock, 0, 0);
    }
    {
        j37dsp::fx::MultibandCompressor mb;
        mb.prepare (sweepRate);
        j37dsp::fx::MultibandCompressor::Settings s;
        s.upward = 0.4f;
        const auto t = runTimedLoopRefilled (source, work, sweepWarmupBlocks, sweepMeasuredBlocks,
            [&] (juce::AudioBuffer<float>& buf)
            {
                auto* l = buf.getWritePointer (0);
                auto* r = buf.getWritePointer (1);
                for (int i = 0; i < sweepBlock; ++i)
                    mb.process (l[i], r[i], s);
            });
        printModuleRow ("FxDynamics::Multiband", t, sweepRate, sweepBlock, 0, 0);
    }

    // 3i. CorrectorStage
    {
        CorrectorStage corr;
        corr.prepare (sweepRate, 2);
        const float ratios[2] = { 1.05946f, 1.05946f };
        const int hints[2] = { 218, 218 };
        const auto t = runTimedLoopRefilled (source, work, sweepWarmupBlocks, sweepMeasuredBlocks,
            [&] (juce::AudioBuffer<float>& buf)
            {
                auto* l = buf.getWritePointer (0);
                auto* r = buf.getWritePointer (1);
                for (int i = 0; i < sweepBlock; ++i)
                {
                    float frame[2] = { l[i], r[i] };
                    corr.processFrame (frame, ratios, hints, 2);
                    l[i] = frame[0];
                    r[i] = frame[1];
                }
            });
        corr.reset();
        const int lag = measureImpulseLag (2048, sweepBlock, [&] (juce::AudioBuffer<float>& buf)
        {
            auto* l = buf.getWritePointer (0);
            auto* r = buf.getWritePointer (1);
            for (int i = 0; i < sweepBlock; ++i)
            {
                float frame[2] = { l[i], r[i] };
                corr.processFrame (frame, ratios, hints, 2);
                l[i] = frame[0];
                r[i] = frame[1];
            }
        });
        printModuleRow ("CorrectorStage", t, sweepRate, sweepBlock, corr.latencyFrames(), lag);
    }

    // 3j. DattorroRoom
    {
        DattorroRoom room;
        room.prepare (sweepRate);
        DattorroRoom::Settings s;
        s.size = 0.65f;
        s.mix = 1.0f;
        const auto t = runTimedLoopRefilled (source, work, sweepWarmupBlocks, sweepMeasuredBlocks,
            [&] (juce::AudioBuffer<float>& buf)
            {
                auto* l = buf.getWritePointer (0);
                auto* r = buf.getWritePointer (1);
                for (int i = 0; i < sweepBlock; ++i)
                {
                    float frame[2] = { l[i], r[i] };
                    room.processFrame (frame, 2, s);
                    l[i] = frame[0];
                    r[i] = frame[1];
                }
            });
        room.reset();
        const int lag = measureImpulseLag (4096, sweepBlock, [&] (juce::AudioBuffer<float>& buf)
        {
            auto* l = buf.getWritePointer (0);
            auto* r = buf.getWritePointer (1);
            for (int i = 0; i < sweepBlock; ++i)
            {
                float frame[2] = { l[i], r[i] };
                room.processFrame (frame, 2, s);
                l[i] = frame[0];
                r[i] = frame[1];
            }
        });
        printModuleRow ("DattorroRoom", t, sweepRate, sweepBlock, 0, lag);
    }

    // 3k. AntiResonantProcessor (active Soothe-style spectral suppressor)
    {
        j37dsp::AntiResonantProcessor ares;
        ares.prepare (sweepRate);
        j37dsp::AntiResonantProcessor::Settings s;
        s.depth01 = 0.5f;
        s.selectivity01 = 0.5f;
        s.sharpness01 = 0.55f;
        s.mix01 = 1.0f;
        const auto t = runTimedLoopRefilled (source, work, sweepWarmupBlocks, sweepMeasuredBlocks,
            [&] (juce::AudioBuffer<float>& buf)
            {
                ares.processBlock (buf.getWritePointer (0), buf.getWritePointer (1), sweepBlock, s);
            });
        ares.reset();
        const int lag = measureImpulseLag (4096, sweepBlock, [&] (juce::AudioBuffer<float>& buf)
        {
            ares.processBlock (buf.getWritePointer (0), buf.getWritePointer (1), sweepBlock, s);
        });
        printModuleRow ("AntiResonant (50%)", t, sweepRate, sweepBlock,
                        ares.getLatencySamples (s.depth01, s.deltaListen), lag);
    }

    // 3l. GateProcessor (0 ms and 5 ms lookahead)
    for (int modeIdx = 0; modeIdx < 2; ++modeIdx)
    {
        j37dsp::GateProcessor gate;
        gate.prepare (sweepRate);
        j37dsp::GateProcessor::Settings s;
        s.thresholdDb = -24.0f;
        s.rangeDb = -40.0f;
        s.lookaheadMs = (modeIdx == 0) ? 0.0f : 5.0f;
        const auto c = j37dsp::GateProcessor::computeBlockCoeffs (sweepRate, s);
        const auto t = runTimedLoopRefilled (source, work, sweepWarmupBlocks, sweepMeasuredBlocks,
            [&] (juce::AudioBuffer<float>& buf)
            {
                auto* l = buf.getWritePointer (0);
                auto* r = buf.getWritePointer (1);
                for (int i = 0; i < sweepBlock; ++i)
                    gate.processFrame (l[i], r[i], 2, s, 1.0f, c);
            });
        gate.reset();
        const int lag = measureImpulseLag (2048, sweepBlock, [&] (juce::AudioBuffer<float>& buf)
        {
            auto* l = buf.getWritePointer (0);
            auto* r = buf.getWritePointer (1);
            for (int i = 0; i < sweepBlock; ++i)
                gate.processFrame (l[i], r[i], 2, s, 1.0f, c);
        });
        printModuleRow (modeIdx == 0 ? "GateProcessor (0 ms)" : "GateProcessor (5 ms)",
                        t, sweepRate, sweepBlock,
                        j37dsp::GateProcessor::lookaheadSamplesFor (sweepRate, s.lookaheadMs),
                        lag);
    }

    // 3m. MultibandDynamics (Pro-MB 6-band and OTT 3-band)
    {
        j37dsp::MultibandDynamics mb;
        mb.prepare (sweepRate);
        j37dsp::MultibandDynamics::Settings s;
        s.mode = j37dsp::MultibandDynamics::Mode::precision;
        s.numBands = 6;
        s.crossoversHz = { 80.0f, 250.0f, 900.0f, 3000.0f, 8000.0f };
        for (std::size_t b = 0; b < 6; ++b)
        {
            s.bands[b].enabled = true;
            s.bands[b].thresholdDb = -18.0f;
            s.bands[b].ratio = 3.0f;
        }
        const auto t = runTimedLoopRefilled (source, work, sweepWarmupBlocks, sweepMeasuredBlocks,
            [&] (juce::AudioBuffer<float>& buf)
            {
                mb.processBlock (buf.getWritePointer (0), buf.getWritePointer (1), sweepBlock, s);
            });
        mb.reset();
        const int lag = measureImpulseLag (1024, sweepBlock, [&] (juce::AudioBuffer<float>& buf)
        {
            mb.processBlock (buf.getWritePointer (0), buf.getWritePointer (1), sweepBlock, s);
        });
        printModuleRow ("MultibandDyn (6b MB)", t, sweepRate, sweepBlock, 0, lag);
    }
    {
        j37dsp::MultibandDynamics ott;
        ott.prepare (sweepRate);
        const auto s = j37dsp::MultibandDynamics::makeExpressiveSettings (1.0f, 0.7f, 0.7f, 1.0f);
        const auto t = runTimedLoopRefilled (source, work, sweepWarmupBlocks, sweepMeasuredBlocks,
            [&] (juce::AudioBuffer<float>& buf)
            {
                ott.processBlock (buf.getWritePointer (0), buf.getWritePointer (1), sweepBlock, s);
            });
        ott.reset();
        const int lag = measureImpulseLag (1024, sweepBlock, [&] (juce::AudioBuffer<float>& buf)
        {
            ott.processBlock (buf.getWritePointer (0), buf.getWritePointer (1), sweepBlock, s);
        });
        printModuleRow ("MultibandDyn (3b OTT)", t, sweepRate, sweepBlock, 0, lag);
    }

    // 4. Denormal-decay tail benchmark (hot impulse -> 256 blocks exact silence)
    std::printf ("\n4. Denormal-decay silent-tail benchmark (48 kHz / 256, 256 silent blocks)\n");
    auto runDecay = [] (const char* name, auto&& processFn)
    {
        juce::AudioBuffer<float> buf (2, sweepBlock);
        buf.clear();
        buf.setSample (0, 0, 1.0f);
        buf.setSample (1, 0, 1.0f);
        processFn (buf);

        std::vector<double> times;
        times.reserve (256);
        for (int b = 0; b < 256; ++b)
        {
            buf.clear();
            const auto start = Clock::now();
            processFn (buf);
            const auto stop = Clock::now();
            times.push_back (std::chrono::duration<double, std::micro> (stop - start).count());
        }
        const double mean = meanOf (times);
        std::sort (times.begin(), times.end());
        const double p99 = percentileSorted (times, 0.99);
        std::printf ("  %-24s mean %7.2f us  p99 %7.2f us\n", name, mean, p99);
    };
    {
        mibox::ParametricEq eq;
        eq.prepare (sweepRate);
        auto p = mibox::ParametricEqParams::makeDefault();
        p.activeBands = 12;
        for (std::size_t i = 0; i < 12; ++i)
        {
            p.bands[i].enabled = true;
            p.bands[i].freqHz = 80.0f + static_cast<float> (i) * 800.0f;
            p.bands[i].gainDb = 6.0f;
            p.bands[i].q = 8.0f;
        }
        eq.setParams (p, true);
        runDecay ("ParametricEq (Q=8)", [&] (juce::AudioBuffer<float>& buf)
        {
            float* ptrs[2] = { buf.getWritePointer (0), buf.getWritePointer (1) };
            eq.processBlock (ptrs, 2, sweepBlock);
        });
    }
    {
        DattorroRoom room;
        room.prepare (sweepRate);
        DattorroRoom::Settings s;
        s.size = 0.85f;
        s.mix = 1.0f;
        runDecay ("DattorroRoom (size 0.85)", [&] (juce::AudioBuffer<float>& buf)
        {
            auto* l = buf.getWritePointer (0);
            auto* r = buf.getWritePointer (1);
            for (int i = 0; i < sweepBlock; ++i)
            {
                float frame[2] = { l[i], r[i] };
                room.processFrame (frame, 2, s);
                l[i] = frame[0];
                r[i] = frame[1];
            }
        });
    }
    {
        FirstAudioProcessor proc;
        proc.setPlayConfigDetails (2, 2, sweepRate, sweepBlock);
        proc.prepareToPlay (sweepRate, sweepBlock);
        setRaw (proc, "bypass", 0.0f);
        setRaw (proc, "mix", 100.0f);
        setRaw (proc, "transport", 1.0f);
        setRaw (proc, "oversampling", 0.0f);
        juce::MidiBuffer midi;
        runDecay ("FirstAudioProcessor", [&] (juce::AudioBuffer<float>& buf)
        {
            proc.processBlock (buf, midi);
        });
    }

    // 5. Rapid GraphSwapController stress test (256 swaps)
    std::printf ("\n5. Rapid GraphSwapController swap stress (256 swaps, 48 kHz / 256)\n");
    {
        DummyNode nodeA, nodeB;
        mibox::GraphSwapController ctrl;
        ctrl.prepare (sweepBlock, 2);

        juce::AudioBuffer<float> buf (2, sweepBlock);
        fillProgramme (buf, sweepRate);
        mibox::ProcessContext ctx { buf, nullptr, nullptr, sweepRate, 120.0, true };

        std::vector<double> times;
        times.reserve (256);
        std::uint64_t totalAllocs = 0;
        std::uint64_t totalFrees = 0;

        for (int i = 0; i < 256; ++i)
        {
            auto g = std::make_unique<mibox::ChainGraph>();
            g->setNodes ({ (i % 2 == 0) ? &nodeA : &nodeB });
            ctrl.publishGraph (std::move (g));

            resetAllocCounters();
            double elapsedUs = 0.0;
            {
                AllocScope scope;
                const auto start = Clock::now();
                ctrl.process (ctx);
                const auto stop = Clock::now();
                elapsedUs = std::chrono::duration<double, std::micro> (stop - start).count();
            }
            totalAllocs += gAudioAllocCount;
            totalFrees += gAudioFreeCount;
            times.push_back (elapsedUs);

            if ((i + 1) % 16 == 0)
                ctrl.reclaimRetired();
        }
        ctrl.reclaimRetired();

        const double mean = meanOf (times);
        std::sort (times.begin(), times.end());
        const double p99 = percentileSorted (times, 0.99);
        std::printf ("  GraphSwapController      mean %7.2f us  p99 %7.2f us"
                     "  audio alloc %llu/%llu\n",
                     mean, p99,
                     static_cast<unsigned long long> (totalAllocs),
                     static_cast<unsigned long long> (totalFrees));
    }

    std::printf ("\nPeak RSS: %.2f MB\n", getPeakRssMegabytes());
    std::printf ("sweep done\n");
}
} // namespace

int main (int argc, char** argv)
{
    double sessionRate = defaultSessionRate;
    int blockSize = defaultBlockSize;
    bool sweepMode = false;

    for (int i = 1; i < argc; ++i)
    {
        const std::string arg = argv[i];
        if (arg == "--sweep")
        {
            sweepMode = true;
        }
        else if (arg == "--rate" && i + 1 < argc)
        {
            sessionRate = std::max (8000.0, std::atof (argv[++i]));
        }
        else if (arg == "--block" && i + 1 < argc)
        {
            blockSize = std::max (16, std::atoi (argv[++i]));
        }
        else
        {
            std::printf ("Unknown argument: %s\n", arg.c_str());
            return 1;
        }
    }

    if (sweepMode)
    {
        runSweep();
        return 0;
    }

    std::printf ("processBlock, stereo, %d samples, %.0f Hz, %d blocks\n\n",
                 blockSize, sessionRate, defaultMeasuredBlocks);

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
        const auto timing = measureProcessBlock (sessionRate, blockSize, factorCase.parameterValue);
        if (! std::isfinite (timing.medianMicroseconds) || timing.medianMicroseconds <= 0.0)
        {
            std::printf ("FAIL: %s produced no measurable block\n", factorCase.label);
            return 1;
        }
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
        printRow (row, sessionRate, blockSize);

    std::printf ("\nbare juce::dsp::Oversampling (up + down, no tape engine)\n");
    std::vector<Row> oversamplerRows;
    for (const auto& factorCase : factors)
    {
        if (factorCase.stages == 0)
            continue;
        const auto timing = measureOversamplerAlone (sessionRate, blockSize, factorCase.stages);
        oversamplerRows.push_back ({ factorCase.label, timing, factorCase.stages });
        printRow (oversamplerRows.back(), sessionRate, blockSize);
        std::printf ("                           filter latency %.0f samples at the session rate\n",
                     timing.latencySamples);
    }

    printHiirComparison (oversamplerRows, sessionRate, blockSize);
    printFilterShares (rows, oversamplerRows);

    std::printf ("\n8x at 96 kHz (768 kHz engine rate)\n");
    const auto heavy = measureProcessBlock (96000.0, blockSize, 3);
    printRow ({ "8x / 96k", heavy, 3 }, 96000.0, blockSize);
    std::printf ("\nPeak RSS: %.2f MB\n", getPeakRssMegabytes());
    std::printf ("\ndone\n");
    return 0;
}
