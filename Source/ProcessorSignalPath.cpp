// =============================================================================
//  The signal path: everything that runs between the host's block and the machine's
//  output.
//
//  Moved out of PluginProcessor.cpp whole - 3,870 lines of it, in order - because
//  that file is the processor's LIFECYCLE (what it is constructed with, what a
//  session saves, what the host asks it) and this is what it does to the audio. The
//  two are read for different reasons and by different people, and the one that
//  dominates the file by length was the one nobody could find anything in.
//
//  What is here, in the order the engine runs it:
//
//    processBlock()              the host entry point: pick the oversampling engine,
//                                hand the block to processTapeEngine()
//    setTransportState()         the public transport command, and the host sync it
//    flushPendingTransportHostSync()  flushes that the editor asks for
//    setSpindownHeld()           the platter brake, held from the panel
//    processBypassedBlock()      what the machine does in BYPASS and DELTA
//    processPostMachineStages()  the corrector, the IR, the room and the vinyl stage
//    scaleOffsetsForMode()       the twelve scale degrees autotune snaps to
//    processAutoTuneSample()     the optional pitch correction: the control, one frame
//                                at a time, and the call into the stage that does it
//    publishBlockTelemetry()     what the panel's meters read, published per block
//    processTapeEngine()         the machine: the block's own setup, and the loop that
//                                runs it
//    processOneSample()          one sample of that block, which is where the audio is
//                                touched
//
//  Nothing was retyped. The spans came out of PluginProcessor.cpp by matching their
//  exact bytes and went in unchanged, so every comment that explains why a stage is
//  shaped the way it is came along with it.
//
//  Two headers came out of the same move, because the helpers this file calls are
//  also called by code that stayed behind: Source/DSP/HotPathMath.h holds the five
//  inline shapers (the preparation code builds its one-pole coefficients with the
//  same two functions), and Source/HotPathProbe.h holds the probe counters the hot
//  loop increments and the processor's telemetry readout inspects. Both say in their
//  own banners why they had to stop being file-local.
//
//  The machine is two pieces, and where the line between them is drawn is the whole point:
//  what one block is SET UP AS is a type (TapeBlockState, declared in PluginProcessor.h)
//  and what happens to one sample is a function of its own (processOneSample below). The
//  coefficients between them keep leaving processTapeEngine() a group at a time, as pure
//  stages under Source/DSP/ that the DSP harness measures rather than only compiles: the
//  block-rate coefficients, the wander, the tape voicing, the couplings, the glue
//  operating points and the delay head's time are headers of their own now. See
//  SPLITTING-BIG-FILES.md, section F.
// =============================================================================
#include "PluginProcessor.h"

#include <chrono>

// The thread table the shutdown report reads: the audio thread names itself in
// processBlock below.
#include "Diagnostics/DiagCore.h"

#include "DSP/AntiPhaseDetector.h"
#include "DSP/AutoGainCompensator.h"
#include "DSP/BlockRateCoefficients.h"
#include "DSP/DelayTime.h"
#include "DSP/GlueOperatingPoints.h"
#include "DSP/HotPathMath.h"
#include "DSP/MixCrossfader.h"
#include "DSP/MultibandPhaseGuard.h"
#include "DSP/PitchCorrectionRule.h"
#include "DSP/TapeSaturationDrive.h"
#include "DSP/TapeTransportFrame.h"
#include "DSP/TrackBleed.h"
#include "DSP/SafetyLimiter.h"
#include "DSP/StereoWidth.h"
#include "DSP/TapeCouplings.h"
#include "DSP/TapeModulation.h"
#include "DSP/TapeModulationDepth.h"
#include "DSP/TapeModulationFrame.h"
#include "DSP/TapeVoicing.h"
#include "HotPathProbe.h"
#include "ScaleDegrees.h"


namespace
{
// Continuous pseudo-random tape noise: a 32-bit LCG held per instance, so the
// hiss is uncorrelated between instances and reproducible for a given one.
// The floor itself is constant - see the note in the tape loop for why there is
// no programme-dependent levelling.
// It is a function rather than a field of TapeBlockState because it takes its own
// state by reference and touches nothing else of the block's, and because it is
// called from inside the machine - where holding it as a std::function would be an
// indirect call per sample.
inline float nextNoise (std::uint32_t& state) noexcept
{
    state = state * 1664525u + 1013904223u;
    return static_cast<float> ((state >> 8) & 0x00ffffffu) * (1.0f / 8388608.0f) - 1.0f;
}

// Configure the track-layout geometry once per block and return the matching
// noise scale for the per-sample tape-floor calculation.
inline float configureTrackGeometry (FirstAudioProcessor::TapeBlockState& state,
                                     int tracksIndex, int bleedBufferLength) noexcept
{
    //  The three modelled layouts, then OFF - the layout not modelled at all:
    //  a full-width track per channel with no fringing field and no spacing, so
    //  the machine keeps its tape floor and loses only what the geometry was
    //  adding. OFF is the last index (see the note on the parameter) and it is
    //  written as its own branch rather than as a fourth row of the tables,
    //  because two of the three numbers it needs are "no term at all".
    static constexpr float tracksWidthScale[3] { 1.00f, 0.94f, 0.82f };
    static constexpr float tracksNoiseScale[3] { 1.00f, 1.06f, 1.22f };

    if (tracksIndex == 3)
    {
        state.trackWidthScale = 1.0f;
        state.trackCrosstalk = 0.0f;
        state.trackBleedDelaySamples = juce::jlimit (1, bleedBufferLength - 2, 1);
        return 1.0f;
    }

    state.trackWidthScale = tracksWidthScale[tracksIndex];
    state.trackCrosstalk = j37dsp::kTrackCrosstalk[static_cast<std::size_t> (tracksIndex)];
    state.trackBleedDelaySamples = juce::jlimit (
        1, bleedBufferLength - 2,
        juce::roundToInt (j37dsp::kTrackSpacingMs[static_cast<std::size_t> (tracksIndex)]
                          * 0.001f * state.engineSampleRate));
    return tracksNoiseScale[tracksIndex];
}

inline bool autoTuneReadingIsUsable (bool& gateOpen, float confidence,
                                    float gateThreshold, float detected) noexcept
{
    if (confidence >= gateThreshold)
        gateOpen = true;
    else if (confidence < gateThreshold - 0.05f)
        gateOpen = false;

    return gateOpen && detected >= 45.0f && detected <= 1400.0f;
}

inline float autoTuneTargetFrequency (float detected, int tonic, int mode)
{
    const auto& offsets = j37::scale::offsets (mode);
    const auto midi = 69.0f + 12.0f * std::log2 (juce::jmax (1.0f, detected) / 440.0f);
    const auto nearest = juce::jlimit (-128, 255, juce::roundToInt (midi));
    auto target = nearest;

    if (mode != 0)
    {
        auto best = std::numeric_limits<int>::max();

        for (int candidate = nearest - 12; candidate <= nearest + 12; ++candidate)
        {
            const auto pitchClass = ((candidate - tonic) % 12 + 12) % 12;

            if (std::find (offsets.begin(), offsets.end(), pitchClass) != offsets.end()
                && std::abs (candidate - nearest) < best)
            {
                target = candidate;
                best = std::abs (candidate - nearest);
            }
        }
    }

    return 440.0f * std::pow (2.0f, (static_cast<float> (target) - 69.0f) / 12.0f);
}

inline void initialiseBlockMeasurements (FirstAudioProcessor::TapeBlockState& state,
                                         juce::dsp::AudioBlock<float>& block,
                                         int activeInputChannels) noexcept
{
    state.activeChannels = activeInputChannels;

    state.channelData = {};
    for (int channel = 0; channel < state.activeChannels; ++channel)
        state.channelData[static_cast<std::size_t> (channel)] =
            block.getChannelPointer (static_cast<std::size_t> (channel));

    state.inputPeak = 0.0f;
    state.outputPeak = 0.0f;
    state.inputSquares = 0.0;
    state.outputSquares = 0.0;
    state.peakReductionDb = 0.0f;
    state.inputPeakReductionDb = 0.0f;
    state.inputEnvelopeActivity = 0.0f;
    state.driftAccumulator = 0.0f;
    state.referenceBlockPower = 0.0f;
    state.currentLufs = -70.0f;
    state.clippingThisBlock = false;
    state.currentInputLufs = -70.0f;
    state.inputClippingThisBlock = false;
    state.inputChainHistory = {};
}

}


namespace
{
    /** The block probe the diagnostics trace reads.

        A destructor rather than two calls at the ends of processBlock, because
        processBlock has more than one way out (the oversampled path returns early)
        and a probe that only counted the common exit would report a session's
        load from whichever path nobody uses.

        With the switch off this is one bool and nothing else: no clock, no scan of
        the buffer, no counter. With it on it adds one steady_clock reading and one
        magnitude pass per block, which is why it is gated rather than always live.
    */
    class BlockProbe
    {
    public:
        BlockProbe (const juce::AudioBuffer<float>& bufferIn, double sampleRateIn,
                    bool shouldMeasure) noexcept
            : buffer (bufferIn), sampleRate (sampleRateIn), measuring (shouldMeasure)
        {
            if (measuring)
                started = std::chrono::steady_clock::now();
        }

        ~BlockProbe()
        {
            if (! measuring)
                return;

            const auto elapsed = std::chrono::duration<double> (
                std::chrono::steady_clock::now() - started).count();

            // The block's own duration is the budget it had: a callback that used
            // more than that is the definition of an overrun, and it is the number
            // the host's own dropout relies on. A processor with no rate yet (the
            // very first block of some hosts) is reported as no load rather than as
            // a division by zero.
            const auto budget = sampleRate > 0.0 && buffer.getNumSamples() > 0
                                    ? static_cast<double> (buffer.getNumSamples()) / sampleRate
                                    : 0.0;

            const auto load = budget > 0.0 ? elapsed / budget : 0.0;

            // Two channels is what every host hands an insert, and it is the pair
            // a "the sound is strange" report is about. The per-side peaks are
            // what say whether the output, ONE side of it, or the image between
            // the two is what broke - a single peak looks healthy for all three.
            if (buffer.getNumChannels() >= 2)
                j37diag::noteStereoBlock (load, sidePeak (0), sidePeak (1));
            else
                j37diag::noteAudioBlock (load, peak());
        }

        BlockProbe (const BlockProbe&) = delete;
        BlockProbe& operator= (const BlockProbe&) = delete;

    private:
        float sidePeak (int channel) const noexcept
        {
            return channel < buffer.getNumChannels()
                       ? buffer.getMagnitude (channel, 0, buffer.getNumSamples())
                       : 0.0f;
        }

        float peak() const noexcept
        {
            auto loudest = 0.0f;

            for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
                loudest = juce::jmax (loudest, buffer.getMagnitude (channel, 0,
                                                                    buffer.getNumSamples()));

            return loudest;
        }

        const juce::AudioBuffer<float>& buffer;
        double sampleRate = 0.0;
        bool measuring = false;
        std::chrono::steady_clock::time_point started {};
    };

    static void preservePeak (std::atomic<float>& target, float peak) noexcept
    {
        float current = target.load (std::memory_order_relaxed);
        while (peak > current && ! target.compare_exchange_weak (
                   current, peak, std::memory_order_relaxed))
        {
        }
    }

    static void applyBypassAutoTuneDelay (juce::dsp::AudioBlock<float>& block,
                                          const FirstAudioProcessor::BlockContext& context,
                                          CorrectorStage& corrector,
                                          AutoTuneInputDelay& inputDelay) noexcept
    {
        const auto frameChannels = juce::jmin (2, context.channels);

        for (int sample = 0; sample < context.samples; ++sample)
        {
            std::array<float, 2> frame {};

            for (int channel = 0; channel < frameChannels; ++channel)
                frame[static_cast<std::size_t> (channel)] = block.getSample (channel, sample);

            //  The same detector alignment the wet path gets: a bypassed plugin
            //  still owes the host the delay it reports, or the dry signal would
            //  arrive a detector window early against the corrected one.
            for (int channel = 0; channel < frameChannels; ++channel)
                frame[static_cast<std::size_t> (channel)]
                    = inputDelay.process (channel, frame[static_cast<std::size_t> (channel)]);

            corrector.delayFrame (frame.data(), frameChannels);

            for (int channel = 0; channel < frameChannels; ++channel)
                block.setSample (channel, sample, frame[static_cast<std::size_t> (channel)]);
        }
    }

    struct BypassPeakAndRms
    {
        float peak = 0.0f;
        float rms = 0.0f;
    };

    static BypassPeakAndRms computeBypassPeakAndRms (const juce::dsp::AudioBlock<float>& block,
                                                     const FirstAudioProcessor::BlockContext& context) noexcept
    {
        float peak = 0.0f;
        double squares = 0.0;

        for (int channel = 0; channel < context.channels; ++channel)
            for (int sample = 0; sample < context.samples; ++sample)
            {
                const auto value = block.getSample (channel, sample);
                peak = juce::jmax (peak, std::abs (value));
                squares += static_cast<double> (value) * value;
            }

        const auto sampleCount = static_cast<double> (context.samples)
                               * static_cast<double> (juce::jmax (1, context.channels));
        const auto rms = sampleCount > 0.0
                             ? static_cast<float> (std::sqrt (squares / sampleCount))
                             : 0.0f;

        return { peak, rms };
    }
} // namespace

void FirstAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    // The shutdown report asks for the audio thread by id, and this is the thread
    // that has it. Two relaxed loads and, once, one store - no lock, no
    // allocation, nothing that could block the callback, and nothing at all when
    // the diagnostic switch is off.
    if (j37diag::enabled() && j37diag::recordedThreadId (j37diag::ThreadSlot::audio) == 0)
        j37diag::recordThread (j37diag::ThreadSlot::audio);

    juce::ScopedNoDenormals noDenormals;

    // The block probe: off with the switch, and then not even a clock read. With
    // it on, one steady_clock reading and one peak scan per block - the peak is
    // what makes a click, a NaN and a runaway gain distinguishable after the
    // fact, and the second reading is what says whether the block overran the
    // time it was given. This is measurement, never behaviour.
    const BlockProbe probe (buffer, getSampleRate(), j37diag::enabled());

    // The oversampling switch is a host parameter; a change requires rebuilding
    // nothing (three fixed engines exist side by side) - only the routing picks
    // which one runs, which is a cheap branch taken once per block.
    if (oversamplingParam != nullptr)
    {
        const auto requested = static_cast<int> (oversamplingParam->load());
        if (requested != static_cast<int> (currentOversampling))
            setOversamplingFactor (static_cast<OversamplingFactor> (requested),
                                   juce::jmax (1, lastBlockSize));
    }

    switch (currentOversampling)
    {
        case OversamplingFactor::x2:
        case OversamplingFactor::x4:
        case OversamplingFactor::x8:
        {
            if (auto* oversampler = oversamplers.getUnchecked (static_cast<int> (currentOversampling)))
            {
                // The block must be non-const: processSamplesDown writes the result
                // back into it, in place over the host's audio.
                juce::dsp::AudioBlock<float> block (buffer);
                processTapeEngine (oversampler->processSamplesUp (block), midiMessages);
                oversampler->processSamplesDown (block);
                // Autotune is part of the engine's final sample path, so it is
                // already processed at the same rate as the tape stage before
                // processSamplesDown(). Do not run a second post-downsample path.
                return;
            }
            break;
        }
        case OversamplingFactor::off:
        default:
            break;
    }

    processTapeEngine (buffer, midiMessages);
}

//==============================================================================
void FirstAudioProcessor::setTransportState (int state)
{
    // This public command originates outside processBlock, so host notification is
    // safe here. Engine-originated transitions are published through an atomic and
    // flushed by the editor timer instead of notifying the host from the audio thread.
    if (auto* parameter = parameters.getParameter ("transport"))
    {
        const auto target = static_cast<float> (juce::jlimit (0, 2, state));
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (target));
    }
}

void FirstAudioProcessor::flushPendingTransportHostSync()
{
    if (! transportHostSyncRequested.exchange (false, std::memory_order_acq_rel))
        return;

    const auto state = static_cast<float> (juce::jlimit (
        0, 2, transportHostSyncState.load (std::memory_order_acquire)));
    if (auto* parameter = parameters.getParameter ("transport"))
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (state));
}


void FirstAudioProcessor::setSpindownHeld (bool shouldHold)
{
    // This is called by the editor's button on the message thread. Update the host
    // parameter here; the audio thread reads its cached raw atomic once per block.
    spindownHeld.store (shouldHold, std::memory_order_relaxed);

    if (auto* parameter = parameters.getParameter ("spindown"))
        parameter->setValueNotifyingHost (shouldHold ? 1.0f : 0.0f);
}

bool FirstAudioProcessor::processBypassedBlock (juce::dsp::AudioBlock<float>& block,
                                                  const BlockContext& context)
{
    const auto bypassRequested = bypassParam != nullptr && bypassParam->load() >= 0.5f;
    const auto deltaRequested = deltaParam != nullptr && deltaParam->load() >= 0.5f;
    const bool deltaEngaged = deltaRequested || deltaListenSmoothed.isSmoothing()
                           || deltaListenSmoothed.getCurrentValue() > 0.0f;

    if (! bypassRequested || bypassSmoothed.isSmoothing()
        || bypassSmoothed.getCurrentValue() > 0.0f || deltaEngaged)
        return false;

    bypassActive.store (true, std::memory_order_relaxed);

    // A bypassed plugin still owes the host the latency it reports. With AUTOTUNE
    // engaged the corrector is part of the chain, so the dry signal this path
    // hands through gets the same lookahead the wet path would have had - without
    // it, bypass would arrive a block early against every other track in the
    // session. With the stage off the delay is zero and none of this costs
    // anything: the loop below advances no ring at all.
    if (autoTuneAmountParam != nullptr && autoTuneAmountParam->load() > 1.0e-5f)
        applyBypassAutoTuneDelay (block, context, activeCorrector(),
                                  activeAutoTuneInputDelay());

    const auto metrics = computeBypassPeakAndRms (block, context);
    const auto peak = metrics.peak;
    const auto rms = metrics.rms;
    const auto peakDb = juce::Decibels::gainToDecibels (peak, -70.0f);
    const auto rmsDb = juce::Decibels::gainToDecibels (rms, -70.0f);
    const auto combined = peakDb * 0.25f + rmsDb * 0.75f;

    // Preserve the highest peak until the UI reads it (getInputPeakLevel exchanges
    // to zero), so a transient in an early buffer is not lost to a later, quieter
    // block before the 30 Hz timer polls.
    preservePeak (inputPeakLevel, peak);
    preservePeak (outputPeakLevel, peak);
    inputRmsLevel.store (rms, std::memory_order_relaxed);
    outputRmsLevel.store (rms, std::memory_order_relaxed);
    inputPeakDb.store (peakDb, std::memory_order_relaxed);
    outputPeakDb.store (peakDb, std::memory_order_relaxed);
    inputRmsDb.store (rmsDb, std::memory_order_relaxed);
    outputRmsDb.store (rmsDb, std::memory_order_relaxed);
    inputLufs.store (rmsDb, std::memory_order_relaxed);
    outputLufs.store (rmsDb, std::memory_order_relaxed);
    inputVuDb.store (rmsDb, std::memory_order_relaxed);
    outputVuDb.store (rmsDb, std::memory_order_relaxed);
    inputCombinedDb.store (combined, std::memory_order_relaxed);
    outputCombinedDb.store (combined, std::memory_order_relaxed);
    inputClipping.store (peak > 1.0f, std::memory_order_relaxed);
    outputClipping.store (peak > 1.0f, std::memory_order_relaxed);
    inputGainReductionDb.store (0.0f, std::memory_order_relaxed);
    outputGainReductionDb.store (0.0f, std::memory_order_relaxed);
    inputCompressorActivity.store (0.0f, std::memory_order_relaxed);
    outputCompressorActivity.store (0.0f, std::memory_order_relaxed);
    compressorActivity.store (0.0f, std::memory_order_relaxed);
    return true;
}

void FirstAudioProcessor::processPostMachineStages (juce::dsp::AudioBlock<float>& block,
                                                    const BlockContext& context)
{
    const auto channels = context.channels;
    const auto samples = context.samples;
    const auto irMix = irMixSmoothed.getCurrentValue();
    if (channels <= 0 || samples <= 0) return;

    // -----------------------------------------------------------------------
    //  AUTOTUNE - the corrector's audio path, on the finished block.
    //
    //  The stage is driven one frame at a time here, exactly as it was inside the
    //  per-sample loop, but the LOOP around it is this block rather than the
    //  engine's, and that is the whole of the move: the phase vocoder behind
    //  CorrectorStage.h is handed blocks, so the stage has to be handed a block's
    //  worth of frames somewhere the engine can afford to wait for them. This is
    //  that place, and it is the same place - and the same reasoning - the IR
    //  cabinet, the reverb and the vinyl stage below are processed in.
    //
    //  It runs BEFORE the IR and the room on purpose. Both of those hear the
    //  corrected performance rather than the raw one, which is what the chain said
    //  when the stage was inside the loop, so moving it here changes the ORDER of
    //  the protection stages and not of the effects: what the corrector is fed is
    //  still the tape machine's output, and what the reverb is fed is still the
    //  corrected signal.
    //
    //  The lookahead the stage costs is reported to the host (see
    //  publishReportedLatency) and is zero while TUNE AMOUNT is zero, so a session
    //  that does not use the stage pays nothing for it - no latency, no CPU, and
    //  the bit-for-bit pass-through the panel's own documentation promises.
    //  TUNE AMOUNT is also the only on/off: there is no switch to disagree with.
    // -----------------------------------------------------------------------
    const bool autoTuneEngaged = autoTuneAmountParam != nullptr
                                 && autoTuneAmountParam->load() > 1.0e-5f;

    if (autoTuneEngaged && activeCorrector().isPrepared())
    {
        const auto frameChannels = juce::jmin (2, channels);

        for (int i = 0; i < samples; ++i)
        {
            std::array<float, 2> tuneFrame {};

            for (int c = 0; c < frameChannels; ++c)
                tuneFrame[static_cast<std::size_t> (c)]
                    = block.getChannelPointer (static_cast<std::size_t> (c))[i];

            //  ONE pass per frame. processAutoTuneSample() is the whole stage -
            //  it measures the note AND hands the frame to the corrector - so
            //  calling processFrame() again here ran the shifter twice on every
            //  sample. That is what the stage sounded like: the first pass made
            //  the corrected note, the second shifted it a second time, and the
            //  two grains did not cancel, they chorused. The corrector is
            //  in place, so the frame written back below is the once-corrected
            //  one and nothing original is left underneath it.
            processAutoTuneSample (tuneFrame.data(), frameChannels, context.sampleRate);

            for (int c = 0; c < frameChannels; ++c)
                block.getChannelPointer (static_cast<std::size_t> (c))[i]
                    = tuneFrame[static_cast<std::size_t> (c)];
        }
    }

    const auto irActive = processIrStage (block, channels, samples, irMix);
    processReverbAndVinylStages (block, context, irMix, irActive);
    processPostEffectsSafetyLimiter (block, channels, samples);
}

bool FirstAudioProcessor::processIrStage (juce::dsp::AudioBlock<float>& block,
                                         int channels, int samples, float irMix)
{
    auto& irStage = activeIrStage();
    if (irMix <= 1.0e-5f || ! irStage.hasIr
        || channels > postFxScratch.getNumChannels()
        || samples > postFxScratch.getNumSamples())
        return false;

    for (int c = 0; c < channels; ++c)
            // AudioBlock::getChannelPointer takes the channel as a size_t; the
            // loops count channels as int because everything around them (frame
            // widths, the stage APIs) does. The five casts in this function are
            // that boundary and nothing else - -Wsign-conversion on both compilers.
            postFxScratch.copyFrom (c, 0, block.getChannelPointer (static_cast<std::size_t> (c)),
                                    samples);
    // Process only this block's samples; unused scratch capacity contains old frames.
    irStage.process (postFxScratch, channels, samples, true);
    return true;
}

void FirstAudioProcessor::processReverbAndVinylStages (juce::dsp::AudioBlock<float>& block,
                                                       const BlockContext& context,
                                                       float irMix, bool irActive)
{
    const auto channels = context.channels;
    const auto samples = context.samples;
    const auto reverbMix = reverbMixSmoothed.getCurrentValue();
    const auto vinylMix = vinylSmoothed.getCurrentValue();
    if (reverbMix <= 1.0e-5f && vinylMix <= 1.0e-5f && ! irActive) return;

    DattorroRoom::Settings reverbSettings;
    reverbSettings.size = reverbSizeSmoothed.getCurrentValue();
    reverbSettings.mix = reverbMix;
    reverbSettings.preDelayMs = reverbPreDelayParam != nullptr ? reverbPreDelayParam->load() : 20.0f;
    reverbSettings.damping = reverbDampParam != nullptr ? reverbDampParam->load() : 0.45f;
    reverbSettings.width = reverbWidthParam != nullptr ? reverbWidthParam->load() : 1.0f;
    reverbSettings.lowCutHz = reverbLowCutParam != nullptr ? reverbLowCutParam->load() : 120.0f;

    // Reuse the processor-owned limiter so its detector and gain envelope persist
    // across blocks, just as they do for the main safety stage.
    // The room takes the WHOLE frame rather than one channel of it: Dattorro's
    // network is fed one signal and its width comes from tapping the tank twice,
    // so there is no per-channel reverb to call. That is what the two loops around
    // it are for - the IR blend is per channel, the tank is one pass over the
    // frame, and the vinyl stage after it is per channel again.
    //
    // The frame is a fixed pair because isBusesLayoutSupported allows a mono or a
    // stereo bus and nothing else; the clamp is what a host that ignores that
    // costs, which is a channel left out rather than a write past the pair.
    const auto frameWidth = juce::jmin (2, channels);
    float frame[2] {};

    // The user's noise print, if one is loaded: ONE acquire load for the whole
    // block, not one per sample. The pointer stays valid for the block even if
    // the loader publishes another one mid-way through it, because a retired
    // print is never freed until the audio thread is stopped - which is the
    // whole reason Source/DSP/NoiseLoader.h keeps a retirement list instead of
    // deleting at the swap. Null here is the ordinary case: the stage then
    // synthesises its own surface, exactly as it did before prints existed.
    const auto* noisePrint = noiseLoader.active();
    vinylL.noisePrint = noisePrint;
    vinylR.noisePrint = noisePrint;

    if (noisePrint != nullptr && ! noisePrint->empty())
    {
        const double printStep = 1.0 / static_cast<double> (juce::jmax (1.0f, oversamplingRateFactor));
        vinylL.noisePrintStep = printStep;
        vinylR.noisePrintStep = printStep;
    }
    else
    {
        vinylL.noisePrintStep = 1.0;
        vinylR.noisePrintStep = 1.0;
    }

    for (int i = 0; i < samples; ++i)
    {
        for (int c = 0; c < frameWidth; ++c)
        {
            auto* data = block.getChannelPointer (static_cast<std::size_t> (c));
            auto value = data[i];
            if (irActive) value += (postFxScratch.getSample (c, i) - value) * irMix;
            frame[c] = value;
        }

        if (reverbMix > 1.0e-5f)
            activeReverb().processFrame (frame, frameWidth, reverbSettings);

        for (int c = 0; c < frameWidth; ++c)
        {
            auto* data = block.getChannelPointer (static_cast<std::size_t> (c));
            auto value = frame[c];
            if (vinylMix > 1.0e-5f)
            {
                auto& stage = c == 0 ? vinylL : vinylR;
                const auto noiseLevel = noiseLvlSmoothed.getCurrentValue() * noiseTrimSmoothed.getCurrentValue();

                // The print's gain is the file's own level scaled by NOISE and by
                // the vinyl mix, and nothing else: a print is a RECORDING of a
                // surface, so attenuating or normalising it here would make two
                // prints of the same surface at different levels sound identical.
                value = stage.process (value, c, vinylCrackleSmoothed.getCurrentValue() * vinylMix * noiseLevel,
                                       vinylRumbleSmoothed.getCurrentValue() * vinylMix * noiseLevel, vinylMix,
                                       vinylRumbleCoefficient, vinylWarmthCoefficient, vinylNoiseState,
                                       noiseLevel * vinylMix);
            }
            data[i] = value;
        }
    }
}

