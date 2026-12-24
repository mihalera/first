// =============================================================================
//  The oversampling seam: one interface, two filter chains.
//
//  The plugin resamples through Laurent de Soras's HIIR library, behind the
//  same five calls `juce::dsp::Oversampling` offers, so the two chains can be
//  measured through exactly the same `processBlock` rather than compared from
//  memory. HIIR is the default chain; the JUCE chain is still here behind
//  `J37_OVERSAMPLER=JUCE` for a whole build, and `j37::OversamplingBackend::juce`
//  per object - which is what tests/processor_profile.cpp uses to time both in
//  ONE binary. A build whose checkout has no HIIR headers runs JUCE in either
//  case (see chooseBackend below); the default flip and its reasons are recorded in
//  docs/oversampler-null-test.md and tests/processor_profile.cpp.
//
//  Why the seam exists at all: HIIR is the same filter family JUCE designs - a
//  two-path polyphase allpass cascade - but its classes are the library's own
//  SIMD kernels. Whether that is worth anything here is a measurement, and
//  docs/library-candidates.md records what it found (the filters are 2.5 % of an
//  8x block; the whole chain is 3.5x real time at 48 kHz and 1.7x at 96 kHz).
//
//  Three things about the HIIR side are not obvious and are load-bearing:
//
//   1. ITS CLASSES ARE TEMPLATED ON THE FILTER ORDER. The order is not a runtime
//      value, so the coefficients are designed at construction and dispatched to
//      a fixed set of instantiations (three to ten coefficients - the specs this
//      file asks for need five to seven).
//
//   2. ITS process_block ASSERTS THAT OUTPUT DOES NOT SIT INSIDE ITS INPUT, and
//      two separately allocated scratch buffers have an arbitrary relative
//      address - so a second `std::vector` would trip that assert at random. All
//      of the buffers therefore live in ONE arena, ordered: the per-channel
//      upsampled region first, then scratch A, then scratch B. Every write is
//      then either below its read (the downsampler's `out_ptr <= in_ptr` branch)
//      or past the end of it (both classes' other branch), by construction.
//
//      ONE case is not, and it is the reason `processSamplesUp` copies at all: a
//      single-stage chain's last stage would have nowhere to write but its own
//      input region, and `out == in` satisfies neither branch of HIIR's assert.
//      Release builds cut the assert, so the loop would silently read samples it
//      had already overwritten - measured as a 2x chain whose output had 19 % too
//      much energy. A one-stage chain therefore ends in scratch and is copied
//      back, which is the only copy this class makes.
//
//   3. ITS DELAY IS QUOTED PER STAGE AT THAT STAGE'S RATE. The reported latency
//      is the sum of each stage's designer phase delay (plus the class's own
//      `_delay`, which is -1 for a downsampler) divided by 2^(stage + 1). The
//      empirical check is in tests/processor_profile.cpp, which prints the
//      measured phase delay of a 30 Hz sine through the chain beside the number
//      this class reports: 2.637 / 3.941 / 4.722 samples at 2x / 4x / 8x, and
//      the formula agrees to three decimals.
//
//  Conventions of Source/DSP/ apply: this header names what its INCLUDER has to
//  have declared rather than including JUCE itself, because a harness compiles
//  every header here against a stand-in with no toolkit on the include path.
//
//    juce_dsp - AudioBlock, Oversampling
//    juce_core - jassert
// =============================================================================
#pragma once

#include "DSP/OptionalLibraries.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <vector>

#if J37_HAS_HIIR
 #include <hiir/PolyphaseIir2Designer.h>

 // One class set per instruction set, and none of them is portable to the
 // others: SSE on x86, NEON on AArch64, the FPU classes everywhere else. The
 // probe in OptionalLibraries.h already required the header this selects, so a
 // target that reaches here has the classes it asks for.
 #if defined (__SSE2__) || defined (_M_X64) || (defined (_M_IX86_FP) && _M_IX86_FP >= 2)
  #include <hiir/Upsampler2xSse.h>
  #include <hiir/Downsampler2xSse.h>
 #elif defined (__ARM_NEON) || defined (__aarch64__)
  #include <hiir/Upsampler2xNeon.h>
  #include <hiir/Downsampler2xNeon.h>
 #else
  #include <hiir/Upsampler2xFpu.h>
  #include <hiir/Downsampler2xFpu.h>
 #endif
#endif

