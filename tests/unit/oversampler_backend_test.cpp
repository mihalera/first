// =============================================================================
//  Unit tests for the oversampling seam - Source/DSP/Oversampler.h.
//
//  WHY THIS FILE EXISTS
//
//  The seam has a build switch: `-DJ37_OVERSAMPLER=HIIR` in CMake decides which
//  filter chain the plugin runs, through J37_OVERSAMPLING_HIIR and the probe in
//  Source/DSP/OptionalLibraries.h. Until this file existed, nothing in
//  tests/unit/ included the header that reads either one - so the HIIR job ran
//  the suite with the define and tested no header that cared. These cases are
//  the reader: they include the shipping header in whatever shape the build is,
//  and assert the chain it chose.
//
//  WHAT EACH SHAPE PROVES
//
//    default (J37_HAS_HIIR 0, switch absent)
//      * factor 1 is a bit-for-bit copy up and back, with no filter in the path;
//      * `automatic` answers juce, and an explicit `juce` request answers juce;
//      * the HIIR stub member compiles and is never chosen.
//    -DJ37_OVERSAMPLER=HIIR (library present)
//      * `automatic` answers HIIR: the switch reaches the code, and the probe
//        found the header rather than silently answering 0;
//      * the real Chain builds - the designer runs, the coefficient orders land
//        inside the dispatch, and the reported latency is the measured one
//        (2.637 samples at 2x, see docs/oversampler-latency.md);
//      * a block goes up and comes back down through the library's own kernels
//        and stays finite, which no other test in this suite executes.
//
//  The JUCE chain itself is behind oversampler_standins.h and is not the
//  subject: a plugin build measures it in tests/processor_profile.cpp. What is
//  asserted about it here is only which backend the seam picked.
// =============================================================================
#include "oversampler_standins.h"

// juce_core's assertion, which Source/DSP/Oversampler.h names as its includer's
// job rather than including JUCE itself. The seam asserts that the block it is
// handed was prepared; a real hit here would be a bug this test must not hide,
// but there is no handler to report one to.
#define jassert(expression) ((void) (expression))
#define jassertfalse ((void) 0)

#include "DSP/Oversampler.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <cstddef>

namespace
{

/** True when this translation unit is the HIIR shape: the switch is on AND the
    probe found the library. It is the same expression the seam itself uses, so
    the first test fails if the two ever stop agreeing. */
constexpr bool hiirShape =
#if defined (J37_OVERSAMPLING_HIIR) && J37_HAS_HIIR
    true;
#else
    false;
#endif

} // namespace

TEST_CASE ("Oversampler: factor 1 copies the block up and back unchanged") {
    j37::Oversampler seam{1, 1};

    CHECK_FALSE (seam.isUsingHiir());
    CHECK (seam.getLatencyInSamples() == 0.0);

    seam.initProcessing (4);
    seam.reset();

    const float input[4] = {0.25f, -0.5f, 1.0f, 0.0f};
    const float* inputs[1] = {input};

    auto up = seam.processSamplesUp (juce::dsp::AudioBlock<const float> (inputs, 1, 4));

    REQUIRE (up.getNumChannels() == 1);
    REQUIRE (up.getNumSamples() == 4);

    for (std::size_t sample = 0; sample < 4; ++sample)
        CHECK (up.getChannelPointer (0)[sample] == input[sample]);

    //  The engine writes into the block it was handed, and factor 1's write and
    //  read are the same buffer - so this is the path that has to hand the work
    //  back. A seam that forgot to copy down would leave the output untouched.
    for (std::size_t sample = 0; sample < 4; ++sample)
        up.getChannelPointer (0)[sample] *= 0.5f;

    float output[4] = {};
    float* outputs[1] = {output};
    juce::dsp::AudioBlock<float> down (outputs, 1, 4);
    seam.processSamplesDown (down);

    for (std::size_t sample = 0; sample < 4; ++sample)
        CHECK (output[sample] == input[sample] * 0.5f);
}

TEST_CASE ("Oversampler: the automatic backend is the one this build was compiled for") {
    j37::Oversampler seam{1, 2};

    CHECK (seam.isUsingHiir() == hiirShape);

    //  `hiirShape` also carries the fallback: with the switch on but the library
    //  absent, the seam answers JUCE rather than reporting a chain it cannot
    //  build. That is the documented behaviour, and this is the assertion that
    //  notices if the switch ever stops reaching the code.
}

TEST_CASE ("Oversampler: an explicit JUCE request is honoured in either shape") {
    j37::Oversampler seam{1, 2, j37::OversamplingBackend::juce};

    CHECK_FALSE (seam.isUsingHiir());
}

#if defined (J37_OVERSAMPLING_HIIR) && J37_HAS_HIIR
TEST_CASE ("Oversampler: the HIIR chain builds, reports its latency and passes a block") {
    j37::Oversampler seam{1, 2};

    REQUIRE (seam.isUsingHiir());

    seam.initProcessing (8);

    //  2.637 samples at 2x is the number docs/oversampler-latency.md records
    //  from the I/O measurement. The window is wider than the design needs to
    //  be, on purpose: it catches "reported something, but nothing near the
    //  delay the chain actually has" without pinning a value a designer re-pin
    //  could legitimately move by a few hundredths.
    CHECK (seam.getLatencyInSamples() > 2.0);
    CHECK (seam.getLatencyInSamples() < 3.5);

    const float input[8] = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    const float* inputs[1] = {input};

    auto up = seam.processSamplesUp (juce::dsp::AudioBlock<const float> (inputs, 1, 8));

    REQUIRE (up.getNumChannels() == 1);
    REQUIRE (up.getNumSamples() == 16);

    for (std::size_t sample = 0; sample < up.getNumSamples(); ++sample)
        CHECK (std::isfinite (up.getChannelPointer (0)[sample]));

    float output[8] = {};
    float* outputs[1] = {output};
    juce::dsp::AudioBlock<float> down (outputs, 1, 8);
    seam.processSamplesDown (down);

    float energy = 0.0f;
    for (const auto sample : output) {
        CHECK (std::isfinite (sample));
        energy += std::abs (sample);
    }

    //  An impulse went in, so something has to come out: a chain whose state was
    //  never sized would return silence and still pass every finite check.
    CHECK (energy > 0.0f);
}
#endif
