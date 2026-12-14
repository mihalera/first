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
//    both shapes
//      * factor 1 is a bit-for-bit copy up and back, with no filter in the path;
//      * a block larger than initProcessing sized comes back SILENT rather than
//        half-copied: the tail of the host's buffer must not be left holding
//        stale audio, and this is the case a host with a late block-size change
//        actually reaches;
//    JUCE shape (J37_OVERSAMPLER=JUCE, or J37_HAS_HIIR 0)
//      * `automatic` answers juce, and an explicit `juce` request answers juce;
//      * the HIIR stub member compiles and is never chosen.
//    HIIR shape (the default: J37_OVERSAMPLER unset or HIIR, library present)
//      * `automatic` answers HIIR: the switch reaches the code, and the probe
//        found the header rather than silently answering 0;
//      * the real Chain builds - the designer runs, the coefficient orders land
//        inside the dispatch, and the reported latency is the measured one
//        (2.637 samples at 2x, see docs/oversampler-latency.md);
//      * a block goes up and comes back down through the library's own kernels
//        and stays finite, which no other test in this suite executes;
//      * the ONE-STAGE chain, which is the only one whose output cannot sit in
//        its own input region, keeps the level of a low sine: the copy-around
//        in `processSamplesUp` is what stands between that path and a release
//        build that silently reads samples it has already overwritten.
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

TEST_CASE ("Oversampler: a block larger than initProcessing sized comes back silent") {
    //  This is the factor-1 path, because it is the one whose up and down calls
    //  are the same buffer: a half-copy here leaves the host's own samples in
    //  the tail of the block, which sounds like a glitch rather than a contract.
    j37::Oversampler seam{1, 1};

    seam.initProcessing (4);

    const float input[8] = {0.25f, -0.5f, 1.0f, 0.0f, 0.25f, -0.5f, 1.0f, 0.0f};
    const float* inputs[1] = {input};

    auto up = seam.processSamplesUp (juce::dsp::AudioBlock<const float> (inputs, 1, 8));

    //  The seam refuses to hand out a block it cannot fill. It asserts in a
    //  debug build (the assert is a no-op here) and returns nothing either way.
    CHECK (up.getNumSamples() == 0);

    float output[8];
    for (auto& sample : output)
        sample = 0.5f;   // what the host's buffer held before the plugin ran

    float* outputs[1] = {output};
    juce::dsp::AudioBlock<float> down (outputs, 1, 8);
    seam.processSamplesDown (down);

    for (const auto sample : output)
        CHECK (sample == 0.0f);
}

TEST_CASE ("Oversampler: a prepared factor-1 block is still a straight copy") {
    //  The guard above must not cost the normal case: four samples sized for
    //  four samples still pass up and back unchanged.
    j37::Oversampler seam{1, 1};

    seam.initProcessing (4);

    const float input[4] = {0.5f, -1.0f, 0.0f, 0.25f};
    const float* inputs[1] = {input};

    auto up = seam.processSamplesUp (juce::dsp::AudioBlock<const float> (inputs, 1, 4));

    REQUIRE (up.getNumSamples() == 4);

    float output[4] = {};
    float* outputs[1] = {output};
    juce::dsp::AudioBlock<float> down (outputs, 1, 4);
    seam.processSamplesDown (down);

    for (int sample = 0; sample < 4; ++sample)
        CHECK (output[sample] == input[sample]);
}

#if defined (J37_OVERSAMPLING_HIIR) && J37_HAS_HIIR
TEST_CASE ("Oversampler: the one-stage HIIR chain keeps the level of a low sine") {
    //  A 2x chain is ONE stage, and a single stage is the one case where HIIR's
    //  process_block would have to write over its own input. Oversampler.h works
    //  around that by writing to scratch and copying back; without the copy, a
    //  release build reads samples it has already overwritten and the output
    //  comes out about 19 % hot. A halfband IIR chain is unity in its passband,
    //  so a level check is the whole test: a corrupted chain cannot stay at 1.
    j37::Oversampler seam{1, 2};

    REQUIRE (seam.isUsingHiir());

    seam.initProcessing (64);
    seam.reset();

    constexpr double twoPi = 6.283185307179586476925286766559;
    constexpr double sampleRate = 48000.0;
    constexpr double frequency = 100.0;
    constexpr int blockCount = 64;
    constexpr int samplesPerBlock = 64;
    constexpr int firstMeasured = 1024;   // past the chain's delay and settling

    double inputEnergy = 0.0;
    double outputEnergy = 0.0;
    int measured = 0;

    for (int block = 0; block < blockCount; ++block)
    {
        float input[samplesPerBlock] = {};

        for (int sample = 0; sample < samplesPerBlock; ++sample)
        {
            const auto index = block * samplesPerBlock + sample;
            input[sample] = static_cast<float> (
                std::sin (twoPi * frequency * static_cast<double> (index) / sampleRate));
        }

        const float* inputs[1] = {input};

        auto up = seam.processSamplesUp (juce::dsp::AudioBlock<const float> (inputs, 1,
                                                                            samplesPerBlock));
        REQUIRE (up.getNumSamples() == samplesPerBlock * 2);

        float output[samplesPerBlock] = {};
        float* outputs[1] = {output};
        juce::dsp::AudioBlock<float> down (outputs, 1, samplesPerBlock);
        seam.processSamplesDown (down);

        for (int sample = 0; sample < samplesPerBlock; ++sample)
        {
            const auto index = block * samplesPerBlock + sample;

            if (index < firstMeasured)
                continue;

            const auto reference = static_cast<double> (input[sample]);
            inputEnergy += reference * reference;
            outputEnergy += static_cast<double> (output[sample]) * output[sample];
            ++measured;
        }
    }

    REQUIRE (measured > 0);
    REQUIRE (inputEnergy > 0.0);

    const auto gain = std::sqrt (outputEnergy / inputEnergy);

    //  3 % is -0.26 dB: far tighter than the 19 % the in-place read costs, and
    //  wider than the passband ripple and the one-sample delay can explain.
    CHECK (std::abs (gain - 1.0) < 0.03);
}

TEST_CASE ("Oversampler: the HIIR chain clears an unprepared block") {
    j37::Oversampler seam{1, 2};

    REQUIRE (seam.isUsingHiir());

    seam.initProcessing (8);

    const float input[16] = {};
    const float* inputs[1] = {input};

    auto up = seam.processSamplesUp (juce::dsp::AudioBlock<const float> (inputs, 1, 16));
    CHECK (up.getNumSamples() == 0);

    float output[16];
    for (auto& sample : output)
        sample = 0.5f;

    float* outputs[1] = {output};
    juce::dsp::AudioBlock<float> down (outputs, 1, 16);
    seam.processSamplesDown (down);

    for (const auto sample : output)
        CHECK (sample == 0.0f);
}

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