namespace j37
{

/** Which filter chain an `Oversampler` runs. `automatic` is the build's choice -
    `J37_OVERSAMPLER` on the configure line - and is what the plugin uses. The
    other two exist so one binary can time both. */
enum class OversamplingBackend
{
    automatic = 0,
    juce      = 1,
    hiir      = 2,
};

#if J37_HAS_HIIR
namespace hiir_oversampling
{

namespace detail
{

#if defined (__SSE2__) || defined (_M_X64) || (defined (_M_IX86_FP) && _M_IX86_FP >= 2)
template <int NC> using HiirUp   = hiir::Upsampler2xSse<NC>;
template <int NC> using HiirDown = hiir::Downsampler2xSse<NC>;
#elif defined (__ARM_NEON) || defined (__aarch64__)
template <int NC> using HiirUp   = hiir::Upsampler2xNeon<NC>;
template <int NC> using HiirDown = hiir::Downsampler2xNeon<NC>;
#else
template <int NC> using HiirUp   = hiir::Upsampler2xFpu<NC>;
template <int NC> using HiirDown = hiir::Downsampler2xFpu<NC>;
#endif

/** One 2x stage, one channel. The virtual call is per stage per block - eight
    calls for the whole 8x chain - and it is what keeps the coefficient count a
    template parameter instead of a switch inside the sample loop. */
struct UpStage
{
    virtual ~UpStage() = default;

    virtual void setCoefficients (const double* coefficients) = 0;
    virtual void clear() = 0;
    virtual void upsample (float* out, const float* in, int samples) = 0;
    virtual double inherentDelay() const = 0;
};

struct DownStage
{
    virtual ~DownStage() = default;

    virtual void setCoefficients (const double* coefficients) = 0;
    virtual void clear() = 0;
    virtual void downsample (float* out, const float* in, int outSamples) = 0;
    virtual double inherentDelay() const = 0;
};

template <int NC>
struct UpStageImpl final : UpStage
{
    HiirUp<NC> filter;

    void setCoefficients (const double* coefficients) override
    {
        filter.set_coefs (coefficients);
    }

    void clear() override { filter.clear_buffers(); }

    void upsample (float* out, const float* in, int samples) override
    {
        filter.process_block (out, in, samples);
    }

    double inherentDelay() const override { return HiirUp<NC>::_delay; }
};

template <int NC>
struct DownStageImpl final : DownStage
{
    HiirDown<NC> filter;

    void setCoefficients (const double* coefficients) override
    {
        filter.set_coefs (coefficients);
    }

    void clear() override { filter.clear_buffers(); }

    void downsample (float* out, const float* in, int outSamples) override
    {
        filter.process_block (out, in, outSamples);
    }

