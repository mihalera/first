// =============================================================================
//  The IR cabinet stage: a per-channel convolution against a user-loaded impulse
//  response, blended by IR MIX exactly the way the neural stage is blended by
//  NEURAL.
//
//  Moved out of PluginProcessor.h, prose and all. What measures this stage is the
//  shipping processor itself: the ir_mix test in tests/parameter_audio.cpp renders
//  through it, including the cabinet level across OVERSAMPLING, and
//  tests/dsp/check_headers_juce.sh compiles every header in Source/DSP/ against the
//  real JUCE modules, which for this file meant the check had to grow two of them
//  (see below).
//
//  The conventions of Source/DSP/ are stated in J37Math.h, and this is the header
//  that leans hardest on the second of them: these headers do not include JUCE
//  themselves, because a harness compiles them against a stand-in with no JUCE on
//  its include path. What this file uses is therefore what its INCLUDER has to have
//  declared, named here so the requirement is visible rather than implied:
//
//    juce_dsp             - Convolution, AudioBlock, ProcessSpec,
//                           ProcessContextReplacing
//    juce_audio_formats   - AudioFormatManager, AudioFormatReader
//    juce_core            - File, AudioBuffer
//
//  Inside the plugin that includer is PluginProcessor.h, whose module headers carry all three. Under
//  tests/dsp/check_headers_juce.sh it is the module headers the script puts in front
//  of every header it compiles - which is why that script, not this file, is where
//  the two extra modules are named. A build that gets this wrong fails loudly on the
//  first declaration below, and that is the intended outcome: there is no stand-in
//  anywhere that could quietly answer for juce::dsp::Convolution.
// =============================================================================
#pragma once

#include <cmath>

//==============================================================================
/**
    The IR cabinet stage: a per-channel convolution against a user-loaded
    impulse response, blended by IR MIX exactly the way the neural stage is
    blended by NEURAL.

    One juce::dsp::Convolution per channel rather than one shared stereo one
    for the same reason the neural stage is two instances: the file the user
    picks is often a MONO cab or room capture, and loading it as stereo would
    correlate the two sides' reverberation tails. A mono IR is loaded once and
    both channels convolve against it independently, which is the reading a
    single-miked cabinet actually deserves. A stereo IR loads both sides and
    each channel keeps its own.

    The convolver is JUCE's zero-latency uniform FFT engine, so the stage adds
    NO latency of its own and never has to report any: the oversamplers' report
    stays the plugin's whole truth, and the stage never has to race the
    oversampling switch for the one latency number.

    The convolution runs OUTSIDE the per-sample loop, on the finished block,
    for the same reason the reverb does: it is a STEREO-tailed effect whose
    input must stay continuous with what the model and the machine produced,
    and it cannot live inside a loop that advances shared smoother state per
    frame.
*/
struct IrStage
{
    /** One convolver per channel, prepared in prepareToPlay. */
    juce::dsp::Convolution convolverL;
    juce::dsp::Convolution convolverR;

    /** True from the moment a file has been HANDED to the loader. The load
        itself finishes on JUCE's background thread; until it does the
        convolvers pass audio through untouched, which is the correct reading
        of "still loading" rather than a drop to dry. */
    bool hasIr = false;

    /** Stereo flag of the last load, so the scratch buffer is only resized
        when it has to be. */
    bool lastLoadWasStereo = false;

    /** The rate and block maximum the convolvers were last prepared for. The
        engine re-prepares them whenever the rate they actually see changes
        (the oversampling factor multiplies it), because the FFT plans and the
        internal buffers are per-rate state. */
    double preparedSampleRate = 0.0;

    int preparedMaxBlock = 0;
    int preparedChannels = 0;

    void clear() noexcept { hasIr = false; }

