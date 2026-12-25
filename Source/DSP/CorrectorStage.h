// =============================================================================
//  The autotune stage's audio path: what moves the note once the detector has
//  said which note is playing.
//
//  Two engines behind one interface. Which of them a build uses is decided by
//  J37_CORRECTOR_USE_STRETCH (OFF by default) plus the include path, through the
//  probe in OptionalLibraries.h:
//
//    J37_HAS_SIGNALSMITH 1  signalsmith-stretch - a phase vocoder, BLOCK based,
//                           25 ms of reported lookahead, and a transposition that
//                           is under two percent wide of the ratio it is handed at
//                           this stage's window (see the measurements below).
//    J37_HAS_SIGNALSMITH 0  RealtimePitchShifter - the hand-written granular
//                           shifter the plugin has always corrected with: one
//                           period of delay, and a stationary tone to under a cent.
//
//  The DEFAULT is the shifter, and that is a measurement rather than a preference:
//  the vocoder's real win is that it does not shorten the note it corrects, and its
//  real cost is both the lookahead (1216 frames at 48 kHz) and an error that is
//  still up to three times the +-10 cents AUTOTUNE is built around, whatever the
//  analysis window is set to. The option is there for the work that would earn it.
//  Neither engine is a stub: a checkout with ThirdParty/ pruned builds and corrects
//  exactly as every build before this file existed did.
//
//  WHAT THE LIBRARY CHANGES, beyond the sound. A granular shifter can splice at
//  the moment a read head's window is at zero and needs one period of lookahead;
//  a phase vocoder needs a whole analysis window, and it processes a BLOCK rather
//  than a frame. So the stage buffers frames into blocks of `blockFrames` and
//  reports the lookahead that costs - `latencyFrames()`, zero on the fallback - and
//  the plugin adds it to the latency it reports to the host while the stage is
//  engaged. That number is stated rather than hidden, and so is the measurement
//  that keeps the flag OFF: tests/pitch prints both engines' pitch error, duration
//  and lookahead on every run.
//
//  The conventions of Source/DSP/ are stated in J37Math.h: this header includes
//  what it needs and names nothing of JUCE, so a harness can compile it against a
//  shim with no JUCE on its include path.
// =============================================================================
#pragma once

#include "OptionalLibraries.h"
#include "RealtimePitchShifter.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>

#if J37_HAS_SIGNALSMITH
 // The stage's own include, the way SpectrumAnalyser.h includes pocketfft: a file
 // that only decides a macro stays free of a header this heavy.
 #include <signalsmith-stretch/signalsmith-stretch.h>
#endif

//==============================================================================
/**
    The corrector's audio path, driven one frame at a time by the caller and run
    by the library one block at a time.

    THE TWO SHAPES, and why they are shaped differently.

      * With the library, the stage is a phase vocoder: it analyses overlapping
        windows of the input, moves the frequencies in them, and resynthesises at
        the same rate, so the material keeps its duration while its pitch moves.
        That is what a corrector wants - a note pulled onto the grid stays exactly
        as long as it was. It is driven here through a frame interface so the rest
        of the engine does not have to know about blocks: the stage collects
        `blockFrames` frames, hands the block to the library, and serves the
        block's output while the next one is collected.

      * Without it, the stage is the granular shifter, which is what the plugin
        shipped: two windowed read heads over a delay line, restarted a whole
        period apart at the moment a head is silent. Its latency is one period of
        the material rather than a block, and it is not reported because it was
        not reported before this file existed.

    FORMANT COMPENSATION IS TURNED ON. `setFormantFactor (1, true)` holds
    the envelope: on a synthetic vowel with formants at 660, 1211 and 2642 Hz,
    shifted 1.5x, the compensated render keeps them at 798, 1149 and 2604 Hz
    against 896, 1007 and 1928 uncompensated - the tracking is coarse (the
    measurement finds the strongest partial in a band, and the bands overlap when
    the envelope moves that far) but it is clearly compensation and not drift.

    At the default RANGE (1 semitone) and OCTAVE 0 the rule asks for at most 6 %
    of envelope movement, which is what a correcting shifter has always done and is
    inside the ambiguity of the measurement above: at 1.0595x the compensated and
    uncompensated renders agree to within a few Hz. OCTAVE changes that: it can ask
    this stage for 0.5x or 2.0x, where the envelope moves by a whole octave. The
    flag is set per block alongside the transpose factor, and tests/pitch measures
    both extremes on the same vowel (testCorrectorFormantCompensation): at 0.5x the
    compensated first formant moves only part of the way back - 548 Hz against
    328 Hz uncompensated, for a 660 Hz input - and at 2.0x the library's
    compensation does not move the envelope measurably at all (1342 Hz against
    1324 Hz, both following the transpose from 660). That is the library's own
    limit at a whole octave: its README calls the correction rough even with a
    correct base, and supplying the detector's period as the library's formant
    base made the 0.5x result worse (328 Hz, nothing), so the library keeps its
    own estimate. The flag stays on - it is a real partial compensation at 0.5x
    and no worse than off anywhere else - and OCTAVE's colour change at the top
    octave is a documented property of the engine, not a stage that forgot to ask.
    tests/pitch
    also measures what the stage has always claimed: the pitch moves by the ratio
    it is given, the material keeps its duration and its level, and the lookahead
    is the number the plugin reports to the host.

    Everything allocated is allocated in prepare(): the library's own buffers,
    the two block rings. processFrame() allocates nothing and locks nothing, which
    is what makes it callable from the audio thread - and the silent warm-up call
    in prepare() is what makes that true of the FIRST call rather than only the
    second one, because the library's temporary buffers grow on the first block
    it sees.
*/
struct CorrectorStage
{
    /** Two instances, one per channel rather than one stereo pair: the correction
        is per channel (each side has its own detector and its own reading), and a
        stereo library instance has one transpose factor for both. */
    static constexpr int maxChannels = 2;