void FirstAudioProcessor::processPostEffectsSafetyLimiter (juce::dsp::AudioBlock<float>& block,
                                                           int channels, int samples)
{
    const auto frameWidth = juce::jmin (2, channels);
    // IR, reverb and vinyl can add peaks. Limit after them so their output also
    // stays inside the output ceiling while normal material remains unchanged.
    for (int i = 0; i < samples; ++i)
    {
        float peak = 0.0f;
        for (int c = 0; c < frameWidth; ++c)
            peak = juce::jmax (peak,
                               std::abs (block.getChannelPointer (static_cast<std::size_t> (c))[i]));

        const auto gain = limiter.process (peak);
        for (int c = 0; c < frameWidth; ++c)
        {
            auto* data = block.getChannelPointer (static_cast<std::size_t> (c));
            data[i] = softClip (data[i] * gain);
        }
    }
}

const std::array<int, 12>& FirstAudioProcessor::scaleOffsetsForMode (int modeIndex) noexcept
{
    // The table itself is Source/ScaleDegrees.h, shared with the OSC ring: the
    // corrector snaps to these degrees and the ring lays them out as the notes it
    // can land on, so one key has one table rather than two copies that agree
    // until one of them is edited.
    return j37::scale::offsets (modeIndex);
}

/**
    The optional pitch correction, one frame at a time.

    Where the reading comes from, and what it is trusted for, is the whole of what
    changed here. The estimate is YIN's (see PitchTracker: a period detector, not
    a crossing counter), and the stage only corrects while that detector is
    actually CONFIDENT. Below the confidence gate the correction glides back to
    unity and the shifter is told to read at unity with a phase-locked splice, so
    the note passes through untouched and unclicked; the alternative - correcting
    towards a number the detector made up out of a cymbal or a breath - is the
    failure the panel used to call "does nothing", because what it did do was
    audible only as wrongness.

    The shifter is handed the detected PERIOD on every frame rather than a fixed
    grain. That is what makes the crossfade a crossfade: its two read heads land
    a whole period apart on a periodic signal, so the fading halves are the same
    waveform and the splice is inaudible. A smooth pad, a chord and a noisy
    fret-release all have readings the detector withholds, and those are exactly
    the frames where the fallback grain is used.

    TUNE AMOUNT is the gate's partner rather than its rival: it sets how much of
    the correction is asked for, while SPEED sets how fast the request travels.
    Half the amount is half the pull, so a low setting nudges and a high one lands
    the note fully on the scale; the two are separate controls because a deep
    correction does not have to be a fast one. At zero the stage is out of the path
    entirely, the detector with it, and the signal is bit-for-bit the one that
    arrived.
*/
void FirstAudioProcessor::processAutoTuneSample (float* samples, int channels, float rate) noexcept
{
    if (samples == nullptr)
        return;

    const auto amount = juce::jlimit (0.0f, 1.0f,
                                      autoTuneAmountParam != nullptr ? autoTuneAmountParam->load() : 0.0f);

    if (amount <= 1.0e-5f)
        return;

    const auto tonicValue = tuningTonicParam != nullptr ? static_cast<int> (tuningTonicParam->load()) : 0;
    const auto tonic = ((tonicValue % 12) + 12) % 12;
    const auto mode = tuningModeParam != nullptr ? static_cast<int> (tuningModeParam->load()) : 0;
    const auto stageRate = rate > 1.0f ? rate : 48000.0f;

    // SPEED is the correction's time constant, separate from its depth. The
    // mapping is cubic at the slow end so the useful, transparent part of the
    // travel gets most of the knob: 0 % is 100 ms, 50 % about 13 ms, 100 % 1 ms.
    // The coefficient is rebuilt here from the ENGINE rate, which is what makes
    // a session at 96 kHz correct at the same speed as one at 48 kHz; the old
    // fixed per-frame coefficient changed its time constant with the rate.
    // RANGE and OCTAVE are read once per frame like the key and the mode. RANGE
    // is the grip in semitones (the old fixed semitone is now the default value
    // of the control); OCTAVE transposes the corrected result by whole octaves.
    const auto range = juce::jlimit (1.0f, 12.0f,
                                     autoTuneRangeParam != nullptr ? autoTuneRangeParam->load() : 1.0f);
    const auto octave = juce::jlimit (j37dsp::PitchCorrectionRule::minOctave,
                                      j37dsp::PitchCorrectionRule::maxOctave,
                                      autoTuneOctaveParam != nullptr
                                          ? juce::roundToInt (autoTuneOctaveParam->load()) : 0);

    const auto speed = juce::jlimit (0.0f, 1.0f,
                                     autoTuneSpeedParam != nullptr ? autoTuneSpeedParam->load() : 0.5f);
    const auto retuneSeconds = 0.001f + std::pow (1.0f - speed, 3.0f) * 0.099f;
    const auto glide = 1.0f - std::exp (-1.0f / (retuneSeconds * stageRate));

    // The return to unity is its own, slower gesture. A gate that closes because
    // a note ended should fade the correction out over 30 ms rather than snap the
    // shifter to 1.0, which is heard as a click on the last syllable.
    const auto releaseGlide = 1.0f - std::exp (-1.0f / (0.030f * stageRate));

    // TOLERANCE and GATE are read once per frame, like the key and the mode. A
    // gate with five points of hysteresis keeps a note hovering at the threshold
    // from switching the corrector on and off every analysis window; that chatter
    // is the other way a corrector adds distortion of its own.
    const auto tolerance = juce::jlimit (0.0f, 100.0f,
                                         autoTuneToleranceParam != nullptr
                                             ? autoTuneToleranceParam->load() : 10.0f);
    const auto gateThreshold = juce::jlimit (0.05f, 0.95f,
                                             autoTuneGateParam != nullptr
                                                 ? autoTuneGateParam->load() : 0.5f);

    // What the stage below is handed, one entry per channel: the ratio that
    // channel's signal should be read at, and the period the fallback shifter
    // splices on. The ratios start at unity, so a channel the loop never reaches
    // (a mono bus) is a pass-through rather than a stale value, and a channel whose
    // reading is gated out simply keeps it.
    autoTuneRatiosForFrame = { 1.0f, 1.0f };
    autoTunePeriodHintsFor = { 0, 0 };

    auto& trackers = activeAutoTuneTrackers();

    for (int channel = 0; channel < juce::jlimit (0, 2, channels); ++channel)
    {
        const auto i = static_cast<std::size_t> (channel);
        const auto input = samples[i];
        auto& tracker = trackers[i];

        tracker.push (input);

        //  The audio the corrector is about to shift is delayed by the
        //  detector's own group delay, so the ratio computed from `detected`
        //  lands on the samples that reading was taken from. Without it a note
        //  whose pitch moves is corrected towards a pitch it has already left,
        //  and the movement is AMPLIFIED - see Source/DSP/AutoTuneInputDelay.h.
        //  The tracker itself still reads the undelayed frame, or its reading
        //  would describe a sample even older than the delay accounts for.
        samples[i] = activeAutoTuneInputDelay().process (channel, input);

        const auto detected = tracker.frequency();
        const auto confidence = tracker.confidence();

        // The gate opens at GATE and closes five points below it. Below the gate
        // the stage is transparent: unity ratio, and a splice length of zero tells
        // the shifter to use its fixed fallback grain. The return is the slower
        // release gesture, not the retune glide.
        auto& gateOpen = autoTuneGateOpen[i];

        if (! autoTuneReadingIsUsable (gateOpen, confidence, gateThreshold, detected))
        {
            autoTuneCorrectionSmoothed[i] += (1.0f - autoTuneCorrectionSmoothed[i])
                                               * releaseGlide;
            autoTuneRatiosForFrame[i] = autoTuneCorrectionSmoothed[i];

            // Hold the last trusted period through the release. Switching to
            // the fallback grain the instant the gate shuts moves the splice
            // while the ratio is still non-unity, which is a click on the last
            // syllable; the grain can go once the ratio has actually arrived.
            autoTunePeriodHintsFor[i] = autoTuneLastPeriodHint[i];
            continue;
        }

        // The target is the closest note in the selected scale, or the nearest
        // semitone in chromatic mode. Keep that mapping separate from frame state.
        const auto targetHz = autoTuneTargetFrequency (detected, tonic, mode);

        // The pull itself, with the rules that make it a corrector rather than a
        // quantiser: a reading within TOLERANCE of the target is left ALONE (the
        // dead zone - a voice is never exactly on the grid, and the part of the
        // performance that is slightly off is the part that sounds human), RANGE
        // clamps the grip in semitones, and OCTAVE transposes the corrected
        // result. All of it lives in Source/DSP/PitchCorrectionRule.h, where
        // tests/pitch drives it at exact cents either side of every boundary.
        //
        // TUNE AMOUNT is the DEPTH and SPEED is the travel. Half the amount is
        // half the pull - a note a hair sharp lands, a note a quarter-tone flat
        // is only nudged - while the glide comes from SPEED alone, so a deep
        // correction can still be a slow, transparent one. Zero amount is the
        // stage's off switch, checked at the top of this function.
        const auto ratio = j37dsp::PitchCorrectionRule::ratio (detected, targetHz, amount,
                                                               tolerance, range, octave);

        autoTuneCorrectionSmoothed[i] += (ratio - autoTuneCorrectionSmoothed[i]) * glide;

        // The splice length is the period of the material in frames of the
        // SHIFTER's rate. The tracker measured it at its own decimated rate, so
        // it is rescaled here - the one place that knows both rates.
        const auto stagePeriod = tracker.periodFrames() * stageRate / tracker.analysisRateHz();
        const auto periodHint = stagePeriod > 0.0f ? juce::roundToInt (stagePeriod) : 0;

        autoTuneRatiosForFrame[i] = autoTuneCorrectionSmoothed[i];
        autoTunePeriodHintsFor[i] = periodHint;

        if (periodHint > 0)
            autoTuneLastPeriodHint[i] = periodHint;
    }

    // The audio path, once for the frame. Everything above this line is the
    // CONTROL - what note is playing, where it should sit, how fast the pull is
    // allowed to travel - and the line below is the engine that does it. Which
    // engine is Source/DSP/CorrectorStage.h's business, not this function's.
    activeCorrector().processFrame (samples, autoTuneRatiosForFrame.data(),
                                    autoTunePeriodHintsFor.data(), channels);
}

void FirstAudioProcessor::publishBlockTelemetry (const BlockContext& context,
                                                float inputPeak, float inputRms,
                                                float outputPeak, float outputRms,
                                                float inputPeakReductionDb, float peakReductionDb,
                                                float inputEnvelopeActivity, float driftNow,
                                                bool clippingThisBlock, bool inputClippingThisBlock,
                                                float currentLufs, float currentInputLufs,
                                                float driveInto)
{
    // -------------------------------------------------------------------------
    //  Four-way loudness meter.
    //
    //  Each view is converted to dB and then averaged with equal weight, so no single
    //  scale can dominate the combined reading:
    //
    //    dB   - true peak of the block, the only view that reports clipping
    //    RMS  - electrical average of the whole block
    //    LUFS - K-weighted, so it tracks perceived loudness rather than voltage
    //    VU   - 300 ms ballistic average, the classic programme-level display
    //
    //  Averaging in dB (rather than linear) keeps the four views comparable, because
    //  all four are already level scales; converting to linear first would let a single
    //  silent view drag the result toward -infinity.
    // -------------------------------------------------------------------------
    const auto outputPeakDbValue = juce::Decibels::gainToDecibels (outputPeak, -70.0f);
    const auto outputRmsDbValue = juce::Decibels::gainToDecibels (outputRms, -70.0f);
    const auto outputVuDbValue = juce::Decibels::gainToDecibels (vuAverage, -70.0f);

    constexpr float viewWeight = 0.25f;
    const auto combinedDb = outputPeakDbValue * viewWeight
                          + outputRmsDbValue * viewWeight
                          + currentLufs * viewWeight
                          + outputVuDbValue * viewWeight;

    outputPeakDb.store (outputPeakDbValue, std::memory_order_relaxed);
    outputRmsDb.store (outputRmsDbValue, std::memory_order_relaxed);
    outputLufs.store (currentLufs, std::memory_order_relaxed);
    outputVuDb.store (outputVuDbValue, std::memory_order_relaxed);
    outputCombinedDb.store (combinedDb, std::memory_order_relaxed);
    outputClipping.store (clippingThisBlock, std::memory_order_relaxed);

    // Same four-way treatment for the input side, so the two meters are directly
    // comparable: the difference between them is what the plugin did to the level.
    const auto inputPeakDbValue = juce::Decibels::gainToDecibels (inputPeak, -70.0f);
    const auto inputRmsDbValue = juce::Decibels::gainToDecibels (inputRms, -70.0f);
    const auto inputVuDbValue = juce::Decibels::gainToDecibels (inputVuAverage, -70.0f);

    const auto inputCombinedValue = inputPeakDbValue * viewWeight
                                  + inputRmsDbValue * viewWeight
                                  + currentInputLufs * viewWeight
                                  + inputVuDbValue * viewWeight;

    inputPeakDb.store (inputPeakDbValue, std::memory_order_relaxed);
    inputRmsDb.store (inputRmsDbValue, std::memory_order_relaxed);
    inputLufs.store (currentInputLufs, std::memory_order_relaxed);
    inputVuDb.store (inputVuDbValue, std::memory_order_relaxed);
    inputCombinedDb.store (inputCombinedValue, std::memory_order_relaxed);
    inputClipping.store (inputClippingThisBlock, std::memory_order_relaxed);

    // The linear peak and RMS levels the scene's peak lamp drains each tick
    // (getOutputPeakLevel is an exchange), published here exactly as the bypass
    // path publishes its own pair in processBypassedBlock.
    // Preserve the highest peak until the UI reads it (see processBlock above).
    preservePeak (inputPeakLevel, inputPeak);
    preservePeak (outputPeakLevel, outputPeak);
    inputRmsLevel.store (inputRms, std::memory_order_relaxed);
    outputRmsLevel.store (outputRms, std::memory_order_relaxed);

    // Subharmonic telemetry: what the undertone cascade is doing. Published once
    // per block from the LEFT generator, because the two are locked to the same
    // note by construction - the anti-phase protection keeps them together, and
    // reporting both would only invite the reader to compare two numbers that are
    // supposed to agree.
    subfundTrackedHz.store (subharmonicL.getTrackedFrequency (context.sampleRate),
                            std::memory_order_relaxed);
    subfundConfidence.store (subharmonicL.getCycleConfidence(), std::memory_order_relaxed);

    // Harmonic character, measured on the shaper earlier in the block. Published so the
    // panel can show the even/odd balance the tape stage is actually producing.
    evenHarmonicRatio.store (harmonicAnalyser.getEvenRatio(), std::memory_order_relaxed);
    oddHarmonicRatio.store (harmonicAnalyser.getOddRatio(), std::memory_order_relaxed);

    // Blocks of zero samples arrive during silence (and with some host buffer sizes),
    // and by then the per-sample smoothing would never have been advanced.
    inputGainSmoothed.skip (context.samples);
    outputGainSmoothed.skip (context.samples);
    mixSmoothed.skip (context.samples);
    widthSmoothed.skip (context.samples);
    bypassSmoothed.skip (context.samples);

    // Glue compressor telemetry: worst-case reduction this block plus an activity
    // envelope the UI can animate, both read without locking. Each stage publishes
    // its own reduction and activity so the editor can give it a dedicated meter.
    inputGainReductionDb.store (inputPeakReductionDb, std::memory_order_relaxed);
    outputGainReductionDb.store (peakReductionDb, std::memory_order_relaxed);
    inputCompressorActivity.store (juce::jlimit (0.0f, 1.0f, inputEnvelopeActivity),
                                   std::memory_order_relaxed);
    outputCompressorActivity.store (juce::jlimit (0.0f, 1.0f,
                                                  outputCompressor.getEnvelopeActivity()),
                                    std::memory_order_relaxed);
    compressorActivity.store (juce::jlimit (0.0f, 1.0f,
                                            juce::jmax (inputEnvelopeActivity,
                                                        outputCompressor.getEnvelopeActivity())),
                              std::memory_order_relaxed);

    // Transport drift mapped to 0..1 for the UI wobble, and a harmonic weight
    // derived from how hard the input is being driven into the tape curve.
    transportDrift.store (juce::jlimit (0.0f, 1.0f, 0.5f + driftNow * 2.0f),
                          std::memory_order_relaxed);
    harmonicCharacter.store (driveInto, std::memory_order_relaxed);

    // Publish the complete frame last, after every block value and mirror is final.
    publishTelemetryFrame (inputPeakReductionDb, peakReductionDb,
                           inputEnvelopeActivity, driveInto);
}

void FirstAudioProcessor::publishTelemetryFrame (float inputPeakReductionDb,
                                                 float peakReductionDb,
                                                 float inputEnvelopeActivity,
                                                 float driveInto)
{
    // Assemble and publish the complete frame, preserving enqueue-then-mirror order.
    TelemetryFrame frame;
    frame.inputPeakDb = inputPeakDb.load (std::memory_order_relaxed);
    frame.inputRmsDb = inputRmsDb.load (std::memory_order_relaxed);
    frame.inputLufs = inputLufs.load (std::memory_order_relaxed);
    frame.inputVuDb = inputVuDb.load (std::memory_order_relaxed);
    frame.inputCombinedDb = inputCombinedDb.load (std::memory_order_relaxed);
    frame.inputClipping = inputClipping.load (std::memory_order_relaxed);

    frame.outputPeakDb = outputPeakDb.load (std::memory_order_relaxed);
    frame.outputRmsDb = outputRmsDb.load (std::memory_order_relaxed);
    frame.outputLufs = outputLufs.load (std::memory_order_relaxed);
    frame.outputVuDb = outputVuDb.load (std::memory_order_relaxed);
    frame.outputCombinedDb = outputCombinedDb.load (std::memory_order_relaxed);
    frame.outputClipping = outputClipping.load (std::memory_order_relaxed);

    frame.inputGainReductionDb = inputPeakReductionDb;
    frame.outputGainReductionDb = peakReductionDb;
    frame.inputCompressorActivity = inputEnvelopeActivity;
    frame.outputCompressorActivity = outputCompressor.getEnvelopeActivity();
    frame.compressorActivity = juce::jmax (inputEnvelopeActivity,
                                           outputCompressor.getEnvelopeActivity());

    frame.transportDrift = transportDrift.load (std::memory_order_relaxed);
    frame.harmonicCharacter = driveInto;
    frame.evenHarmonicRatio = evenHarmonicRatio.load (std::memory_order_relaxed);
    frame.oddHarmonicRatio = oddHarmonicRatio.load (std::memory_order_relaxed);

    // The spectrum has no mirror atomic, so builds without the queue show a flat
    // curve rather than a stale one.
    frame.spectrumBandsDb = spectrumAnalyser.bands();
    frame.subfundTrackedHz = subfundTrackedHz.load (std::memory_order_relaxed);
    frame.subfundConfidence = subfundConfidence.load (std::memory_order_relaxed);
    frame.antiPhaseAmount = antiPhaseCorrection;
    frame.transportRamp = transportRampPublished.load (std::memory_order_relaxed);
    frame.spindownRamp = spindownRampPublished.load (std::memory_order_relaxed);
    frame.bypassActive = bypassActive.load (std::memory_order_relaxed);

#if J37_HAS_RWQ
    // The editor is the queue's sole consumer. A full ring drops this newest frame
    // rather than waiting; atomic mirrors still publish the latest values.
    juce::ignoreUnused (telemetryQueue.try_enqueue (frame));
#endif

    telemetryInputPeakDb.store (frame.inputPeakDb, std::memory_order_relaxed);
    telemetryOutputPeakDb.store (frame.outputPeakDb, std::memory_order_relaxed);
    telemetryInputRmsDb.store (frame.inputRmsDb, std::memory_order_relaxed);
    telemetryOutputRmsDb.store (frame.outputRmsDb, std::memory_order_relaxed);
    telemetryAntiPhase.store (frame.antiPhaseAmount, std::memory_order_relaxed);
    telemetryPlatter.store (frame.transportRamp, std::memory_order_relaxed);
}

void FirstAudioProcessor::configureBlockRateCoefficients (float engineSampleRate, float cabinetAmount)
{
    const auto blockRate = j37rate::makeBlockRateCoefficients (engineSampleRate, cabinetAmount);
    cabinetLowCoefficient = blockRate.cabinetLow;
    cabinetPeakCoefficient = blockRate.cabinetPeak;
    presenceCoefficient = blockRate.presence;
    sagAttackCoefficient = blockRate.sagAttack;
    sagReleaseCoefficient = blockRate.sagRelease;

    // The limiter's four coefficients and its ceiling travel together, so they are
    // handed over as one struct rather than kept as five members of this engine -
    // and the stage that reads them is Source/DSP/SafetyLimiter.h.
    j37dsp::SafetyLimiter::Coefficients limiterCoefficients;
    limiterCoefficients.detectorAttack = blockRate.limiterDetectorAttack;
    limiterCoefficients.detectorRelease = blockRate.limiterDetectorRelease;
    limiterCoefficients.catchCoefficient = blockRate.limiterCatch;
    limiterCoefficients.recoveryCoefficient = blockRate.limiterRecovery;
    limiterCoefficients.ceiling = blockRate.limiterCeiling;
    limiter.prepare (limiterCoefficients);

    antiPhaseCoefficient = blockRate.antiPhase;
}

//==============================================================================
//  OSC: the note the deck's ring landed on, generated into the machine's INPUT.
//
//  Where it goes is the whole design. The tone is summed into the block before
//  any stage runs, so INPUT trims it, the machine colours it, MIX blends it and
//  the output stage finishes it - the panel's own generator sounds like this
//  machine rather than like a tone that was pasted over the top of one. The
//  alternative (summing at the end) was refused for exactly that reason: it
//  would have been a tone the user's settings could not reach.
//
//  Three things keep it from sounding like a defect:
//
//    - a GATE that is a one-pole toward the switch's state, so pressing OSC
//      fades the tone in and out over about fifteen milliseconds instead of
//      starting or stopping it mid-cycle with a click;
//    - a MODAL STRIKE that each wall hit starts from scratch: six inharmonic
//      resonators tuned to the note, so a contact is heard as a struck bar
//      rather than as the previous note bending to a new pitch, and a harder
//      hit opens the upper modes as well as raising the level;
//    - no shared phase to reset. The bank's modes are independent, so a retune
//      is a new strike rather than a discontinuity in a running wave.
//
//  The bank itself is Source/DSP/ModalVoice.h: JUCE-free, allocation-free and
//  exercised by tests/osc, so the audio thread is not the only place it runs.
//
//  WHOSE CLOCK. With an editor on screen its timer steps the ball and calls
//  setOscNote(); with no editor the engine steps the SAME physics itself, in
//  advanceOscBall() above, from the state the editor handed over. Closing the
//  window therefore changes the clock, never the sound or the trajectory.
//
//  Everything it reads is an atomic written by the message thread or by that
//  clock and everything else is the voice, the gate and the pulse it has seen,
//  all owned here, so the audio thread takes no lock and allocates nothing. With
//  the switch off the function returns before the loop once the gate has faded,
//  which is what makes it free when the module is not in use.
//==============================================================================
void FirstAudioProcessor::advanceOscBall (double seconds) noexcept
{
    // The editor's handover is a one-shot: after this exchange the ball below is
    // the engine's own, and the atomics are its output for the next editor.
    if (oscBallPending.exchange (false, std::memory_order_acquire))
    {
        oscBall.x = oscBallX.load (std::memory_order_relaxed);
        oscBall.y = oscBallY.load (std::memory_order_relaxed);
        oscBall.vx = oscBallVX.load (std::memory_order_relaxed);
        oscBall.vy = oscBallVY.load (std::memory_order_relaxed);
        oscBall.angle = oscBallAngle.load (std::memory_order_relaxed);
        oscBall.angularVelocity = oscBallSpin.load (std::memory_order_relaxed);
        oscBall.accumulator = oscBallAccumulator.load (std::memory_order_relaxed);
        oscBall.randomState = oscBallRandom.load (std::memory_order_relaxed);
        j37::oscball::sanitise (oscBall);
    }

    const auto tonic = getTuningTonic();
    const auto mode = juce::jlimit (0, j37::scale::modeCount - 1, getTuningMode());
    const auto count = juce::jmax (1, j37::scale::ringNoteCount (mode));

    // A key change while the window is closed retunes the note under the sector
    // the ball last hit. The ball keeps its position and momentum: a key change
    // changes the instrument, it does not interrupt the bounce.
    if (tonic != oscSequencerTonic || mode != oscSequencerMode)
    {
        oscSequencerTonic = tonic;
        oscSequencerMode = mode;

        const auto sector = juce::jlimit (0, count - 1, oscSector.load (std::memory_order_relaxed));
        oscSector.store (sector, std::memory_order_relaxed);
        oscNoteMidi.store (j37::scale::ringNoteAt (tonic, mode, sector), std::memory_order_relaxed);
        oscImpactGain.store (0.80f, std::memory_order_relaxed);
        oscPulse.fetch_add (1, std::memory_order_relaxed);
    }

    const auto step = (seconds > 0.0 && std::isfinite (seconds))
                        ? static_cast<float> (seconds) : 0.0f;
    const auto result = j37::oscball::advance (oscBall, step);

    // Every contact is a note. Two in one block collapse into the last one - the
    // oscillator is monophonic, and the newest contact is the one still ringing.
    for (int impact = 0; impact < result.impactCount; ++impact)
    {
        const auto& hit = result.impacts[impact];
        const auto sector = j37::oscball::sectorForNormal (hit.normalX, hit.normalY, count);

        oscSector.store (sector, std::memory_order_relaxed);
        oscNoteMidi.store (j37::scale::ringNoteAt (tonic, mode, sector),
                           std::memory_order_relaxed);
        oscImpactGain.store (j37::oscball::gainForImpactSpeed (hit.speed),
                             std::memory_order_relaxed);
        oscPulse.fetch_add (1, std::memory_order_relaxed);
    }

    // Publish the state after stepping, so an editor opened now starts where the
    // engine actually is rather than at the previous window's last frame.
    oscBallX.store (oscBall.x, std::memory_order_relaxed);
    oscBallY.store (oscBall.y, std::memory_order_relaxed);
    oscBallVX.store (oscBall.vx, std::memory_order_relaxed);
    oscBallVY.store (oscBall.vy, std::memory_order_relaxed);
    oscBallAngle.store (oscBall.angle, std::memory_order_relaxed);
    oscBallSpin.store (oscBall.angularVelocity, std::memory_order_relaxed);
    oscBallAccumulator.store (oscBall.accumulator, std::memory_order_relaxed);
    oscBallRandom.store (oscBall.randomState, std::memory_order_relaxed);
}