    /** Hands an already decoded impulse response to the channel convolvers.
        Returns false without touching the previous IR when there is nothing to
        load.

        THE RESPONSE IS NORMALISED HERE, at its own rate, and handed over with
        Normalise::no. That split is the fix for a rate-dependent cabinet: see
        the measurement below. */
    bool loadFromBuffer (const juce::AudioBuffer<float>& ir, double sampleRate)
    {
        if (ir.getNumSamples() <= 0 || ir.getNumChannels() <= 0 || sampleRate <= 0.0)
            return false;

        const bool stereo = ir.getNumChannels() >= 2;

        //  JUCE's Normalise::yes divides by the energy of the RESAMPLED response
        //  and leaves the rate ratio out, so the energy it divides by follows how
        //  the file happened to resample - and the cabinet's level followed the
        //  rate the convolution runs at. Measured on the shipping processor, a
        //  1 kHz tone at -26 dBFS with IR MIX 100 and a cab capture: -47.70 dB at
        //  48 kHz against -44.54 at 96, -41.49 at 192 and -38.46 at 384, i.e.
        //  +10 * log10 (engine / file) dB, so OVERSAMPLING Off -> 4x made the
        //  cabinet 6 dB louder. Normalising the file at ITS OWN rate to the same
        //  total energy (0.125 / sqrt (sum of squares), exactly the factor JUCE
        //  applies) and asking for Normalise::no leaves JUCE its
        //  originalRate / engineRate gain, which is the density of the resampled
        //  taps. The same capture then reads -47.70 / -47.55 / -47.51 / -47.50 dB.
        juce::AudioBuffer<float> normalised (ir);

        float energy = 0.0f;

        for (int channel = 0; channel < normalised.getNumChannels(); ++channel)
        {
            const auto* samples = normalised.getReadPointer (channel);
            float sum = 0.0f;

            for (int i = 0; i < normalised.getNumSamples(); ++i)
                sum += samples[i] * samples[i];

            energy = juce::jmax (energy, sum);
        }

        if (energy > 1.0e-8f)
            normalised.applyGain (0.125f / std::sqrt (energy));

        //  Stereo::no would MIX a stereo file down; a stereo IR must stay a
        //  stereo IR, so the flag follows the file.
        const auto stereoMode = stereo ? juce::dsp::Convolution::Stereo::yes
                                       : juce::dsp::Convolution::Stereo::no;

        convolverL.loadImpulseResponse (juce::AudioBuffer<float> (normalised), sampleRate,
                                        stereoMode,
                                        juce::dsp::Convolution::Trim::yes,
                                        juce::dsp::Convolution::Normalise::no);
        convolverR.loadImpulseResponse (juce::AudioBuffer<float> (normalised), sampleRate,
                                        stereoMode,
                                        juce::dsp::Convolution::Trim::yes,
                                        juce::dsp::Convolution::Normalise::no);

        lastLoadWasStereo = stereo;
        hasIr = true;
        return true;
    }

    /** Prepares both convolvers for a rate/block change. Safe before any IR
        exists: the convolver treats a pre-prepare load as the initial state.

        The SPEC IS THE ENGINE'S, not the session's. Everything this stage
        convolves runs at the oversampled rate on the oversampled block (it is
        called from the machine's own block, after the upsampler and before the
        downsampler), so preparing from prepareToPlay's session rate sized both
        the FFT plans and the segment buffers for a rate and a block this stage
        never sees - and an impulse response resampled for the wrong rate plays
        at the wrong length. The rate half of that mistake is silent; the block
        half is the crash, and it is stated at process() below.

        An identical spec is a no-op: this is reached from a parameter change as
        well as from prepareToPlay, and re-preparing rebuilds every plan for a
        rate that has not moved. */
    void prepare (const juce::dsp::ProcessSpec& spec)
    {
        const auto blockSize = static_cast<int> (spec.maximumBlockSize);
        const auto channels = static_cast<int> (spec.numChannels);

        //  exactlyEqual rather than ==: this is a question about the spec the
        //  caller handed in, not about two measured levels, and it is the same
        //  value the stage stored on the previous prepare.
        if (juce::exactlyEqual (spec.sampleRate, preparedSampleRate)
            && blockSize == preparedMaxBlock
            && channels == preparedChannels)
            return;

        convolverL.prepare (spec);
        convolverR.prepare (spec);
        preparedSampleRate = spec.sampleRate;
        preparedMaxBlock = blockSize;
        preparedChannels = channels;
    }