    double inherentDelay() const override { return HiirDown<NC>::_delay; }
};

/** The instantiations the designer can land on for the specs below. Five to
    seven are what they actually produce at 90/75 dB with these transitions; the
    neighbours are kept so a re-pin of HIIR's designer cannot silently produce a
    chain with a hole in it. A missing order is reported, not guessed. */
inline std::unique_ptr<UpStage> makeUpStage (int order)
{
    switch (order)
    {
        case 3:  return std::make_unique<UpStageImpl<3>>();
        case 4:  return std::make_unique<UpStageImpl<4>>();
        case 5:  return std::make_unique<UpStageImpl<5>>();
        case 6:  return std::make_unique<UpStageImpl<6>>();
        case 7:  return std::make_unique<UpStageImpl<7>>();
        case 8:  return std::make_unique<UpStageImpl<8>>();
        case 9:  return std::make_unique<UpStageImpl<9>>();
        case 10: return std::make_unique<UpStageImpl<10>>();
        default: return {};
    }
}

inline std::unique_ptr<DownStage> makeDownStage (int order)
{
    switch (order)
    {
        case 3:  return std::make_unique<DownStageImpl<3>>();
        case 4:  return std::make_unique<DownStageImpl<4>>();
        case 5:  return std::make_unique<DownStageImpl<5>>();
        case 6:  return std::make_unique<DownStageImpl<6>>();
        case 7:  return std::make_unique<DownStageImpl<7>>();
        case 8:  return std::make_unique<DownStageImpl<8>>();
        case 9:  return std::make_unique<DownStageImpl<9>>();
        case 10: return std::make_unique<DownStageImpl<10>>();
        default: return {};
    }
}

} // namespace detail

/** The HIIR chain: `ratio`-times oversampling, planar float blocks, one filter
    set per channel.

    The specs mirror what the plugin asks JUCE for - `isMaxQuality` and integer
    latency in `PluginProcessor.cpp` - so the comparison is of two implementations
    of one specification rather than of two different filters:

      stage n, up    : 90 + 10n dB stopband, 0.10 transition (0.05 on stage 0)
      stage n, down  : 75 + 10n dB stopband, 0.12 transition (0.06 on stage 0)
*/
class Chain
{
public:
    Chain (size_t numChannels, size_t ratio)
        : channels (numChannels), factor (ratio), capacity (0)
    {
        jassert (factor >= 2);

        while ((static_cast<size_t> (1) << stages) < factor)
            ++stages;

        ups.resize (channels * stages);
        downs.resize (channels * stages);

        double totalLatency = 0.0;
        double divisor = 2.0;

        for (size_t stage = 0; stage < stages; ++stage)
        {
            std::vector<double> upCoefficients (hiir::PolyphaseIir2Designer::_max_order, 0.0);
            const auto upOrder = hiir::PolyphaseIir2Designer::compute_coefs (
                upCoefficients.data(), 90.0 + 10.0 * static_cast<double> (stage),
                (stage == 0 ? 0.05 : 0.10));
            upCoefficients.resize (static_cast<size_t> (upOrder));

            std::vector<double> downCoefficients (hiir::PolyphaseIir2Designer::_max_order, 0.0);
            const auto downOrder = hiir::PolyphaseIir2Designer::compute_coefs (
                downCoefficients.data(), 75.0 + 10.0 * static_cast<double> (stage),
                (stage == 0 ? 0.06 : 0.12));
            downCoefficients.resize (static_cast<size_t> (downOrder));

            for (size_t ch = 0; ch < channels; ++ch)
            {
                const auto idx = ch * stages + stage;
                ups[idx] = detail::makeUpStage (upOrder);
                downs[idx] = detail::makeDownStage (downOrder);

                if (ups[idx] == nullptr || downs[idx] == nullptr)
                {
                    // A designer order outside the dispatch is a bug in this file, not
                    // a property of the audio: say so and leave the chain unusable
                    // rather than process through a filter with no coefficients.
                    jassertfalse;
                    usable = false;
                    return;
                }

                ups[idx]->setCoefficients (upCoefficients.data());
                downs[idx]->setCoefficients (downCoefficients.data());
            }

            const auto upDelay = hiir::PolyphaseIir2Designer::compute_phase_delay (
                upCoefficients.data(), upOrder, 0.0001, false);
            const auto downDelay = hiir::PolyphaseIir2Designer::compute_phase_delay (
                downCoefficients.data(), downOrder, 0.0001, false);

            totalLatency += (upDelay + ups[stage]->inherentDelay()) / divisor;
            totalLatency += (downDelay + downs[stage]->inherentDelay()) / divisor;

            divisor *= 2.0;
        }

        latencySamples = totalLatency;
    }

    /** Sizes the arena. Message thread, before the first block - the same contract
        `juce::dsp::Oversampling::initProcessing` has. */
    void initProcessing (size_t maxSamples)
    {
        if (! usable)
            return;

        capacity = maxSamples * factor;
        arena.assign (channels * capacity + 2 * capacity, 0.0f);

        upPointers.resize (channels);
        for (size_t channel = 0; channel < channels; ++channel)
            upPointers[channel] = arena.data() + channel * capacity;

        for (auto& filter : ups)
            filter->clear();

        for (auto& filter : downs)
            filter->clear();
    }

    void reset()
    {
        for (auto& filter : ups)
            filter->clear();

        for (auto& filter : downs)
            filter->clear();
    }

    double getLatencyInSamples() const noexcept { return latencySamples; }

    bool isUsable() const noexcept { return usable; }

    juce::dsp::AudioBlock<float> processSamplesUp (const juce::dsp::AudioBlock<const float>& inputBlock)
    {
        const auto numSamples = inputBlock.getNumSamples();
        const auto numChannels = inputBlock.getNumChannels();

        if (! usable || numSamples == 0 || numChannels == 0 || ! preparedFor (numSamples))
        {
            jassert (preparedFor (numSamples));
            return {};
        }

        auto* scratchA = arena.data() + channels * capacity;
        auto* scratchB = scratchA + capacity;

        for (size_t channel = 0; channel < numChannels; ++channel)
        {
            float* slice = upPointers[channel];
            const float* source = inputBlock.getChannelPointer (channel);
            std::copy (source, source + numSamples, slice);

            float* src = slice;
            int count = static_cast<int> (numSamples);

            for (size_t stage = 0; stage < stages; ++stage)
            {
                // The last stage writes back into the channel's own region: its
                // input is a scratch buffer past that region, which is the one
                // overlap HIIR's assert accepts, and it saves a copy of the whole
                // upsampled block. A ONE-stage chain has no such buffer - src is
                // already `slice` - so it writes to scratch and is copied back.
                const bool writesBackIntoSlice = (stage + 1 == stages) && src != slice;

                float* out = writesBackIntoSlice
                                 ? slice
                                 : (src == scratchA ? scratchB : scratchA);

                ups[channel * stages + stage]->upsample (out, src, count);
                count *= 2;
                src = out;
            }

            if (src != slice)
                std::copy (src, src + numSamples * factor, slice);
        }

        return juce::dsp::AudioBlock<float> (upPointers.data(), numChannels,
                                             numSamples * factor);
    }