void FirstAudioProcessor::mixOscillatorIntoInput (juce::dsp::AudioBlock<float>& block,
                                                  float engineSampleRate, int channels)
{
    const bool running = oscOnParam != nullptr && oscOnParam->load() >= 0.5f;

    // The engine is the ball's clock, always - with or without an editor. It used
    // to step only while no window existed, and to read the note an open editor
    // handed over; that made the module's rhythm a property of the panel's frame
    // rate, so a slow phone quantised every contact to a frame. Stepping here
    // puts every contact on the audio thread's own clock: the same bounce at 20
    // and at 60 fps. An editor now MIRRORS this state (OscRing::follow).
    if (running)
    {
        const auto blockSeconds = static_cast<double> (block.getNumSamples())
                                / static_cast<double> (juce::jmax (1.0f, engineSampleRate));
        advanceOscBall (blockSeconds);
    }

    const auto rate = juce::jmax (1.0f, engineSampleRate);

    // Oversampling changes the engine rate inside the same session. The voice's
    // resonator coefficients are derived from that rate, so a bank prepared at
    // the session rate would play flat or sharp by the oversampling factor. The
    // comparison is deliberately loose: it is a rate identity check, not a
    // control smoother, and a one-hertz difference is not a rate change.
    if (std::abs (oscVoice.sampleRateHz() - static_cast<double> (rate)) > 0.5)
        oscVoice.prepare (rate);

    // Nothing to render and nothing left to fade: stop cheaply. The voice keeps
    // its state across the off switch, but the gate is what the listener hears,
    // and a gate at zero is silence whether the tail is still ringing or not.
    if (! running && oscGate < 1.0e-5f)
    {
        oscGate = 0.0f;
        return;
    }

    // The ring hands over an absolute MIDI note (60 = C4), because its notes are
    // the degrees of the selected key across three octaves rather than twelve
    // semitones of one. Equal temperament, stated once here: A4 is 440 Hz and a
    // semitone is a twelfth of an octave, so no part of the panel needs its own
    // frequency table.
    const auto note = juce::jlimit (0, 127, oscNoteMidi.load (std::memory_order_relaxed));
    const auto frequency = 440.0f * std::pow (2.0f, static_cast<float> (note - 69) / 12.0f);
    const auto gain = juce::jlimit (0.05f, 2.0f,
                                    oscImpactGain.load (std::memory_order_relaxed));

    // A wall hit since the last block starts a new modal strike. It is a counter
    // read rather than a flag: two hits inside one block collapse into one note,
    // which is correct - the newest contact is the one that sounds. The gain
    // scales the bank and also opens its upper modes, so a hard hit is brighter
    // as well as louder; the old sine could only do the second.
    const auto pulse = oscPulse.load (std::memory_order_relaxed);
    if (pulse != oscSeenPulse)
    {
        oscSeenPulse = pulse;
        oscVoice.trigger (frequency, gain);
    }

    // The gate's time constant, as a per-sample fraction. It is computed once per
    // block; it is not a smoother that steps a control, so nothing here is
    // measured against the control ramp the rest of the engine uses.
    const auto gateStep = 1.0f - std::exp (-1.0f / (0.015f * rate));

    // Roughly -20 dBFS at the reference impact into the input: audible through a
    // neutral chain, and still thirty dB below the point where it would be the
    // loudest thing in the block for anyone who has simply left OSC on while
    // working on something else. The impact gain is already inside the modal
    // voice, so this is the fixed trim the bank's own output leaves for the
    // machine.
    constexpr float level = 0.125f;

    const auto numSamples = static_cast<int> (block.getNumSamples());
    const auto activeChannels = juce::jmax (0, juce::jmin (2, channels));

    for (int sample = 0; sample < numSamples; ++sample)
    {
        oscGate += ((running ? 1.0f : 0.0f) - oscGate) * gateStep;

        const auto value = oscVoice.renderSample() * level * oscGate;

        // Identical on every channel: this is one mono source entering a stereo
        // machine, not a stereo image of its own. Output-only channels (a
        // mono-in/stereo-out host) were cleared above and are left alone here.
        for (int channel = 0; channel < activeChannels; ++channel)
            block.setSample (channel, sample, block.getSample (channel, sample) + value);
    }
}