    void reset() noexcept
    {
        convolverL.reset();
        convolverR.reset();
    }

    /** Convolves `numSamples` frames of `buffer`, in place, on `numChannels`
        channels. Dry/wet is the CALLER's business (the IR MIX control crossfades
        against the un-IR'd signal, which the stage does not hold), so this is
        all-or-nothing and the pass-through case is decided before any
        processing is paid for.

        `numSamples` is the LIVE frame count of the block, which is not the
        buffer's capacity. The engine's scratch buffer is allocated for the
        longest block it can ever see (eight times the session block, at 8x
        oversampling), and passing it whole was TWO defects at once: the stale
        tail beyond the current block was convolved too, and - the one a user met
        as a crash on the first block after an IR load - it ran JUCE's convolution
        mixer past the end of its own buffers. See the note in the body. */
    void process (juce::AudioBuffer<float>& buffer, int numChannels, int numSamples, bool wet)
    {
        if (! hasIr || ! wet || numChannels <= 0 || preparedMaxBlock <= 0)
            return;

        //  One block at a time, in slices no longer than the maximum the
        //  convolvers were prepared for. A host may hand the engine a longer
        //  block than prepareToPlay announced (some do while frozen, some on the
        //  first block after a rate change), and JUCE's engine is sized in
        //  segments of exactly that maximum - but the reason this is not optional
        //  is the mixer, not the FFT engine: Convolution's Pimpl keeps a
        //  CrossoverMixer whose smootherBuffer and mixBuffer are set to
        //  spec.maximumBlockSize in prepare(), and the block after a load is the
        //  one where its smoother is running (beginTransition is called when the
        //  new engine is installed). That branch writes one smoother value per
        //  input sample into smootherBuffer and multiplies mixBuffer over the same
        //  count, so a block of the wrong length is a write past the end of both.
        //  Slicing keeps the stage inside the contract it was prepared under at
        //  every host block size and every oversampling factor.
        //  The channel count is capped by the BUFFER's as well as the caller's:
        //  the stereo-IR branch below asks for a two-channel block, and a buffer
        //  without a second channel would make that an out-of-range subset.
        const auto channels = juce::jmin (2, numChannels, buffer.getNumChannels());
        const auto totalSamples = juce::jlimit (0, buffer.getNumSamples(), numSamples);
        juce::dsp::AudioBlock<float> whole (buffer);

        for (int offset = 0; offset < totalSamples; offset += preparedMaxBlock)
        {
            const auto length = juce::jmin (preparedMaxBlock, totalSamples - offset);
            auto slice = whole.getSubBlock (static_cast<std::size_t> (offset),
                                            static_cast<std::size_t> (length));

            if (channels == 1 || ! lastLoadWasStereo)
            {
                // Mono IR: each channel convolves against the SAME response, which
                // is one cabinet heard by two microphones rather than two
                // different rooms. The blocks are named rather than passed as
                // temporaries: ProcessContextReplacing holds a reference to the one
                // it is given.
                auto left = slice.getSingleChannelBlock (0);
                convolverL.process (juce::dsp::ProcessContextReplacing<float> (left));

                if (channels == 2)
                {
                    auto right = slice.getSingleChannelBlock (1);
                    convolverR.process (juce::dsp::ProcessContextReplacing<float> (right));
                }
            }
            else
            {
                // Stereo IR: the file's own two sides belong to the two channels,
                // so they are processed as the stereo pair they were captured as.
                auto pair = slice.getSubsetChannelBlock (0, 2);
                convolverL.process (juce::dsp::ProcessContextReplacing<float> (pair));
            }
        }
    }
};