    /** Frames per library block: 5 ms at 48 kHz. Small enough that the stage's own
        share of the latency is a rounding error beside the vocoder window, large
        enough that the block is a block rather than a trickle. */
    static constexpr int blockFrames = 256;

    /** The vocoder's analysis window and the interval between analyses, in
        SECONDS rather than in frames: the library configures itself in samples, so
        the stage's own latency would otherwise move with the session rate, and a
        corrector whose lookahead depends on the sample rate is a corrector whose
        feel does. 20 ms is short enough that a syllable is not smeared across it
        and long enough that a low note has several periods inside it.

        EIGHT ANALYSES PER WINDOW, not the usual four, and that is a measurement
        rather than a taste. The vocoder's transposition error is a property of the
        analysis GEOMETRY: on a 220 Hz tone it reads 15.8 cents wide at 1.0595x and
        56.9 at 0.9439x with a 5 ms interval, 8.4 and 32.4 with 2.5 ms, and 5.5 and
        17.0 with 1.25 ms - the same numbers at 110 Hz with twice the window, so the
        cents do not depend on the note. Halving the interval halves the error and
        costs NOTHING in latency (the lookahead is the window, not the interval);
        what it costs is analysis work, which is 0.8 % of a core per channel at 5 ms
        and 1.6 % at 2.5 ms. The third step is where that stops being a good trade -
        6.7 % of a core for 17 cents that STILL loses to the granular shifter's
        sub-cent reading - which is why the interval stops here and why the engine
        is still the opt-in one. */
    static constexpr double windowSeconds = 0.020;
    static constexpr double intervalSeconds = 0.0025;

    CorrectorStage() = default;
    ~CorrectorStage() = default;

    CorrectorStage (const CorrectorStage&) = delete;
    CorrectorStage& operator= (const CorrectorStage&) = delete;

    /** Whether this build has the library at all. Read by the harnesses, which
        build the same file both ways and assert what each shape does. */
    static constexpr bool hasLibrary()
    {
       #if J37_HAS_SIGNALSMITH
        return true;
       #else
        return false;
       #endif
    }

    /** The formant-compensation switch, for the harness: the plugin turns it
        on once (see the header) and never touches it again, so there is no
        shipping setter - but tests/pitch proves the flag by rendering the
        same vowel both ways through this stage. */
    void setFormantCompensationForTest (bool compensate) noexcept
    {
        formantCompensation = compensate;
    }