void FirstAudioProcessor::processTapeEngine (juce::dsp::AudioBlock<float> block,
                                             juce::MidiBuffer& midiMessages)
{
    // Everything this block is set up as, worked out below and read by the machine
    // one sample at a time (see TapeBlockState in PluginProcessor.h). The fields the
    // old locals put on the stack are here instead, because the machine is a function
    // now and cannot capture them.
    TapeBlockState state;

    juce::ignoreUnused (midiMessages);

    const int numSamples = static_cast<int> (block.getNumSamples());
    const auto engineSampleRate = juce::jmax (1.0f, sampleRate * oversamplingRateFactor);

    // Host automation and editor gestures both update this cached raw parameter;
    // sample it once at the block boundary for the transport engine.
    if (spindownParam != nullptr)
        spindownHeld.store (spindownParam->load (std::memory_order_relaxed) >= 0.5f,
                            std::memory_order_relaxed);

    // processBlock has already expanded oversampled blocks. Build all DSP time
    // constants against the rate of this block, not the host/base rate.
    state.engineSampleRate = engineSampleRate;

    // The engine works directly on the block: in the oversampled path the block
    // references the oversampler's internal storage, in the plain path it wraps
    // the host buffer. Either way processing is in place, so what arrives also
    // leaves through the same block.

    // Channels the engine actually works with: up to two, bounded by both what the
    // host delivers and what the oversampler's internal storage provides. Clearing
    // output-only channels (a mono-in/stereo-out host) must not write past the block.
    const int activeInputChannels = juce::jmin (2, juce::jmin (getTotalNumInputChannels(),
                                                               (int) block.getNumChannels()));

    // Clear any output-only channels (mono->stereo hosts) the host expects filled.
    // AudioBlock::clear() in JUCE 9 takes no arguments and clears EVERY channel,
    // so the per-channel primitive is FloatVectorOperations::clear directly -
    // exactly what AudioBlock's own clearInternal() calls.
    for (int channel = activeInputChannels;
         channel < juce::jmin (2, (int) block.getNumChannels());
         ++channel)
        juce::FloatVectorOperations::clear (
            block.getChannelPointer (static_cast<std::size_t> (channel)), numSamples);

    // Fast bypass exits before coefficient setup and the per-sample machine loop.
    // Delta Listen deliberately disables this shortcut until its fade reaches zero.
    BlockContext blockContext { numSamples, activeInputChannels, state.engineSampleRate };
    if (processBypassedBlock (block, blockContext))
        return;

    bypassActive.store (false, std::memory_order_relaxed);

    // The OSC module's note goes in HERE - at the input, before any stage, so the
    // whole machine processes it. It is deliberately after the bypass early-out
    // above: a machine switched out generates nothing, which is the difference
    // between a tone the plugin makes and a tone the plugin passes through.
    mixOscillatorIntoInput (block, state.engineSampleRate, activeInputChannels);

    neuralL.adoptPendingModel();
    neuralR.adoptPendingModel();

    const auto tapeType = static_cast<int> (tapeTypeParam->load());
    const auto speed = static_cast<int> (speedParam->load());
    const auto instrument = (instrumentParam != nullptr)
                                ? static_cast<int> (instrumentParam->load()) : 0;
    const auto drive = driveParam->load();
    const auto bias = biasParam->load();
    const auto tone = toneParam->load();
    const auto character = characterParam != nullptr ? characterParam->load() : 0.5f;
    const auto wow = wowParam->load();
    const auto flutter = flutterParam->load();
    const auto mix = (mixParam != nullptr ? mixParam->load() : 50.0f) * 0.01f;
    const auto outputDb = outputDbParam->load();
    const auto inputDb = inputDbParam->load();
    // WIDTH is centred at 50%: 0 is mono, 50 is natural, 100 doubles SIDE.
    const auto stereoWidth = widthParam != nullptr
        ? j37dsp::stereoWidthFromControl (widthParam->load()) : 1.0f;
    state.compressorThreshold = compressorThresholdParam != nullptr ? compressorThresholdParam->load() : -18.0f;
    state.compressorRatio = compressorRatioParam != nullptr ? compressorRatioParam->load() : 2.0f;
    state.compressorAttack = compressorAttackParam != nullptr ? compressorAttackParam->load() : 10.0f;
    state.compressorRelease = compressorReleaseParam != nullptr ? compressorReleaseParam->load() : 120.0f;
    state.compressorMakeup = compressorMakeupParam != nullptr ? compressorMakeupParam->load() : 0.0f;
    const auto compressorMix = compressorMixParam != nullptr ? compressorMixParam->load() : 0.0f;
    state.compressorMixAmount = juce::jlimit (0.0f, 1.0f, compressorMix);
    state.compressorUpwardAmount = compUpwardParam != nullptr
                                       ? juce::jlimit (0.0f, 1.0f, compUpwardParam->load()) : 0.0f;

    // -------------------------------------------------------------------------
    //  THE CREATIVE EFFECTS RACK: twenty-five amounts, read ONCE per block.
    //
    //  This is the same split every other control in the engine uses - block rate
    //  sets up, sample rate consumes - and it is what keeps twenty-five atomics
    //  out of the per-sample loop. The rack smooths each amount at audio rate from
    //  here (Source/DSP/FxRack.h), so a host writing a parameter between two blocks
    //  moves a fuzz's gain as a ramp rather than as a step.
    //
    //  A parameter with no value (a session saved before the rack existed) reads as
    //  zero: every stage out of the path, which is exactly the plugin those
    //  sessions were made with. SPEED is the one whose default is not zero - its
    //  0.5 is 1x - and that comes from the table, not from this fallback.
    // -------------------------------------------------------------------------
    fxTargets.wah = fxWahParam != nullptr ? fxWahParam->load() : 0.0f;
    fxTargets.antiSpike = fxAntiSpikeParam != nullptr ? fxAntiSpikeParam->load() : 0.0f;
    fxTargets.gate = fxGateParam != nullptr ? fxGateParam->load() : 0.0f;
    fxTargets.overdrive = fxOverdriveParam != nullptr ? fxOverdriveParam->load() : 0.0f;
    fxTargets.fuzz = fxFuzzParam != nullptr ? fxFuzzParam->load() : 0.0f;
    fxTargets.wavefolder = fxWavefolderParam != nullptr ? fxWavefolderParam->load() : 0.0f;
    fxTargets.bitcrusher = fxBitcrusherParam != nullptr ? fxBitcrusherParam->load() : 0.0f;
    fxTargets.rateCrusher = fxRateCrusherParam != nullptr ? fxRateCrusherParam->load() : 0.0f;
    fxTargets.ringMod = fxRingModParam != nullptr ? fxRingModParam->load() : 0.0f;
    fxTargets.octaver = fxOctaverParam != nullptr ? fxOctaverParam->load() : 0.0f;
    fxTargets.pitch = fxPitchParam != nullptr ? fxPitchParam->load() : 0.0f;
    fxTargets.comb = fxCombParam != nullptr ? fxCombParam->load() : 0.0f;
    fxTargets.formant = fxFormantParam != nullptr ? fxFormantParam->load() : 0.0f;
    fxTargets.dynamicEq = fxDynamicEqParam != nullptr ? fxDynamicEqParam->load() : 0.0f;
    fxTargets.deEsser = fxDeEsserParam != nullptr ? fxDeEsserParam->load() : 0.0f;
    fxTargets.chorus = fxChorusParam != nullptr ? fxChorusParam->load() : 0.0f;
    fxTargets.flanger = fxFlangerParam != nullptr ? fxFlangerParam->load() : 0.0f;
    fxTargets.phaser = fxPhaserParam != nullptr ? fxPhaserParam->load() : 0.0f;
    fxTargets.tremolo = fxTremoloParam != nullptr ? fxTremoloParam->load() : 0.0f;
    fxTargets.vibrato = fxVibratoParam != nullptr ? fxVibratoParam->load() : 0.0f;
    fxTargets.rotary = fxRotaryParam != nullptr ? fxRotaryParam->load() : 0.0f;
    fxTargets.vocoder = fxVocoderParam != nullptr ? fxVocoderParam->load() : 0.0f;
    fxTargets.granular = fxGranularParam != nullptr ? fxGranularParam->load() : 0.0f;
    fxTargets.spectral = fxSpectralParam != nullptr ? fxSpectralParam->load() : 0.0f;
    // SPEED's neutral is 0.5 (1x), not zero, so a missing parameter has to fall
    // back to the middle: zero here would mean half speed - a session that never
    // stated the control would come back an octave down, and the rack would never
    // close, because isActive() reads this target as off-centre.
    fxTargets.speed = fxSpeedParam != nullptr ? fxSpeedParam->load() : 0.5f;
    // STUTTER is an amount like the rest, and a missing parameter means out of
    // the path - the machine every session written before it existed was.
    fxTargets.stutter = fxStutterParam != nullptr ? fxStutterParam->load() : 0.0f;
    activeFxRack().setTargets (fxTargets);
    const auto autoTuneAmount = autoTuneAmountParam != nullptr ? autoTuneAmountParam->load() : 0.0f;
    state.autoTuneStrength = juce::jlimit (0.0f, 1.0f, autoTuneAmount);

    // The corrector's lookahead is part of the plugin's latency only while the
    // stage is engaged. That is the whole of the trade the library makes: a phase
    // vocoder is handed whole blocks, so it runs one block behind, and a session
    // whose AUTOTUNE is off pays none of it - the stage is not in the path at all,
    // and neither is the number. See publishReportedLatency().
    //  The corrector runs at the ENGINE's rate, but the host compensates in
    //  SESSION samples. `latencyFrames()` is therefore divided by the oversampling
    //  factor before it joins the oversampler's own (base-rate) latency; without
    //  that division a 2x session reported twice the corrector delay it had, and
    //  a 4x one four times, which pulled every other track early.
    //  The alignment delay is part of that number for the same reason: it is
    //  real latency the wet path adds, and leaving it out would put every other
    //  track in the session a detector window early.
    const auto correctorLatencyEngine = state.autoTuneStrength > 1.0e-5f
                                            ? activeCorrector().latencyFrames()
                                                  + activeAutoTuneInputDelay().frames()
                                            : 0;
    const auto correctorLatency = static_cast<int> (
        std::lround (static_cast<double> (correctorLatencyEngine)
                     / static_cast<double> (juce::jmax (1.0f, oversamplingRateFactor))));

    if (correctorLatency != publishedCorrectorLatencySamples)
    {
        publishedCorrectorLatencySamples = correctorLatency;
        publishReportedLatency();
    }
    // The anti-phase guard's switch, read once per block like every other choice.
    // A missing parameter (a host that restored a session written before the
    // switch existed) means ON: the guard is protection, and the safe reading of
    // "not stated" is the state the plugin has always shipped in.
    state.antiPhaseGuardOn = antiPhaseGuardParam == nullptr
                                 || antiPhaseGuardParam->load() >= 0.5f;

    // -------------------------------------------------------------------------
    //  MODELED TRACKS: the geometry of the tape, read once per block.
    //
    //  Three consequences of the layout, all of them geometry rather than taste:
    //
    //    widthScale   how WIDE each track is. A stereo deck's two tracks each
    //                 get half the tape; a three-track deck's get a third. A
    //                 narrower track reads less low end per channel and a
    //                 proportionally higher noise floor for the same tape, so
    //                 this is the same number driving both.
    //
    //    crosstalk    how much of the OTHER channel leaks into this one, from
    //                 the head's fringing field. The closer the tracks, the
    //                 more - so a three-track deck leaks most and the 2+3
    //                 layout, with a whole track between the two channels,
    //                 leaks least.
    //
    //    spacingDelay how long the leakage takes to arrive, in samples. The
    //                 fringing path is short but it is not instant, and on a
    //                 multitrack the spacing between the tracks is what sets
    //                 it - which is why the leak is a tiny DELAY rather than an
    //                 instantaneous blend. It is a fraction of a millisecond in
    //                 every real layout, so it reads as thickening rather than
    //                 as an echo, which is exactly what track-to-track bleed is.
    // -------------------------------------------------------------------------
    const auto tracksIndex = tracksParam != nullptr
                                 ? juce::jlimit (0, 3, static_cast<int> (tracksParam->load())) : 0;

    //       2-track        2+3 (4-track used as 2)     3-track
    //       widest/tightest spacing,       widest spacing,        narrowest tracks,
    //       least crosstalk                least crosstalk        most crosstalk
    // The same geometry table is shared by the state fields and the floor scale.
    const float trackNoiseScale = configureTrackGeometry (state, tracksIndex,
                                                           tracksBleedBufferLength);

    // The one-sample floor keeps the bleed line valid at every engine rate.

    // Output-stage switches are read once per block. Polarity is applied to each
    // final sample, after the clean-mono diagnostics, and auto gain gates the slow
    // programme-level compensator.
    state.polaritySign = (polarityParam != nullptr && polarityParam->load() >= 0.5f) ? -1.0f : 1.0f;
    state.autoGainEnabled = autoGainParam == nullptr || autoGainParam->load() >= 0.5f;
    // The two glue compressors, as one switch. A missing parameter (a session
    // written before the switch existed) means ON, which is the machine those
    // sessions were made with.
    glueShareSmoothed.setTargetValue (glueOnParam == nullptr || glueOnParam->load() >= 0.5f
                                          ? 1.0f : 0.0f);

    inputGainSmoothed.setTargetValue (juce::Decibels::decibelsToGain (inputDb));
    outputGainSmoothed.setTargetValue (juce::Decibels::decibelsToGain (outputDb));
    mixSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, mix));
    widthSmoothed.setTargetValue (stereoWidth);
    // BYPASS and DELTA are read here as plain flags for the smoother targets;
    // processBypassedBlock above read them for its own early-out.
    const auto bypassRequested = bypassParam != nullptr && bypassParam->load() >= 0.5f;
    const auto deltaRequested = deltaParam != nullptr && deltaParam->load() >= 0.5f;
    bypassSmoothed.setTargetValue (bypassRequested ? 0.0f : 1.0f);
    deltaListenSmoothed.setTargetValue (deltaRequested ? 1.0f : 0.0f);

    // Delay, stereo offset, noise trim and transport state. All read once per block
    // and fed to smoothers, so none of them can step the signal.
    const auto delayMs = delayTimeParam != nullptr ? delayTimeParam->load() : 0.0f;
    // The second head has ONE control and this is it: the tapped output's level
    // is its return amount, which is what a single LEVEL knob on a tape machine
    // means (TIME says where the head is, LEVEL says how loud its output is - see
    // the parameter's own note). It used to be two members bound to the SAME
    // parameter id under two different names, one called feedback and one called
    // level, which is an invitation to someone later "fixing" the level and
    // silently changing the decay instead.
    const auto delayFeedback = delayFeedbackParam != nullptr ? delayFeedbackParam->load() : 0.0f;
    const auto delayPingPong = delayPingPongParam != nullptr ? delayPingPongParam->load() : 0.0f;
    const auto delayTone = juce::jlimit (0.0f, 1.0f,
                                        delayToneParam != nullptr ? delayToneParam->load() : 0.5f);
    const auto delayLowCut = juce::jlimit (20.0f, 500.0f,
                                           delayLowCutParam != nullptr ? delayLowCutParam->load() : 80.0f);
    const auto delayDamp = juce::jlimit (0.0f, 1.0f,
                                         delayDampParam != nullptr ? delayDampParam->load() : 0.0f);
    state.delayTone = delayTone;
    state.delayDamp = delayDamp;
    const auto stOffsetUs = stOffsetParam != nullptr ? stOffsetParam->load() : 0.0f;
    const auto noiseAmount = noiseParam != nullptr ? noiseParam->load() : 0.5f;
    const auto noiseLvlAmount = noiseLvlParam != nullptr ? noiseLvlParam->load() : 1.0f;
    // The transport state, read once per block from the parameter. The engine reads
    // it here and does not write it: the state it settles on by itself (START
    // arriving at speed, or a hold released on a stopped machine) leaves the rig as a
    // request, and the editor's timer is what turns that into a host notification.
    const auto transportState = transportParam != nullptr
                                    ? static_cast<int> (transportParam->load()) : 1;

    // -----------------------------------------------------------------------
    //  Tempo, from the host.
    //
    //  Read once per block from the playhead. `getPlayHead()` may return null (a
    //  host that does not offer one, or an offline render), and the position may
    //  be absent even when the playhead exists - so both are checked, and the
    //  last known tempo is kept when either is missing. Resetting to a default
    //  instead would make the delay jump every time the transport stopped.
    //
    //  getPosition() is called ONCE here rather than per parameter read, because
    //  it is a virtual call into the host and hosts are entitled to make it
    //  expensive.
    //
    //  The same call also answers the other question the playhead is asked -
    //  whether the host's transport is ROLLING - because START is armed on it
    //  (see the arm in TransportRig). It defaults to rolling, and it takes a
    //  POSITION for the host to be believed at all: JUCE carries the transport
    //  state as a flag inside this same struct and reports `false` for a host
    //  that never set one, so an unanswered playhead and a parked one are the
    //  same reading - and a key that refused to engage on a host that does not
    //  report would be a worse fault than the one the arm fixes.
    // -----------------------------------------------------------------------
    bool hostRolling = true;

    if (auto* hostPlayHead = getPlayHead())
    {
        if (auto position = hostPlayHead->getPosition())
        {
            if (auto bpm = position->getBpm())
            {
                // Guard against a host reporting nonsense during a seek or a
                // tempo ramp: a zero or negative tempo would divide by zero below.
                if (*bpm > 1.0 && *bpm < 1000.0)
                {
                    hostTempoBpm = *bpm;
                    hostTempoValid = true;
                }
            }

            // A position is what makes the playhead's own answer worth reading:
            // every format JUCE supports sets the transport state from the host's
            // own, so a host that supplies timing supplies this too, and a host
            // that supplies nothing keeps the rolling default above rather than
            // being read as parked.
            if (! position->getIsPlaying()
                && (position->getTimeInSamples().hasValue()
                    || position->getPpqPosition().hasValue()))
                hostRolling = false;
        }
    }

    // -----------------------------------------------------------------------
    //  The delay time, free-running or tempo-locked.
    //
    //  In free mode it is the DELAY control in milliseconds, converted to samples
    //  at the ENGINE rate, so a 100 ms head spacing is 100 ms of tape travel
    //  whether the engine runs at the session rate or at 8x it.
    //
    //  In sync mode the time is derived from the host's tempo and the note value
    //  RATE selects. A quarter note at 120 BPM is 500 ms, which is the whole
    //  calculation: one beat is 60000/tempo ms, and the ratio scales it.
    // -----------------------------------------------------------------------
    const bool delaySyncOn = delaySyncParam != nullptr && delaySyncParam->load() >= 0.5f;
    const auto delayRateIndex = delayRateParam != nullptr
                                    ? static_cast<int> (delayRateParam->load()) : 2;

    // The delay head's time: the DELAY control when free-running, or the host tempo
    // scaled by the RATE note choice when synced. The note table, its clamp and the
    // tempo conversion are a pure function of four numbers, so they are
    // Source/DSP/DelayTime.h - a header the DSP harness calls directly.
    const float effectiveDelayMs = j37delay::effectiveDelayMs (delayMs, delaySyncOn,
                                                               delayRateIndex, hostTempoBpm);

    delaySamplesSmoothed.setTargetValue (
        juce::jlimit (0.0f, static_cast<float> (juce::jmax (0, delayBufferLength - 1)),
                      effectiveDelayMs * 0.001f * state.engineSampleRate));
    delayFeedbackSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, delayFeedback));
    pingPongSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, delayPingPong));

    // The repeat's tone is a fixed 2.5 kHz tilt; LOW CUT is a one-pole high-pass
    // in the standard DC-blocker form, rebuilt once per block from the rate. Both
    // are cheap and neither allocates on the audio thread.
    state.delayToneCoefficient = onePoleCoefficientHz (2500.0f, state.engineSampleRate);
    state.delayFeedbackHpR = juce::jlimit (
        0.5f, 0.9999f,
        1.0f - (juce::MathConstants<float>::twoPi * delayLowCut) / state.engineSampleRate);
    state.delayControlCoefficient = onePoleCoefficient (20.0f, state.engineSampleRate);

    // DLY DAMP is a low-pass in the FEEDBACK path only. 0 % is bypassed outright
    // (the branch below keeps the old repeat bit-for-bit); above it the cutoff
    // falls from 20 kHz to 500 Hz, so each pass loses a little more top end.
    state.delayFeedbackDampCoefficient = onePoleCoefficientHz (
        juce::jlimit (500.0f, 20000.0f, 20000.0f * std::pow (0.025f, delayDamp)),
        state.engineSampleRate);

    // ST OFFSET is given in microseconds and converted to samples the same way. Only
    // the magnitude is the read offset; the sign decides WHICH channel is delayed, so
    // a negative value lags the left channel instead of the right.
    const float stOffsetSamples = std::abs (stOffsetUs) * 1.0e-6f * state.engineSampleRate;
    // The history has to cover the control's whole travel at THIS engine rate:
    // the delay is a time, and in samples it grows with the rate, so a fixed
    // 64-sample history lost the top of ST OFFSET to oversampling (500 us
    // became 161 us at 8x). 48 kHz is still 64 samples, unchanged.
    stOffsetSamplesSmoothed.setTargetValue (
        juce::jlimit (0.0f,
                      static_cast<float> (stOffsetBuffer.length - 2),
                      stOffsetSamples));
    state.offsetRightChannel = stOffsetUs >= 0.0f;

    // -----------------------------------------------------------------------
    //  The saturation mix and the amp voicing.
    //
    //  All nine SOURCE amounts are read once per block and fed to smoothers,
    //  so none of them can step the curve. The weights themselves are applied
    //  inside the core from the SMOOTHED values, so moving a SOURCE knob morphs
    //  the harmonics continuously rather than switching between nine curves.
    // -----------------------------------------------------------------------
    const auto tapeAmount = tapeSourceParam != nullptr ? tapeSourceParam->load() : 1.0f;
    const auto valveAmount = valveSourceParam != nullptr ? valveSourceParam->load() : 0.0f;
    const auto pentodeAmount = pentodeSourceParam != nullptr ? pentodeSourceParam->load() : 0.0f;
    const auto triodeAmount = triodeSourceParam != nullptr ? triodeSourceParam->load() : 0.0f;
    const auto transistorAmount = transistorSourceParam != nullptr ? transistorSourceParam->load() : 0.0f;
    const auto foldAmount = foldSourceParam != nullptr ? foldSourceParam->load() : 0.0f;
    const auto glassAmount = glassSourceParam != nullptr ? glassSourceParam->load() : 0.0f;
    const auto transformerAmount = transformerSourceParam != nullptr ? transformerSourceParam->load() : 0.0f;
    const auto digitalAmount = digitalSourceParam != nullptr ? digitalSourceParam->load() : 0.0f;
    const auto sagAmount = sagParam != nullptr ? sagParam->load() : 0.0f;
    const auto presenceAmount = presenceParam != nullptr ? presenceParam->load() : 0.5f;
    const auto cabinetAmount = cabinetParam != nullptr ? cabinetParam->load() : 0.0f;
    const auto ampBiasAmount = ampBiasParam != nullptr ? ampBiasParam->load() : 0.5f;

    tapeSourceSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, tapeAmount));
    valveSourceSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, valveAmount));
    pentodeSourceSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, pentodeAmount));
    triodeSourceSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, triodeAmount));
    transistorSourceSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, transistorAmount));
    foldSourceSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, foldAmount));
    glassSourceSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, glassAmount));
    transformerSourceSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, transformerAmount));
    digitalSourceSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, digitalAmount));
    sagSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, sagAmount));
    presenceSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, presenceAmount));
    cabinetSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, cabinetAmount));
    ampBiasSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, ampBiasAmount));

    // -----------------------------------------------------------------------
    //  Transient shaper and neural stage.
    //
    //  Four controls, read once per block and fed to smoothers like the rest.
    //  The transient stage's two DETECTOR poles are the only rate-dependent
    //  numbers here, and they are block-rate constants for the same reason every
    //  other coefficient is: they cannot change within a block. The stage's own
    //  gain smoother is one of them, so it costs no exp() in the loop.
    // -----------------------------------------------------------------------
    const auto transientAttackAmount = transientAttackParam != nullptr
                                           ? transientAttackParam->load() : 0.0f;
    const auto transientSustainAmount = transientSustainParam != nullptr
                                            ? transientSustainParam->load() : 0.0f;
    const auto transientMixAmount = transientMixParam != nullptr
                                        ? transientMixParam->load() : 0.0f;
    const auto neuralMixAmount = neuralMixParam != nullptr ? neuralMixParam->load() : 0.0f;
    const auto irMixAmount = irMixParam != nullptr ? irMixParam->load() : 0.0f;

    transientAttackSmoothed.setTargetValue (juce::jlimit (-1.0f, 1.0f, transientAttackAmount));
    transientSustainSmoothed.setTargetValue (juce::jlimit (-1.0f, 1.0f, transientSustainAmount));
    transientMixSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, transientMixAmount));
    neuralMixSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, neuralMixAmount));
    irMixSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, irMixAmount));

    // ~2 ms transient window against a ~120 ms programme reference: the ratio of
    // the two is what the detector reads as an edge, so the gap between them is
    // the effect's whole time constant. 30 ms on the applied gain keeps the ride
    // a ride rather than a per-sample multiply of the envelope's own wobble.
    transientFastCoefficient = onePoleCoefficient (2.0f, state.engineSampleRate);
    transientSlowCoefficient = onePoleCoefficient (120.0f, state.engineSampleRate);
    transientGainCoefficient = onePoleCoefficient (30.0f, state.engineSampleRate);

    // -----------------------------------------------------------------------
    //  Preamp, distortion, tape condition, reverb, vinyl and the two modes.
    //
    //  All read once per block and fed to smoothers, so none of them can step
    //  the signal. The modes are read as plain bools because they change the
    //  MACHINE's voicing rather than a per-sample coefficient, and a mode is not
    //  something a user sweeps.
    // -----------------------------------------------------------------------
    const auto preampAmount = preampParam != nullptr ? preampParam->load() : 0.0f;
    const auto distortionAmount = distortionParam != nullptr ? distortionParam->load() : 0.0f;
    const auto fluxAmount = fluxParam != nullptr ? fluxParam->load() : 0.5f;
    const auto wearAmount = wearParam != nullptr ? wearParam->load() : 0.0f;
    const auto mechanicsAmount = mechanicsParam != nullptr ? mechanicsParam->load() : 0.0f;
    const auto reverbMix = reverbParam != nullptr ? reverbParam->load() : 0.0f;
    const auto reverbSize = reverbSizeParam != nullptr ? reverbSizeParam->load() : 0.4f;
    const auto vinylAmount = vinylParam != nullptr ? vinylParam->load() : 0.0f;
    const auto vinylCrackle = vinylCrackleParam != nullptr ? vinylCrackleParam->load() : 0.5f;
    const auto vinylRumble = vinylRumbleParam != nullptr ? vinylRumbleParam->load() : 0.35f;

    preampSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, preampAmount));
    distortionSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, distortionAmount));

    // -----------------------------------------------------------------------
    //  The DI box.
    //
    //  The pad is a CHOICE parameter (0 / -10 / -20 / -30 dB), so its raw value
    //  is the index and the dB it means is looked up in ONE place here. A pad is
    //  a switch, not a sweep, which is why it goes through no smoother - a
    //  smoothed pad would glide between two pads and briefly sit at a level that
    //  is neither.
    //
    //  The load and transformer coefficients are built from the engine rate, so
    //  the box behaves identically at every rate and at every oversampling
    //  factor - they are rate-dependent time constants like every other one in
    //  this file. The hum increment is the mains frequency the ground loop picks
    //  up (50 Hz), converted the same way.
    // -----------------------------------------------------------------------
    diSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, diParam != nullptr ? diParam->load() : 0.0f));
    diLoadSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f,
                                                 diLoadParam != nullptr ? diLoadParam->load() : 0.0f));
    diTransformerSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f,
                                                        diTransformerParam != nullptr
                                                            ? diTransformerParam->load() : 0.0f));

    {
        static constexpr float padDbValues[4] { 0.0f, -10.0f, -20.0f, -30.0f };
        const auto padIndex = diPadParam != nullptr
                                  ? juce::jlimit (0, 3, static_cast<int> (diPadParam->load())) : 0;
        diPadDb = padDbValues[padIndex];
    }

    // The load's own bandwidth: a very high input impedance is effectively
    // transparent (12 kHz at the neutral end), and a heavy load damps the
    // source's top octave. The LOAD control then scales this further inside the
    // stage, so the two together give the full range from "no load" to "heavy".
    diLoadCoefficient = onePoleCoefficientHz (12000.0f, state.engineSampleRate);
    // The DI transformer's own low split: small transformers bloom the bottom of
    // their band, and 200 Hz is where that starts being audible as "thickness".
    diTransformerCoefficient = onePoleCoefficientHz (200.0f, state.engineSampleRate);
    diHumIncrement = 50.0f / state.engineSampleRate;
    fluxSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, fluxAmount));
    wearSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, wearAmount));
    mechanicsSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, mechanicsAmount));
    reverbMixSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, reverbMix));
    reverbSizeSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, reverbSize));
    vinylSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, vinylAmount));
    vinylCrackleSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, vinylCrackle));
    vinylRumbleSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, vinylRumble));

    // The two mode switches. They are mutually exclusive BY DESIGN - a machine
    // cannot be both a modern deck and a deliberately degraded one - so MODERN
    // wins when both are set, which is the safer of the two to be wrong about.
    // The raw value of a bool parameter is a float, so it is tested against 0.5 -
    // exactly how `bypassParam` and `polarityParam` are read. Using it as a bool
    // directly would compile only because of an implicit conversion and would
    // read as "not zero", which happens to work here but hides the type.
    const bool modernRequested = modernModeParam != nullptr && modernModeParam->load() >= 0.5f;
    const bool lofiRequested = lofiModeParam != nullptr && lofiModeParam->load() >= 0.5f;
    modernMode = modernRequested;
    lofiMode = ! modernRequested && lofiRequested;

    // The delay character, cached as an int so the per-sample loop branches on a
    // register rather than reading an atomic.
    delayTypeCached = delayTypeParam != nullptr
                          ? static_cast<int> (delayTypeParam->load()) : 0;

    // The five type switches, cached for the same reason. Each is clamped to its
    // own list before it reaches the engine: a choice parameter should never
    // exceed its list, but a restored state that predates the parameter could
    // hand back anything, and every one of these indexes a static table.
    valveTypeCached = juce::jlimit (0, valveTypeCount - 1,
                          valveTypeParam != nullptr
                              ? static_cast<int> (valveTypeParam->load()) : 0);
    pentodeTypeCached = juce::jlimit (0, pentodeTypeCount - 1,
                            pentodeTypeParam != nullptr
                                ? static_cast<int> (pentodeTypeParam->load()) : 0);
    triodeTypeCached = juce::jlimit (0, triodeTypeCount - 1,
                           triodeTypeParam != nullptr
                               ? static_cast<int> (triodeTypeParam->load()) : 0);
    transistorTypeCached = juce::jlimit (0, transistorTypeCount - 1,
                               transistorTypeParam != nullptr
                                   ? static_cast<int> (transistorTypeParam->load()) : 0);
    transformerTypeCached = juce::jlimit (0, transformerTypeCount - 1,
                                transformerTypeParam != nullptr
                                    ? static_cast<int> (transformerTypeParam->load()) : 0);
    digitalTypeCached = juce::jlimit (0, digitalTypeCount - 1,
                            digitalTypeParam != nullptr
                                ? static_cast<int> (digitalTypeParam->load()) : 0);
    vinylTypeCached = juce::jlimit (0, vinylTypeCount - 1,
                          vinylTypeParam != nullptr
                              ? static_cast<int> (vinylTypeParam->load()) : 0);

    // Vinyl setup values are snapshotted once per block for the two stages.
    {
        struct VinylSetup
        {
            int type, speed, generation, turntable, cartridge;
            float dust, scratch, warp, electrical, clicks;
        };
        const VinylSetup setup { vinylTypeCached,
            vinylSpeedParam != nullptr ? juce::jlimit (0, 3, static_cast<int> (vinylSpeedParam->load())) : 0,
            vinylGenerationParam != nullptr ? juce::jlimit (0, 3, static_cast<int> (vinylGenerationParam->load())) : 0,
            vinylTurntableParam != nullptr ? juce::jlimit (0, 3, static_cast<int> (vinylTurntableParam->load())) : 0,
            vinylCartridgeParam != nullptr ? juce::jlimit (0, 3, static_cast<int> (vinylCartridgeParam->load())) : 0,
            vinylDustParam != nullptr ? vinylDustParam->load() : 0.0f,
            vinylScratchParam != nullptr ? vinylScratchParam->load() : 0.0f,
            vinylWarpParam != nullptr ? vinylWarpParam->load() : 0.0f,
            vinylElectricalParam != nullptr ? vinylElectricalParam->load() : 0.0f,
            vinylClicksParam != nullptr ? vinylClicksParam->load() : 0.0f };
        const auto configureVinyl = [&] (VinylStage& left, VinylStage& right, float rate, const VinylSetup& values)
        {
            const int vinylSpeedIndex = juce::jlimit (0, 3, values.speed);
            //  OFF is the fourth entry: the platter's ROTATION is not modelled,
            //  so what is left is the disc itself - no wander, and the fault
            //  rates at their neutral 33 rpm reference instead of a choice's own.
            const bool platterOff = vinylSpeedIndex >= 3;
            const int platterIndex = platterOff ? 0 : vinylSpeedIndex;
            VinylStage* vinylStages[2] = { &left, &right };
            // riaa, rumble, crackle, decay, surface
            static constexpr float vinylVoices[6][5] =
            {
                // Standard LP: the reference pressing. Full RIAA, quiet surface.
                { 0.45f, 1.00f, 0.60f, 0.99850f, 0.00f },
                // Single: less play per side, wider grooves, a little more top. The
                // rumble is lower - a single spins faster and the bearing sees less
                // time under the stylus.
                { 0.42f, 0.80f, 0.70f, 0.99820f, 0.00f },
                // Shellac 78: pre-vinyl. Shellac is abrasive, so the surface is
                // LOUD between every note, the groove hiss is continuous, the
                // rumble is a wind-up motor's, and there is no RIAA to undo - 78s
                // predate the curve, so the tilt here is the rougher blunt one.
                { 0.18f, 1.60f, 1.35f, 0.99700f, 1.00f },
                // Worn Classic: a well-loved record. The ticks multiply and ring,
                // the surface hiss rises, the top end has been played off.
                { 0.40f, 1.15f, 1.60f, 0.99880f, 0.35f },
                // Dubplate: soft lacquer, loud cut, played minutes after the cut.
                // Crackle is nearly absent and the RIAA is hot - the lathe was
                // pushed for a sound system.
                { 0.55f, 0.90f, 0.25f, 0.99900f, 0.05f },
                // Half-Speed Master: the cleanest pressing. The lathe tracked at
                // half speed, so the RIAA is deep and the surface is almost silent.
                { 0.55f, 0.70f, 0.30f, 0.99920f, 0.02f },
            };

        // VINYL TYPE = OFF: no DISC at all.
        //
        // The record is removed from the turntable, so what is left is the
        // PLAYBACK CHAIN with nothing in the groove: no RIAA, no crackle, no
        // rumble, no groove hiss, no surface character. The stage's own controls
        // (DUST, SCRATCH, WARP, CLICKS, ELECTRICAL) still work, because they
        // describe the record and the deck modelling rather than the pressing -
        // but with the disc off they act on a silent groove, so the faults that
        // need programme (dust, which follows the level) fall silent with it.
        //
        // It is the reference state for hearing what the DISC contributes.
        const bool vinylTypeOff = (values.type == modelOffIndex);
        const auto& v = vinylVoices[juce::jlimit (0, 5, values.type)];
        left.riaaAmount = vinylTypeOff ? 0.0f : v[0];
        left.rumbleAmount = vinylTypeOff ? 0.0f : v[1];
        left.crackleAmount = vinylTypeOff ? 0.0f : v[2];
        left.crackleDecay = v[3];
        left.surfaceNoise = v[4];
        right.riaaAmount = vinylTypeOff ? 0.0f : v[0];
        right.rumbleAmount = vinylTypeOff ? 0.0f : v[1];
        right.crackleAmount = vinylTypeOff ? 0.0f : v[2];
        right.crackleDecay = v[3];
        right.surfaceNoise = v[4];

        // VINYL SPEED selects one of the three platter-rate setups.
        static constexpr float wanderRate[3] = { 0.62f, 1.10f, 3.30f };   // Hz
        static constexpr float wanderDepth[3] = { 0.010f, 0.016f, 0.028f };

        // The noise department's single gain: NOISE (the mix, whose own parameter
        // is 0..1 and whose 0.5 is unity) times NOISE LVL (the level of the
        // sources). Both are smoothed members, and both are READ here rather than
        // passed down because the five faults below are set on the stage as plain
        // amounts, not as call arguments like the crackle and the rumble are.
        const auto recordNoiseLevel = juce::jlimit (
            0.0f, 2.0f,
            noiseLvlSmoothed.getCurrentValue() * noiseTrimSmoothed.getCurrentValue());

        for (auto* stage : vinylStages)
        {
            stage->vinylWowIncrement = wanderRate[platterIndex] / rate;
            // The turntable scales the depth (see the voicing below, which runs
            // after this and overwrites it with the scale applied) - the deck's
            // stability is what decides how much of the disc's wander you hear.
            // With the platter's speed OFF there is no wander to scale.
            stage->speedModulation = platterOff ? 0.0f : wanderDepth[platterIndex];

            // Every one of the four faults' rates is derived from the SAME platter
            // speed the wander uses, because they are all consequences of how fast
            // the disc turns: a scratch closes on the stylus once per revolution,
            // a warp lifts it once per revolution, and a 78's motor hums over a
            // winding that is not synchronised to a 33's at all. Deriving them from
            // one number is what makes the faults belong to the SAME record instead
            // of being four unrelated generators.
            const float revolutionHz = wanderRate[platterIndex];

            stage->scratchIncrement = revolutionHz / rate;
            stage->warpIncrement = revolutionHz / rate;

            // The dust's bandwidth is a real corner frequency - the grit sits above
            // the programme's own top end - converted the same way every other
            // coefficient here is. It also opens slightly with the platter speed,
            // because a faster stylus excites finer grit.
            stage->dustCoefficient = onePoleCoefficientHz (
                6000.0f + 2000.0f * static_cast<float> (platterIndex), rate);

            // Mains hum is the one rate that is NOT the disc's: it is the supply's.
            // 50 Hz is the standard outside North America and 60 Hz inside it; the
            // engine uses the host's declared sample rate to place it and defaults
            // to 50 Hz, which is the more common supply and the lower, more audible
            // hum. The second harmonic is set from the same base so the two can
            // never lose their 2:1 relationship.
            constexpr float humHz = 50.0f;
            stage->humIncrement = humHz / rate;
            stage->humIncrement2 = humHz * 2.0f / rate;

            // The four amounts, read once per block like every other control. They
            // are squared inside the stage, so the control's travel is gentle at the
            // bottom (a little dust is a little dust) and the top end is where the
            // damage actually sounds like damage.
            //
            // NOISE and NOISE LVL scale them too. The pointer used to stop at the
            // crackle and the rumble (those arrive at process() already multiplied),
            // which left the five RECORD-page faults audible with NOISE at zero - a
            // record that ticks, hisses and hums while the panel says there is no
            // noise. The noise department is one department: the mix sets how much
            // of it reaches the output and the level sets how loud its sources are,
            // and every source it owns - the tape floor, the disc's surface and the
            // record's five faults - answers to both.
            stage->dustAmount = values.dust * recordNoiseLevel;
            stage->scratchAmount = values.scratch * recordNoiseLevel;
            stage->warpAmount = values.warp * recordNoiseLevel;
            stage->electricalAmount = values.electrical * recordNoiseLevel;

            // CLICKS rides the same platter-locked rate as the scratch and the
            // warp, because the periodic half of it IS a once-per-revolution
            // event: a pressing fault crossed by the stylus every turn. It answers
            // to NOISE and NOISE LVL for the same reason the four above do.
            stage->clickAmount = values.clicks * recordNoiseLevel;
            stage->clickIncrement = revolutionHz / rate;

            // The split the GENERATION and CARTRIDGE tilts both act around: a
            // real playback-band boundary at 1.2 kHz, converted the same way
            // every other coefficient here is. One coefficient, two users, so
            // the two controls cannot disagree about where the boundary is.
            stage->cartridgeCoefficient = onePoleCoefficientHz (1200.0f, rate);
        }

        // ------------------------------------------------------------------
        //  GENERATION, TURNTABLE and CARTRIDGE - the voicing of the three
        //  selectors. They are read once per block here, and the stage applies
        //  them per sample, exactly like the type voices above.
        // ------------------------------------------------------------------
        const auto generationIndex = values.generation;
        const auto turntableIndex = values.turntable;
        const auto cartridgeIndex = values.cartridge;

        struct GenerationVoice { float topLoss; float bottomLift; float noise; };
        //  The fourth entry is OFF: a flat pair and no extra noise, so the cut
        //  contributes nothing to a record that is still being played.
        static constexpr GenerationVoice generationVoices[4]
        {
            { 0.94f, 1.02f, 1.00f },
            { 1.03f, 1.00f, 0.90f },
            { 0.80f, 1.08f, 1.35f },
            { 1.00f, 1.00f, 1.00f },
        };
        struct TurntableVoice { float wowScale; float stability; };
        //  OFF: the platter does not rescale the wander at all, so the disc's
        //  own speed error is heard exactly as the type set it.
        static constexpr TurntableVoice turntableVoices[4]
        {
            { 1.10f, 1.15f }, { 0.55f, 0.70f }, { 1.35f, 1.55f },
            { 1.00f, 1.00f },
        };
        struct CartridgeVoice { float top; float bottom; float noise; float hiss; };
        //  OFF: a flat pair and no added noise - nothing is reading the groove
        //  differently from the reference.
        static constexpr CartridgeVoice cartridgeVoices[4]
        {
            { 0.94f, 1.04f, 1.00f, 1.00f },
            { 1.12f, 0.96f, 1.05f, 1.30f },
            { 1.05f, 1.12f, 1.30f, 1.10f },
            { 1.00f, 1.00f, 1.00f, 1.00f },
        };

        const auto& generation = generationVoices[generationIndex];
        const auto& turntable = turntableVoices[turntableIndex];
        const auto& cartridge = cartridgeVoices[cartridgeIndex];
        for (auto* stage : vinylStages)
        {
            stage->generationTopLoss = generation.topLoss;
            stage->generationBottomLift = generation.bottomLift;
            stage->generationNoiseScale = generation.noise;
            stage->turntableWowScale = turntable.wowScale;
            stage->turntableStability = turntable.stability;
            stage->cartridgeTopGain = cartridge.top;
            stage->cartridgeBottomGain = cartridge.bottom;
            stage->cartridgeNoiseGain = cartridge.noise * generation.noise;
            stage->cartridgeHissGain = cartridge.hiss * generation.noise;
            stage->speedModulation *= turntable.stability;
            stage->vinylWowIncrement *= turntable.wowScale;
        }
        };
        configureVinyl (vinylL, vinylR, state.engineSampleRate, setup);
    }

    // The stage coefficients. Every frequency is converted with
    // onePoleCoefficientHz, so they mean the same thing at every sample rate.
    //   preamp low-cut  - the input transformer's roll-off, 40 Hz
    //   flux shelf      - the split the FLUX control lifts, 220 Hz
    //   wear loss       - the top-end the WEAR control removes, 6 kHz
    //   vinyl rumble    - the turntable's low-frequency floor, 30 Hz
    //   vinyl warmth    - the RIAA playback tilt's pivot, 400 Hz
    preampLowCutCoefficient = onePoleCoefficientHz (40.0f, state.engineSampleRate);
    fluxShelfCoefficient = onePoleCoefficientHz (220.0f, state.engineSampleRate);
    wearLossCoefficient = onePoleCoefficientHz (6000.0f, state.engineSampleRate);
    vinylRumbleCoefficient = onePoleCoefficientHz (30.0f, state.engineSampleRate);
    vinylWarmthCoefficient = onePoleCoefficientHz (400.0f, state.engineSampleRate);

    // The two stages that run a per-sample servo rather than a filter: InputStage's
    // valve bias and AC coupling and SaturationCore's germanium bias are TIME
    // constants, and a fixed per-sample coefficient made each of them twice as fast
    // at 96 kHz as at 48 (measured: 17.35 ms became 8.68 ms, 34.71 became 17.35,
    // 10.42 became 5.21). They are scaled here, with the rest of the block-rate
    // coefficients, so the servo a session hears does not depend on its rate.
    inputStageL.prepare (state.engineSampleRate);
    stOffsetBuffer.prepare (state.engineSampleRate);
    inputStageR.prepare (state.engineSampleRate);
    saturationL.prepare (state.engineSampleRate);
    saturationR.prepare (state.engineSampleRate);

    // The LO-FI mode's two constants. 3.2 kHz is the band limit - roughly a cheap
    // radio, and the most recognisable part of the mode - and the hold is four
    // samples, which is a 4x sample-rate reduction at any rate (it is expressed in
    // samples rather than in Hz so it stays the same reduction as the rate moves).
    lofiLowCoefficient = onePoleCoefficientHz (3200.0f, state.engineSampleRate);
    // The hold is a TIME (four samples at 48 kHz), not four samples of
    // whatever the engine runs at: a fixed 4 loses the mode's aliasing to
    // oversampling - measured 17.6 dB below the tone at 1x against 71.6 dB
    // down at 8x - and shortens it at a 96 kHz session. 48 kHz at 1x is 4,
    // which is the render the mode has always had.
    lofiHoldSamples = LofiHoldClock::samplesForEngineRate (state.engineSampleRate);

    // -------------------------------------------------------------------------
    //  The two equalisers.
    //
    //  The split coefficients are rebuilt once per block, because the engine rate
    //  can change with oversampling without prepareToPlay running again.
    //
    //  The band gains come from the parameters, converted from dB to linear,
    //  and are fed to the smoothies so a drag glides. 0 dB converts to exactly
    //  1.0, which is what keeps a neutral EQ bit-for-bit transparent.
    // -------------------------------------------------------------------------
    struct EqSetupParameters
    {
        std::atomic<float>* hpFrequency;
        std::atomic<float>* lpFrequency;
        std::atomic<float>* order;
        std::atomic<float>* q;
        std::atomic<float>* hpEnabled;
        std::atomic<float>* lpEnabled;
    };
    const auto configureEq = [] (ThreeBandEq& eq, float rate, const EqSetupParameters& params) -> float
    {
        eq.prepare (rate);
        static constexpr float slopes[6] { 6.0f, 12.0f, 18.0f, 24.0f, 36.0f, 48.0f };
        const auto orderIndex = params.order != nullptr
            ? juce::jlimit (0, 5, static_cast<int> (params.order->load())) : 0;
        eq.prepareFilters (rate,
                          params.hpFrequency != nullptr ? params.hpFrequency->load() : 20.0f,
                          params.lpFrequency != nullptr ? params.lpFrequency->load() : 20000.0f,
                          slopes[orderIndex],
                          params.q != nullptr ? params.q->load() : 0.7f);
        if (params.hpEnabled != nullptr && params.hpEnabled->load() < 0.5f)
            eq.hpActive = false;
        if (params.lpEnabled != nullptr && params.lpEnabled->load() < 0.5f)
            eq.lpActive = false;
        return eq.midBandCoefficient (rate);
    };

    state.inputEqMidCoefficient = configureEq (inputEq, state.engineSampleRate,
        { inputEqHpFreqParam, inputEqLpFreqParam, inputEqOrderParam, inputEqQParam,
          inputEqHpOnParam, inputEqLpOnParam });
    state.outputEqMidCoefficient = configureEq (outputEq, state.engineSampleRate,
        { outputEqHpFreqParam, outputEqLpFreqParam, outputEqOrderParam, outputEqQParam,
          outputEqHpOnParam, outputEqLpOnParam });

    inputEqLowSmoothed.setTargetValue (
        juce::Decibels::decibelsToGain (inputEqLowParam != nullptr ? inputEqLowParam->load() : 0.0f));
    inputEqMidSmoothed.setTargetValue (
        juce::Decibels::decibelsToGain (inputEqMidParam != nullptr ? inputEqMidParam->load() : 0.0f));
    inputEqHighSmoothed.setTargetValue (
        juce::Decibels::decibelsToGain (inputEqHighParam != nullptr ? inputEqHighParam->load() : 0.0f));
    outputEqLowSmoothed.setTargetValue (
        juce::Decibels::decibelsToGain (outputEqLowParam != nullptr ? outputEqLowParam->load() : 0.0f));
    outputEqMidSmoothed.setTargetValue (
        juce::Decibels::decibelsToGain (outputEqMidParam != nullptr ? outputEqMidParam->load() : 0.0f));
    outputEqHighSmoothed.setTargetValue (
        juce::Decibels::decibelsToGain (outputEqHighParam != nullptr ? outputEqHighParam->load() : 0.0f));

    // -----------------------------------------------------------------------
    //  MODERN mode: the machine re-voiced for a well-maintained 1990s deck.
    //
    //  It moves the COEFFICIENTS rather than the signal, because that is what
    //  actually differs about a modern machine: its head losses sit further out of
    //  the audio band, its floor is lower, and its magnetic memory is thinner
    //  because the tape is better. Applying these as block-rate scales means the
    //  mode changes the machine's calibration, not its level, so nothing else has
    //  to be recalibrated around it.
    // -----------------------------------------------------------------------
    modernHeadGapScale = modernMode ? 1.35f : 1.0f;
    modernHissScale = modernMode ? 0.35f : 1.0f;
    modernHysteresisScale = modernMode ? 0.75f : 1.0f;

    // The block's own coefficients: the cabinet's two poles, the SAG envelope's pair,
    // the safety limiter's four and its ceiling, and the anti-phase guard's pole. They
    // are functions of the rate and of CABINET alone and they are rebuilt once per
    // block, which is why they are a stage of their own rather than a run of lines in
    // this preamble - and why the DSP harness can check them: the stage, and the prose
    // that says what each asymmetry is for, are Source/DSP/BlockRateCoefficients.h.
    configureBlockRateCoefficients (state.engineSampleRate, cabinetAmount);

    // The normaliser: the correlation is divided by a slow measure of the frame's
    // own energy, so the guard reads the RATIO of opposition to total energy rather
    // than an absolute number that would depend on the programme's level. It is
    // seeded here and tracked per frame inside the loop; the floor keeps a silent
    // passage from dividing by nothing.
    antiPhaseProductMagnitude = juce::jmax (j37dsp::kAntiPhaseSeedMagnitude,
                                            antiPhaseProductMagnitude);

    // -------------------------------------------------------------------------
    //  Transport: handed to the rig.
    //
    //  Everything about the gesture - the three states, their durations, the
    //  deck's own settings that scale them, the momentary hold, and the
    //  auto-advance out of START - lives in TransportRig, because that is the
    //  part worth exercising on its own. What the engine does with it is follow
    //  `platter()`: the machine's level, its modulation depth and its speed
    //  response are all functions of that one number, and the gate below is
    //  where the machine's output stops.
    //
    //  The rig is handed SPEED (the tape speed), VINYL SPEED (the turntable) and
    //  the host tempo every block, because the three of them scale the gestures:
    //  a 30 ips machine takes longer to come up and to coast, a 78 rpm platter
    //  runs down for longer, and a take at 60 BPM moves twice as slowly as one at
    //  120. A host that offers no tempo leaves the rig on its 120 BPM anchor.
    //
    //  It is handed the host's TRANSPORT STATE as well. That is the one input
    //  to the transport that is not the deck's own: START pressed on a parked
    //  DAW arms the key rather than spinning the machine up, so a take begins
    //  with the machine engaging as the host rolls instead of a second and a
    //  half before it.
    //
    //  The state the rig settles on (START arriving at speed, or a hold released
    //  on a stopped machine) comes back as a request rather than as a host call:
    //  the atomics here are flushed to the parameter by the editor's timer, so no
    //  host notification ever happens on the audio thread.
    // -------------------------------------------------------------------------
    const bool spindownNow = spindownHeld.load (std::memory_order_relaxed);
    const auto vinylSpeedChoice = vinylSpeedParam != nullptr
                                      ? static_cast<int> (vinylSpeedParam->load()) : 0;
    transport.beginBlock (transportState, spindownNow, hostRolling, state.engineSampleRate,
                          speed, vinylSpeedChoice, hostTempoBpm);

    // The arm is published with the request rather than inside the per-frame loop:
    // it is block-granular state (the host rolls or it does not, for the whole
    // block), and the panel reads it to tell a START that is WAITING FOR THE DAW
    // from the two ways the machine can be at rest. Relaxed store, like the ramps
    // beside it: this is an advisory UI value.
    transportArmedPublished.store (transport.armedForHost, std::memory_order_relaxed);

    if (const auto requestedTransportState = transport.takeRequestedState();
        requestedTransportState >= 0)
    {
        transportHostSyncState.store (requestedTransportState, std::memory_order_relaxed);
        transportHostSyncRequested.store (true, std::memory_order_release);
    }

    // The machine's own rate and its four shaping curves, as one stage: the drive,
    // bias, wow and flutter curves, the SPEED control's scale on the platter, and the
    // two wander rates. It is a pure function of seven numbers, so it is
    // Source/DSP/TapeModulation.h - a header the DSP harness calls directly, which is
    // what makes the prose it carries (the tempo lock, the clamp, the speed mapping)
    // checkable rather than only readable. The names below are the ones the per-sample
    // loop captures.
    const auto modulation = j37mod::makeTapeModulation (drive, bias, wow, flutter, speed,
                                                        transport.platter(), hostTempoBpm);
    state.driveCurve = modulation.driveCurve;
    const auto biasCurve = modulation.biasCurve;
    const auto wowCurve = modulation.wowCurve;
    const auto flutterCurve = modulation.flutterCurve;
    const auto speedScale = modulation.speedScale;
    state.wowFreq = modulation.wowFreq;
    state.flutterFreq = modulation.flutterFreq;

    // MIX carries no shaping curve of its own: its smoothed value IS the blend
    // position, converted to the raised-cosine dry/wet gains per sample below. Any
    // extra curve on it would only make the blend disagree with its own readout.
    state.twoPi = juce::MathConstants<float>::twoPi;

    // The tape formula and the instrument selector's voicing, as one stage: the TONE
    // macro's crossfade between the slow and fast machine states, the TAPE TYPE
    // switch's own bias on top of it, the INSTRUMENT selector's, and the clamps that
    // bound the pair. It is a pure function of character, the formula and the
    // instrument choice, so it is Source/DSP/TapeVoicing.h - a header the DSP harness
    // calls directly, which is what makes its prose (the crossfade, the off state, the
    // hotter formulas' harder bend, the clamps) checkable rather than only readable.
    //
    // The OFF index the header carries is the tape table's own; this is the pin that
    // keeps them from drifting, since a Source/DSP/ header cannot include
    // PluginProcessor.h to read it. The range assert below is the table's other half:
    // a choice parameter is clamped to tapeStockCount on the way in.
    static_assert (j37voice::tapeModelOffIndex == modelOffIndex,
                   "Source/DSP/TapeVoicing.h's OFF index must be the tape table's modelOffIndex");
    jassert (tapeType >= 0 && tapeType < tapeStockCount);

    const auto voicing = j37voice::makeTapeVoicing (character, tapeType, instrument);
    state.tapeCurve = voicing.tapeCurve;
    float tapeAsymmetry = voicing.tapeAsymmetry;
    state.tapeHiss = voicing.tapeHiss;
    float headDampingHz = voicing.headDampingHz;
    float hysteresis = voicing.hysteresis;
    const float instrumentTransportScale = voicing.instrumentTransportScale;

    // TAPE TYPE = OFF is the one part of the voicing that is not the stage's answer:
    // it also tells the saturation core that the tape principle is absent, so the
    // blend redistributes its share among the principles still present. The cores are
    // the processor's own state, which is why that one line stays here (see
    // Source/DSP/TapeVoicing.h).
    const bool tapeModelOff = (tapeType == modelOffIndex);
    saturationL.tapeOff = tapeModelOff;
    saturationR.tapeOff = tapeModelOff;

    // -------------------------------------------------------------------------
    //  Tape-type change.
    //
    //  Detected once per switch so the shaper's memory can be released at exactly
    //  that moment, and so the head-damping pole can be moved on the slow ramp instead
    //  of the 20 ms control ramp. See the note on activeTapeType in the header for why
    //  ramping the coefficients alone cannot make this continuous: the hysteresis term
    //  feeds the previous output back through a non-linear function, so stale memory
    //  inside a new curve is a step no amount of coefficient smoothing can remove.
    //
    //  The memory is faded rather than zeroed. Writing zeros would itself be a step -
    //  the curve would be evaluated against silence for one frame. Halving the three
    //  history slots lets the state unwind into the new curve over a few samples
    //  instead of jumping, which is inaudible at any level.
    // -------------------------------------------------------------------------
    const bool tapeTypeChanged = (activeTapeType != tapeType);

    if (tapeTypeChanged)
    {
        activeTapeType = tapeType;

        for (auto& memory : hystL) memory *= 0.5f;
        for (auto& memory : hystR) memory *= 0.5f;

        // Hold the slow ramp open long enough to cover the whole travel. The countdown
        // is in samples, so it scales with the rate like every other time constant.
        tapeTypeChangeCountdown = juce::roundToInt (state.engineSampleRate * 0.15f);
    }

    // The switch ramp is only consulted while its countdown is running. Outside that
    // window the ordinary control ramp owns the pole, so moving a knob keeps its 20 ms
    // response and only a formula change pays for the slower one.
    state.tapeTypeSwitching = tapeTypeChangeCountdown > 0;

    if (state.tapeTypeSwitching)
        tapeTypeChangeCountdown -= numSamples;

    // DRIVE has no floor. It used to start at 0.28, which meant the signal was pushed
    // 38 % harder into the saturator even with the control at zero - a large part of why
    //    the plugin sounded overdriven at every setting. Now zero drive means unity gain
    // into the record head, so the machine is clean until the control asks it not to be.
    //
    // Compressor-coupled saturation: the smoothed squeeze of both glue stages (updated
    // once per block, see the end of processBlock) adds drive on top of the DRIVE
    // control. The harder the compressors work, the hotter the record head is run and
    // the harder the tape saturates - how a compressed signal hits a real machine.
    const float driveAmount = j37dsp::tapeDriveAmount (state.driveCurve,
                                                       squeezeSaturationDrive);
    const float biasAmount = 0.18f + biasCurve * 1.55f;

    // Dry/wet blend. MIX is a genuine crossfade: at 0 % the signal is untouched dry
    // and at 100 % it is fully through the tape path. Previously the wet side had a
    // 12 % floor and the dry side was never fully removed, so MIX could not reach a
    // clean bypass or a fully saturated signal and its travel felt dead at the ends.
    // The gains themselves are derived per sample further down, from the smoothed MIX.
    // The three depths those curves are turned into - the wander each LFO is
    // multiplied by, and how far the bias follows the speed. The floors and the
    // slopes per unit of speed, and why they have those values, are
    // Source/DSP/TapeModulationDepth.h; the instrument's own transport scale comes
    // from the voicing above.
    const auto modulationDepths = j37mod::makeModulationDepths (wowCurve, flutterCurve,
                                                                speedScale,
                                                                instrumentTransportScale);
    state.wowDepth = modulationDepths.wowDepth;
    state.flutterDepth = modulationDepths.flutterDepth;
    state.speedBias = modulationDepths.speedBias;

    // The device couplings, as one stage: where one control changes what another one
    // MEANS - a worn capstan deepens the wow, a hot head hisses louder, a dark gap
    // hides modulation, a loaded platter loses speed before signal. It is a pure
    // function of the signals it couples, so it is Source/DSP/TapeCouplings.h - a
    // header the DSP harness calls directly.
    const auto couplings = j37coupling::makeTapeCouplings (mechanicsSmoothed.getCurrentValue(),
                                                           wearSmoothed.getCurrentValue(),
                                                           driveAmount, tone, wowCurve, flutterCurve);
    state.wearWowCoupling = couplings.wearWowCoupling;
    const float driveHissCoupling = couplings.driveHissCoupling;
    state.headGapModulationMask = couplings.headGapModulationMask;
    state.platterPitchExponent = couplings.platterPitchExponent;
    state.platterGateExponent = couplings.platterGateExponent;
    state.loadInducedSpeedError = couplings.loadInducedSpeedError;
    state.transportActivityGate = couplings.transportActivityGate;

    // Tone tilt: 0 = warm/soft, 1 = open/bright. The coefficients are cached by
    // updateToneCoefficients, which also derives the TONE-macro machine-state scalars
    // (head gap, pre-bias, flutter scale). They are rebuilt whenever either control
    // moves, and also whenever the sample rate changes (see
    // resetSampleRateDependentState and setOversamplingFactor).
    if (std::abs (tone - previousTone) > 1.0e-5f
        || std::abs (character - previousCharacter) > 1.0e-5f
        || std::abs (state.engineSampleRate - previousToneSampleRate) > 0.5f)
        updateToneCoefficients (tone, state.engineSampleRate);

    // Feed the ramps from the cached coefficients once per block; the per-sample loop
    // then reads getCurrentValue(), which advances the ramp one sample at a time. Only
    // these two gains are ramped - every other control either feeds a memoryless curve
    // (DRIVE, BIAS), an oscillator (WOW, FLUTTER) or an already-smoothed value
    // (INPUT, OUTPUT, MIX, WIDTH, BYPASS), none of which can step the waveform.
    toneShelfGainSmoothed.setTargetValue (toneShelfGain);
    toneShelfBoostSmoothed.setTargetValue (toneShelfBoost);
    preDriveGainSmoothed.setTargetValue (preDriveGain);

    // The magnetic curve's own two arguments ramp for the same reason: BIAS shifts the
    // whole transfer curve, so a per-block step is a hard discontinuity, not a zipper.
    const auto shaperDriveTarget = j37dsp::tapeShaperDrive (state.driveCurve,
                                                            state.tapeCurve, hysteresis,
                                                            squeezeSaturationDrive);
    const auto shaperAsymmetryTarget = tapeAsymmetry * (biasAmount * 0.42f);
    shaperDriveSmoothed.setTargetValue (shaperDriveTarget);
    shaperAsymmetrySmoothed.setTargetValue (shaperAsymmetryTarget);

    // The TONE curve used by the tilt stage below is the one computed above the tape
    // character section, so the head poles, the machine crossfade and the tilt all
    // read the same value.

    // The playback head poles are constants for the whole block (they only depend on
    // the controls and the rate), so they are built here once rather than per sample.
    // The head-gap pole is the TONE macro's own crossfade - slow/soft machine (4.3 kHz)
    // to fast/open machine (24 kHz) - divided by the selected speed's damping, so SPEED
    // and TONE keep their independent meaning on the same head.
    // MODERN mode opens the head losses up: the gap and damping corners move
    // further out of the audio band, which is what a better-maintained machine
    // actually does. The scale is 1.0 when the mode is off, so the tape machine is
    // bit-for-bit unchanged.
    const float headGapCoefficient = onePoleCoefficientHz (headGapHz * speedScale * modernHeadGapScale,
                                                           state.engineSampleRate);
    const float hfPostCoefficient = onePoleCoefficientHz (headDampingHz * speedScale * modernHeadGapScale,
                                                          state.engineSampleRate);

    // Tape hiss is a continuous noise floor, so its density is expressed per sample and
    // therefore scales with the sample rate.
    //
    // Two things are needed for this to stay correct up to 192 kHz:
    //
    //   1. The noise is BAND-LIMITED by the coefficient below rather than running white all
    //      the way to Nyquist. Real tape hiss comes from the medium and stops well short of
    //      the top octave; left white it would spread over 96 kHz at a 192 kHz rate, which
    //      sounds like a bright digital hiss instead of tape. Filtering it also means the
    //      noise occupies a fixed bandwidth at every rate, which is what makes point 2 work.
    //
    //   2. Because the bandwidth is now fixed, the gain no longer needs the sqrt(rate)
    //      compensation - that term existed only to keep total white-noise energy constant
    //      as more samples were added per second. Adding it on top of the band limit would
    //      double-compensate and the hiss would get louder as the rate went up, which is
    //      exactly the bug this replaces.
    // MODERN mode lowers the floor, which is the single most obvious difference
    // between an old machine and a well-kept one. 1.0 when the mode is off.
    // NOISE LVL is the trim that acts on the floors themselves. NOISE is the
    // mix of every noise source; this is the level both floors share. It rides
    // the same smoother family, so a drag glides rather than steps.
    const float hissGain = state.tapeHiss * 0.00042f * modernHissScale
                         * noiseLvlSmoothed.getCurrentValue()
                         // A narrower track has a proportionally higher noise
                         // floor for the same tape, because the signal it carries
                         // is smaller and the medium's noise is not. This is the
                         // same geometric fact that costs the low end below -
                         // one cause, two consequences.
                         * trackNoiseScale;

    // The floor is gated by the transport. Tape hiss exists only while the tape is
    // actually MOVING across the head: a machine at rest is silent, because the
    // oxide never passes the playback gap. When both Wow and Flutter are closed the
    // machine is at rest and the floor coasts down to silence; opening either
    // control spins it back up. The fade itself is the hiss ramp's own slow window
    // (750 ms, see resetSampleRateDependentState), so a stop between takes reads as
    // the machine coasting to rest rather than a mute-switch drop. This is the fix
    // for the "noise while paused with Wow and Flutter at zero" report: the floor
    // was the only ungated always-on source left in the engine.
    //
    // driveHissCoupling rides on top of that: a head driven harder is a noisier head,
    // so the floor rises with the drive actually reaching the tape. It is added to the
    // gate rather than to the gain, so a machine whose transport is at rest still
    // cannot hiss - the coupling only makes a moving machine louder, which is the
    // physical thing it models.
    const float gatedHissGain = hissGain * juce::jlimit (0.0f, 1.0f,
                                                        state.transportActivityGate + driveHissCoupling * 0.6f
                                                            * state.transportActivityGate);

    // The two slow random sources - the MECHANICS drift and the WEAR contact
    // noise - are advanced ONCE per block, not per sample. Both are sub-audio
    // (the drift targets change every 120 ms, the contact noise follows over about
    // half a second), so a block-rate update is not an approximation, it is the
    // correct rate: a per-sample update would compute the same number a thousand
    // times and then use it once.
    //
    // They share the tape noise generator rather than carrying their own, because
    // a second LCG would double the state for no benefit - the two sources are
    // already decorrelated by being sampled at different moments.
    const int blockSamples = juce::jmax (1, numSamples);
    tapeConditionL.updateSlowSources (mechanicsSmoothed.getCurrentValue(),
                                      wearSmoothed.getCurrentValue(),
                                      blockSamples, noiseState,
                                      state.engineSampleRate);
    tapeConditionR.updateSlowSources (mechanicsSmoothed.getCurrentValue(),
                                      wearSmoothed.getCurrentValue(),
                                      blockSamples, noiseState,
                                      state.engineSampleRate);

    // The NOISE control trims the floor on top of the formula's own figure: 0.5 is
    // unity, so the knob starts neutral and the stock's own character is unchanged
    // unless the user asks for a different floor.
    noiseTrimSmoothed.setTargetValue (juce::jlimit (0.0f, 2.0f, noiseAmount * 2.0f));
    noiseLvlSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, noiseLvlAmount));

    // ST LINK: 1.0 is fully linked (one shared detector per stage), 0.0 is fully
    // unlinked (two independent detectors). Ramped, because it scales the gain
    // difference between the two paths and a step there is a step in the waveform.
    const auto stLinkAmount = stLinkParam != nullptr ? stLinkParam->load() : 1.0f;
    stLinkSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, stLinkAmount));

    // Every control-derived coefficient the block needs is in scope by now, so the
    // ramps are fed once here and read per sample with getCurrentValue(): no
    // multiplier and no pole in the wet path can step from one block to the next.
    driveAmountSmoothed.setTargetValue (driveAmount);
    toneLpSmoothed.setTargetValue (toneLpAc);
    hfPostSmoothed.setTargetValue (hfPostCoefficient);
    headGapSmoothed.setTargetValue (headGapCoefficient);
    flutterScaleSmoothed.setTargetValue (flutterScale);

    // The switch ramp tracks the same pole but over a much longer window. It is only
    // read while tapeTypeSwitching is true, so feeding it every block costs nothing
    // when no formula change is happening.
    headDampingSwitchSmoothed.setTargetValue (hfPostCoefficient);
    hissGainSmoothed.setTargetValue (gatedHissGain);
    subFundamentalSmoothed.setTargetValue (subFundamentalParam != nullptr
                                               ? subFundamentalParam->load() : 0.0f);

    // -----------------------------------------------------------------------
    //  Noise floor.
    //
    //  The hiss is a constant, band-limited floor - the sound of the medium. It is
    //  deliberately NOT programme-dependent: tracking the signal would make the
    //  noise breathe with the music, and the hiss must sound the same in a pause as
    //  under the programme.
    // -----------------------------------------------------------------------

    // onePoleCoefficient takes MILLISECONDS, so the 16 kHz corner is converted to the
    // equivalent time constant first: 1 / (2*pi*f). Passing 16000 here would be read as a
    // 16-second time constant, which would all but remove the hiss instead of shaping it.
    state.hissBandLimit = onePoleCoefficient (1000.0f / (juce::MathConstants<float>::twoPi * 16000.0f),
                                                    state.engineSampleRate);

    // Playback AC coupling: an 8 Hz one-pole DC blocker, rebuilt per block from the
    // rate. The standard form is y = x - x1 + R*y; R = 1 - 2*pi*fc/rate puts the
    // corner exactly at fc Hz, and clamping keeps the arithmetic safe at any rate.
    state.dcBlockR = juce::jlimit (0.5f, 0.9999f,
                                   1.0f - (juce::MathConstants<float>::twoPi * 8.0f)
                                             / state.engineSampleRate);

    // Output staging: the loudness the model adds is balanced out here, so OUTPUT
    // is a clean, calibrated +/- dB trim rather than an extra hidden gain stage.
    //
    // This is the STATIC calibration only: it compensates for the fixed gain the
    // saturation curve adds at a nominal level. The level that is actually lost inside
    // the shaper as it clamps is tracked per sample in the tape loop (driveCompensation),
    // so the two do not fight each other - one sets the operating level, the other keeps
    // the stage gain-neutral as DRIVE and the signal level move.
    //
    // Recalibrated for the corrected shaper. The old constants assumed a stage that
    // saturated at every setting, so they were fighting a permanent loss; now that the
    // shaper is near-unity at zero drive and only compresses when pushed, the static trim
    // has to be close to unity as well or the plugin ends up quiet instead of clean.
    const float driveGainCompensation = j37dsp::tapeDriveGainCompensation (state.driveCurve);

    // -----------------------------------------------------------------------
    //  Compressor-coupled saturation.
    //
    //  The two glue stages are part of the machine, so how hard THEY work changes
    //  how hard the tape saturates - the way pushing an already-compressed signal
    //  into a real record head makes it saturate sooner and bloom harder. The
    //  drive term below grows smoothly (200 ms smoothing, so it follows the
    //  programme's density rather than individual transients) with the total gain
    //  reduction both stages are currently applying.
    //
    //  The tape stage runs BEFORE the output compressor in the chain, so it cannot
    //  see that stage's current-block reduction; it uses the previous block's
    //  value instead, which at one-block latency is indistinguishable musically.
    // -----------------------------------------------------------------------
    // 200 ms, stated as a duration rather than as a reciprocal.
    const float squeezeDriveSmoothing = onePoleCoefficient (200.0f, state.engineSampleRate);

    // The static calibration stays as designed: the slow programme compensator after
    // the output stage already restores any residual broadband loss against the
    // post-INPUT reference, so no extra static boost is wanted here - with the tape
    // poles now in the audio range the passband is close to unity and the wet path
    // level-tracks the dry one at any MIX setting.
    state.finalOutputGain = 0.78f * driveGainCompensation * (0.94f + speedScale * 0.08f);

    // Continuous pseudo-random tape noise: a 32-bit LCG held per instance, so the
    // hiss is uncorrelated between instances and reproducible for a given one.
    // The floor itself is constant - see the note in the tape loop for why there is
    // no programme-dependent levelling.

    initialiseBlockMeasurements (state, block, activeInputChannels);

    // Slow one-pole coefficient for the compensation itself. Deliberately far slower
    // than either compressor, so the correction settles on the programme level instead
    // of pumping along with the transients.
    // 450 ms, stated as a duration rather than as a reciprocal.
    state.compensationCoefficient = onePoleCoefficient (450.0f, state.engineSampleRate);

    // VU ballistics (300 ms) for the input and output meters. The coefficient is a
    // constant for the whole block - it depends only on the sample rate - so it is
    // computed once here instead of re-evaluating an exp() twice per sample inside
    // the loop below.
    // 300 ms, stated as a duration rather than as a reciprocal.
    state.vuBallisticCoefficient = onePoleCoefficient (300.0f, state.engineSampleRate);

    // The two glue stages' calibration, as one stage: the thresholds, knees, ratios
    // and reduction limits both trims dial in, the attack and release the tape formula
    // and SPEED stretch them to, the detectors' coefficients and the makeup each stage
    // pays its reduction back with. It is a pure function of the two trims, the
    // formula and the speed scale, so it is Source/DSP/GlueOperatingPoints.h - a header
    // the DSP harness calls directly.
    const auto gluePoints = j37glueop::makeGlueOperatingPoints (inputDb, outputDb, tapeType,
                                                                speedScale, state.engineSampleRate);
    state.inputThresholdDb = gluePoints.inputThresholdDb;
    state.inputKneeDb = gluePoints.inputKneeDb;
    state.inputCompressorRatio = gluePoints.inputCompressorRatio;
    state.inputReductionLimitDb = gluePoints.inputReductionLimitDb;
    state.outputThresholdDb = gluePoints.outputThresholdDb;
    state.outputKneeDb = gluePoints.outputKneeDb;
    state.outputCompressorRatio = gluePoints.outputCompressorRatio;
    state.outputReductionLimitDb = gluePoints.outputReductionLimitDb;
    state.inputCompressorCoefficients = gluePoints.inputCoefficients;
    state.outputCompressorCoefficients = gluePoints.outputCoefficients;

    // The K-weighted meters' 400 ms window coefficients, same reasoning: a function
    // of the rate alone, so two std::exp calls per frame per meter become two per
    // block.
    state.outputLoudnessCoefficient = LoudnessMeter::makeWindowCoefficient (state.engineSampleRate);
    state.inputLoudnessCoefficient = LoudnessMeter::makeWindowCoefficient (state.engineSampleRate);

    // Makeup rides with the same trim control and is computed beside the rest of the
    // stage's calibration (see Source/DSP/GlueOperatingPoints.h).
    state.inputMakeupFraction = gluePoints.inputMakeupFraction;
    state.outputMakeupFraction = gluePoints.outputMakeupFraction;



    for (int sample = 0; sample < numSamples; ++sample)
        processOneSample (state, sample);

    processPostMachineStages (block, blockContext);

    const auto measuredSamples = static_cast<double> (numSamples)
                               * static_cast<double> (juce::jmax (1, state.activeChannels));
    const float inputRms = measuredSamples > 0.0
        ? static_cast<float> (std::sqrt (state.inputSquares / measuredSamples)) : 0.0f;
    const float outputRms = measuredSamples > 0.0
        ? static_cast<float> (std::sqrt (state.outputSquares / measuredSamples)) : 0.0f;

    // Compressor-coupled saturation drive update (see the note at driveAmount): the
    // total gain reduction both stages applied this block is smoothed into
    // squeezeSaturationDrive over about 200 ms, so the tape stage reads programme
    // density rather than individual transients. Zero squeeze leaves the shaper
    // exactly as the DRIVE control set it; a slammed programme grows it smoothly.
    {
        const auto totalSqueezeDb = j37dsp::tapeSqueezeDb (state.inputPeakReductionDb,
                                                           state.peakReductionDb);
        const auto targetSqueeze = j37dsp::tapeSqueezeTarget (totalSqueezeDb);
        squeezeSaturationDrive += (targetSqueeze - squeezeSaturationDrive)
                                * squeezeDriveSmoothing;
    }

    // Noise-floor levelling is deliberately absent. See the note in the tape loop:
    // the hiss is a constant band-limited floor, not a programme-tracking one.

    const float driveInto = juce::jlimit (0.0f, 1.0f, inputRms * inputGainSmoothed.getCurrentValue()
                                                          * (0.5f + state.driveCurve));
    publishBlockTelemetry (blockContext, state.inputPeak, inputRms, state.outputPeak, outputRms,
                           state.inputPeakReductionDb, state.peakReductionDb, state.inputEnvelopeActivity,
                           state.driftAccumulator, state.clippingThisBlock, state.inputClippingThisBlock,
                           state.currentLufs, state.currentInputLufs, driveInto);