    void processSamplesDown (juce::dsp::AudioBlock<float>& outputBlock)
    {
        const auto numSamples = outputBlock.getNumSamples();
        const auto numChannels = outputBlock.getNumChannels();

        if (! usable || numSamples == 0 || numChannels == 0 || ! preparedFor (numSamples))
        {
            jassert (preparedFor (numSamples));
            outputBlock.clear();
            return;
        }

        auto* scratchA = arena.data() + channels * capacity;
        auto* scratchB = scratchA + capacity;

        for (size_t channel = 0; channel < numChannels; ++channel)
        {
            const float* src = upPointers[channel];
            int count = static_cast<int> (numSamples * factor);

            for (size_t stage = stages; stage-- > 0;)
            {
                const auto outSamples = count / 2;
                float* out = (src == scratchA) ? scratchB : scratchA;

                downs[channel * stages + stage]->downsample (out, src, outSamples);
                count = outSamples;
                src = out;
            }

            float* destination = outputBlock.getChannelPointer (channel);
            std::copy (src, src + numSamples, destination);
        }
    }

private:
    bool preparedFor (size_t numSamples) const noexcept
    {
        return capacity >= numSamples * factor;
    }

    size_t channels = 1;
    size_t factor = 1;
    size_t stages = 0;
    size_t capacity = 0;

    std::vector<std::unique_ptr<detail::UpStage>> ups;
    std::vector<std::unique_ptr<detail::DownStage>> downs;

    // One allocation, three regions, in address order: per-channel upsampled
    // audio, scratch A, scratch B. See the banner for why it is one.
    std::vector<float> arena;
    std::vector<float*> upPointers;

    double latencySamples = 0.0;
    bool usable = true;
};

} // namespace hiir_oversampling
#else
namespace hiir_oversampling
{
/** A build without HIIR still compiles the seam: the stub keeps the member and
    its null checks out of the preprocessor, and says plainly that there is no
    chain to select. Nothing constructs one - `chooseBackend` returns JUCE when
    the library is absent - so this is a declaration, not a code path. */
class Chain
{
public:
    Chain (size_t, size_t) {}
    void initProcessing (size_t) {}
    void reset() {}
    double getLatencyInSamples() const noexcept { return 0.0; }
    bool isUsable() const noexcept { return false; }

    juce::dsp::AudioBlock<float> processSamplesUp (const juce::dsp::AudioBlock<const float>&)
    {
        return {};
    }

    void processSamplesDown (juce::dsp::AudioBlock<float>&) {}
};
} // namespace hiir_oversampling
#endif // J37_HAS_HIIR

/** The plugin's oversampler: factor 1 is a bit-for-bit pass-through, everything
    else is one of the two chains above.

    The surface is the subset of `juce::dsp::Oversampling` the engine calls, kept
    deliberately identical so `ProcessorSignalPath.cpp` did not have to learn a
    second vocabulary: initProcessing, reset, getLatencyInSamples,
    processSamplesUp, processSamplesDown. */
class Oversampler
{
public:
    Oversampler (size_t numChannels,
                 size_t ratio = 1,
                 OversamplingBackend backend = OversamplingBackend::automatic)
        : channels (numChannels), factor (ratio)
    {
        if (factor <= 1)
            return;

        const auto selected = chooseBackend (backend);

       #if J37_HAS_HIIR
        if (selected == OversamplingBackend::hiir)
            hiirChain = std::make_unique<hiir_oversampling::Chain> (channels, factor);
       #else
        jassert (selected != OversamplingBackend::hiir);
       #endif

        if (selected != OversamplingBackend::hiir
            || (hiirChain != nullptr && ! hiirChain->isUsable()))
        {
            hiirChain.reset();

            size_t stages = 0;
            while ((static_cast<size_t> (1) << stages) < factor)
                ++stages;

            juceChain = std::make_unique<juce::dsp::Oversampling<float>> (
                channels, stages,
                juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,
                true,  // maximum quality: the same 90/75 dB specs HIIR gets
                true); // integer latency: the host is told a whole number
        }
    }

