// =============================================================================
//  The two juce::dsp types Source/DSP/Oversampler.h names, and nothing else.
//
//  This is NOT part of tests/dsp/shim.h. That file stands in for juce_core's
//  helpers and is compiled by every harness and every unit test; these two are
//  here for ONE test, because what the seam's default chain needs is a toolkit
//  and a unit test has none. Keeping them apart is deliberate: a test that
//  wanted an AudioBlock would have to ask for this header, and a fake
//  Oversampling that spread through the suite would let other tests believe they
//  had resampled something.
//
//  They are deliberately dumb. The JUCE chain is not oversampler_backend_test's
//  subject - the real one is measured in a plugin build by
//  tests/processor_profile.cpp - so a stand-in that filtered audio would prove
//  only that the stand-in works. What these have to do is be the right SHAPE:
//  the constructors and the five calls Oversampler.h makes, on planar float
//  blocks, so the header compiles and its copy paths can be driven.
//
//  The one shape that is real in this suite is HIIR: with the library on the
//  include path the seam compiles the shipping Chain against shipping headers,
//  and the test runs it. Neither class below is reached then.
// =============================================================================
#pragma once

#include <algorithm>
#include <cstddef>

namespace juce
{
namespace dsp
{

/** A planar float block: the subset of juce::dsp::AudioBlock the seam calls.
    Templated exactly as JUCE's is, because the seam asks for
    `AudioBlock<const float>` on the way up and `AudioBlock<float>` on the way
    down, and the constness of the sample pointer is part of what it relies on. */
template <typename SampleType>
class AudioBlock
{
public:
    AudioBlock() = default;

    AudioBlock (SampleType* const* channelData, std::size_t numChannels,
                std::size_t numSamples) noexcept
        : channels (channelData), channelCount (numChannels), sampleCount (numSamples)
    {
    }

    std::size_t getNumChannels() const noexcept { return channelCount; }
    std::size_t getNumSamples() const noexcept { return sampleCount; }

    SampleType* getChannelPointer (std::size_t channel) const noexcept
    {
        return channels[channel];
    }

    /** Only reachable from `AudioBlock<float>`: the seam calls it to silence a
        failed downsample, which never happens on the const block. */
    void clear() const noexcept
    {
        for (std::size_t channel = 0; channel < channelCount; ++channel)
            std::fill_n (channels[channel], sampleCount, SampleType {});
    }

private:
    SampleType* const* channels = nullptr;
    std::size_t channelCount = 0;
    std::size_t sampleCount = 0;
};

/** The JUCE chain's type and the constructor the seam calls. It keeps no state:
    every method is a stub, so nothing here can be mistaken for a resampling
    result. */
template <typename SampleType>
class Oversampling
{
public:
    enum FilterType
    {
        filterHalfBandFIREquiripple,
        filterHalfBandPolyphaseIIR,
    };

    Oversampling (std::size_t, std::size_t, FilterType, bool, bool) noexcept {}

    void initProcessing (std::size_t) noexcept {}
    void reset() noexcept {}

    double getLatencyInSamples() const noexcept { return 0.0; }

    AudioBlock<SampleType> processSamplesUp (const AudioBlock<const SampleType>&) const noexcept
    {
        return {};
    }

    void processSamplesDown (AudioBlock<SampleType>&) const noexcept {}
};

} // namespace dsp
} // namespace juce