#if ! defined (J37_DSP_HARNESS) && defined (J37_ENABLE_HOTPATH_PROBE)
    // Flush the optional hot-path probe for this block. The probe in processOneSample
    // only increments counters; this is the one place the block-level summary is read
    // out, so the probe does not affect the audio path and does not allocate.
    hotPathThisBlockActive.store (hotPathThisSampleActive.load());
    if (hotPathThisSampleActive.load())
        ++hotPathActiveSampleCount;
#endif
}

//==============================================================================
//  The machine, one sample at a time.
//
    //  This was the per-sample machine body inside processTapeEngine(). It takes
    //  explicit block state, and all sample-clock reads remain in their original order.
    //==============================================================================
FirstAudioProcessor::SampleInputContext FirstAudioProcessor::prepareSampleInput (
    const TapeBlockState& state, int sample, float inputGain) noexcept
{
    SampleInputContext input;
    for (int channel = 0; channel < state.activeChannels; ++channel)
    {
        const auto index = static_cast<std::size_t> (channel);
        input.trimmedByChannel[index] = state.channelData[index][sample] * inputGain;
        input.detectorPower += input.trimmedByChannel[index] * input.trimmedByChannel[index];
    }
    input.detectorPower /= static_cast<float> (juce::jmax (1, state.activeChannels));
    return input;
}