    void initProcessing (size_t maxSamples)
    {
        passCapacity = (factor <= 1) ? maxSamples : 0;

        if (factor <= 1)
        {
            passBuffer.assign (channels * maxSamples, 0.0f);
            passPointers.resize (channels);

            for (size_t channel = 0; channel < channels; ++channel)
                passPointers[channel] = passBuffer.data() + channel * maxSamples;

            return;
        }

        if (hiirChain != nullptr)
            hiirChain->initProcessing (maxSamples);

        if (juceChain != nullptr)
            juceChain->initProcessing (maxSamples);
    }

    void reset()
    {
        if (hiirChain != nullptr)
            hiirChain->reset();

        if (juceChain != nullptr)
            juceChain->reset();
    }

    double getLatencyInSamples() const noexcept
    {
        if (hiirChain != nullptr)
            return hiirChain->getLatencyInSamples();

        if (juceChain != nullptr)
            return juceChain->getLatencyInSamples();

        return 0.0;
    }

    juce::dsp::AudioBlock<float> processSamplesUp (const juce::dsp::AudioBlock<const float>& inputBlock)
    {
        if (hiirChain != nullptr)
            return hiirChain->processSamplesUp (inputBlock);

        if (juceChain != nullptr)
            return juceChain->processSamplesUp (inputBlock);

        // Factor 1: a copy, because the engine writes into what it is handed and
        // the host's buffer is const here.
        const auto numSamples = inputBlock.getNumSamples();
        const auto numChannels = inputBlock.getNumChannels();

        if (numSamples > passCapacity)
        {
            jassertfalse; // processSamplesUp before initProcessing
            return {};
        }

        for (size_t channel = 0; channel < numChannels; ++channel)
            std::copy (inputBlock.getChannelPointer (channel),
                       inputBlock.getChannelPointer (channel) + numSamples,
                       passPointers[channel]);

        return juce::dsp::AudioBlock<float> (passPointers.data(), numChannels, numSamples);
    }

    void processSamplesDown (juce::dsp::AudioBlock<float>& outputBlock)
    {
        if (hiirChain != nullptr)
        {
            hiirChain->processSamplesDown (outputBlock);
            return;
        }

        if (juceChain != nullptr)
        {
            juceChain->processSamplesDown (outputBlock);
            return;
        }

        // Factor 1 has nothing to filter, but it does have to hand the engine's
        // work back: processSamplesUp returned the pass buffer, so the host's
        // block is stale until this copy.
        //
        // A block larger than initProcessing sized cannot be served: the pass
        // buffer holds only `passCapacity` samples. Copying the part that fits
        // would leave the tail holding whatever the host last put there, which
        // is stale audio rather than an error - so the whole block is cleared
        // and the host gets silence, the same answer the two filtered chains
        // give through their own prepared checks.
        if (outputBlock.getNumSamples() > passCapacity)
        {
            jassertfalse; // processSamplesDown after a block larger than initProcessing sized
            outputBlock.clear();
            return;
        }

        const auto numSamples = outputBlock.getNumSamples();
        const auto numChannels = std::min (outputBlock.getNumChannels(), passPointers.size());

        for (size_t channel = 0; channel < numChannels; ++channel)
            std::copy (passPointers[channel], passPointers[channel] + numSamples,
                       outputBlock.getChannelPointer (channel));
    }

    bool isUsingHiir() const noexcept { return hiirChain != nullptr; }

private:
    static OversamplingBackend chooseBackend (OversamplingBackend requested) noexcept
    {
        if (requested != OversamplingBackend::automatic)
            return requested;

       #if defined (J37_OVERSAMPLING_HIIR) && J37_HAS_HIIR
        return OversamplingBackend::hiir;
       #else
        return OversamplingBackend::juce;
       #endif
    }

    size_t channels = 1;
    size_t factor = 1;

    std::unique_ptr<juce::dsp::Oversampling<float>> juceChain;
    std::unique_ptr<hiir_oversampling::Chain> hiirChain;

    std::vector<float> passBuffer;
    std::vector<float*> passPointers;
    size_t passCapacity = 0;
};

} // namespace j37