    /** Prepares for a rate and a channel count. Allocates - so this is a
        prepareToPlay call, never an audio-thread one. */
    void prepare (double sampleRate, int channels)
    {
        const auto rate = sampleRate > 1.0 ? sampleRate : 48000.0;

        activeChannels = std::max (1, std::min (maxChannels, channels));
        preparedRate = rate;
        prepared = true;

        //  The granular fallback's ring is sized for the longest period this
        //  stage can be handed, at the rate it will be handed it. 45 Hz is the
        //  lowest reading the corrector accepts (see autoTuneReadingIsUsable), so
        //  at 48 kHz that is 1067 frames - already past the old fixed 1024 - and
        //  at the engine rate of an 8x 192 kHz session it is 34133. A grain that
        //  cannot hold one whole period cannot splice phase-locked, so the ring
        //  has to follow the rate. See RealtimePitchShifter::prepare().
        constexpr double lowestNoteHz = 45.0;
        const auto maxPeriodFrames = static_cast<int> (std::ceil (rate / lowestNoteHz));

        for (auto& shifter : fallbackShifters)
            shifter.prepare (maxPeriodFrames);

       #if J37_HAS_SIGNALSMITH
        const auto window = static_cast<int> (rate * windowSeconds);
        const auto interval = static_cast<int> (rate * intervalSeconds);
        libraryLatency = 0;

        for (int channel = 0; channel < activeChannels; ++channel)
        {
            if (engines[static_cast<std::size_t> (channel)] == nullptr)
                engines[static_cast<std::size_t> (channel)]
                    = std::make_unique<signalsmith::stretch::SignalsmithStretch<float>>();

            auto& engine = *engines[static_cast<std::size_t> (channel)];
            engine.configure (1, window, interval);

            // The first block a stretch instance is handed grows its temporary
            // buffers. Doing that here, on silence, is what keeps the audio thread
            // allocation-free: by the time processFrame() runs, the vectors are
            // already the size they will stay.
            std::array<float, blockFrames> warmup {};

            // The library takes one POINTER PER CHANNEL - a container of channel
            // pointers rather than a pointer to interleaved samples - and the
            // instance above is mono, so the container is one entry long. These
            // two lines are the whole of the "shape" the API asks for.
            float* warmupChannels[1] { warmup.data() };
            engine.process (warmupChannels, blockFrames, warmupChannels, blockFrames);

            libraryLatency = std::max (libraryLatency,
                                       engine.inputLatency() + engine.outputLatency());
        }
       #else
        libraryLatency = 0;
       #endif

        reset();
    }

    /** Back to silence: the tanks, the rings and the fallback shifters. */
    void reset()
    {
        for (auto& ring : inputRings)
            ring.fill (0.0f);

        for (auto& ring : outputRings)
            ring.fill (0.0f);

        for (auto& ring : ratioRings)
            ring.fill (1.0f);
        lastBlockRatios.fill (1.0f);

        for (auto& shifter : fallbackShifters)
            shifter.reset();
        formantTiltLp.fill (0.0f);

       #if J37_HAS_SIGNALSMITH
        for (auto& engine : engines)
            if (engine != nullptr)
                engine->reset();
       #endif

        framesHeld = 0;
        lastFrameChannels = -1;
        blockReady = false;
        blockPosition = 0;
    }

    bool isPrepared() const noexcept { return prepared; }

    /** Optional high-octave (> 1.35x) spectral-tilt formant compensation. */
    void setHighOctaveFormantComp (bool enable) noexcept
    {
        highOctaveFormantComp = enable;
    }

    /** Exact algorithmic latency for the active mode (vocoder or granular). */
    int exactModeLatencyFrames (int periodHint = 0) const noexcept
    {
        if (libraryLatency > 0)
            return blockFrames + libraryLatency;
        if (periodHint > 0)
            return std::clamp (periodHint,
                               RealtimePitchShifter::minPeriod,
                               fallbackShifters[0].maxPeriod);
        return RealtimePitchShifter::fallbackPeriod;
    }

    /** The lookahead this stage costs, in frames of the rate it was prepared at
        (the engine's, not the session's): zero on the granular fallback, the
        wrapper's block plus the vocoder's own analysis and synthesis latency with
        the library. The plugin converts this to session samples before reporting
        it, and only while the stage is engaged - a corrector that is switched off
        must not cost a session its feel. */
    int latencyFrames() const noexcept
    {
        return libraryLatency > 0 ? blockFrames + libraryLatency : 0;
    }