void FirstAudioProcessor::processOneSample (TapeBlockState& state, int sample) noexcept
{
    std::array<float, 2> delayFeedbackWriteFrame {};
    std::array<float, 2> delayWriteFrame {};

    // -----------------------------------------------------------------
    //  SAMPLE-LEVEL CONTROL READS.
    //
    //  Every control that the hot path depends on is read ONCE per sample
    //  from a single advancing sample clock, in the order below. The block-
    //  rate feed points live above this function; this function only READS, it
    //  never feeds a target. That split is the rule: block rate sets up the
    //  ramp, sample rate consumes it. If a control is read here it must be
    //  read from the same per-sample value everywhere else in the frame.
    //
    // INPUT owns the shared sample-clock advance; the following reads advance
    //  their individual ramps lazily for this same frame.
    const float inputGain = inputGainSmoothed.getNextValue();
    const float outputGain = outputGainSmoothed.getCurrentValue();
    const bool loFiModeForFrame = lofiMode;
    const float currentWidth = widthSmoothed.getCurrentValue();
    // MIX is the equal-power dry/wet crossfade and Source/DSP/MixCrossfader.h is
    // the law: the gain pair, the endpoint behaviour and the transport gate both
    // legs carry. tests/mix_crossfader measures it; this reads one position per
    // frame off the block-rate smoother and keeps it for the hot-path probe below.
    const float mixNow = j37dsp::MixCrossfader::clampMix (mixSmoothed.getCurrentValue());
    const auto mixGains = j37dsp::MixCrossfader::gainsFor (mixNow);
    const float bypassMix = bypassSmoothed.getCurrentValue();
    const float deltaMix = deltaListenSmoothed.getCurrentValue();
    const float driveNow = shaperDriveSmoothed.getCurrentValue();
    const float asymmetryNow = shaperAsymmetrySmoothed.getCurrentValue();
    const float diNow = diSmoothed.getCurrentValue();
    const float diLoadNow = diLoadSmoothed.getCurrentValue();
    const float diTransformerNow = diTransformerSmoothed.getCurrentValue();
    const float distortionNow = distortionSmoothed.getCurrentValue();
    const float preampNow = preampSmoothed.getCurrentValue();
    state.referenceBlockPower = 0.0f;
    // Optional hot-path activity probe. Behind the DSP harness guard so the
    // release and the harness both compile, and behind an explicit enable so
    // it never runs in a normal build. The probe is deliberately read-only and
    // allocation-free: it exists to make the hot loop observable, not to change
    // it. It sits after the sample clock has advanced and after MIX has been
    // read, so its reads are peeks and no smoother can advance twice a sample.
#if ! defined (J37_DSP_HARNESS) && defined (J37_ENABLE_HOTPATH_PROBE)
    ++hotPathSampleCount;
    hotPathThisSampleActive = (mixNow > 1.0e-5f)
                             || (driveNow > 1.0e-5f)
                             || (subFundamentalSmoothed.getCurrentValue() > 1.0e-5f);
#endif

    // ------------------------------------------------------------------
    //  The transport's own frame.
    //
    //  One advance per FRAME and one value used for the whole frame, so both
    //  channels ride the same capstan - advancing a ramp per channel would put
    //  the sides a sample apart, which is a channel skew, not a transport. The
    //  rig owns the arithmetic and the gesture; this is the only place the
    //  engine touches it inside the loop.
    // ------------------------------------------------------------------
    transport.advanceFrame();

    // The transport's frame: what the platter is doing, how much of the
    // machine's own motion reaches the signal, and what the output gate passes.
    // The arithmetic and the numbers behind it live in
    // Source/DSP/TapeTransportFrame.h, where tests/transport can reach them;
    // what stays here is the frame's place in the chain.
    const auto transportFrame = j37dsp::tapeTransportFrame (transport.platter(),
                                                            transport.spindown,
                                                            state.platterPitchExponent,
                                                            state.platterGateExponent,
                                                            state.loadInducedSpeedError);
    const float platterSpeed = transportFrame.platterSpeed;
    const float speedError = transportFrame.speedError;
    const float platterGate = transportFrame.platterGate;

    // Publish the platter speed and the run-down alone for the editor's reels
    // and momentary button. Relaxed stores: these are advisory UI values, and
    // the UI reads them with relaxed loads, so there is nothing to synchronise.
    transportRampPublished.store (platterSpeed, std::memory_order_relaxed);
    spindownRampPublished.store (transportFrame.spindown, std::memory_order_relaxed);

    std::array<float, 2> tapeOutput {};

    // The machine's DRY leg, for DELTA listen: the signal after the input trim
    // and the input glue compressor and nothing else - the same `x` the raised-
    // cosine MIX crossfade feeds its dry side further down. Held per channel so
    // it can be scaled by stageGain once that gain is known, which it is not at
    // this point in the frame.
    std::array<float, 2> machineDryInput {};

    // The SUBFUND undertones, one per channel. They are generated from the
    // shaper's output down in the tape loop but deliberately NOT summed into
    // the tape path: everything between there and here is a nonlinearity that
    // would distort them into harmonics of themselves. They join the finished
    // signal further down instead, where the remaining stages are linear or
    // gain-only.
    std::array<float, 2> undertoneOutput {};

    // ------------------------------------------------------------------
    //  Input stage glue compressor, detected ONCE per frame.
    //
    //  It sits straight after the input trim, so the signal that reaches the
    //  tape is always the controlled one and the INPUT control is what drives
    //  this stage - exactly like hitting a recorder input harder. Fully
    //  independent of the output stage: this detector only ever sees the
    //  trimmed input.
    //
    //  It used to run inside the per-channel loop, once per channel, on that
    //  channel's own power. In stereo that is a detector advancing twice per
    //  frame, so every attack and release constant silently halved, and each
    //  channel taking its gain from an envelope the other channel had already
    //  moved - the two sides compressed at slightly different instants, which
    //  is where stereo image wander on a transient comes from. The gain is now
    //  computed once, from the power averaged over the channels, and both
    //  sides are given the same one. This is the arrangement the OUTPUT stage
    //  compressor below has always used.
    // ------------------------------------------------------------------
    const auto inputContext = prepareSampleInput (state, sample, inputGain);
    const auto& inputTrimmedByChannel = inputContext.trimmedByChannel;
    const auto inputDetectorPower = inputContext.detectorPower;

    // ------------------------------------------------------------------
    //  Input stage glue, LINKED or per-channel.
    //
    //  The shared detector always runs: it is the linked answer, and it is the
    //  path that has to stay warm so moving ST LINK cannot resume it from a
    //  stale envelope. When ST LINK is below 100 % each channel's own detector
    //  is advanced too, on that channel's own power, and the control blends
    //  the two gains.
    //
    //  Both paths use the same coefficients, so the only thing that differs is
    //  WHICH signal the detector sees: the channel average, or one side. That
    //  is exactly the difference between a bus compressor and a dual-mono one.
    //
    //  The blend happens per channel below, where each side's gain is applied,
    //  because the unlinked answer is different for L and R.
    // ------------------------------------------------------------------
    //  The two glue stages' own switch, as a SHARE of their gain reduction.
    //  Scaling the reduction (rather than bypassing the stages) is what lets the
    //  switch be a fade: at 0 the detectors still run, every gain becomes 1.0 and
    //  both makeups collapse with it, so the machine is exactly the machine with
    //  the compressors out.
    const float glueShare = glueShareSmoothed.getCurrentValue();

    const float inputEnvelopeDb = inputCompressor.processDetection (
        inputDetectorPower, state.engineSampleRate, state.inputCompressorCoefficients);
    const float linkedReductionDb = juce::jmax (state.inputReductionLimitDb,
                                                softKneeReductionDb (inputEnvelopeDb,
                                                                     state.inputThresholdDb,
                                                                     state.inputKneeDb,
                                                                     state.inputCompressorRatio));
    const float inputReductionDb = linkedReductionDb * glueShare;
    const float linkNow = stLinkSmoothed.getCurrentValue();

    // The per-channel reductions, valid only when the control is actually
    // asking for them. At full link this array is unused and the detectors are
    // left alone, so the default path costs nothing extra.
    std::array<float, 2> inputPerChannelReductionDb {};
    if (linkNow < 0.999f)
    {
        for (int channel = 0; channel < state.activeChannels; ++channel)
        {
            const auto trimmed = inputTrimmedByChannel[static_cast<std::size_t> (channel)];
            const auto channelEnvelopeDb = inputCompressorChannels[static_cast<std::size_t> (channel)]
                .processDetection (trimmed * trimmed, state.engineSampleRate,
                                   state.inputCompressorCoefficients);
            inputPerChannelReductionDb[static_cast<std::size_t> (channel)] =
                juce::jmax (state.inputReductionLimitDb,
                            softKneeReductionDb (channelEnvelopeDb, state.inputThresholdDb,
                                                 state.inputKneeDb, state.inputCompressorRatio));
        }
    }

    const float inputCompressionGain = juce::Decibels::decibelsToGain (linkedReductionDb * glueShare);

    state.inputPeakReductionDb = juce::jmin (state.inputPeakReductionDb, inputReductionDb);
    state.inputEnvelopeActivity = juce::jmax (state.inputEnvelopeActivity,
                                        inputCompressor.getEnvelopeActivity());

    for (int channel = 0; channel < state.activeChannels; ++channel)
    {
        auto& wowPhase = channel == 0 ? wowPhaseL : wowPhaseR;
        auto& flutterPhase = channel == 0 ? flutterPhaseL : flutterPhaseR;
        auto& hysteresisMemory = channel == 0 ? hystL : hystR;
        auto& highFreqMemory = channel == 0 ? highFreqL : highFreqR;

        const float rawInput = state.channelData[static_cast<std::size_t> (channel)][sample];
        state.inputPeak = juce::jmax (state.inputPeak, std::abs (rawInput));
        state.inputSquares += static_cast<double> (rawInput) * rawInput;
        state.inputChainHistory[static_cast<std::size_t> (channel)] = rawInput;

        // Input-side VU ballistic and clipping, measured on the raw signal arriving
        // at the plugin so the INPUT meter shows what the host is actually sending.
        inputVuAverage += (std::abs (rawInput) - inputVuAverage) * state.vuBallisticCoefficient;
        if (std::abs (rawInput) > 1.0f)
            state.inputClippingThisBlock = true;

        // The trimmed input for this channel, and this frame's compressor gain
        // for both of them, as computed once above the loop.
        const float inputTrimmed = inputTrimmedByChannel[static_cast<std::size_t> (channel)];

        // Track the power of the post-INPUT, pre-first-compressor signal, summed
        // over every active channel and averaged right after the loop. The old
        // first-channel-only reference was a different scale from the averaged
        // post-compressor power it is compared against, so a hard-panned right
        // channel could hide a genuine level loss and switch the compensation off.
        state.referenceBlockPower += inputTrimmed * inputTrimmed;

        // The glue gain for THIS channel. At full link it is the shared
        // reduction, as it always was; below that it is a blend toward this
        // channel's own reduction, so a loud left side ducks only the left.
        float inputCompressionGainThisChannel = inputCompressionGain;
        if (linkNow < 0.999f)
        {
            const auto unlinkedGain = juce::Decibels::decibelsToGain (
                inputPerChannelReductionDb[static_cast<std::size_t> (channel)] * glueShare);
            inputCompressionGainThisChannel = inputCompressionGain
                                            + (unlinkedGain - inputCompressionGain)
                                                  * (1.0f - linkNow);
        }

        float x = inputTrimmed * inputCompressionGainThisChannel;

        // ------------------------------------------------------------------
        //  Preamp and distortion - the two gain stages in FRONT of the machine.
        //
        //  They run here, on the trimmed and glue-compressed input, so the tape
        //  stage hears what they produced. That ordering is the whole point:
        //  a distorted signal recorded to tape sounds like a record rather than
        //  a pedal precisely because the machine smooths what the pedal did.
        //
        //  Both are level-matched internally (see InputStage), so neither
        //  changes the operating level - the INPUT control remains the thing
        //  that sets it, and these two only change the character.
        // ------------------------------------------------------------------
        auto& inputStage = channel == 0 ? inputStageL : inputStageR;

        // ------------------------------------------------------------------
        //  THE DI BOX, first in the chain.
        //
        //  First for a physical reason, not an arbitrary one: a DI box is
        //  what the instrument is plugged INTO, so everything after it - the
        //  distortion, the preamp, the saturation curve, the glue stages -
        //  hears a signal the box has already loaded, padded and coloured.
        //  That ordering is what makes the DI a real part of the chain
        //  rather than a tone control: a padded signal drives the tape curve
        //  differently from an unpadded one at the same level.
        //
        //  It runs before the IN EQ as well, because on the hardware the
        //  box is physically between the instrument and everything else.
        // ------------------------------------------------------------------
        if (diNow > 1.0e-5f)
        {
            x = inputStage.processDiBox (x, diNow, diLoadNow,
                                         diPadDb, diTransformerNow,
                                         diLoadCoefficient, diTransformerCoefficient,
                                         diHumIncrement);
        }

        if (distortionNow > 1.0e-5f)
            x = inputStage.processDistortion (x, distortionNow);

        if (preampNow > 1.0e-5f)
            x = inputStage.processPreamp (x, preampNow, preampLowCutCoefficient);
        // ------------------------------------------------------------------
        //  IN EQ - the input equaliser, and the position is the point.
        //
        //  It sits here, after the trim and the two input stages and BEFORE
        //  the tape, so what it shapes is what the machine HEARS. That makes
        //  it a different control from the output EQ: lifting the low end
        //  here pushes more low end into the saturation curve and the glue
        //  compressors, so the result is not merely a bass boost - the machine
        //  processes that bass, saturates on it and compresses it, and the
        //  character of the whole chain changes with it. This is the EQ an
        //  engineer uses to feed the recorder what it wants.
        //
        //  `machineDryInput` is captured BEFORE the EQ so that DELTA still
        //  subtracts the machine's own dry reference and not the EQ'd version
        //  of it - otherwise a neutral EQ would be invisible in delta while a
        //  boosted one would read as "character", which it is not.
        // ------------------------------------------------------------------
        machineDryInput[static_cast<std::size_t> (channel)] = x;

        inputEq.lowGain = inputEqLowSmoothed.getCurrentValue();
        inputEq.midGain = inputEqMidSmoothed.getCurrentValue();
        inputEq.highGain = inputEqHighSmoothed.getCurrentValue();
        x = inputEq.process (x, channel, state.inputEqMidCoefficient);

        const float wowLfo = std::sin (wowPhase);
        const float flutterLfo = std::sin (flutterPhase);
        const float grainLfo = std::sin (wowPhase * 0.8f + flutterPhase * 1.3f
                                         + static_cast<float> (channel) * 2.4f);

        wowPhase += (state.twoPi * state.wowFreq) / state.engineSampleRate;
        flutterPhase += (state.twoPi * state.flutterFreq) / state.engineSampleRate;
        // Wrap rather than a single subtraction: at very low rates, or with a
        // high wow/flutter setting, one increment can exceed a full turn and a
        // lone `-= twoPi` would leave the phase running away unbounded.
        wowPhase = std::fmod (wowPhase, state.twoPi);
        flutterPhase = std::fmod (flutterPhase, state.twoPi);

        if (channel == 0)
            state.driftAccumulator = wowLfo * state.wowDepth + flutterLfo * state.flutterDepth;

        // Transport speed modulation: wow is a slow pitch wander, flutter a fast
        // shimmer, and the grain term adds the fine tape-surface texture. The grain
        // is gated by the transport's actual activity: with Wow AND Flutter both at
        // zero the machine is mathematically still, so no modulation of any kind
        // reaches the signal.
        // Every transport term is scaled by speedError, which is below 1 while
        // START spins the capstan up. That is what turns the transport ramp into a
        // PITCH ramp rather than a level fade: the modulation deepens and the whole
        // wet path runs flat until the machine reaches speed.
        // MECHANICS and WEAR both add irregularity on top of the periodic wow
        // and flutter, and they are different mechanisms: MECHANICS is the
        // transport (dry bearings, a slack belt), WEAR is the medium (patchy
        // contact against the head). Both are folded in as extra depth rather
        // than as separate oscillators, because that is what they do to the
        // modulation that already exists - they make it less even, not more.
        const float mechanicsNow = mechanicsSmoothed.getCurrentValue();
        const float wearNowMod = wearSmoothed.getCurrentValue();
        // Two couplings meet here:
        //   - wearWowCoupling, the part WEAR/MECHANICS own on their own, so a
        //     worn machine wanders even with WOW and FLUTTER closed;
        //   - headGapModulationMask, the dark-head damping that softens the
        //     pitch shimmer at the top of the TONE travel before it softens
        //     anything else. Both are block-rate constants.
        // The depth the two irregularity mechanisms add, the drift's own offset,
        // and the shaping the head-gap mask and the transport put on it - all in
        // Source/DSP/TapeModulationFrame.h, where each literal is named and
        // explained.
        const float irregularDepth = j37mod::irregularDepth (state.wowDepth, mechanicsNow,
                                                             wearNowMod,
                                                             state.wearWowCoupling);
        const float irregularOffset = j37mod::irregularOffset (
            (channel == 0 ? tapeConditionL : tapeConditionR).driftState, mechanicsNow);

        const float wowMod = j37mod::wowModulation (wowLfo, irregularDepth, irregularOffset,
                                                    state.headGapModulationMask, speedError);
        const float flutterMod = j37mod::flutterModulation (
            flutterLfo, state.flutterDepth, flutterScaleSmoothed.getCurrentValue(),
            state.headGapModulationMask, speedError);
        const float grainMod = j37mod::grainModulation (state.tapeHiss,
                                                        state.transportActivityGate, grainLfo);

        // Record head: pre-emphasis, tape bias offset and drive. With DRIVE at zero
        // this is exactly unity, so the saturator sees the signal at the level the
        // user dialled in rather than a pre-boosted version of it. The TONE macro
        // adds the slow-machine pre-bias on top, scaled by the speed's own bias so
        // the two controls multiply naturally instead of fighting.
        const float preDrive = j37dsp::tapePreDrive (x, driveAmountSmoothed.getCurrentValue(),
                                                     state.speedBias,
                                                     preDriveGainSmoothed.getCurrentValue());
        // Magnetic hysteresis with memory - the core of the tape sound. The
        // squeeze term in the slope is the compressor coupling: dense, compressed
        // programme literally thickens the magnetic curve, not just its level.
        // Both arguments come from the ramps, so DRIVE and BIAS morph the curve
        // continuously instead of stepping it on every block boundary - BIAS was
        // the loudest of all, because its asymmetry term shifts the whole curve
        // rather than merely scaling it.
        // ------------------------------------------------------------------
        //  The saturation core.
        //
        //  This replaces the single magneticHysteresis call. It runs the same
        //  DRIVE and BIAS arguments the old shaper took - so both controls keep
        //  their meaning and their existing calibration - but weights nine
        //  distinct curve shapes together: tape, valve, pentode, triode,
        //  transistor, fold, glass, transformer and digital. See SaturationCore
        //  for what each one is and why they are genuinely different mechanisms
        //  rather than nine settings of one.
        //
        //  The weights come from the SMOOTHED SOURCE controls, so moving a
        //  SOURCE knob morphs the harmonics continuously instead of stepping
        //  between nine curves on a block boundary.
        //
        //  SAG acts on the DRIVE, not on the output, because that is what the
        //  supply does: it is the gain that droops under sustained demand. The
        //  sag envelope follows the signal's own power, so a held chord gives
        //  and then recovers while a short transient never moves it - which is
        //  exactly how a real amplifier behaves.
        // ------------------------------------------------------------------
        auto& saturation = channel == 0 ? saturationL : saturationR;
        auto& amp = channel == 0 ? ampL : ampR;

        saturation.setWeights (tapeSourceSmoothed.getCurrentValue(),
                               valveSourceSmoothed.getCurrentValue(),
                               pentodeSourceSmoothed.getCurrentValue(),
                               triodeSourceSmoothed.getCurrentValue(),
                               transistorSourceSmoothed.getCurrentValue(),
                               foldSourceSmoothed.getCurrentValue(),
                               glassSourceSmoothed.getCurrentValue(),
                               transformerSourceSmoothed.getCurrentValue(),
                               digitalSourceSmoothed.getCurrentValue());

        // The type switches re-voice their own curve. Valve, transformer and
        // digital are voices on SaturationCore's curves and live here; the tape
        // stock is applied by the head, and the vinyl type re-voices the
        // VinylStage at the end of the chain once per block.
        //
        // Each switch is cheap - a table read into three floats - but it is
        // still per sample here rather than per block so that sweeping a type
        // control mid-note lands the same way the curve does: sample-locked
        // to the block the host handed us, with no extra state to unwind.
        saturation.setValveVoice (valveTypeCached);
        saturation.setPentodeVoice (pentodeTypeCached);
        saturation.setTriodeVoice (triodeTypeCached);
        saturation.setTransistorVoice (transistorTypeCached);
        saturation.setTransformerVoice (transformerTypeCached);
        saturation.setDigitalVoice (digitalTypeCached);

        // AMP BIAS lands with the amp's own voice members: the smoothed control
        // was ramped per block at the top of the frame, and the curve reads it
        // per sample inside shapeAmp.
        saturation.setAmpBiasAmount (ampBiasSmoothed.getCurrentValue());

        // Sag: the supply envelope. The two coefficients are BLOCK-RATE
        // constants (see where they are built, above the loop) - rebuilding
        // them here cost two std::exp per sample per channel for values that
        // cannot change within the block.
        const float sagAmountNow = sagSmoothed.getCurrentValue();
        // The demand the supply sees is the signal ARRIVING at the stage, not
        // what leaves it: a real supply droops in proportion to how hard it is
        // being asked to work, which is the input to the gain stage.
        const float demand = std::abs (preDrive);
        const float sagCoefficient = demand > amp.sagEnvelope ? sagAttackCoefficient
                                                              : sagReleaseCoefficient;
        amp.sagEnvelope += (demand - amp.sagEnvelope) * sagCoefficient;
        amp.sagGain = j37dsp::tapeSagGain (sagAmountNow, amp.sagEnvelope);

        const float driveWithSag = driveNow * amp.sagGain;

        const float shapedCore = saturation.process (preDrive, driveWithSag,
                                                     asymmetryNow);

        // The amp's post-curve voicing: cabinet, then presence. It is applied
        // only in proportion to how much amp is in the blend, so a pure tape
        // setting is bit-for-bit the machine it always was.
        //  The AMP practice curve is gone, and its share folded onto VALVE; the
        //  cabinet and presence stay gated on that share so a pure TAPE setting
        //  is still bit-for-bit the machine it always was. The gate is the
        //  saturation mix, not a loaded NAM model - SAG, PRESENCE, CABINET and
        //  AMP BIAS all work on an empty rack.
        const float ampShare = juce::jlimit (0.0f, 1.0f, saturation.valveWeight);
        float voicedCore = shapedCore;
        if (ampShare > 1.0e-4f)
        {
            const float voiced = amp.process (shapedCore,
                                              cabinetLowCoefficient,
                                              cabinetPeakCoefficient,
                                              presenceCoefficient,
                                              (presenceSmoothed.getCurrentValue() - 0.5f) * 2.0f
                                                  * 0.6f);
            // Crossfade rather than switch, so the voicing fades in with the
            // amp share and there is no step at any BLEND position.
            voicedCore = shapedCore + (voiced - shapedCore)
                                      * ampShare * cabinetSmoothed.getCurrentValue();
        }

        hysteresisMemory[2] = hysteresisMemory[1];
        hysteresisMemory[1] = hysteresisMemory[0];
        hysteresisMemory[0] = voicedCore;

        // ------------------------------------------------------------------
        //  Sub-Fundamental: the multi-stage undertone series with downward saturation.
        //
        //  Generated here, from the SHAPER's output rather than the raw input, so
        //  it is excited by the signal that actually reached the magnetic domain,
        //  and per channel: one generator on the mono sum would collapse the
        //  stereo image at precisely the octave the control is meant to thicken.
        //
        //  The result is parked in undertoneOutput[] rather than summed into the
        //  tape path. Everything between here and the output is a nonlinearity -
        //  the bias-compression curve, the wow and flutter modulation, the output
        //  glue compressor - and each of them will happily turn the undertones
        //  into harmonics of themselves. That is the "regular harmonics are
        //  generated from the subharmonic" report: the undertones went in as
        //  partials and came out as a full harmonic series built on each of them.
        //  They are added back where the rest of the chain is linear or gain-only.
        // ------------------------------------------------------------------
        auto& subharmonic = channel == 0 ? subharmonicL : subharmonicR;
        undertoneOutput[static_cast<std::size_t> (channel)] = subharmonic.process (
            voicedCore, driveAmountSmoothed.getCurrentValue(),
            subFundamentalSmoothed.getCurrentValue(), state.engineSampleRate);

        // A parallel addition, not a blend: the control reads as adding weight
        // below the note instead of crossfading the tape away. The depth ramp keeps
        // the level change from stepping the phase-locked oscillator.
        // The voiced core is what continues down the tape path: the cabinet and
        // presence stages are part of the amp, so discarding them here would
        // compute the whole voicing and then throw it away.
        const float withSubharmonic = voicedCore;

        // Measure what the shaper actually produced, comparing its input against its
        // output. Harmonics are the reason this plugin exists, so the character is
        // observed rather than assumed: the analyser separates the even content
        // (warmth, from the bias asymmetry) from the odd content (edge, from the
        // symmetric tanh). Only the left channel is measured, since the two are driven
        // identically and doubling the analyser would cost twice as much for the same
        // reading.
        if (channel == 0)
        {
            harmonicAnalyser.analyse (preDrive, voicedCore, state.engineSampleRate);

            // The spectrum, fed the same sample the harmonic balance is measured
            // on: the shaper's own output, which is what makes the curve a
            // measurement of what the machine produced rather than a copy of what
            // went into it. One sample per call and the transform every 512 of
            // them, so the per-sample cost is a call and a store and the work is
            // amortised - the same shape the analyser beside it already has, and
            // the reason it is measured on channel 0 alone (the two channels are
            // driven identically; see the comment above).
            spectrumAnalyser.process (&voicedCore, 1);
        }

        // Tape is a low-pass medium: the faster the tape and the brighter the
        // tone setting, the more top end survives. The undertones are NOT part of
        // this - they join below, after the last nonlinearity.
        highFreqMemory[1] += (withSubharmonic - highFreqMemory[1]) * toneLpSmoothed.getCurrentValue();
        const float afterTapeLoss = highFreqMemory[1];

        // Per-model head damping (the headDampingHz each TAPE TYPE sets, scaled
        // by the transport speed). This pole used to be computed and then never
        // applied - the formulas' damping figures were a no-op.
        //
        // Two ramps share this target: the ordinary 20 ms control ramp, and the
        // slow one used while a tape formula is being switched. A formula change
        // moves this pole by up to 8 kHz, and 20 ms of that travel is an audible
        // sweep rather than a crossfade, which is why the slow ramp exists.
        const float dampingCoefficient = state.tapeTypeSwitching
            ? headDampingSwitchSmoothed.getCurrentValue()
            : hfPostSmoothed.getCurrentValue();

        // Both ramps must advance every sample even when one is idle, or the unused
        // one would resume from a stale value on the next switch. Reading advances
        // it lazily through the shared sample clock, so touching the other one here
        // is enough.
        if (state.tapeTypeSwitching)
            hfPostSmoothed.getCurrentValue();
        else
            headDampingSwitchSmoothed.getCurrentValue();

        highFreqMemory[2] += (afterTapeLoss - highFreqMemory[2]) * dampingCoefficient;
        const float dampedLoss = highFreqMemory[2];

        // Playback head gap loss: the TONE macro's crossfade of the head itself.
        highFreqMemory[0] += (dampedLoss - highFreqMemory[0]) * headGapSmoothed.getCurrentValue();
        const float headLoss = highFreqMemory[0];
        highFreqMemory[1] = afterTapeLoss;

        // ------------------------------------------------------------------
        //  MODELED TRACKS: the track WIDTH's two consequences.
        //
        //  A narrower track reads less low end per channel, because the head
        //  gap sees less of the recorded wavelength at the bottom of the
        //  band. That is the same geometry that raised the noise floor above,
        //  and it is applied here as a gentle bottom-end tilt rather than as
        //  a level change: the machine's overall level is the OUTPUT
        //  control's job, and a layout should not be a volume knob.
        //
        // The tilt is taken from the same split the tape condition stage
        // uses, so a narrower track's difference lands in the same place a
        // FLUX change does - which is correct, because both are statements
        // about how much of the medium's depth is being used. At the
        // two-track default the scale is exactly 1.0, so the machine is
        // bit-for-bit what it always was.
        // ------------------------------------------------------------------
        const float widthTilt = j37dsp::trackWidthTilt (state.trackWidthScale);

        // Scale compensation, gentle level-dependent bias compression and the
        // tape noise floor ride on the modulated signal.
        const float compensation = state.tapeCurve / 1.30f * widthTilt;

        // Nonlinearity costs level, but only when the shaper is actually working. The
        // corrected shaper is near-unity at low drive, so this correction scales with
        // the drive amount rather than applying a large standing boost - the old 2.2x
        // ceiling was compensating for a stage that saturated at every setting and is
        // no longer appropriate, which is part of why the plugin came out harsh and
        // loud. It now recovers a modest amount of the level the clamps removed and
        // stays close to unity when the machine is running clean.
        const float shapedLevel = std::abs (voicedCore);
        const float shaperLoss = juce::jlimit (0.0f, 1.0f,
                                               state.driveCurve * 0.22f * (1.0f - shapedLevel * 0.7f));
        const float driveCompensation = 1.0f + shaperLoss;

        const float compressedBias = headLoss * (1.0f - 0.18f * headLoss * headLoss)
                                   / juce::jmax (0.35f, compensation)
                                   * juce::jlimit (0.8f, 1.35f, driveCompensation);

        // The hiss is band-limited rather than white, so its spectrum is the same at
        // 44.1 kHz and 192 kHz and it reads as tape noise instead of digital hiss. The
        // filter state is per channel so the two sides stay uncorrelated.
        auto& hissLowPass = channel == 0 ? hissLowPassL : hissLowPassR;
        const float rawHiss = nextNoise (noiseState) * hissGainSmoothed.getCurrentValue();
        hissLowPass += (rawHiss - hissLowPass) * state.hissBandLimit;

        // The band limit costs most of the noise power, so the gain is compensated by
        // the inverse of the filter's RMS response. Deriving it from the coefficient
        // rather than a fixed number keeps the perceived level flat at every rate.
        //
        // NOTE: there is deliberately no programme-dependent levelling here. An
        // earlier version divided the floor back up by the amount the glue stages had
        // ducked, with the intent of holding the level constant between pause and
        // signal. The maths was inverted - the compensation ran from 1.0 in a pause up
        // to a 1.05 ceiling under signal - so the hiss was loudest when nothing was
        // playing and slightly louder still when the compressors clamped down. Tape
        // hiss is simply a constant floor; tracking the programme makes it breathe
        // with the music, which is the one thing a noise floor must not do.
        const float bandLimitCompensation = 1.0f / std::sqrt (juce::jmax (0.05f, state.hissBandLimit));
        // The NOISE control trims the floor on top of the formula's own figure:
        // 0.5 is unity, so the knob starts neutral and the stock's own character
        // is unchanged unless the user asks for a different floor. The multiplier
        // is carried by a smoother, so dragging the knob glides the hiss rather
        // than stepping it.
        const float noiseFloor = hissLowPass * bandLimitCompensation
                               * noiseTrimSmoothed.getCurrentValue();

        const float motioned = (compressedBias + noiseFloor) * wowMod * flutterMod * grainMod;

        // Playback EQ: the BRIGHTNESS tilt. A one-pole low-pass at the fixed
        // 1.6 kHz pivot splits the wet signal ITSELF into low and high bands
        // (the old code split it against its own filtered copy, so the "high
        // band" was hiss residue and the control was inaudible on an
        // analyser). The matched gain pair then moves the two bands in
        // opposite directions - removals capped near 4 dB, boosts to +15 dB,
        // exactly unity at the 50 percent pivot. Both smoothers advance every sample, so the
        // tilt can never step the waveform.
        auto& pivotLow = toneShelfSplit[static_cast<std::size_t> (channel)];
        pivotLow += (motioned - pivotLow) * toneShelfCoefficient;
        const float highBand = motioned - pivotLow;
        const float deEmphasised = pivotLow * toneShelfGainSmoothed.getCurrentValue()
                                 + highBand * toneShelfBoostSmoothed.getCurrentValue();

        // ------------------------------------------------------------------
        //  Tape condition: FLUX and WEAR.
        //
        //  FLUX is the record head's depth into the oxide - more flux is more
        //  low end and a stronger hysteresis memory, less is thin and bright.
        //  WEAR is the state of the heads and the tape: a rounded gap and
        //  patchy oxide lose top end.
        //
        //  They run here, after the playback tilt, because both are properties
        //  of the RECORDED signal rather than of the electronics - the tilt is
        //  the playback EQ, and these two are what the medium did before it.
        // ------------------------------------------------------------------
        auto& condition = channel == 0 ? tapeConditionL : tapeConditionR;
        const float fluxNow = fluxSmoothed.getCurrentValue();
        const float wearNow = wearSmoothed.getCurrentValue();

        float conditioned = deEmphasised;
        if (std::abs (fluxNow - 0.5f) > 1.0e-4f || wearNow > 1.0e-5f)
            conditioned = condition.processTone (deEmphasised, channel,
                                                 fluxNow, wearNow,
                                                 fluxShelfCoefficient, wearLossCoefficient);

        // -------------------------------------------------------------------
        //  Playback AC coupling (DC blocker) - the fix for "MIX at maximum
        //  produces garbage instead of a warm signal".
        //
        //  The shaper is deliberately asymmetric (that asymmetry is what creates
        //  the even harmonics), which leaves a small DC component and a slightly
        //  lopsided envelope on the tape signal. On a real machine the playback
        //  electronics are AC-coupled, so that offset never reaches the output;
        //  here it used to ride all the way into the glue compressor, the safety
        //  limiter and the soft clipper. The clipper then worked on an off-centre
        //  waveform: one half clipped much earlier than the other, the safety
        //  limiter sat permanently pulled down by the DC, and the result was a
        //  harsh, congested mess exactly when MIX was at 100 %.
        //
        //  A gentle one-pole DC blocker (about 8 Hz corner) removes the offset
        //  without touching the bass the way a steep high-pass would, which is
        //  precisely what the coupling capacitors in the playback chain do.
        // -------------------------------------------------------------------
        auto& dcX = dcBlockXState[static_cast<std::size_t> (channel)];
        auto& dcY = dcBlockYState[static_cast<std::size_t> (channel)];
        const float dcBlocked = conditioned - dcX + state.dcBlockR * dcY;
        dcX = conditioned;
        dcY = dcBlocked;

        // -------------------------------------------------------------------
        //  Playback head delay.
        //
        //  The delayed signal is taken from the DC-blocked wet path, which is
        //  the signal as it actually leaves the playback head - so the repeats
        //  inherit the tape's own bandwidth and saturation rather than being a
        //  clean digital echo of the input. That is the whole difference between
        //  a second tape head and a delay unit.
        //
        //  The read offset is the smoothed delay in samples, read with a
        //  four-point cubic: the smoothing means the offset is almost never
        //  whole, and linear interpolation loses top end and adds a moving
        //  comb as the knob sweeps. The cubic needs one sample either side of
        //  the read point, so the read itself stays three samples behind the
        //  write head; a shorter setting is still a delay, just not one where
        //  the interpolator can see a sample that has not been written yet.
        // -------------------------------------------------------------------
        // Zero means the second head is disengaged. An active head must read at
        // least one sample behind the current write position, or a zero offset
        // wraps around and reads stale audio from the end of the ring.
        const float requestedDelaySamples = delaySamplesSmoothed.getCurrentValue();
        const bool delayEnabled = requestedDelaySamples > 0.0f;
        const float delaySamples = juce::jmax (1.0f, requestedDelaySamples);
        float delayed = 0.0f;
        if (delayBufferLength > 0 && delayEnabled)
        {
            const float readDelaySamples = juce::jmax (3.0f, delaySamples);
            float readPosition = static_cast<float> (delayWritePosition) - readDelaySamples;
            if (readPosition < 0.0f)
                readPosition += static_cast<float> (delayBufferLength);

            const int readIndex = static_cast<int> (readPosition);
            const float fraction = readPosition - static_cast<float> (readIndex);
            const auto* delayRead = delayBuffer.getReadPointer (channel);

            const auto tap = [delayRead, this, readIndex] (int offset) noexcept
            {
                auto index = (readIndex + offset) % delayBufferLength;
                if (index < 0)
                    index += delayBufferLength;
                return delayRead[index];
            };

            const auto y0 = tap (-1);
            const auto y1 = tap (0);
            const auto y2 = tap (1);
            const auto y3 = tap (2);

            // Catmull-Rom, the same four-point kernel the reverb's rate bridge
            // uses: it passes through the sample at fraction 0 and has a
            // continuous first derivative across taps.
            const auto c0 = y1;
            const auto c1 = 0.5f * (y2 - y0);
            const auto c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
            const auto c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);

            delayed = ((c3 * fraction + c2) * fraction + c1) * fraction + c0;
        }

        // LOW CUT is a one-pole high-pass at the head of the repeat path. It is
        // before the character filter so the first repeat and every feedback pass
        // share it, and it is what keeps a long delay from turning the low end
        // into a cloud.
        // Advance the two control ramps once per frame, not once per channel; the
        // second channel reads the value the first one just produced.
        if (channel == 0)
        {
            delayToneCurrent += (state.delayTone - delayToneCurrent) * state.delayControlCoefficient;
            delayFeedbackHpRCurrent += (state.delayFeedbackHpR - delayFeedbackHpRCurrent)
                                       * state.delayControlCoefficient;
        }

        auto& delayHpX = delayHpXState[static_cast<std::size_t> (channel)];
        auto& delayHpY = delayHpYState[static_cast<std::size_t> (channel)];
        delayHpY = delayed - delayHpX + delayFeedbackHpRCurrent * delayHpY;
        delayHpX = delayed;
        const float delayedLowCut = delayHpY;

        // ------------------------------------------------------------------
        //  The repeat's character: TAPE / BBD / MODERN.
        //
        //  DELAY and DLY LVL set the time and the level; this sets what the
        //  repeats SOUND like, and the three are genuinely different machines
        //  rather than three amounts of the same loss:
        //
        //    TAPE   - the original behaviour. Each pass round the loop loses
        //             top end, because the repeat is recorded onto the tape and
        //             played back through the same losses the main path has.
        //    BBD    - a bucket-brigade chip, the analogue delay of the era.
        //             Darker still, and its bandwidth narrows as the delay
        //             lengthens - which is what a BBD physically does, because
        //             the same number of buckets is being clocked more slowly.
        //    MODERN - a clean digital delay: full bandwidth, no loss.
        // ------------------------------------------------------------------
        auto& damp = delayDampState[static_cast<std::size_t> (channel)];
        float delayCharacter = delayedLowCut;

        if (delayTypeCached == 0)
        {
            // TAPE: the original damping, unchanged.
            damp += (delayedLowCut - damp) * delayDampCoefficient;
            delayCharacter = damp;
        }
        else if (delayTypeCached == 1)
        {
            // BBD: darker still, and the loss rises with the delay time - a
            // long setting on a bucket brigade is a dull one, because the same
            // buckets are being clocked more slowly and the anti-alias filter
            // tracks the clock.
            auto& bbdLow = channel == 0 ? bbdLowL : bbdLowR;
            auto& bbdNoise = channel == 0 ? bbdNoiseStateL : bbdNoiseStateR;

            // The BBD's bandwidth is a fraction of its clock, which is the
            // defining limitation of the technology - and the clock rate is
            // set by the delay time, so this coefficient DOES have to track a
            // smoothed value and cannot be hoisted to the block.
            //
            // It is refreshed on a stride instead. The delay time ramps over
            // 20 ms, so recomputing the coefficient every 32 samples still
            // follows that ramp with 750 points at 48 kHz - indistinguishable
            // - and it costs one std::exp per 32 samples rather than one per
            // sample. The counter is advanced once per frame, not per channel,
            // so both sides refresh on the same instants.
            if (channel == 0 && --bbdCoefficientCountdown <= 0)
            {
                bbdCoefficientCountdown = bbdCoefficientStride;

                const float delaySamplesNow = juce::jmax (1.0f, delaySamplesSmoothed.getCurrentValue());
                const float clockRate = state.engineSampleRate / delaySamplesNow;
                const float bbdBandwidthHz = juce::jlimit (800.0f, 6000.0f, clockRate * 0.22f);
                bbdLowCoefficient = onePoleCoefficientHz (bbdBandwidthHz, state.engineSampleRate);
            }

            bbdLow += (delayedLowCut - bbdLow) * bbdLowCoefficient;

            // The clock's own noise: a small, high-frequency buzz riding on the
            // repeats, which is the audible signature of a BBD.
            bbdNoise = bbdNoise * 1664525u + 1013904223u;
            const float clockNoise = (static_cast<float> ((bbdNoise >> 8) & 0x00ffffffu)
                                        * (1.0f / 8388608.0f) - 1.0f) * 0.006f;

            delayCharacter = bbdLow + clockNoise;
            damp = bbdLow;
        }
        else
        {
            // MODERN: full bandwidth. The damping state is still advanced so
            // switching back to TAPE does not resume from a stale value.
            damp += (delayedLowCut - damp) * delayDampCoefficient;
            delayCharacter = delayedLowCut;
        }

        // TONE is a tilt around 2.5 kHz. At 50 percent the two legs are equal
        // and the repeat is what the character stage made; above that it leans
        // on the low-pass, below it lifts the top end. It also gives BBD and
        // MODERN a colour control, which scaling the tape's damping could not.
        auto& delayToneLp = delayToneLpState[static_cast<std::size_t> (channel)];
        delayToneLp += (delayCharacter - delayToneLp) * state.delayToneCoefficient;
        const float tilt = (delayToneCurrent - 0.5f) * 2.0f;
        const float voiced = delayCharacter + tilt * (delayToneLp - delayCharacter);

        const float delayAmount = delayFeedbackSmoothed.getCurrentValue();
        const float delayTap = voiced * delayAmount;

        // ------------------------------------------------------------------
        //  What is written back into the line.
        //
        //  Two things matter here, and both are what make this a head on the
        //  machine rather than a parallel effect:
        //
        //    - the wet signal is written, so the echo is recorded onto the
        //      tape and saturates on the way round;
        //
        //    - the FEEDBACK goes into the line as well, and which line it
        //      goes into is what PING-PONG changes. At 0 the repeat is written
        //      back into its own channel, so the echoes stay where they started
        //      - a normal tape slap. At 1 it is written into the OTHER channel,
        //      so each repeat arrives on the opposite side and the echoes
        //      alternate left, right, left - the classic ping-pong.
        //
        //  The delay line itself is one stereo buffer indexed by channel, so
        //  "the other channel" is a one-bit difference in this index. That is
        //  the whole of the implementation: ping-pong is not a second delay
        //  unit, it is the SAME head read on the other side of the machine,
        //  which is what it physically is when two heads are wired across a
        //  stereo pair.
        // ------------------------------------------------------------------
        if (delayBufferLength > 0)
        {
            // The channel the feedback is written into. At a full ping-pong
            // this is the other side; in between it is neither, and the two
            // writes below distribute the feedback across both lines so the
            // control sweeps continuously rather than switching.
            // The tone is an OUTPUT trim, so the feedback stays on the
            // character stage's own signal. Putting the bright half of the tilt
            // inside the loop would give it more than unity gain at the top end
            // and turn a long repeat into a runaway filter; the low cut is before
            // this point, so it still governs what accumulates.
            //  DLY DAMP is inside the loop and nowhere else: it shapes what the
            //  NEXT pass records, not the repeat the user hears now. The branch
            //  at 0 keeps the old feedback bit-for-bit; above it the low-pass
            //  state is per channel and follows the character stage.
            auto& feedbackDamp = delayFeedbackDampState[static_cast<std::size_t> (channel)];
            float feedbackSignal = delayCharacter;

            if (state.delayDamp > 1.0e-4f)
            {
                feedbackDamp += (delayCharacter - feedbackDamp)
                                * state.delayFeedbackDampCoefficient;
                feedbackSignal = feedbackDamp;
            }

            const float feedbackAmount = delayAmount * feedbackSignal;
            const float pingPongNow = pingPongSmoothed.getCurrentValue();
            StereoDelayFeedback::accumulate (delayFeedbackWriteFrame, channel,
                                             state.activeChannels, feedbackAmount,
                                             pingPongNow, delayEnabled);
        }

        const float withDelay = dcBlocked + delayTap;

        // Store the dry delay input first; cross-channel ping-pong feedback from a
        // higher channel index can still add into delayFeedbackWriteFrame[0], so
        // the buffer write sums both after the whole frame has accumulated.
        delayWriteFrame[static_cast<std::size_t> (channel)] = dcBlocked;
        if (channel + 1 == state.activeChannels && delayBufferLength > 0)
            for (int writeChannel = 0; writeChannel < state.activeChannels; ++writeChannel)
                delayBuffer.getWritePointer (writeChannel)[delayWritePosition] =
                    delayWriteFrame[static_cast<std::size_t> (writeChannel)]
                    + delayFeedbackWriteFrame[static_cast<std::size_t> (writeChannel)];

        // -------------------------------------------------------------------
        //  Stereo tape offset.
        //
        //  A fractional-sample delay on ONE channel, set by ST OFFSET. Each side
        //  keeps its own history so a left delay can never read the right channel.
        //  It is deliberately tiny - a few tens of microseconds - and it is what
        //  makes a tape bounce sit wide instead of merely being equalised wide.
        //
        //  A linear-interpolating buffer rather than an all-pass: an all-pass
        //  gives the same group delay for less memory but colours the phase
        //  differently across the band, and the point here is that the two
        //  channels differ by TIME, not by filter shape.
        // -------------------------------------------------------------------
        float aligned = withDelay;
        stOffsetBuffer.write (channel, withDelay);
        const bool offsetThisChannel = (channel == 1) == state.offsetRightChannel;
        if (offsetThisChannel && state.activeChannels > 1)
            aligned = stOffsetBuffer.readInterpolated (
                channel, stOffsetSamplesSmoothed.getCurrentValue());
        // Raised-cosine crossfade between the DRY INPUT and the fully processed
        // tape signal, driven by the smoothed MIX. 0 % is a transparent dry signal
        // and 100 % is all tape, both at unity, with the level held across the
        // middle of the travel.
        //
        // The dry leg is `machineDryInput` - the sample captured right after the
        // input trim and glue compressor, BEFORE the DI, DISTORT, PREAMP and the
        // IN EQ - and not `x`, which by this point has been through every one of
        // those stages. The dry leg used to ride `x`, so MIX 0 was never the
        // untouched input: with a DI engaged the dry side carried the box's
        // colouring, and the whole output then multiplied by stageGain (the
        // compressors' gain, both makeups and the static calibration) left MIX 0
        // both coloured AND several dB off the input. `machineDryInput` is the
        // same capture DELTA subtracts its reference from, so both controls now
        // agree on what "dry" means - and because the dry leg no longer rides
        // the processed signal, MIX 0 IS the input, whatever the front-end
        // stages are doing.
        //
        //  The transport gates BOTH legs. A stopped machine passes nothing, so
        //  STOP is silence rather than "the wet part went away and the input is
        //  still there" - which is exactly what a stop on a deck does, and
        //  what the panel's STOP key and its tooltip promise. With MIX at 0 the
        //  machine is the input's path, so STOP there is a stop too. The gate's
        //  SHAPE is `platterGate` and not the platter speed itself: a linear
        //  gate is a fader, and a fader is what the report heard. tests/transport
        //  reads both of these legs as text precisely so neither can lose it, and
        //  the crossfade itself - the gain pair and the gate on BOTH legs - lives
        //  in Source/DSP/MixCrossfader.h.
        const float wetMix = j37dsp::MixCrossfader::wetLeg (aligned, mixGains, platterGate);
        const float dryMix = j37dsp::MixCrossfader::dryLeg (
            machineDryInput[static_cast<std::size_t> (channel)], mixGains, platterGate);
        tapeOutput[static_cast<std::size_t> (channel)] = dryMix + wetMix;
    }

    // ------------------------------------------------------------------
    //  THE REPITCH STAGE - the pitch of the transport.
    //
    //  Everything above this line reads the platter's speed as a GAIN: the
    //  level, the modulation depth, the heads' speed response and the gate
    //  that shapes STOP. None of those can bend a pitch, and a deck slowing
    //  down is first of all a pitch. This stage is the one place the format
    //  of the machine's output changes rather than its level: the finished
    //  frame is recorded into a delay line and read back out at the
    //  platter's own speed, so a coast walks the programme down through the
    //  octaves and a spin-up walks it back.
    //
    //  It sits AFTER the crossfade, on the frame both legs made, because the
    //  transport governs both legs - a stopped deck passes nothing, whatever
    //  its MIX is set to - and it sits BEFORE every gain that follows, so the
    //  machine's own level, the compensator and the limiter all see the
    //  pitch-bent signal rather than the other way round. One call per FRAME,
    //  like the transport's own advance: the delay line's two heads move once
    //  per frame and the two channels are one tape.
    // ------------------------------------------------------------------
    activeRepitchStage().processFrame (tapeOutput, state.activeChannels, platterSpeed);

    // ------------------------------------------------------------------
    //  Subharmonic anti-phase protection.
    //
    //  Runs once per FRAME, after both channels have generated their
    //  undertones, because it is a statement about the PAIR - the channel loop
    //  cannot see both sides at once.
    //
    //  The 1/2 stage carries the most energy of the whole cascade, so it is
    //  the one that matters if the two sides disagree: two octaves in opposite
    //  phase cancel when the mix is summed to mono, and the low end the
    //  control was asked for simply disappears. That is not a fault in either
    //  generator - each is correctly locked to its own channel's waveform -
    //  but it is a fault in the result.
    //
    //  The fix is to pull the two octaves back together. The correction is a
    //  small rotation of the master phase toward the other channel's, applied
    //  only while the two are actually disagreeing and only in proportion to
    //  how much they disagree, so an already-aligned pair is untouched.
    // ------------------------------------------------------------------
    if (state.activeChannels == 2)
    {
        const float errorL = subharmonicL.getOctavePhaseError();
        const float errorR = subharmonicR.getOctavePhaseError();

        // The signed difference, wrapped to [-0.5, 0.5): zero means the two
        // octaves are in phase, +/-0.5 means they are exactly opposite.
        float octaveError = errorL - errorR;
        if (octaveError > 0.5f)  octaveError -= 1.0f;
        if (octaveError < -0.5f) octaveError += 1.0f;

        // Only correct a genuine disagreement, and only gently. A 0.05
        // threshold means small tracking differences are left alone - they are
        // not audible and correcting them would fight the per-channel lock -
        // while a real opposition is pulled back over a few cycles.
        if (std::abs (octaveError) > 0.05f)
        {
            const float correction = -octaveError * 0.02f;
            subharmonicR.nudgeMasterPhase (correction);
        }
    }

    // One advance of the delay line's write head per FRAME, not per channel:
    // advancing it inside the channel loop would move the line twice per stereo
    // frame, halving every delay time and putting the two channels a sample
    // apart. The ST OFFSET buffer advances with it so the two stay aligned.
    if (delayBufferLength > 0)
        delayWritePosition = (delayWritePosition + 1) % delayBufferLength;
    stOffsetBuffer.advanceFrame();

    // The track-bleed ring advances once per FRAME for the same reason the
    // other two do: advancing it per channel would move it twice per stereo
    // frame and halve the spacing between the two heads.
    tracksBleedWritePosition = (tracksBleedWritePosition + 1) % tracksBleedBufferLength;

    // The reference is a per-channel average now, the same scale the
    // post-compressor power below is measured on.
    state.referenceBlockPower /= static_cast<float> (juce::jmax (1, state.activeChannels));

    // ---------------------------------------------------------------------
    //  Output stage glue compressor. It is immediately before the output trim,
    //  so the headroom it creates is spent directly on the OUTPUT control and
    //  the level leaving the plugin stays calibrated. Independent of the input
    //  stage: this detector only sees the tape output, and its operating point
    //  follows the OUTPUT trim.
    // ---------------------------------------------------------------------
    float detectorPower = 0.0f;
    if (state.activeChannels > 0)
    {
        for (int channel = 0; channel < state.activeChannels; ++channel)
        {
            const auto signal = tapeOutput[static_cast<std::size_t> (channel)];
            detectorPower += signal * signal;
        }
        detectorPower /= static_cast<float> (state.activeChannels);
    }

    const float envelopeDb = outputCompressor.processDetection (detectorPower, state.engineSampleRate,
                                                                state.outputCompressorCoefficients);
    //  The same share the input stage uses. Both stages are one switch, so both
    //  are scaled by the value read once per sample above the input detector.
    const float reductionDb = juce::jmax (state.outputReductionLimitDb,
                                          softKneeReductionDb (envelopeDb,
                                                               state.outputThresholdDb,
                                                               state.outputKneeDb,
                                                               state.outputCompressorRatio)) * glueShare;

    // The output stage's per-channel detectors, on the same terms as the input
    // stage's: advanced only when ST LINK is actually asking for them, so the
    // default linked path costs nothing extra. They see the TAPE output, which
    // is what this stage has always detected.
    std::array<float, 2> outputPerChannelReductionDb {};
    if (linkNow < 0.999f)
    {
        for (int channel = 0; channel < state.activeChannels; ++channel)
        {
            const auto signal = tapeOutput[static_cast<std::size_t> (channel)];
            const auto channelEnvelopeDb = outputCompressorChannels[static_cast<std::size_t> (channel)]
                .processDetection (signal * signal, state.engineSampleRate,
                                   state.outputCompressorCoefficients);
            outputPerChannelReductionDb[static_cast<std::size_t> (channel)] =
                juce::jmax (state.outputReductionLimitDb,
                            softKneeReductionDb (channelEnvelopeDb, state.outputThresholdDb,
                                                 state.outputKneeDb, state.outputCompressorRatio));
        }
    }
    // The output stage's three dB-to-gain conversions are also per sample. They
    // are grouped behind one guard rather than three, because the branch is
    // compile-time and the three always travel together.
#if J37_HAS_CHOWDSP_MATH
    const float compressionGain = chowdsp::DecibelsApprox::decibelsToGain (reductionDb);
#else
    const float compressionGain = juce::Decibels::decibelsToGain (reductionDb);
#endif
    state.peakReductionDb = juce::jmin (state.peakReductionDb, reductionDb);

    // Each stage pays back part of the reduction it applied, weighted by how hard
    // its trim control is driving it, so both together cannot leave the machine
    // quieter than it arrived. Use the live smoothed input reduction rather than
    // the block-peak latch so inputMakeup tracks compression smoothly without
    // resetting to 0 dB at every block boundary.
#if J37_HAS_CHOWDSP_MATH
    const float inputMakeup = chowdsp::DecibelsApprox::decibelsToGain (-inputReductionDb
                                                                        * state.inputMakeupFraction);
    const float outputMakeup = chowdsp::DecibelsApprox::decibelsToGain (-reductionDb
                                                                         * state.outputMakeupFraction);
#else
    const float inputMakeup = juce::Decibels::decibelsToGain (-inputReductionDb
                                                              * state.inputMakeupFraction);
    const float outputMakeup = juce::Decibels::decibelsToGain (-reductionDb
                                                               * state.outputMakeupFraction);
#endif
    const float stageGain = compressionGain * outputMakeup * state.finalOutputGain * inputMakeup;

    // The same blend for the output stage's gain, per channel. Held as an
    // array so the loop below applies each side's own answer.
    std::array<float, 2> stageGainPerChannel { stageGain, stageGain };
    if (linkNow < 0.999f)
    {
        for (int channel = 0; channel < state.activeChannels; ++channel)
        {
            const auto unlinkedCompressionGain = juce::Decibels::decibelsToGain (
                outputPerChannelReductionDb[static_cast<std::size_t> (channel)] * glueShare);
            const auto blended = compressionGain
                               + (unlinkedCompressionGain - compressionGain) * (1.0f - linkNow);
            stageGainPerChannel[static_cast<std::size_t> (channel)] =
                blended * outputMakeup * state.finalOutputGain * inputMakeup;
        }
    }

    // ---------------------------------------------------------------------
    //  Final gain compensation.
    //
    //  Source/DSP/AutoGainCompensator.h is the rule itself - restore what the
    //  chain lost, never boost, smooth it over 450 ms, stop at 12 dB - and
    //  tests/gain measures it on signal. What is here is the measurement it is
    //  handed and the gate around it.
    //
    //  The compensation measures the MACHINE's output against the input, so it
    //  must not try to correct a machine that is not running: with STOP gating
    //  that output the measurement would collapse, the compensator would ramp
    //  to its +12 dB limit while the machine sat still, and START would then
    //  come back loud before the correction relaxed. While the platter is not
    //  at speed the stage is not advanced at all, so the last correction is
    //  held - which is also the honest reading, because a stopped machine has
    //  no output to measure.
    //
    //  The power below is the signal as it leaves the compressors and tape
    //  stage, but BEFORE this compensation is folded in - measuring the
    //  compensated output would make the correction chase its own tail.
    // ---------------------------------------------------------------------
    float compensationGain = 1.0f;

    if (state.autoGainEnabled && transport.atSpeed())
    {
        float postCompressorPower = 0.0f;
        for (int channel = 0; channel < state.activeChannels; ++channel)
        {
            const auto signal = tapeOutput[static_cast<std::size_t> (channel)]
                              * stageGainPerChannel[static_cast<std::size_t> (channel)];
            postCompressorPower += signal * signal;
        }

        compensationGain = autoGainCompensator.process (state.referenceBlockPower,
                                                       postCompressorPower,
                                                       state.compensationCoefficient);
    }

    std::array<float, 2> outputSignal {};
    std::array<float, 2> machineDry {};
    for (int channel = 0; channel < state.activeChannels; ++channel)
    {
        const auto index = static_cast<std::size_t> (channel);
        outputSignal[index] = tapeOutput[index]
                            * stageGainPerChannel[index] * compensationGain;

        // The same signal at MIX 0. Because it carries the identical
        // stageGain * compensationGain, everything that is gain rather than
        // character cancels in the subtraction below and DELTA shows only what
        // the machine ADDS. Subtracting the raw host sample instead left all of
        // it in the difference: the input trim, both compressors, both makeups,
        // the compensator and the output trim all read as "character", so a
        // perfectly dry MIX 0 still monitored as a loud level change rather than
        // silence.
        // Gated with the machine, for the same reason the dry leg is: DELTA is
        // the difference between what the machine made and the same signal at
        // MIX 0, and at rest both are nothing. Ungated, DELTA on a stopped
        // machine would monitor the input on its own - the opposite of silence.
        machineDry[index] = machineDryInput[index]
                          * stageGainPerChannel[index] * compensationGain * platterSpeed;
    }

    // -------------------------------------------------------------------
    //  SUBFUND joins here: the one point in the chain where the undertones
    //  can enter without anything downstream turning them into harmonics of
    //  themselves.
    //
    //  Upstream of here sit the three stages that caused the fault - the
    //  bias-compression curve, the wow and flutter modulation and the output
    //  glue compressor - which is why the sum was held back rather than added
    //  at the shaper. Downstream of here every stage is linear or gain-only:
    //  the stereo width, the OUTPUT trim, the safety limiter and the bypass
    //  crossfade. The limiter still sees the undertones, so a genuine
    //  overshoot is caught by it and the soft clipper stays a safety net
    //  rather than a shaper of them.
    //
    //  Two scalings keep the control meaning what it says:
    //
    //    - `mixGains.wet`, so MIX 0 is the untouched input and the undertones go
    //      with it, exactly like the rest of the tape path;
    //    - `finalOutputGain`, the machine's static output calibration, so the
    //      knob holds the same level in the mix that it held when the sum ran
    //      through the whole chain. The DYNAMIC part of the glue stage is
    //      deliberately left out: a per-sample gain riding on the undertones
    //      would pump them at the note rate, which is the same fault as letting
    //      the compressor distort them.
    // -------------------------------------------------------------------
    for (int channel = 0; channel < state.activeChannels; ++channel)
        outputSignal[static_cast<std::size_t> (channel)] +=
            undertoneOutput[static_cast<std::size_t> (channel)] * mixGains.wet * state.finalOutputGain
            * platterSpeed;

    // -------------------------------------------------------------------
    //  OUT EQ - the output equaliser, at the other end of the machine.
    //
    //  It sits after everything the machine does - the tape, both glue
    //  stages, the SUBFUND undertones - and before the width, the output
    //  trim, the anti-phase guard and the limiter. That means it corrects
    //  the RESULT rather than the input: nothing downstream responds to what
    //  it does, so it is the neutral, predictable EQ - the one you use to
    //  place the finished sound. The input EQ is the one that changes what
    //  the machine does; this is the one that changes what comes out.
    //
    //  It runs before the limiter deliberately: a boost here is caught by
    //  the protection chain like any other level, rather than being applied
    //  after the ceiling and forcing the clipper to work.
    // -------------------------------------------------------------------
    for (int channel = 0; channel < state.activeChannels; ++channel)
    {
        outputEq.lowGain = outputEqLowSmoothed.getCurrentValue();
        outputEq.midGain = outputEqMidSmoothed.getCurrentValue();
        outputEq.highGain = outputEqHighSmoothed.getCurrentValue();
        outputSignal[static_cast<std::size_t> (channel)] =
            outputEq.process (outputSignal[static_cast<std::size_t> (channel)],
                              channel, state.outputEqMidCoefficient);
    }

    // -------------------------------------------------------------------
    //  NEURAL stage.
    //
    //  A learned model run as a per-channel nonlinearity, in the wet path
    //  and after the machine's own curve. It is deliberately placed AFTER
    //  the tape and BEFORE the transient shaper: a model that has been
    //  trained on a piece of hardware is itself a saturation curve, so it
    //  belongs beside the hand-written one rather than after the envelope
    //  stage - and running it before the shaper means the shaper can still
    //  sharpen whatever the model produced, which is the order an engineer
    //  would use the two.
    //
    //  At NEURAL MIX 0, or with no model loaded, this is a bit-for-bit
    //  pass-through, so a build without a model is exactly the plugin it was
    //  before this stage existed. The model is read-only at run time; the
    //  per-channel state lives in each stage.
    // -------------------------------------------------------------------
    const float neuralMixNow = neuralMixSmoothed.getCurrentValue();
    if (neuralMixNow > 1.0e-5f)
    {
        for (int channel = 0; channel < state.activeChannels; ++channel)
        {
            auto& neural = channel == 0 ? neuralL : neuralR;
            outputSignal[static_cast<std::size_t> (channel)] =
                neural.process (outputSignal[static_cast<std::size_t> (channel)], neuralMixNow);
        }
    }

    // -------------------------------------------------------------------
    //  TRANSIENT SHAPER.
    //
    //  Attack and sustain, applied to the finished wet signal. It is the
    //  only stage in the chain that changes the ENVELOPE rather than the
    //  waveform, which is why it sits here: it moves the level of events
    //  without adding a harmonic, so the character the machine and the model
    //  just produced survives intact.
    //
    //  At both amounts zero the stage is transparent - the envelopes still
    //  run so the controls do not restart from rest, but the applied gain
    //  stays exactly 1. TRANSIENT MIX crossfades the shaped signal against
    //  the unshaped one, so the stage can be blended rather than switched.
    // -------------------------------------------------------------------
    const float transientMixNow = transientMixSmoothed.getCurrentValue();
    const float transientAttackNow = transientAttackSmoothed.getCurrentValue();
    const float transientSustainNow = transientSustainSmoothed.getCurrentValue();

    if (transientMixNow > 1.0e-5f
        && (std::abs (transientAttackNow) > 1.0e-5f || std::abs (transientSustainNow) > 1.0e-5f))
    {
        for (int channel = 0; channel < state.activeChannels; ++channel)
        {
            auto& shaper = channel == 0 ? transientL : transientR;
            const auto index = static_cast<std::size_t> (channel);

            const float shaped = shaper.process (outputSignal[index],
                                                 transientAttackNow, transientSustainNow,
                                                 transientFastCoefficient,
                                                 transientSlowCoefficient,
                                                 transientGainCoefficient);

            // The wet/dry crossfade is the MIX control: the shaper is the
            // wet leg, the untouched signal the dry one, so MIX 0 is exactly
            // the plugin without the stage.
            outputSignal[index] += (shaped - outputSignal[index]) * transientMixNow;
        }
    }

    // ------------------------------------------------------------------
    // -------------------------------------------------------------------
    //  THE CREATIVE EFFECTS RACK.
    //
    //  Twenty-five stages, in a pedalboard's order, at the ENGINE rate: the rack
    //  sits inside the oversampled region, so the stages that make harmonics get
    //  their headroom from the same factor the record head's own curvature does.
    //  It is deliberately BEFORE the compressor and everything after it, so the
    //  protection chain still sees what the rack produced rather than being asked
    //  to clean up behind a fuzz it never heard.
    //
    //  An untouched rack - every amount at zero - is bit-for-bit the signal it was
    //  handed: Source/DSP/FxRack.h does not call a stage whose smoothed amount is
    //  zero. A rate change prepares the rack slots in prepareOversamplingStages
    //  and resets the active slot on a switch so no stale tail plays across rates.
    // -------------------------------------------------------------------
    if (auto& rack = activeFxRack(); rack.isActive())
    {
        if (state.activeChannels >= 2)
        {
            rack.processSample (outputSignal[0], outputSignal[1]);
        }
        else
        {
            // Mono: the two-sample interface still needs a right leg, and there
            // is nothing else to hand it than the same sample.
            auto monoRight = outputSignal[0];
            rack.processSample (outputSignal[0], monoRight);
        }
    }

    // ------------------------------------------------------------------
    //  AUTOTUNE is no longer here.
    //
    //  It was the last per-frame stage in this loop, and the phase vocoder the
    //  corrector is built on (Source/DSP/CorrectorStage.h) is a BLOCK processor:
    //  it analyses overlapping windows, so it cannot be driven a frame at a time
    //  without a wrapper whose only job would be to pretend a block is a frame.
    //  The stage therefore moved to the block section of the chain, which is where
    //  the other block-rate stages already live - see processPostMachineStages(),
    //  which runs it before the IR cabinet, the reverb and the vinyl stage.
    //
    //  Two consequences, stated rather than discovered:
    //
    //    * the corrector now runs AFTER the per-frame protection chain (the
    //      compressor, the width stage, the anti-phase guard, the output trim, the
    //      limiter and the soft clipper) rather than before it. What that costs is
    //      the limiter no longer seeing a corrected signal; what it buys is the
    //      stage running on the block the engine actually has, and its own
    //      lookahead being reported to the host instead of hidden in the middle of
    //      the chain, where it would move every later stage against the host's
    //      timeline;
    //
    //    * the rate it sees is the ENGINE's (see processPostMachineStages), which
    //      is the rate every other block stage in that function is prepared at and
    //      the rate the tracker's period is already rescaled to here.
    // ------------------------------------------------------------------
    // -------------------------------------------------------------------
    //  Conventional compressor - now MULTIBAND, with an upward stage.
    //
    //  It is still post-tape, pre-width and independent of both glue stages, and
    //  it is still a transparent bypass at MIX 0. What changed is that the
    //  finished signal is split at 120 Hz and 1.2 kHz and each band is compressed
    //  on its own, so a loud bass note no longer ducks the presence range with it
    //  - the single-band stage's most audible fault on a full mix. UPWARD lifts
    //  what sits below its own ceiling toward it, which is the other half of a
    //  mastering compressor and the reason the quiet end of a programme can be
    //  brought forward without the loud end being pushed down further.
    //
    //  The detector is linked across the two channels per band (see
    //  MultibandCompressor::process): the sides must not compress at different
    //  instants, which is the same rule the input and output glue stages state.
    // -------------------------------------------------------------------
    if (state.compressorMixAmount > 1.0e-5f)
    {
        j37dsp::fx::MultibandCompressor::Settings compressorSettings;
        compressorSettings.thresholdDb = state.compressorThreshold;
        compressorSettings.ratio = state.compressorRatio;
        compressorSettings.attackMs = state.compressorAttack;
        compressorSettings.releaseMs = state.compressorRelease;
        compressorSettings.makeupDb = state.compressorMakeup;
        compressorSettings.mix = state.compressorMixAmount;
        compressorSettings.upward = state.compressorUpwardAmount;

        if (state.activeChannels >= 2)
        {
            multibandCompressor.process (outputSignal[0], outputSignal[1], compressorSettings);
        }
        else
        {
            auto monoRight = outputSignal[0];
            multibandCompressor.process (outputSignal[0], monoRight, compressorSettings);
        }
    }

    if (state.activeChannels == 2)
    {
        // ------------------------------------------------------------------
        //  MODELED TRACKS: the bleed between the two heads.
        //
        //  Each channel reads what the OTHER wrote a few samples ago and
        //  adds a little of it to itself - the fringing field reaching the
        //  neighbouring track. It runs BEFORE the width stage because it is
        //  part of what the machine put on the tape, not part of how the
        //  image is presented: the width control is the user's choice, the
        //  bleed is the layout's consequence.
        //
        //  The writes happen FIRST, for both channels, so the read below
        //  always sees the other channel's CURRENT frame rather than a frame
        //  that has already been overwritten by this one. That is the same
        //  discipline the ST OFFSET buffer uses and for the same reason.
        //
        //  At a two-track layout with the crosstalk figures above the leak
        //  is 0.010 to 0.055 - about -40 to -25 dB, which is the range real
        //  track-to-track bleed sits in. It is a small number on purpose: it
        //  should be felt as the image sitting slightly differently, not
        //  heard as anything at all.
        // ------------------------------------------------------------------
        tracksBleedBuffer[0][static_cast<std::size_t> (tracksBleedWritePosition)]
            = outputSignal[0];
        tracksBleedBuffer[1][static_cast<std::size_t> (tracksBleedWritePosition)]
            = outputSignal[1];

        // The read position, wrapped rather than clamped: the ring is a
        // circle, and the delay is always well under its length.
        int bleedReadPosition = tracksBleedWritePosition - state.trackBleedDelaySamples;
        if (bleedReadPosition < 0)
            bleedReadPosition += tracksBleedBufferLength;

        // Each channel takes the OTHER channel's delayed sample. This is what
        // makes the two sides of a three-track deck sound slightly closer
        // together: the leak is symmetric, so the image narrows a touch
        // without either side gaining on the other.
        const float bleedToLeft  = tracksBleedBuffer[1][static_cast<std::size_t> (bleedReadPosition)];
        const float bleedToRight = tracksBleedBuffer[0][static_cast<std::size_t> (bleedReadPosition)];

        if (j37dsp::MixCrossfader::isOpen (mixNow))
        {
            const auto bleed = j37dsp::trackBleedFrame (outputSignal[0], outputSignal[1],
                                                        bleedToLeft, bleedToRight,
                                                        state.trackCrosstalk);
            outputSignal[0] = bleed.left;
            outputSignal[1] = bleed.right;
        }

        // Keep the transport's inter-track bleed here. The user WIDTH control
        // is applied once at the final output stage, after the anti-phase guard.

        // ------------------------------------------------------------------
        //  Anti-phase prevention.
        //
        //  A stereo signal whose two sides are largely in OPPOSITE polarity
        //  cancels when the mix is folded to mono - the classic cause being an
        //  inverted source, a mis-wired cable, or the plugin's own modulation
        //  and undertone generators landing out of step across the pair. It is
        //  inaudible in stereo and then the low end and the centre of the image
        //  simply disappear the moment anything downstream sums the channels:
        //  a broadcast mono fold-down, a club PA, a phone speaker, a mono
        //  mastering check.
        //
        //  The guard measures how much of the frame's energy sits in the SIDE
        //  (the difference) relative to the MID (the sum), using the smoothed
        //  correlation of the two channels. When the two are genuinely in
        //  anti-phase the correlation goes negative and the guard ROTATES the
        //  pair's mid/side plane toward mono - in proportion to how wrong it
        //  is, over a slow ramp, so a real stereo image is never touched and a
        //  genuinely inverted channel is recovered over tens of milliseconds
        //  rather than switched.
        //
        //  ROTATION rather than attenuation, and the difference is the whole
        //  point of the guard. Attenuating the SIDE does not make a folding
        //  mix quieter in the way that matters: the mono sum is 2 x MID and
        //  scaling SIDE leaves MID exactly where it was, so the null it exists
        //  to prevent survives untouched - and on a fully inverted pair, where
        //  MID is zero and every bit of the programme is in SIDE, it fades the
        //  whole signal to silence instead of recovering it. Rotating the pair
        //  moves what is in SIDE into MID, which is what makes the fold-down
        //  audible again: at full engagement an inverted pair comes out as the
        //  (correct, full-level) mono signal it actually is. The rotation is
        //  orthogonal, so it preserves the pair's energy exactly - no pumping,
        //  no fading, nothing to hear except the image coming back.
        //
        //  It deliberately does NOT touch the width control: WIDTH can widen
        //  the image as far as the user likes, because a wide image is a
        //  legitimate stereo choice. What this prevents is the OTHER thing -
        //  the sides being in OPPOSITE polarity, which is not width at all.
        //
        //  antiPhaseGuardOn is the user's switch. With the guard off the
        //  correction is not merely skipped, it is RELAXED through the same
        //  pole the engagement uses, so turning the switch off unwinds the
        //  rotation smoothly instead of switching the image back in one
        //  sample - a click, which is the one thing this stage must never
        //  make. The DETECTOR keeps running while it is off, because the
        //  readout is the panel's warning that the sides are in opposition.
        // ------------------------------------------------------------------
        const float frameMid = outputSignal[0] + outputSignal[1];
        const float frameSide = outputSignal[0] - outputSignal[1];

        // The correlation envelope: a slow one-pole on the difference between
        // the mid power and the side power. Positive means the frame's energy
        // sits in the SUM (the sides agree - normal stereo), negative means it
        // sits in the DIFFERENCE (the sides oppose - the fault).
        antiPhaseProduct = j37dsp::antiPhaseTrackEnergy (
            antiPhaseProduct, j37dsp::antiPhaseFrameEnergy (frameMid, frameSide),
            antiPhaseCoefficient);

        // The normaliser tracks the frame's total energy on the same pole, so
        // the guard measures a RATIO and cannot be fooled by the programme
        // simply being louder or quieter.
        antiPhaseProductMagnitude = j37dsp::antiPhaseTrackMagnitude (
            antiPhaseProductMagnitude, j37dsp::antiPhaseFrameMagnitude (frameMid, frameSide),
            antiPhaseCoefficient);

        // A bounded correction: only an actual negative correlation pulls the
        // guard into action, and it can only ever REDUCE the opposition, never
        // invert a healthy image.
        const float opposition = j37dsp::antiPhaseOpposition (antiPhaseProduct,
                                                              antiPhaseProductMagnitude);
        antiPhaseCorrection = j37dsp::antiPhaseEngage (antiPhaseCorrection, opposition,
                                                       antiPhaseCoefficient,
                                                       state.antiPhaseGuardOn);

        // What the panel shows: the amount the guard is actually working by,
        // so a switch that is off reads as 0 rather than as the detector's
        // opinion. The readout's own text distinguishes "off" from "clean".
        antiPhaseAmount.store (state.antiPhaseGuardOn ? antiPhaseCorrection : 0.0f,
                               std::memory_order_relaxed);

        if (j37dsp::antiPhaseIsEngaged (antiPhaseCorrection)
            && j37dsp::MixCrossfader::isOpen (mixNow))
        {
            // The correction above is the FRAME's, and it is what gates the
            // guard. The rotation itself happens per BAND, in
            // Source/DSP/MultibandPhaseGuard.h: the frame is split by
            // Linkwitz-Riley crossovers at 200 Hz and 2 kHz, each band's own
            // correlation decides how far that band rotates, and the result is
            // blended back by the frame's engagement times the opposition the
            // bands actually reported. So a low end that cancels is fixed
            // without flattening the bands that were fine - and a frame with no
            // fault comes back bit for bit, because the blend is zero.
            //
            // Two things that used to be inline and are now in that header, so
            // they are not lost: the rotation is stated as an ANGLE rather than
            // as its sine (d(angle)/d(sin) is unbounded at a quarter turn, and a
            // guard sitting at full engagement would turn every wobble of the
            // detector into a step), and the rotation is ORTHOGONAL, so it moves
            // what opposes from side into mid instead of fading it out - no
            // pumping, no level lost, nothing to hear but the image coming back.
            antiPhaseGuard.process (outputSignal[0], outputSignal[1],
                                    juce::jlimit (0.0f, 1.0f, antiPhaseCorrection));
        }
    }
    else
    {
        // Mono: there is no pair to be out of phase, so the guard's state is
        // allowed to relax rather than freezing at whatever the last stereo
        // block left it at.
        antiPhaseCorrection += (0.0f - antiPhaseCorrection) * antiPhaseCoefficient;
        antiPhaseAmount.store (0.0f, std::memory_order_relaxed);
    }

    // Final stereo width matrix. It runs immediately before output trim/limiting,
    // so the protection sees the widened peaks. 50% is unity Side, 0% is mono,
    // 100% is 2x Side; the Mid component remains unchanged.
    if (state.activeChannels == 2)
    {
        const auto widened = j37dsp::stereoWidthFrame (outputSignal[0], outputSignal[1],
                                                       currentWidth);
        outputSignal[0] = widened.left;
        outputSignal[1] = widened.right;
    }

    // Apply output trim before the limiter so boosts remain protected.
    for (int channel = 0; channel < state.activeChannels; ++channel)
        outputSignal[static_cast<std::size_t> (channel)] *= outputGain;

    // ---------------------------------------------------------------------
    //  Program-dependent safety limiter.
    //
    //  This exists so the soft clipper downstream stays idle. It watches the loudest
    //  channel of the frame and pulls the gain back whenever the signal is heading for
    //  the ceiling, then releases slowly enough to stay musical.
    //
    //  It is a GAIN stage rather than a shaper, so it adds no harmonics of its own:
    //  the only distortion in the output is the tape stage's, which is intentional.
    //  Normal material is limited transparently and only genuinely excessive level
    //  ever reaches the clipper.
    // ---------------------------------------------------------------------
    float framePeak = 0.0f;
    for (int channel = 0; channel < state.activeChannels; ++channel)
        framePeak = juce::jmax (framePeak, std::abs (outputSignal[static_cast<std::size_t> (channel)]));

    // The stage itself - the fast detector, the catch/release asymmetry and the
    // ceiling on softClip's knee - is Source/DSP/SafetyLimiter.h, and tests/limiter
    // measures it on generated signal. It is handed the FRAME's loudest channel, so
    // both sides get one gain and limiting cannot shift the image; and its four
    // coefficients are block-rate constants, built above the loop rather than
    // rebuilt here (four std::exp per sample per channel, with both branches of a
    // ternary evaluated and one thrown away).
    const auto limiterGain = limiter.process (framePeak);

    for (int channel = 0; channel < state.activeChannels; ++channel)
        outputSignal[static_cast<std::size_t> (channel)] *= limiterGain;

    const bool captureLofiSample = loFiModeForFrame
                                && loFiHoldClock.beginFrame (lofiHoldSamples);

    for (int channel = 0; channel < state.activeChannels; ++channel)
    {
        const auto index = static_cast<std::size_t> (channel);
        auto& destination = state.channelData[index][sample];

        // DELTA listen: the finished signal minus the machine's own dry
        // reference. Both legs are computed on this frame, in this loop, from
        // the same input sample, so the subtraction is phase-perfect at every
        // oversampling factor with no compensation delay of its own. The
        // reference is the signal the machine WOULD have produced with the tape
        // stage silent - same input trim, same input compressor, same static
        // output gain - so what is left is character, not level.
        const auto delta = outputSignal[index] - machineDry[index];

        // Normal monitoring: the bypass crossfade, from the untouched host sample
        // to the finished signal. DELTA applies the SAME crossfade to the
        // difference rather than replacing it, so engaging BYPASS while DELTA
        // listens ramps the difference to silence instead of snapping to the dry
        // signal - and the early return above is held off until that ramp has
        // finished, so there is no step at the end of it either.
        const auto monitored = destination + (outputSignal[index] - destination) * bypassMix;
        const auto deltaMonitored = delta * bypassMix;

        // The two monitor positions themselves are crossfaded by the smoothed
        // DELTA ramp, so switching the button in or out is a 20 ms fade between
        // two continuous signals rather than a step. The meters keep reading the
        // finished output path below, so in delta mode they show the level of what
        // the machine adds.
        const auto blended = monitored + (deltaMonitored - monitored) * deltaMix;

        // Protection for the output, in two stages:
        //
        //   1. The safety limiter above keeps normal programme below the ceiling.
        //   2. The soft clipper only bends what still overshoots - a peak faster than
        //      the limiter's attack - so it is the last resort, not the mechanism that
        //      keeps the level in range.
        //
        // The flag therefore means "the soft clipper had to act", not merely "the
        // signal was loud", so the meter warns about real distortion.
        if (std::abs (blended) > 0.985f)
            state.clippingThisBlock = true;

        // ------------------------------------------------------------------
        //  LO-FI mode: the deliberate degradation.
        //
        //  Where MODERN opens the machine up, LO-FI closes it down: a hard
        //  bandwidth limit, a sample-and-hold quantisation (the bit-crush that
        //  gives the mode its grit) and a raised noise floor. It runs on the
        //  finished sample, after the protection chain, so the quantisation
        //  cannot be smoothed away by the limiter - the point of the mode is
        //  that it is a fault, and a fault should survive to the output.
        // ------------------------------------------------------------------
        float modeProcessed = blended;

        if (lofiMode)
        {
            auto& lofiLow = channel == 0 ? lofiLowL : lofiLowR;
            auto& lofiHold = channel == 0 ? lofiHoldL : lofiHoldR;

            // The bandwidth limit: a 3.2 kHz one-pole, which is the telephone/
            // cheap-radio band and the single most recognisable part of the
            // mode.
            lofiLow += (modeProcessed - lofiLow) * lofiLowCoefficient;

            // The sample-and-hold: the signal is held for a few samples, which
            // is a sample-rate reduction rather than a bit-depth one - it is
            // the aliasing that gives the mode its edge. The hold counter is
            // advanced once per frame by the caller, so both channels hold the
            // same instants and the image does not smear.
            // One frame-level capture decision is shared by both channels, keeping
            // the sample-and-hold clocks synchronized without favoring the left.
            if (captureLofiSample)
                lofiHold = lofiLow;

            modeProcessed = lofiHold;
        }

        // The polarity switch flips the finished sample after the clipper, so a
        // 180-degree source mis-wiring is corrected at the very last stage.
        const auto limitedOut = softClip (modeProcessed) * state.polaritySign;
        destination = limitedOut;
        state.outputPeak = juce::jmax (state.outputPeak, std::abs (limitedOut));
        state.outputSquares += static_cast<double> (limitedOut) * limitedOut;

        // VU ballistics read the magnitude, so a polarity flip cannot make the
        // meter lie about the programme level.
        vuAverage += (std::abs (limitedOut) - vuAverage) * state.vuBallisticCoefficient;
    }

    // Measure K-weighted output loudness after state.channelData[c][sample] holds
    // limitedOut, while state.inputChainHistory still holds the pre-chain pair.
    updateSampleLoudnessMeters (state, sample);
}

void FirstAudioProcessor::updateSampleLoudnessMeters (TapeBlockState& state, int sample) noexcept
{
    // K-weighted loudness runs on the finished output sample. The input pair was
    // saved before the buffer was overwritten, so both meters see this same frame.
    if (state.activeChannels == 2)
    {
        state.currentLufs = outputLoudness.processFrame (state.channelData[0][sample],
                                                        state.channelData[1][sample],
                                                        state.outputLoudnessCoefficient);
        state.currentInputLufs = inputLoudness.processFrame (state.inputChainHistory[0],
                                                             state.inputChainHistory[1],
                                                             state.inputLoudnessCoefficient);
    }
    else if (state.activeChannels == 1)
    {
        state.currentLufs = outputLoudness.processFrame (state.channelData[0][sample],
                                                        state.channelData[0][sample],
                                                        state.outputLoudnessCoefficient);
        state.currentInputLufs = inputLoudness.processFrame (state.inputChainHistory[0],
                                                             state.inputChainHistory[0],
                                                             state.inputLoudnessCoefficient);
    }
}