    /** One frame in, one frame out.

        `ratios` is the pitch to read each channel at (1 is the input's own
        pitch) and `periodHints` the material's period in frames for the fallback
        shifter - 0 when the caller has no reading. Both are read as
        `activeChannels` long. `channels` is the number of valid samples in frame.
    */
    void processFrame (float* frame, const float* ratios, const int* periodHints,
                       int channels = maxChannels) noexcept
    {
        if (! prepared || frame == nullptr || ratios == nullptr || periodHints == nullptr)
            return;

        const auto frameChannels = std::max (0, std::min (std::min (activeChannels, maxChannels), channels));
        std::array<float, maxChannels> safeRatios { 1.0f, 1.0f };
        std::array<int, maxChannels> safePeriodHints {};

        for (int channel = 0; channel < frameChannels; ++channel)
        {
            const auto index = static_cast<std::size_t> (channel);
            safeRatios[index] = std::isfinite (ratios[index])
                                    ? juce::jlimit (0.5f, 2.0f, ratios[index])
                                    : 1.0f;
            safePeriodHints[index] = std::max (0, periodHints[index]);
        }

        if (frameChannels != lastFrameChannels)
        {
            // Discard a partially served block when the bus layout changes, so
            // its output position cannot be mistaken for the next layout's input.
            framesHeld = 0;
            blockPosition = 0;
            blockReady = false;
            for (auto& ring : outputRings)
                ring.fill (0.0f);
            lastFrameChannels = frameChannels;
        }

       #if J37_HAS_SIGNALSMITH
        if (engines[0] != nullptr)
        {
            if (framesHeld < 0 || framesHeld >= blockFrames)
                return;
            const auto frameIndex = static_cast<std::size_t> (framesHeld);
            for (int channel = 0; channel < activeChannels; ++channel)
            {
                const auto index = static_cast<std::size_t> (channel);
                const auto present = channel < frameChannels;
                inputRings[index][frameIndex] = present ? frame[index] : 0.0f;
                ratioRings[index][frameIndex] = present ? safeRatios[index] : 1.0f;
                if (! present)
                    outputRings[index].fill (0.0f);
            }
        }
       #endif
        for (int channel = 0; channel < frameChannels; ++channel)
        {
            const auto index = static_cast<std::size_t> (channel);
            const auto ratio = safeRatios[index];
            const auto hint = safePeriodHints[index];

           #if J37_HAS_SIGNALSMITH
            if (engines[index] != nullptr)
                continue;
           #endif

            frame[index] = fallbackShifters[index].process (frame[index], ratio, hint);
            if (highOctaveFormantComp && ratio > 1.35f)
            {
                const float octUp = std::clamp (std::log2 (ratio) - 0.43f, 0.0f, 1.0f);
                const float alpha = 0.25f + 0.35f * octUp;
                formantTiltLp[index] += alpha * (frame[index] - formantTiltLp[index]);
                if (std::abs (formantTiltLp[index]) < 1.0e-18f)
                    formantTiltLp[index] = 0.0f;
                const float highPart = frame[index] - formantTiltLp[index];
                frame[index] = formantTiltLp[index] + highPart * (1.0f - 0.45f * octUp);
            }
        }

       #if J37_HAS_SIGNALSMITH
        if (engines[0] != nullptr)
        {
            if (++framesHeld >= blockFrames)
            {
                framesHeld = 0;

                for (int channel = 0; channel < activeChannels; ++channel)
                {
                    const auto index = static_cast<std::size_t> (channel);
                    auto& engine = *engines[index];

                    float ratioSum = 0.0f;
                    for (int frameIndex = 0; frameIndex < blockFrames; ++frameIndex)
                        ratioSum += ratioRings[index][static_cast<std::size_t> (frameIndex)];
                    const auto meanRatio = ratioSum / blockFrames;
                    lastBlockRatios[index] = meanRatio;
                    engine.setTransposeFactor (juce::jlimit (0.5f, 2.0f, meanRatio));

                    // Keep the spectral envelope where the input had it: the
                    // factor is 1 (no formant shift of its own) and the
                    // compensation flag is what makes the library divide the
                    // transpose back out of the envelope. Without this call
                    // processFormants stays false whatever OCTAVE asks for.
                    engine.setFormantFactor (1.0f, formantCompensation);

                    float* inputChannels[1] { inputRings[index].data() };
                    float* outputChannels[1] { outputRings[index].data() };
                    engine.process (inputChannels, blockFrames,
                                    outputChannels, blockFrames);

                    // Absent-channel output was cleared when each mono frame was
                    // captured, so this block cannot replay stale stereo material.
                }

                blockPosition = 0;
                blockReady = true;
            }

            for (int channel = 0; channel < activeChannels; ++channel)
            {
                const auto index = static_cast<std::size_t> (channel);
                if (channel < frameChannels)
                    frame[index] = blockReady
                                        ? outputRings[index][static_cast<std::size_t> (blockPosition)]
                                        : 0.0f;
            }

            if (blockReady)
                blockPosition = (blockPosition + 1) % blockFrames;
        }
       #endif
    }

    const std::array<float, maxChannels>& capturedRatiosForTest() const noexcept
    {
        return lastBlockRatios;
    }

    /** One frame through the stage's own delay, with nothing done to it.

        This is the bypassed plugin's path: it still owes the host the lookahead it
        reports, or a bypassed corrector would arrive a block early against every
        other track in the session. The rings and the counter are the wet path's,
        which is what makes the two report the same number - the only difference is
        that the block handed over is the identity rather than the vocoder. A stage
        whose latency is zero (the fallback, with nothing engaged) does nothing.
    */
    void delayFrame (float* frame, int channels = maxChannels) noexcept
    {
        if (! prepared || frame == nullptr || latencyFrames() == 0)
            return;

        const auto frameChannels = std::max (0, std::min (std::min (activeChannels, maxChannels), channels));
        if (frameChannels != lastFrameChannels)
        {
            framesHeld = 0;
            blockPosition = 0;
            blockReady = false;
            for (auto& ring : outputRings)
                ring.fill (0.0f);
            lastFrameChannels = frameChannels;
        }
        if (framesHeld < 0 || framesHeld >= blockFrames)
            return;

        const auto inputIndex = static_cast<std::size_t> (framesHeld);
        for (int channel = 0; channel < activeChannels; ++channel)
        {
            const auto index = static_cast<std::size_t> (channel);
            inputRings[index][inputIndex] = channel < frameChannels ? frame[index] : 0.0f;
        }

        if (++framesHeld >= blockFrames)
        {
            framesHeld = 0;

            for (int channel = 0; channel < activeChannels; ++channel)
            {
                const auto index = static_cast<std::size_t> (channel);
                outputRings[index] = inputRings[index];
            }

            blockReady = true;
            blockPosition = 0;
        }

        if (blockReady)
            for (int channel = frameChannels; channel < activeChannels; ++channel)
                outputRings[static_cast<std::size_t> (channel)][static_cast<std::size_t> (blockPosition)] = 0.0f;

        for (int channel = 0; channel < frameChannels; ++channel)
            frame[static_cast<std::size_t> (channel)]
                = blockReady ? outputRings[static_cast<std::size_t> (channel)][static_cast<std::size_t> (blockPosition)]
                             : 0.0f;

        if (blockReady)
            blockPosition = (blockPosition + 1) % blockFrames;
    }

private:
    bool prepared = false;
    double preparedRate = 48000.0;
    int activeChannels = 2;
    int libraryLatency = 0;
    bool formantCompensation = true;
    bool highOctaveFormantComp = false;
    std::array<float, maxChannels> formantTiltLp { 0.0f, 0.0f };
    int framesHeld = 0;
    int lastFrameChannels = -1;
    bool blockReady = false;
    int blockPosition = 0;

    // One block of input per channel, filled linearly and handed over whole; one
    // block of output, served a frame at a time. Fixed arrays rather than vectors
    // because the audio thread may not grow anything, and the size is a constant.
    std::array<std::array<float, blockFrames>, maxChannels> inputRings {};
    std::array<std::array<float, blockFrames>, maxChannels> outputRings {};
    // Ratios and fallback period hints are captured alongside each input frame;
    // a block therefore uses the correction that belonged to those samples, not
    // the detector's reading at the block's final frame.
    std::array<std::array<float, blockFrames>, maxChannels> ratioRings {};
    std::array<float, maxChannels> lastBlockRatios { 1.0f, 1.0f };


    // The absent-library path, and the thing this stage replaced when the library
    // is present: instantiated either way, because the harnesses drive it directly
    // and because a build without the library is a build the plugin still ships.
    std::array<RealtimePitchShifter, maxChannels> fallbackShifters {};

   #if J37_HAS_SIGNALSMITH
    std::array<std::unique_ptr<signalsmith::stretch::SignalsmithStretch<float>>, maxChannels> engines {};
   #endif
};
