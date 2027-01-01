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
//  what one block is SET UP AS is a type (EngineBlockContext, declared in PluginProcessor.h)
//  and what happens to one sample is a function of its own (processOneSample below). The
//  coefficients between them keep leaving processTapeEngine() a group at a time, as pure
//  stages under Source/DSP/ that the DSP harness measures rather than only compiles: the
//  block-rate coefficients, the wander, the tape voicing, the couplings, the glue
//  operating points and the delay head's time are headers of their own now.
// =============================================================================
#include "PluginProcessor.h"

#include <chrono>

// The thread table the shutdown report reads: the audio thread names itself in
// processBlock below.
#include "Diagnostics/DiagCore.h"

#include "DSP/AntiPhaseDetector.h"
#include "DSP/BlockRateCoefficients.h"
#include "DSP/DelayTime.h"
#include "DSP/EngineSwitches.h"
#include "DSP/EqSetup.h"
#include "DSP/FxTargets.h"
#include "DSP/HotPathMath.h"
#include "DSP/MixCrossfader.h"
#include "DSP/MultibandPhaseGuard.h"
#include "DSP/ParameterSnapshot.h"
#include "DSP/PitchCorrectionRule.h"
#include "DSP/TapeSaturationDrive.h"
#include "DSP/TapeTransportFrame.h"
#include "DSP/TrackBleed.h"
#include "DSP/StereoWidth.h"
#include "DSP/TapeCouplings.h"
#include "DSP/TapeModulation.h"
#include "DSP/TapeModulationDepth.h"
#include "DSP/TapeModulationFrame.h"
#include "DSP/TapeHeadPoles.h"
#include "DSP/TapeOutputStage.h"
#include "DSP/TapeSmootherTargets.h"
#include "DSP/TapeTypeSwitch.h"
#include "DSP/TapeVoicing.h"
#include "DSP/VinylSetup.h"
#include "HotPathProbe.h"
#include "ScaleDegrees.h"


namespace
{
// Continuous pseudo-random tape noise: a 32-bit LCG held per instance, so the
// hiss is uncorrelated between instances and reproducible for a given one.
// The floor itself is constant - see the note in the tape loop for why there is
// no programme-dependent levelling.
// It is a function rather than a field of EngineBlockContext because it takes its own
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
inline float configureTrackGeometry (FirstAudioProcessor::EngineBlockContext& state,
                                     int tracksIndex, int bleedBufferLength) noexcept
{
    static constexpr float tracksWidthScale[3] { 1.00f, 0.94f, 0.82f };
    static constexpr float tracksNoiseScale[3] { 1.00f, 1.06f, 1.22f };

    const int clampedTracks = juce::jlimit (0, 2, tracksIndex);
    state.trackGeometry.widthScale = tracksWidthScale[clampedTracks];
    state.trackGeometry.crosstalk = j37dsp::kTrackCrosstalk[static_cast<std::size_t> (clampedTracks)];
    state.trackGeometry.bleedDelaySamples = juce::jlimit (
        1, bleedBufferLength - 2,
        juce::roundToInt (j37dsp::kTrackSpacingMs[static_cast<std::size_t> (clampedTracks)]
                          * 0.001f * state.engineSampleRate));
    return tracksNoiseScale[clampedTracks];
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

inline void initialiseBlockMeasurements (FirstAudioProcessor::EngineBlockContext& state,
                                         juce::dsp::AudioBlock<float>& block,
                                         int activeInputChannels) noexcept
{
    state.activeChannels = activeInputChannels;

    state.channelData = {};
    for (int channel = 0; channel < state.activeChannels; ++channel)
        state.channelData[static_cast<std::size_t> (channel)] =
            block.getChannelPointer (static_cast<std::size_t> (channel));

    state.meters.inputPeak = 0.0f;
    state.meters.outputPeak = 0.0f;
    state.meters.inputSquares = 0.0;
    state.meters.outputSquares = 0.0;
    state.meters.peakReductionDb = 0.0f;
    state.meters.inputPeakReductionDb = 0.0f;
    state.meters.inputEnvelopeActivity = 0.0f;
    state.meters.driftAccumulator = 0.0f;
    state.meters.currentLufs = -70.0f;
    state.meters.clippingThisBlock = false;
    state.meters.currentInputLufs = -70.0f;
    state.meters.inputClippingThisBlock = false;
    state.meters.inputChainHistory = {};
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

    // During offline bounce (VST3 kOfflineProcessing / AU offline), timerCallback()
    // does not fire between blocks, so flush retired graphs and latency synchronously.
    if (isNonRealtime())
    {
        insertRackEngine.reclaimRetired();
        masteringMeter.drainAndCompute();
        const int pendingLatency = requestedLatencySamples.load (std::memory_order_acquire);
        if (getLatencySamples() != pendingLatency)
            AudioProcessor::setLatencySamples (pendingLatency);
    }

    auto mainBuffer = getBusBuffer (buffer, true, 0);
    juce::AudioBuffer<float> scBuffer;
    bool scConnected = false;
    if (getBusCount (true) > 1)
    {
        if (auto* scBus = getBus (true, 1); scBus != nullptr && scBus->isEnabled())
        {
            scBuffer = getBusBuffer (buffer, true, 1);
            scConnected = scBuffer.getNumChannels() > 0
                       && scBuffer.getNumSamples() >= mainBuffer.getNumSamples();
        }
    }
    sidechainConnectedPublished.store (scConnected, std::memory_order_relaxed);
    struct ScPtrGuard
    {
        const juce::AudioBuffer<float>*& ptr;
        ~ScPtrGuard() noexcept { ptr = nullptr; }
    } scPtrGuard { activeSidechainBuffer };
    activeSidechainBuffer = scConnected ? &scBuffer : nullptr;

    // The block probe: off with the switch, and then not even a clock read. With
    // it on, one steady_clock reading and one peak scan per block - the peak is
    // what makes a click, a NaN and a runaway gain distinguishable after the
    // fact, and the second reading is what says whether the block overran the
    // time it was given. This is measurement, never behaviour.
    const BlockProbe probe (mainBuffer, getSampleRate(), j37diag::enabled());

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
                juce::dsp::AudioBlock<float> block (mainBuffer);
                processTapeEngine (oversampler->processSamplesUp (block), midiMessages);
                oversampler->processSamplesDown (block);
                processSessionRatePostStages (mainBuffer, &midiMessages);
                masteringMeter.pushBlock (
                    mainBuffer.getReadPointer (0),
                    mainBuffer.getNumChannels() >= 2 ? mainBuffer.getReadPointer (1) : nullptr,
                    mainBuffer.getNumChannels(), mainBuffer.getNumSamples());
                applyOutputMonitorControls (mainBuffer);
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

    processTapeEngine (mainBuffer, midiMessages);
    processSessionRatePostStages (mainBuffer, &midiMessages);
    masteringMeter.pushBlock (
        mainBuffer.getReadPointer (0),
        mainBuffer.getNumChannels() >= 2 ? mainBuffer.getReadPointer (1) : nullptr,
        mainBuffer.getNumChannels(), mainBuffer.getNumSamples());
    applyOutputMonitorControls (mainBuffer);
}

void FirstAudioProcessor::applyOutputMonitorControls (juce::AudioBuffer<float>& buffer) noexcept
{
    const float monoTarget = monitorMono.load (std::memory_order_relaxed) ? 1.0f : 0.0f;
    const float dimTarget = monitorDim.load (std::memory_order_relaxed) ? 0.25118864f : 1.0f; // -12 dB
    monitorMonoBlend.setTargetValue (monoTarget);
    monitorDimGain.setTargetValue (dimTarget);

    if (! monitorMonoBlend.isSmoothing() && ! monitorDimGain.isSmoothing()
        && monoTarget <= 0.0f && dimTarget >= 0.9999f)
        return;

    const int numCh = buffer.getNumChannels();
    const int numSamples = buffer.getNumSamples();
    if (numCh <= 0 || numSamples <= 0)
        return;

    float* ch0 = buffer.getWritePointer (0);
    float* ch1 = (numCh >= 2) ? buffer.getWritePointer (1) : nullptr;
    for (int i = 0; i < numSamples; ++i)
    {
        const float m = monitorMonoBlend.getNextValue();
        const float g = monitorDimGain.getNextValue();
        if (ch1 != nullptr && m > 0.0f)
        {
            const float mid = 0.5f * (ch0[i] + ch1[i]);
            ch0[i] += (mid - ch0[i]) * m;
            ch1[i] += (mid - ch1[i]) * m;
        }
        if (g < 0.9999f)
        {
            ch0[i] *= g;
            if (ch1 != nullptr)
                ch1[i] *= g;
        }
    }
}

void FirstAudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer,
                                                juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused (midiMessages);

    if (isNonRealtime())
    {
        insertRackEngine.reclaimRetired();
        masteringMeter.drainAndCompute();
        const int pendingLatency = requestedLatencySamples.load (std::memory_order_acquire);
        if (getLatencySamples() != pendingLatency)
            AudioProcessor::setLatencySamples (pendingLatency);
    }

    bypassActive.store (true, std::memory_order_relaxed);
    sidechainConnectedPublished.store (false, std::memory_order_relaxed);
    activeSidechainBuffer = nullptr;

    auto mainBuffer = getBusBuffer (buffer, true, 0);
    const int channels = mainBuffer.getNumChannels();
    const int samples = mainBuffer.getNumSamples();
    if (channels <= 0 || samples <= 0)
        return;

    juce::dsp::AudioBlock<float> block (mainBuffer);
    const BlockContext context { samples, channels, static_cast<float> (getSampleRate()) };
    const auto metrics = computeBypassPeakAndRms (block, context);
    const auto peakDb = juce::Decibels::gainToDecibels (metrics.peak, -70.0f);
    const auto rmsDb = juce::Decibels::gainToDecibels (metrics.rms, -70.0f);
    const auto combined = peakDb * 0.25f + rmsDb * 0.75f;

    preservePeak (inputPeakLevel, metrics.peak);
    preservePeak (outputPeakLevel, metrics.peak);
    inputRmsLevel.store (metrics.rms, std::memory_order_relaxed);
    outputRmsLevel.store (metrics.rms, std::memory_order_relaxed);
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
    inputClipping.store (metrics.peak > 1.0f, std::memory_order_relaxed);
    outputClipping.store (metrics.peak > 1.0f, std::memory_order_relaxed);
    applyBypassLatencyCompensation (mainBuffer);
    inputGainReductionDb.store (0.0f, std::memory_order_relaxed);
    outputGainReductionDb.store (0.0f, std::memory_order_relaxed);
    inputCompressorActivity.store (0.0f, std::memory_order_relaxed);
    outputCompressorActivity.store (0.0f, std::memory_order_relaxed);
    compressorActivity.store (0.0f, std::memory_order_relaxed);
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
    const auto autotuneMuted = (mutedCoreMask.load (std::memory_order_acquire)
                                & (std::uint64_t { 1 } << static_cast<unsigned> (mibox::ModuleKind::autotune))) != 0u;
    if (! autotuneMuted && autoTuneAmountParam != nullptr && autoTuneAmountParam->load() > 1.0e-5f)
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

bool FirstAudioProcessor::processPostMachineStages (juce::dsp::AudioBlock<float>& block,
                                                    const BlockContext& context,
                                                    const juce::MidiBuffer* midiMessages)
{
    const auto channels = context.channels;
    const auto samples = context.samples;
    if (channels <= 0 || samples <= 0)
        return false;

    const auto mutedCore = mutedCoreMask.load (std::memory_order_acquire);
    const auto isAgOn = [this, mutedCore] (mibox::ModuleKind kind) noexcept -> bool
    {
        if ((mutedCore & (std::uint64_t { 1 } << static_cast<unsigned> (kind))) != 0u)
            return false;
        return isCoreAutoGainOn (kind);
    };
    const auto runWithSessionAutoGain = [this, &block, channels, samples] (
        mibox::ModuleKind kind, j37dsp::ModuleAutoGain& ag, j37dsp::ModuleStereoLink& sl,
        bool agOn, auto&& stageFn) noexcept
    {
        const int frameWidth = juce::jmin (2, channels);
        const float stLink = loadCoreStLink (kind);
        const bool needLink = frameWidth >= 2 && stLink < 0.999f;
        const bool needAg = agOn || ag.isActive();
        const bool needPre = (needAg || needLink) && frameWidth > 0
                             && autoGainPreScratch.getNumSamples() >= samples;
        if (needPre)
        {
            for (int c = 0; c < frameWidth; ++c)
                autoGainPreScratch.copyFrom (c, 0,
                                             block.getChannelPointer (static_cast<std::size_t> (c)),
                                             samples);
        }
        stageFn();
        if (needPre && needLink)
        {
            sl.processBlock (autoGainPreScratch.getReadPointer (0),
                             autoGainPreScratch.getReadPointer (1),
                             block.getChannelPointer (0),
                             block.getChannelPointer (1),
                             samples, frameWidth, stLink);
        }
        if (needPre && needAg)
        {
            ag.processBlock (autoGainPreScratch.getReadPointer (0),
                             frameWidth > 1 ? autoGainPreScratch.getReadPointer (1) : nullptr,
                             block.getChannelPointer (0),
                             frameWidth > 1 ? block.getChannelPointer (1) : nullptr,
                             samples, frameWidth, agOn, stLink);
        }
    };
    const bool autotuneMuted = (mutedCore & (std::uint64_t { 1 } << static_cast<unsigned> (mibox::ModuleKind::autotune))) != 0u;
    const bool ampCabMuted   = (mutedCore & (std::uint64_t { 1 } << static_cast<unsigned> (mibox::ModuleKind::ampCab))) != 0u;
    const bool spaceMuted    = (mutedCore & (std::uint64_t { 1 } << static_cast<unsigned> (mibox::ModuleKind::space))) != 0u;
    const bool vinylMuted    = (mutedCore & (std::uint64_t { 1 } << static_cast<unsigned> (mibox::ModuleKind::vinyl))) != 0u;

    // Seed standalone per-sample post-machine smoothers from live parameters.
    const float rawIrMix = juce::jlimit (0.0f, 1.0f, irMixParam != nullptr ? irMixParam->load (std::memory_order_relaxed) : 0.0f);
    const float rawReverbMix = juce::jlimit (0.0f, 1.0f, reverbParam != nullptr ? reverbParam->load (std::memory_order_relaxed) : 0.0f);
    const float rawReverbSize = juce::jlimit (0.0f, 1.0f, reverbSizeParam != nullptr ? reverbSizeParam->load (std::memory_order_relaxed) : 0.40f);
    const float rawVinylMix = juce::jlimit (0.0f, 1.0f, vinylParam != nullptr ? vinylParam->load (std::memory_order_relaxed) : 0.0f);
    const float rawCrackle = juce::jlimit (0.0f, 1.0f, vinylCrackleParam != nullptr ? vinylCrackleParam->load (std::memory_order_relaxed) : 0.50f);
    const float rawRumble = juce::jlimit (0.0f, 1.0f, vinylRumbleParam != nullptr ? vinylRumbleParam->load (std::memory_order_relaxed) : 0.35f);
    irMixPostSmoothed.setTargetValue (ampCabMuted ? 0.0f : rawIrMix);
    reverbMixPostSmoothed.setTargetValue (spaceMuted ? 0.0f : rawReverbMix);
    reverbSizePostSmoothed.setTargetValue (rawReverbSize);
    vinylMixPostSmoothed.setTargetValue (vinylMuted ? 0.0f : rawVinylMix);
    vinylCracklePostSmoothed.setTargetValue (rawCrackle);
    vinylRumblePostSmoothed.setTargetValue (rawRumble);

    const bool irPotentiallyActive = (irMixPostSmoothed.getCurrentValue() > 1.0e-5f
                                      || irMixPostSmoothed.getTargetValue() > 1.0e-5f)
                                     && activeIrStage().hasIr.load (std::memory_order_acquire);
    const bool autoTuneEngaged = ! autotuneMuted
                                 && autoTuneAmountParam != nullptr
                                 && autoTuneAmountParam->load() > 1.0e-5f;
    bool anyStageRan = false;
    bool ranAutotune = false;
    bool ranSpace = false;
    bool ranVinyl = false;
    bool ranIr = false;

    const auto runAutotuneStage = [&]() noexcept
    {
        const bool voicesHarmActive = (voicesHarmMixParam != nullptr
                                       && voicesHarmMixParam->load (std::memory_order_relaxed) > 1.0e-4f);
        if (! autoTuneEngaged || ! activeCorrector().isPrepared())
        {
            autoTuneEngagedPublished.store (false, std::memory_order_relaxed);
            if (autoTuneMonitorRequested.load (std::memory_order_relaxed) || voicesHarmActive)
            {
                const int frameChannels = juce::jmin (2, channels);
                auto& tracker = activeAutoTuneTrackers()[0];
                const float* lPtr = block.getChannelPointer (0);
                const float* rPtr = frameChannels > 1 ? block.getChannelPointer (1) : nullptr;
                for (int i = 0; i < samples; ++i)
                {
                    const float mono = rPtr != nullptr ? 0.5f * (lPtr[i] + rPtr[i]) : lPtr[i];
                    tracker.push (mono);
                }

                const float detected = tracker.frequency();
                const float confidence = tracker.confidence();
                autoTuneConfidencePublished.store (confidence, std::memory_order_relaxed);
                if (detected >= 45.0f && detected <= 1400.0f && confidence >= 0.45f)
                {
                    const int tonicVal = tuningTonicParam != nullptr
                                             ? static_cast<int> (tuningTonicParam->load (std::memory_order_relaxed))
                                             : 0;
                    const int tonic = ((tonicVal % 12) + 12) % 12;
                    const int mode = tuningModeParam != nullptr
                                         ? static_cast<int> (tuningModeParam->load (std::memory_order_relaxed))
                                         : 0;
                    const float targetHz = autoTuneTargetFrequency (detected, tonic, mode);
                    const float cents = targetHz > 20.0f
                                            ? (1200.0f * std::log2 (detected / targetHz))
                                            : 0.0f;
                    autoTuneDetectedHzPublished.store (detected, std::memory_order_relaxed);
                    autoTuneTargetHzPublished.store (targetHz, std::memory_order_relaxed);
                    autoTuneCentsPublished.store (juce::jlimit (-50.0f, 50.0f, cents),
                                                  std::memory_order_relaxed);
                }
                else
                {
                    autoTuneDetectedHzPublished.store (0.0f, std::memory_order_relaxed);
                    autoTuneTargetHzPublished.store (0.0f, std::memory_order_relaxed);
                    autoTuneCentsPublished.store (0.0f, std::memory_order_relaxed);
                }
            }
            else
            {
                autoTuneDetectedHzPublished.store (0.0f, std::memory_order_relaxed);
                autoTuneTargetHzPublished.store (0.0f, std::memory_order_relaxed);
                autoTuneCentsPublished.store (0.0f, std::memory_order_relaxed);
                autoTuneConfidencePublished.store (0.0f, std::memory_order_relaxed);
            }
            return;
        }
        autoTuneEngagedPublished.store (true, std::memory_order_relaxed);
        ranAutotune = true;
        anyStageRan = true;

        const auto frameChannels = juce::jmin (2, channels);
        const int ringLen = coreAutotuneDryRing.getNumSamples();
        const int totalLat = juce::jlimit (
            0, juce::jmax (0, ringLen - 1),
            activeCorrector().latencyFrames() + activeAutoTuneInputDelay().frames());

        for (int i = 0; i < samples; ++i)
        {
            const float coreAtMix = coreAutotuneMixSmoothed.getNextValue();
            std::array<float, 2> tuneFrame {};
            std::array<float, 2> dryDelayed {};

            for (int c = 0; c < frameChannels; ++c)
            {
                const float inSample = block.getChannelPointer (static_cast<std::size_t> (c))[i];
                tuneFrame[static_cast<std::size_t> (c)] = inSample;
                if (ringLen > 0)
                {
                    auto* ring = coreAutotuneDryRing.getWritePointer (c);
                    ring[coreAutotuneDryWritePos] = inSample;
                    const int readPos = (coreAutotuneDryWritePos - totalLat + ringLen) % ringLen;
                    dryDelayed[static_cast<std::size_t> (c)] = ring[readPos];
                }
                else
                {
                    dryDelayed[static_cast<std::size_t> (c)] = inSample;
                }
            }
            if (ringLen > 0)
                coreAutotuneDryWritePos = (coreAutotuneDryWritePos + 1) % ringLen;

            processAutoTuneSample (tuneFrame.data(), frameChannels, context.sampleRate);

            for (int c = 0; c < frameChannels; ++c)
            {
                const float wet = tuneFrame[static_cast<std::size_t> (c)];
                const float outSample = (coreAtMix < 0.999999f)
                    ? (dryDelayed[static_cast<std::size_t> (c)]
                       + (wet - dryDelayed[static_cast<std::size_t> (c)]) * coreAtMix)
                    : wet;
                block.getChannelPointer (static_cast<std::size_t> (c))[i] = outSample;
            }
        }
    };

    const float irBlockMix = irPotentiallyActive
                                 ? juce::jmax (irMixPostSmoothed.getCurrentValue(),
                                               irMixPostSmoothed.getTargetValue())
                                 : 0.0f;

    const bool autoTuneAgOn = isAgOn (mibox::ModuleKind::autotune);
    const bool ampCabAgOn = isAgOn (mibox::ModuleKind::ampCab);
    const bool spaceAgOn = isAgOn (mibox::ModuleKind::space);
    const bool vinylAgOn = isAgOn (mibox::ModuleKind::vinyl);
    const bool antiResAgOn = isAgOn (mibox::ModuleKind::antiResonant);
    const bool cleanupAgOn = isAgOn (mibox::ModuleKind::cleanup);
    const bool spectralAgOn = isAgOn (mibox::ModuleKind::fxSpectral);
    const bool exciterAgOn = isAgOn (mibox::ModuleKind::exciter);
    const bool unmaskAgOn = isAgOn (mibox::ModuleKind::unmask);
    const bool voicesAgOn = isAgOn (mibox::ModuleKind::vocalVoices);
    const bool masterAutoEqAgOn = isAgOn (mibox::ModuleKind::masterAutoEq);

    if (! customCoreOrderActive.load (std::memory_order_acquire))
    {
        runWithSessionAutoGain (mibox::ModuleKind::autotune, coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::autotune)], coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::autotune)],
                                autoTuneAgOn, [&]() noexcept { runAutotuneStage(); });
        const float ampCabBlockMix = coreAmpCabMixSmoothed.getCurrentValue();
        const float effectiveIrMix = irBlockMix * ampCabBlockMix;
        const bool irActive = effectiveIrMix > 1.0e-5f
                              && processIrStage (block, channels, samples, effectiveIrMix);
        ranIr = irActive;
        anyStageRan = anyStageRan || irActive;
        if (processReverbAndVinylStages (block, context, effectiveIrMix, irActive))
        {
            ranSpace = true;
            ranVinyl = true;
            anyStageRan = true;
        }
        else
        {
            if (ampCabIrAutoGain.isActive())
                runWithSessionAutoGain (mibox::ModuleKind::ampCab, ampCabIrAutoGain, ampCabIrStereoLink, false, [&]() noexcept {});
            if (coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::space)].isActive())
                runWithSessionAutoGain (mibox::ModuleKind::space, coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::space)], coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::space)],
                                        false, [&]() noexcept {});
            if (coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::vinyl)].isActive())
                runWithSessionAutoGain (mibox::ModuleKind::vinyl, coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::vinyl)], coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::vinyl)],
                                        false, [&]() noexcept {});
        }
    }
    else
    {
        for (std::size_t slot = 0; slot < mibox::coreKindCount; ++slot)
        {
            const auto kind = static_cast<mibox::ModuleKind> (
                coreOrderKinds[slot].load (std::memory_order_relaxed));
            if (kind == mibox::ModuleKind::autotune)
            {
                runWithSessionAutoGain (mibox::ModuleKind::autotune, coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::autotune)], coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::autotune)],
                                        autoTuneAgOn, [&]() noexcept { runAutotuneStage(); });
            }
            else if (kind == mibox::ModuleKind::ampCab)
            {
                const float ampCabMix = coreAmpCabMixSmoothed.getCurrentValue();
                const float effectiveIrMix = irBlockMix * ampCabMix;
                runWithSessionAutoGain (mibox::ModuleKind::ampCab, ampCabIrAutoGain, ampCabIrStereoLink, ampCabAgOn, [&]() noexcept
                {
                    if (effectiveIrMix > 1.0e-5f && processIrStage (block, channels, samples, effectiveIrMix))
                    {
                        ranIr = true;
                        anyStageRan = true;
                        const auto frameWidth = juce::jmin (2, channels);
                        for (int i = 0; i < samples; ++i)
                        {
                            const float stepIrMix = irMixPostSmoothed.getNextValue() * ampCabMix;
                            for (int c = 0; c < frameWidth; ++c)
                            {
                                auto* data = block.getChannelPointer (static_cast<std::size_t> (c));
                                data[i] += (postFxScratch.getSample (c, i) - data[i]) * stepIrMix;
                            }
                        }
                    }
                });
            }
            else if (kind == mibox::ModuleKind::space)
            {
                runWithSessionAutoGain (mibox::ModuleKind::space, coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::space)], coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::space)],
                                        spaceAgOn, [&]() noexcept
                {
                    if (reverbMixPostSmoothed.getCurrentValue() > 1.0e-5f
                        || reverbMixPostSmoothed.getTargetValue() > 1.0e-5f)
                    {
                        ranSpace = true;
                        anyStageRan = true;
                        DattorroRoom::Settings reverbSettings;
                        reverbSettings.preDelayMs = reverbPreDelayParam != nullptr ? reverbPreDelayParam->load() : 20.0f;
                        reverbSettings.damping = reverbDampParam != nullptr ? reverbDampParam->load() : 0.45f;
                        reverbSettings.width = reverbWidthParam != nullptr ? reverbWidthParam->load() : 1.0f;
                        reverbSettings.lowCutHz = reverbLowCutParam != nullptr ? reverbLowCutParam->load() : 120.0f;
                        reverbSettings.duckAmount01 = juce::jlimit (
                            0.0f, 1.0f, reverbDuckParam != nullptr ? reverbDuckParam->load (std::memory_order_relaxed) : 0.0f);
                        reverbSettings.duckThresholdDb = reverbDuckThreshParam != nullptr
                                                             ? reverbDuckThreshParam->load (std::memory_order_relaxed)
                                                             : -24.0f;
                        const auto frameWidth = juce::jmin (2, channels);
                        float frame[2] {};
                        float preFrame[2] {};
                        for (int i = 0; i < samples; ++i)
                        {
                            const float cSpaceMix = coreSpaceMixSmoothed.getNextValue();
                            reverbSettings.mix = reverbMixPostSmoothed.getNextValue();
                            reverbSettings.size = reverbSizePostSmoothed.getNextValue();
                            for (int c = 0; c < frameWidth; ++c)
                            {
                                frame[c] = block.getChannelPointer (static_cast<std::size_t> (c))[i];
                                preFrame[c] = frame[c];
                            }
                            if (reverbSettings.mix > 1.0e-5f)
                                activeReverb().processFrame (frame, frameWidth, reverbSettings);
                            for (int c = 0; c < frameWidth; ++c)
                            {
                                const float outS = (cSpaceMix < 0.999999f)
                                    ? (preFrame[c] + (frame[c] - preFrame[c]) * cSpaceMix)
                                    : frame[c];
                                block.getChannelPointer (static_cast<std::size_t> (c))[i] = outS;
                            }
                        }
                        reverbDuckGainPublished.store (activeReverb().getDuckGain(), std::memory_order_relaxed);
                    }
                });
            }
            else if (kind == mibox::ModuleKind::vinyl)
            {
                runWithSessionAutoGain (mibox::ModuleKind::vinyl, coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::vinyl)], coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::vinyl)],
                                        vinylAgOn, [&]() noexcept
                {
                    if (vinylMixPostSmoothed.getCurrentValue() > 1.0e-5f
                        || vinylMixPostSmoothed.getTargetValue() > 1.0e-5f)
                    {
                        ranVinyl = true;
                        anyStageRan = true;
                        const auto frameWidth = juce::jmin (2, channels);
                        const auto* noisePrint = noiseLoader.active();
                        vinylL.noisePrint = noisePrint;
                        vinylR.noisePrint = noisePrint;
                        const double printStep = (noisePrint != nullptr && ! noisePrint->empty())
                            ? (1.0 / static_cast<double> (juce::jmax (1.0f, oversamplingRateFactor)))
                            : 1.0;
                        vinylL.noisePrintStep = printStep;
                        vinylR.noisePrintStep = printStep;
                        const auto noiseLevel = noiseLvlSmoothed.getCurrentValue() * noiseTrimSmoothed.getCurrentValue();
                        for (int i = 0; i < samples; ++i)
                        {
                            const float cVinylMix = coreVinylMixSmoothed.getNextValue();
                            const float vinylMixNow = vinylMixPostSmoothed.getNextValue();
                            const float crackleNow = vinylCracklePostSmoothed.getNextValue();
                            const float rumbleNow = vinylRumblePostSmoothed.getNextValue();
                            for (int c = 0; c < frameWidth; ++c)
                            {
                                auto* data = block.getChannelPointer (static_cast<std::size_t> (c));
                                const float preV = data[i];
                                auto& stage = c == 0 ? vinylL : vinylR;
                                const float wetV = vinylMixNow > 1.0e-5f
                                    ? stage.process (preV, c,
                                                     crackleNow * vinylMixNow * noiseLevel,
                                                     rumbleNow * vinylMixNow * noiseLevel,
                                                     vinylMixNow, vinylRumbleCoefficient,
                                                     vinylWarmthCoefficient, vinylNoiseState,
                                                     noiseLevel * vinylMixNow)
                                    : preV;
                                data[i] = (cVinylMix < 0.999999f)
                                    ? (preV + (wetV - preV) * cVinylMix)
                                    : wetV;
                            }
                        }
                    }
                });
            }
        }
    }

    // Keep skipped smoothers advancing so muted/idle modules never freeze at 1.0.
    if (! ranAutotune)
        coreAutotuneMixSmoothed.skip (samples);
    if (! ranIr)
        irMixPostSmoothed.skip (samples);
    if (! ranSpace)
    {
        coreSpaceMixSmoothed.skip (samples);
        reverbMixPostSmoothed.skip (samples);
        reverbSizePostSmoothed.skip (samples);
        reverbDuckGainPublished.store (1.0f, std::memory_order_relaxed);
    }
    if (! ranVinyl)
    {
        coreVinylMixSmoothed.skip (samples);
        vinylMixPostSmoothed.skip (samples);
        vinylCracklePostSmoothed.skip (samples);
        vinylRumblePostSmoothed.skip (samples);
    }

    if (insertRackEngine.hasActivePost())
    {
        anyStageRan = true;
        const int postCh = juce::jmin (2, channels);
        float* ptrs[2] {
            block.getChannelPointer (0),
            postCh > 1 ? block.getChannelPointer (1) : block.getChannelPointer (0)
        };
        juce::AudioBuffer<float> postView (ptrs, postCh, samples);
        mibox::ProcessContext postCtx { postView, midiMessages, nullptr,
                                        context.sampleRate,
                                        hostTempoBpm.load (std::memory_order_relaxed),
                                        hostRollingPublished.load (std::memory_order_relaxed),
                                        activeSidechainBuffer,
                                        activeSidechainBuffer != nullptr, 0 };
        insertRackEngine.processPost (postCtx);
    }

    // Apply BYPASS / DELTA after post-machine stages & POST inserts so bypassing
    // or auditing delta covers the full chain with zero abrupt hard-cut clicks.
    const bool bypassTarget = bypassParam != nullptr && bypassParam->load() >= 0.5f;
    const bool deltaTarget = deltaParam != nullptr && deltaParam->load() >= 0.5f;
    bypassPostSmoothed.setTargetValue (bypassTarget ? 0.0f : 1.0f);
    deltaPostSmoothed.setTargetValue (deltaTarget ? 1.0f : 0.0f);
    const bool needBypassDelta = bypassPostSmoothed.isSmoothing()
                                 || bypassPostSmoothed.getCurrentValue() < 0.999999f
                                 || deltaPostSmoothed.isSmoothing()
                                 || deltaPostSmoothed.getCurrentValue() > 1.0e-6f;
    if (needBypassDelta && bypassDryScratch.getNumSamples() >= samples
        && machineDryScratch.getNumSamples() >= samples)
    {
        const int frameWidth = juce::jmin (2, channels);
        for (int i = 0; i < samples; ++i)
        {
            const float bMix = bypassPostSmoothed.getNextValue();
            const float dMix = deltaPostSmoothed.getNextValue();
            for (int c = 0; c < frameWidth; ++c)
            {
                auto* data = block.getChannelPointer (static_cast<std::size_t> (c));
                const float dryRef = bypassDryScratch.getSample (c, i);
                const float mDry = machineDryScratch.getSample (c, i);
                const float wet = data[i];
                const float delta = wet - mDry;
                const float monitored = dryRef + (wet - dryRef) * bMix;
                const float deltaMonitored = delta * bMix;
                data[i] = monitored + (deltaMonitored - monitored) * dMix;
            }
        }
    }
    else
    {
        bypassPostSmoothed.skip (samples);
        deltaPostSmoothed.skip (samples);
    }

    if (anyStageRan)
        sanitizePostEffectsBlock (block, channels, samples);

    return anyStageRan;
}

void FirstAudioProcessor::applyBypassLatencyCompensation (juce::AudioBuffer<float>& mainBuffer) noexcept
{
    const int ringLen = bypassDelayRing.getNumSamples();
    const int chCount = juce::jmin (2, mainBuffer.getNumChannels());
    const int numSamples = mainBuffer.getNumSamples();
    if (ringLen <= 1 || chCount <= 0 || numSamples <= 0)
        return;

    const int delaySamples = juce::jlimit (
        0, ringLen - 1, requestedLatencySamples.load (std::memory_order_acquire));
    if (delaySamples <= 0)
        return;

    for (int i = 0; i < numSamples; ++i)
    {
        const int readPos = (bypassDelayWritePos - delaySamples + ringLen) % ringLen;
        for (int c = 0; c < chCount; ++c)
        {
            auto* data = mainBuffer.getWritePointer (c);
            const float in = data[i];
            const float out = bypassDelayRing.getSample (c, readPos);
            bypassDelayRing.setSample (c, bypassDelayWritePos, std::isfinite (in) ? in : 0.0f);
            data[i] = out;
        }
        bypassDelayWritePos = (bypassDelayWritePos + 1) % ringLen;
    }
}

void FirstAudioProcessor::processSessionRatePostStages (juce::AudioBuffer<float>& mainBuffer,
                                                        const juce::MidiBuffer* midiMessages) noexcept
{
    const int channels = mainBuffer.getNumChannels();
    const int samples = mainBuffer.getNumSamples();
    if (channels <= 0 || samples <= 0)
        return;

    juce::dsp::AudioBlock<float> block (mainBuffer);
    const double sessionRate = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
    const auto mutedCore = mutedCoreMask.load (std::memory_order_acquire);
    const bool internallyBypassed = bypassParam != nullptr && bypassParam->load() >= 0.5f;
    bool anyStageRan = false;

    const auto isAgOn = [this, mutedCore] (mibox::ModuleKind kind) noexcept -> bool
    {
        if ((mutedCore & (std::uint64_t { 1 } << static_cast<unsigned> (kind))) != 0u)
            return false;
        return isCoreAutoGainOn (kind);
    };
    const auto runWithSessionAutoGain = [this, &block, channels, samples] (
        mibox::ModuleKind kind, j37dsp::ModuleAutoGain& ag, j37dsp::ModuleStereoLink& sl,
        bool agOn, auto&& stageFn) noexcept
    {
        const int frameWidth = juce::jmin (2, channels);
        const float stLink = loadCoreStLink (kind);
        const bool needLink = frameWidth >= 2 && stLink < 0.999f;
        const bool needAg = agOn || ag.isActive();
        const bool needPre = (needAg || needLink) && frameWidth > 0
                             && autoGainPreScratch.getNumSamples() >= samples;
        if (needPre)
        {
            for (int c = 0; c < frameWidth; ++c)
                autoGainPreScratch.copyFrom (c, 0,
                                             block.getChannelPointer (static_cast<std::size_t> (c)),
                                             samples);
        }
        stageFn();
        if (needPre && needLink)
        {
            sl.processBlock (autoGainPreScratch.getReadPointer (0),
                             autoGainPreScratch.getReadPointer (1),
                             block.getChannelPointer (0),
                             block.getChannelPointer (1),
                             samples, frameWidth, stLink);
        }
        if (needPre && needAg)
        {
            ag.processBlock (autoGainPreScratch.getReadPointer (0),
                             frameWidth > 1 ? autoGainPreScratch.getReadPointer (1) : nullptr,
                             block.getChannelPointer (0),
                             frameWidth > 1 ? block.getChannelPointer (1) : nullptr,
                             samples, frameWidth, agOn, stLink);
        }
    };

    if (! internallyBypassed)
    {
        const bool antiResAgOn = isAgOn (mibox::ModuleKind::antiResonant);
        const bool cleanupAgOn = isAgOn (mibox::ModuleKind::cleanup);
        const bool spectralAgOn = isAgOn (mibox::ModuleKind::fxSpectral);
        const bool exciterAgOn = isAgOn (mibox::ModuleKind::exciter);
        const bool unmaskAgOn = isAgOn (mibox::ModuleKind::unmask);
        const bool voicesAgOn = isAgOn (mibox::ModuleKind::vocalVoices);
        const bool masterAutoEqAgOn = isAgOn (mibox::ModuleKind::masterAutoEq);

    // Dynamic spectral resonance suppressor (ANTI-RESONANT module, session rate).
    {
        const bool antiResMuted = (mutedCore & (std::uint64_t { 1 } << static_cast<unsigned> (mibox::ModuleKind::antiResonant))) != 0u;
        const float arDepth = antiResMuted ? 0.0f
                                           : (antiResDepthParam != nullptr ? antiResDepthParam->load (std::memory_order_relaxed) : 0.0f);
        const bool arDelta = ! antiResMuted && antiResDeltaParam != nullptr
                             && antiResDeltaParam->load (std::memory_order_relaxed) >= 0.5f;
        const float arMixPct = antiResMuted ? 0.0f
                                            : (coreAntiResMixParam != nullptr ? coreAntiResMixParam->load (std::memory_order_relaxed) : 100.0f);
        const float arMix01 = juce::jlimit (0.0f, 1.0f, arMixPct * 0.01f);
        const bool arActive = (arDepth > 1.0e-4f || arDelta) && arMix01 > 1.0e-4f;
        const int newArLat = arActive ? j37dsp::AntiResonantProcessor::latencySamplesActive() : 0;
        if (publishedAntiResLatencySamples.load (std::memory_order_relaxed) != newArLat)
        {
            publishedAntiResLatencySamples.store (newArLat, std::memory_order_release);
            publishReportedLatency();
        }
        if (arActive)
        {
            anyStageRan = true;
            antiResWasActive = true;
            j37dsp::AntiResonantProcessor::Settings ars {};
            ars.depth01 = arDepth;
            ars.sharpness01 = antiResSharpnessParam != nullptr ? antiResSharpnessParam->load (std::memory_order_relaxed) : 0.55f;
            ars.selectivity01 = antiResSelectivityParam != nullptr ? antiResSelectivityParam->load (std::memory_order_relaxed) : 0.50f;
            ars.lowHz = antiResLowFreqParam != nullptr ? antiResLowFreqParam->load (std::memory_order_relaxed) : 200.0f;
            ars.highHz = antiResHighFreqParam != nullptr ? antiResHighFreqParam->load (std::memory_order_relaxed) : 12000.0f;
            ars.attackMs = antiResAttackParam != nullptr ? antiResAttackParam->load (std::memory_order_relaxed) : 12.0f;
            ars.releaseMs = antiResReleaseParam != nullptr ? antiResReleaseParam->load (std::memory_order_relaxed) : 120.0f;
            ars.hardMode = antiResModeParam != nullptr && antiResModeParam->load (std::memory_order_relaxed) >= 0.5f;
            ars.deltaListen = arDelta;
            ars.mix01 = arMix01;
            runWithSessionAutoGain (mibox::ModuleKind::antiResonant, coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::antiResonant)], coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::antiResonant)],
                                    antiResAgOn, [&]() noexcept
            {
                antiResonantProcessor.processBlock (
                    block.getChannelPointer (0),
                    channels > 1 ? block.getChannelPointer (1) : nullptr,
                    samples, ars);
            });
        }
        else
        {
            if (antiResWasActive)
            {
                antiResonantProcessor.reset();
                antiResWasActive = false;
            }
            if (coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::antiResonant)].isActive())
                runWithSessionAutoGain (mibox::ModuleKind::antiResonant, coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::antiResonant)], coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::antiResonant)],
                                        false, [&]() noexcept {});
            j37dsp::AntiResonantProcessor::Settings bypassArs {};
            bypassArs.depth01 = 0.0f;
            bypassArs.deltaListen = false;
            antiResonantProcessor.processBlock (block.getChannelPointer (0), nullptr, samples, bypassArs);
        }
    }

    // CLEANUP session stages: DE-HUM + DE-NOISE wrapped in one stereo-linked Auto Gain.
    {
        const bool cleanupMuted = (mutedCore & (std::uint64_t { 1 } << static_cast<unsigned> (mibox::ModuleKind::cleanup))) != 0u;
        const float clMixPct = cleanupMuted ? 0.0f
                                            : (coreCleanupMixParam != nullptr ? coreCleanupMixParam->load (std::memory_order_relaxed) : 100.0f);
        const float clMix01 = juce::jlimit (0.0f, 1.0f, clMixPct * 0.01f);
        const float dhBaseHz = dehumFreqParam != nullptr ? dehumFreqParam->load (std::memory_order_relaxed) : 50.0f;
        const float dhAmount01 = cleanupMuted ? 0.0f
                                              : juce::jlimit (0.0f, 1.0f, dehumAmountParam != nullptr ? dehumAmountParam->load (std::memory_order_relaxed) : 0.0f);
        const bool dhDelta = ! cleanupMuted && dehumDeltaParam != nullptr
                             && dehumDeltaParam->load (std::memory_order_relaxed) >= 0.5f;
        const bool dhActive = (dhAmount01 > 1.0e-4f || dhDelta) && clMix01 > 1.0e-4f;

        const float dnReductionDb = cleanupMuted ? 0.0f
                                                   : (denoiseReductionParam != nullptr ? denoiseReductionParam->load (std::memory_order_relaxed) : 0.0f);
        const bool dnLearn = ! cleanupMuted && denoiseLearnParam != nullptr
                             && denoiseLearnParam->load (std::memory_order_relaxed) >= 0.5f;
        const bool dnDelta = ! cleanupMuted && denoiseDeltaParam != nullptr
                             && denoiseDeltaParam->load (std::memory_order_relaxed) >= 0.5f;
        const bool dnActive = (dnReductionDb > 1.0e-4f || dnLearn || dnDelta) && clMix01 > 1.0e-4f;
        const int newDnLat = dnActive ? static_cast<int> (j37dsp::AdaptiveSpectralDenoise::fftSize) : 0;
        if (publishedDenoiseLatencySamples.load (std::memory_order_relaxed) != newDnLat)
        {
            publishedDenoiseLatencySamples.store (newDnLat, std::memory_order_release);
            publishReportedLatency();
        }

        const bool anyCleanupSession = dhActive || dnActive;
        runWithSessionAutoGain (mibox::ModuleKind::cleanup, cleanupSessionAutoGain, cleanupSessionStereoLink, cleanupAgOn && anyCleanupSession, [&]() noexcept
        {
            if (dhActive)
            {
                anyStageRan = true;
                dehumWasActive = true;
                const bool needBlend = clMix01 < 0.999999f && dehumDryScratch.getNumSamples() >= samples;
                const int frameWidth = juce::jmin (2, channels);
                if (needBlend)
                {
                    for (int c = 0; c < frameWidth; ++c)
                        dehumDryScratch.copyFrom (c, 0,
                                                  block.getChannelPointer (static_cast<std::size_t> (c)),
                                                  samples);
                }
                j37dsp::DeHumProcessor::Settings dhs {};
                dhs.baseFreqHz = dhBaseHz;
                dhs.harmonics = juce::roundToInt (dehumHarmonicsParam != nullptr ? dehumHarmonicsParam->load (std::memory_order_relaxed) : 6.0f);
                dhs.amount01 = dhAmount01;
                dhs.maxDepthDb = dehumDepthParam != nullptr ? dehumDepthParam->load (std::memory_order_relaxed) : 24.0f;
                dhs.q = dehumQParam != nullptr ? dehumQParam->load (std::memory_order_relaxed) : 28.0f;
                dhs.adaptiveTracking = dehumAdaptiveParam == nullptr || dehumAdaptiveParam->load (std::memory_order_relaxed) >= 0.5f;
                dhs.deltaListen = dhDelta;
                dehumProcessor.processBlock (
                    block.getChannelPointer (0),
                    channels > 1 ? block.getChannelPointer (1) : nullptr,
                    samples, dhs);
                if (needBlend)
                {
                    const float dryGain = 1.0f - clMix01;
                    for (int c = 0; c < frameWidth; ++c)
                    {
                        const auto* dry = dehumDryScratch.getReadPointer (c);
                        auto* data = block.getChannelPointer (static_cast<std::size_t> (c));
                        for (int i = 0; i < samples; ++i)
                            data[i] = dry[i] * dryGain + data[i] * clMix01;
                    }
                }
                dehumTrackedHzPublished.store (dehumProcessor.getTrackedFreqHz(), std::memory_order_relaxed);
            }
            else
            {
                if (dehumWasActive)
                {
                    dehumProcessor.reset();
                    dehumWasActive = false;
                }
                dehumTrackedHzPublished.store (dhBaseHz, std::memory_order_relaxed);
            }

            if (dnActive)
            {
                anyStageRan = true;
                spectralDenoiseWasActive = true;
                j37dsp::AdaptiveSpectralDenoise::Settings dns {};
                dns.reductionDb = dnReductionDb;
                dns.sensitivity = denoiseSensitivityParam != nullptr ? denoiseSensitivityParam->load (std::memory_order_relaxed) : 1.0f;
                dns.smoothing01 = juce::jlimit (0.0f, 0.98f,
                                                (denoiseSmoothParam != nullptr ? denoiseSmoothParam->load (std::memory_order_relaxed) : 85.0f) * 0.01f);
                dns.learnNoiseProfile = dnLearn;
                dns.adaptiveFloor = denoiseAdaptiveParam == nullptr || denoiseAdaptiveParam->load (std::memory_order_relaxed) >= 0.5f;
                dns.mix01 = clMix01;
                dns.deltaListen = dnDelta;
                spectralDenoiseProcessor.processBlock (
                    block.getChannelPointer (0),
                    channels > 1 ? block.getChannelPointer (1) : nullptr,
                    samples, dns);
            }
            else if (spectralDenoiseWasActive)
            {
                spectralDenoiseProcessor.flushAudioBuffers();
                spectralDenoiseWasActive = false;
            }
        });
        denoiseProfileLearnedPublished.store (spectralDenoiseProcessor.hasLearnedProfile(), std::memory_order_relaxed);
    }

    // STFT Spectral Blur & Infinite Freeze (SPECTRAL BLUR module, session rate, 2048-sample PDC only when active).
    {
        const bool spMuted = (mutedCore & (std::uint64_t { 1 } << static_cast<unsigned> (mibox::ModuleKind::fxSpectral))) != 0u;
        const float spBlur01 = spMuted ? 0.0f
                                       : juce::jlimit (0.0f, 1.0f, fxSpectralParam != nullptr ? fxSpectralParam->load (std::memory_order_relaxed) : 0.0f);
        const bool spFreeze = ! spMuted && spectralFreezeParam != nullptr
                              && spectralFreezeParam->load (std::memory_order_relaxed) >= 0.5f;
        constexpr std::size_t kFxSpectralIdx = static_cast<std::size_t> (
            static_cast<int> (mibox::ModuleKind::fxSpectral) - static_cast<int> (mibox::ModuleKind::fxChorus));
        const auto* spMixPtr = coreFxMixParams[kFxSpectralIdx];
        const float spMixPct = spMuted ? 0.0f
                                       : (spMixPtr != nullptr ? spMixPtr->load (std::memory_order_relaxed) : 100.0f);
        const float spMix01 = juce::jlimit (0.0f, 1.0f, spMixPct * 0.01f);
        const bool spActive = (spBlur01 > 1.0e-4f || spFreeze) && spMix01 > 1.0e-4f;
        const int newSpLat = spActive ? static_cast<int> (j37dsp::SpectralBlur::fftSize) : 0;
        if (publishedSpectralLatencySamples.load (std::memory_order_relaxed) != newSpLat)
        {
            publishedSpectralLatencySamples.store (newSpLat, std::memory_order_release);
            publishReportedLatency();
        }
        if (spActive)
        {
            anyStageRan = true;
            spectralBlurWasActive = true;
            j37dsp::SpectralBlur::Settings sbs {};
            sbs.blur01 = spBlur01;
            sbs.tilt = juce::jlimit (-1.0f, 1.0f,
                                     (spectralTiltParam != nullptr ? spectralTiltParam->load (std::memory_order_relaxed) : 0.0f) * 0.01f);
            sbs.lowCutHz = spectralLowCutParam != nullptr ? spectralLowCutParam->load (std::memory_order_relaxed) : 80.0f;
            sbs.highCutHz = spectralHighCutParam != nullptr ? spectralHighCutParam->load (std::memory_order_relaxed) : 16000.0f;
            sbs.width01 = juce::jlimit (0.0f, 1.0f,
                                        spectralWidthParam != nullptr ? spectralWidthParam->load (std::memory_order_relaxed) : 0.75f);
            sbs.freeze = spFreeze;
            sbs.mix01 = spMix01;
            runWithSessionAutoGain (mibox::ModuleKind::fxSpectral, coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::fxSpectral)], coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::fxSpectral)],
                                    spectralAgOn, [&]() noexcept
            {
                spectralBlurProcessor.processBlock (
                    block.getChannelPointer (0),
                    channels > 1 ? block.getChannelPointer (1) : nullptr,
                    samples, sbs);
            });
            const auto bands = spectralBlurProcessor.getVisualBandsDb();
            for (std::size_t b = 0; b < bands.size(); ++b)
                spectralCloudBandsDb[b].store (bands[b], std::memory_order_relaxed);
        }
        else
        {
            if (spectralBlurWasActive)
            {
                spectralBlurProcessor.reset();
                spectralBlurWasActive = false;
                for (auto& v : spectralCloudBandsDb)
                    v.store (-90.0f, std::memory_order_relaxed);
            }
            if (coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::fxSpectral)].isActive())
                runWithSessionAutoGain (mibox::ModuleKind::fxSpectral, coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::fxSpectral)], coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::fxSpectral)],
                                        false, [&]() noexcept {});
        }
    }

    // Band-limited harmonic exciter (EXCITER module, session rate, 0 latency when idle).
    {
        const bool excMuted = (mutedCore & (std::uint64_t { 1 } << static_cast<unsigned> (mibox::ModuleKind::exciter))) != 0u;
        const float excDrive01 = excMuted ? 0.0f
                                          : juce::jlimit (0.0f, 1.0f, exciterDriveParam != nullptr ? exciterDriveParam->load (std::memory_order_relaxed) : 0.0f);
        const float excMixPct = excMuted ? 0.0f
                                         : (coreExciterMixParam != nullptr ? coreExciterMixParam->load (std::memory_order_relaxed) : 100.0f);
        const float excMix01 = juce::jlimit (0.0f, 1.0f, excMixPct * 0.01f);
        const int osIdx = juce::jlimit (0, 2, exciterOsParam != nullptr ? static_cast<int> (std::lround (exciterOsParam->load (std::memory_order_relaxed))) : 1);
        const int osFactor = (osIdx == 2) ? 4 : ((osIdx == 1) ? 2 : 1);
        exciterProcessor.setOversampleFactor (osFactor);
        const bool excActive = excDrive01 > 1.0e-4f && excMix01 > 1.0e-4f;
        const int newExcLat = excActive ? exciterProcessor.getLatencySamples() : 0;
        if (publishedExciterLatencySamples.load (std::memory_order_relaxed) != newExcLat)
        {
            publishedExciterLatencySamples.store (newExcLat, std::memory_order_release);
            publishReportedLatency();
        }
        if (excActive)
        {
            anyStageRan = true;
            exciterWasActive = true;
            j37dsp::ExciterProcessor::Settings exs {};
            exs.freqHz = exciterFreqParam != nullptr ? exciterFreqParam->load (std::memory_order_relaxed) : 3500.0f;
            exs.drive01 = excDrive01;
            exs.harmonics01 = exciterHarmonicsParam != nullptr ? exciterHarmonicsParam->load (std::memory_order_relaxed) : 0.50f;
            exs.mix01 = excMix01;
            exs.outputTrimDb = exciterTrimParam != nullptr ? exciterTrimParam->load (std::memory_order_relaxed) : 0.0f;
            exs.creativeIntensity01 = 1.0f;
            runWithSessionAutoGain (mibox::ModuleKind::exciter, coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::exciter)], coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::exciter)],
                                    exciterAgOn, [&]() noexcept
            {
                exciterProcessor.processBlock (
                    block.getChannelPointer (0),
                    channels > 1 ? block.getChannelPointer (1) : nullptr,
                    samples, exs);
            });
        }
        else
        {
            if (exciterWasActive)
            {
                exciterProcessor.reset();
                exciterWasActive = false;
            }
            if (coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::exciter)].isActive())
                runWithSessionAutoGain (mibox::ModuleKind::exciter, coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::exciter)], coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::exciter)],
                                        false, [&]() noexcept {});
        }
    }

    // 8-band external/self-sidechain spectral unmasker (UNMASK module, session rate, 0 latency).
    {
        const bool umMuted = (mutedCore & (std::uint64_t { 1 } << static_cast<unsigned> (mibox::ModuleKind::unmask))) != 0u;
        const float umAmount01 = umMuted ? 0.0f
                                         : juce::jlimit (0.0f, 1.0f, unmaskAmountParam != nullptr ? unmaskAmountParam->load (std::memory_order_relaxed) : 0.0f);
        const bool umDelta = ! umMuted && unmaskDeltaParam != nullptr
                             && unmaskDeltaParam->load (std::memory_order_relaxed) >= 0.5f;
        const bool umSelf = unmaskScSourceParam != nullptr
                            && unmaskScSourceParam->load (std::memory_order_relaxed) >= 0.5f;
        const float umMixPct = umMuted ? 0.0f
                                       : (coreUnmaskMixParam != nullptr ? coreUnmaskMixParam->load (std::memory_order_relaxed) : 100.0f);
        const float umMix01 = juce::jlimit (0.0f, 1.0f, umMixPct * 0.01f);

        const float* scL = nullptr;
        const float* scR = nullptr;
        if (umSelf)
        {
            scL = block.getChannelPointer (0);
            scR = channels > 1 ? block.getChannelPointer (1) : nullptr;
        }
        else if (activeSidechainBuffer != nullptr && activeSidechainBuffer->getNumChannels() > 0
                 && activeSidechainBuffer->getNumSamples() >= samples)
        {
            scL = activeSidechainBuffer->getReadPointer (0);
            scR = activeSidechainBuffer->getNumChannels() > 1
                      ? activeSidechainBuffer->getReadPointer (1)
                      : nullptr;
        }

        const bool umActive = ! umMuted && scL != nullptr && (umAmount01 > 1.0e-4f || umDelta) && umMix01 > 1.0e-4f;
        if (umActive)
        {
            anyStageRan = true;
            unmaskWasActive = true;
            j37dsp::UnmaskProcessor::Settings ums {};
            ums.amount01 = umAmount01;
            ums.maxCutDb = unmaskMaxCutParam != nullptr ? unmaskMaxCutParam->load (std::memory_order_relaxed) : 12.0f;
            ums.sensitivityDb = unmaskSensitivityParam != nullptr ? unmaskSensitivityParam->load (std::memory_order_relaxed) : -24.0f;
            ums.attackMs = unmaskAttackParam != nullptr ? unmaskAttackParam->load (std::memory_order_relaxed) : 5.0f;
            ums.releaseMs = unmaskReleaseParam != nullptr ? unmaskReleaseParam->load (std::memory_order_relaxed) : 120.0f;
            ums.lowFreqHz = unmaskLowFreqParam != nullptr ? unmaskLowFreqParam->load (std::memory_order_relaxed) : 80.0f;
            ums.highFreqHz = unmaskHighFreqParam != nullptr ? unmaskHighFreqParam->load (std::memory_order_relaxed) : 12000.0f;
            ums.mix01 = umMix01;
            ums.deltaListen = umDelta;
            runWithSessionAutoGain (mibox::ModuleKind::unmask, coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::unmask)], coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::unmask)],
                                    unmaskAgOn, [&]() noexcept
            {
                unmaskProcessor.processBlock (
                    block.getChannelPointer (0),
                    channels > 1 ? block.getChannelPointer (1) : nullptr,
                    samples, scL, scR, ums);
            });
            for (std::size_t b = 0; b < j37dsp::UnmaskProcessor::numBands; ++b)
                unmaskBandCutsPublished[b].store (unmaskProcessor.getBandCutDb (b), std::memory_order_relaxed);
            unmaskSidechainActivePublished.store (true, std::memory_order_relaxed);
        }
        else
        {
            if (unmaskWasActive)
            {
                unmaskProcessor.reset();
                unmaskWasActive = false;
            }
            if (coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::unmask)].isActive())
                runWithSessionAutoGain (mibox::ModuleKind::unmask, coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::unmask)], coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::unmask)],
                                        false, [&]() noexcept {});
            for (auto& g : unmaskBandCutsPublished)
                g.store (0.0f, std::memory_order_relaxed);
            unmaskSidechainActivePublished.store (false, std::memory_order_relaxed);
        }
    }

    // Vocal Doubler + 4-Voice Harmony + Stereo Dimension (VOICES module, session rate, 0 latency).
    {
        const bool vvMuted = (mutedCore & (std::uint64_t { 1 } << static_cast<unsigned> (mibox::ModuleKind::vocalVoices))) != 0u;
        const float dblMix01 = vvMuted ? 0.0f
                                       : juce::jlimit (0.0f, 1.0f, voicesDoublerMixParam != nullptr ? voicesDoublerMixParam->load (std::memory_order_relaxed) : 0.0f);
        const float harmMix01 = vvMuted ? 0.0f
                                        : juce::jlimit (0.0f, 1.0f, voicesHarmMixParam != nullptr ? voicesHarmMixParam->load (std::memory_order_relaxed) : 0.0f);
        const float dimAmt01 = vvMuted ? 0.0f
                                       : juce::jlimit (0.0f, 1.0f, voicesDimAmountParam != nullptr ? voicesDimAmountParam->load (std::memory_order_relaxed) : 0.0f);
        const float vvMixPct = vvMuted ? 0.0f
                                       : (coreVocalVoicesMixParam != nullptr ? coreVocalVoicesMixParam->load (std::memory_order_relaxed) : 100.0f);
        const float vvMix01 = juce::jlimit (0.0f, 1.0f, vvMixPct * 0.01f);
        const bool vvActive = ! vvMuted && vvMix01 > 1.0e-4f
                              && (dblMix01 > 1.0e-4f || harmMix01 > 1.0e-4f || dimAmt01 > 1.0e-4f);
        if (vvActive)
        {
            anyStageRan = true;
            vocalVoicesWasActive = true;
            const int frameWidth = juce::jmin (2, channels);
            const bool needBlend = vvMix01 < 0.999999f && dehumDryScratch.getNumSamples() >= samples;
            if (needBlend)
                for (int c = 0; c < frameWidth; ++c)
                    dehumDryScratch.copyFrom (c, 0, block.getChannelPointer (static_cast<std::size_t> (c)), samples);

            const int harmModeIdx = juce::jlimit (0, 2, voicesHarmModeParam != nullptr ? static_cast<int> (std::lround (voicesHarmModeParam->load (std::memory_order_relaxed))) : 0);
            if (harmModeIdx == 2 && midiMessages != nullptr)
            {
                for (const auto metadata : *midiMessages)
                {
                    const auto msg = metadata.getMessage();
                    if (msg.isNoteOn())
                        vocalHarmony.noteOn (msg.getNoteNumber(), msg.getFloatVelocity());
                    else if (msg.isNoteOff())
                        vocalHarmony.noteOff (msg.getNoteNumber());
                }
            }

            j37dsp::VocalDoubler::Settings ds {};
            const float detuneCt = voicesDoublerDetuneParam != nullptr ? voicesDoublerDetuneParam->load (std::memory_order_relaxed) : 11.0f;
            const float delayMs = voicesDoublerDelayParam != nullptr ? voicesDoublerDelayParam->load (std::memory_order_relaxed) : 15.0f;
            const bool fourVoices = voicesDoublerVoicesParam != nullptr && voicesDoublerVoicesParam->load (std::memory_order_relaxed) >= 0.5f;
            ds.voices[0] = { -detuneCt, juce::jmax (0.0f, delayMs - 3.0f), -0.80f, 0.55f, true };
            ds.voices[1] = {  detuneCt, juce::jlimit (0.0f, 40.0f, delayMs + 4.0f), 0.80f, 0.55f, true };
            ds.voices[2] = { -detuneCt * 1.6f, juce::jlimit (0.0f, 40.0f, delayMs + 10.0f), -0.45f, 0.35f, fourVoices };
            ds.voices[3] = {  detuneCt * 1.6f, juce::jlimit (0.0f, 40.0f, delayMs + 16.0f),  0.45f, 0.35f, fourVoices };
            ds.mix01 = dblMix01;

            static constexpr j37dsp::VocalHarmony::ScaleMode kScaleMap[6] {
                j37dsp::VocalHarmony::ScaleMode::chromatic,
                j37dsp::VocalHarmony::ScaleMode::major,
                j37dsp::VocalHarmony::ScaleMode::naturalMinor,
                j37dsp::VocalHarmony::ScaleMode::dorian,
                j37dsp::VocalHarmony::ScaleMode::pentatonicMajor,
                j37dsp::VocalHarmony::ScaleMode::pentatonicMinor
            };
            j37dsp::VocalHarmony::Settings hs {};
            hs.mode = static_cast<j37dsp::VocalHarmony::Mode> (harmModeIdx);
            const int tmIdx = juce::jlimit (0, 5, tuningModeParam != nullptr ? static_cast<int> (std::lround (tuningModeParam->load (std::memory_order_relaxed))) : 0);
            hs.scale = kScaleMap[tmIdx];
            hs.tonicSemitone = juce::jlimit (0, 11, tuningTonicParam != nullptr ? static_cast<int> (std::lround (tuningTonicParam->load (std::memory_order_relaxed))) : 0);
            const float intervalSt = voicesHarmIntervalParam != nullptr ? voicesHarmIntervalParam->load (std::memory_order_relaxed) : 4.0f;
            const float spread01 = juce::jlimit (0.0f, 1.0f, voicesHarmSpreadParam != nullptr ? voicesHarmSpreadParam->load (std::memory_order_relaxed) : 0.65f);
            const int deg = juce::jlimit (-7, 7, static_cast<int> (std::lround (intervalSt * 0.5f)));
            hs.voices[0] = { deg, intervalSt, -spread01, 0.65f, true };
            hs.voices[1] = { -deg, -intervalSt, spread01, 0.50f, spread01 > 0.50f };
            hs.mix01 = harmMix01;

            j37dsp::VocalDimension::Settings dims {};
            dims.amount01 = dimAmt01;
            dims.airGainDb = voicesDimAirParam != nullptr ? voicesDimAirParam->load (std::memory_order_relaxed) : 2.0f;

            const float trackedHz = autoTuneDetectedHzPublished.load (std::memory_order_relaxed);
            const float detHz = trackedHz > 40.0f ? trackedHz : 220.0f;
            runWithSessionAutoGain (mibox::ModuleKind::vocalVoices, coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::vocalVoices)], coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::vocalVoices)],
                                    voicesAgOn, [&]() noexcept
            {
                float* lPtr = block.getChannelPointer (0);
                float* rPtr = frameWidth > 1 ? block.getChannelPointer (1) : nullptr;
                for (int i = 0; i < samples; ++i)
                {
                    float l = lPtr[i];
                    float r = rPtr != nullptr ? rPtr[i] : l;
                    if (dblMix01 > 1.0e-4f)
                        vocalDoubler.processFrame (l, r, frameWidth, ds);
                    if (harmMix01 > 1.0e-4f)
                        vocalHarmony.processFrame (l, r, frameWidth, hs, detHz);
                    if (dimAmt01 > 1.0e-4f && frameWidth >= 2)
                        vocalDimension.processFrame (l, r, frameWidth, dims);
                    lPtr[i] = l;
                    if (rPtr != nullptr)
                        rPtr[i] = r;
                }

                if (needBlend)
                {
                    const float dryGain = 1.0f - vvMix01;
                    for (int c = 0; c < frameWidth; ++c)
                    {
                        const auto* dry = dehumDryScratch.getReadPointer (c);
                        auto* data = block.getChannelPointer (static_cast<std::size_t> (c));
                        for (int i = 0; i < samples; ++i)
                            data[i] = dry[i] * dryGain + data[i] * vvMix01;
                    }
                }
            });
        }
        else
        {
            if (vocalVoicesWasActive)
            {
                vocalDoubler.reset();
                vocalHarmony.reset();
                vocalDimension.reset();
                vocalVoicesWasActive = false;
            }
            if (coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::vocalVoices)].isActive())
                runWithSessionAutoGain (mibox::ModuleKind::vocalVoices, coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::vocalVoices)], coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::vocalVoices)],
                                        false, [&]() noexcept {});
        }
    }

    // Master AutoEQ (session rate, linear-phase STFT, 2048-sample PDC only when active).
    {
        const bool aeMuted = (mutedCore & (std::uint64_t { 1 } << static_cast<unsigned> (mibox::ModuleKind::masterAutoEq))) != 0u;
        const float aeAmount01 = aeMuted ? 0.0f
                                         : juce::jlimit (0.0f, 1.0f, autoEqAmountParam != nullptr ? autoEqAmountParam->load (std::memory_order_relaxed) : 0.0f);
        const bool aeLearn = ! aeMuted && autoEqLearnParam != nullptr
                             && autoEqLearnParam->load (std::memory_order_relaxed) >= 0.5f;
        const float aeMixPct = aeMuted ? 0.0f
                                       : (coreMasterAutoEqMixParam != nullptr ? coreMasterAutoEqMixParam->load (std::memory_order_relaxed) : 100.0f);
        const float aeMix01 = juce::jlimit (0.0f, 1.0f, aeMixPct * 0.01f);
        const bool aeActive = (aeAmount01 > 1.0e-4f || aeLearn) && aeMix01 > 1.0e-4f;
        const int newAeLat = aeActive ? static_cast<int> (j37dsp::MasterAutoEq::fftSize) : 0;
        if (publishedAutoEqLatencySamples.load (std::memory_order_relaxed) != newAeLat)
        {
            publishedAutoEqLatencySamples.store (newAeLat, std::memory_order_release);
            publishReportedLatency();
        }
        if (aeActive)
        {
            anyStageRan = true;
            masterAutoEqWasActive = true;
            j37dsp::MasterAutoEq::Settings aes {};
            aes.amount01 = aeAmount01;
            aes.targetMode = autoEqTargetParam != nullptr
                                 ? juce::jlimit (0, static_cast<int> (j37dsp::MasterAutoEq::TargetMode::count) - 1,
                                                 static_cast<int> (std::lround (autoEqTargetParam->load (std::memory_order_relaxed))))
                                 : 1;
            aes.smooth01 = juce::jlimit (0.0f, 1.0f, autoEqSmoothParam != nullptr ? autoEqSmoothParam->load (std::memory_order_relaxed) : 0.45f);
            aes.maxRangeDb = juce::jlimit (1.0f, 12.0f, autoEqRangeParam != nullptr ? autoEqRangeParam->load (std::memory_order_relaxed) : 6.0f);
            aes.speed01 = juce::jlimit (0.0f, 1.0f, autoEqSpeedParam != nullptr ? autoEqSpeedParam->load (std::memory_order_relaxed) : 0.35f);
            aes.tiltDb = juce::jlimit (-6.0f, 6.0f, autoEqTiltParam != nullptr ? autoEqTiltParam->load (std::memory_order_relaxed) : 0.0f);
            aes.learnRef = aeLearn;
            aes.mix01 = aeMix01;

            const float* scL = nullptr;
            const float* scR = nullptr;
            if (activeSidechainBuffer != nullptr && activeSidechainBuffer->getNumChannels() > 0
                && activeSidechainBuffer->getNumSamples() >= samples)
            {
                scL = activeSidechainBuffer->getReadPointer (0);
                scR = activeSidechainBuffer->getNumChannels() > 1
                          ? activeSidechainBuffer->getReadPointer (1)
                          : nullptr;
            }
            runWithSessionAutoGain (mibox::ModuleKind::masterAutoEq, coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::masterAutoEq)], coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::masterAutoEq)],
                                    masterAutoEqAgOn, [&]() noexcept
            {
                masterAutoEqProcessor.processBlock (
                    block.getChannelPointer (0),
                    channels > 1 ? block.getChannelPointer (1) : nullptr,
                    samples, scL, scR, aes);
            });
        }
        else
        {
            if (masterAutoEqWasActive)
            {
                masterAutoEqProcessor.reset();
                masterAutoEqWasActive = false;
            }
            if (coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::masterAutoEq)].isActive())
                runWithSessionAutoGain (mibox::ModuleKind::masterAutoEq, coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::masterAutoEq)], coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::masterAutoEq)],
                                        false, [&]() noexcept {});
        }
    }


        if (anyStageRan)
            sanitizePostEffectsBlock (block, channels, samples);
    }

    // Lock-free DSP Assistant audio capture (strictly gated by atomic flag; zero overhead when off).
    if (assistantCapturing.load (std::memory_order_acquire) && ! assistantCaptureL.empty()
        && assistantCaptureL.size() == assistantCaptureR.size())
    {
        const std::size_t cap = assistantCaptureL.size();
        const float* srcL = block.getChannelPointer (0);
        const float* srcR = channels > 1 ? block.getChannelPointer (1) : srcL;
        for (int i = 0; i < samples && assistantCaptureWritePos < cap; ++i)
        {
            assistantCaptureL[assistantCaptureWritePos] = srcL[i];
            assistantCaptureR[assistantCaptureWritePos] = srcR[i];
            ++assistantCaptureWritePos;
        }
        assistantCaptureCount.store (static_cast<std::uint64_t> (assistantCaptureWritePos),
                                     std::memory_order_release);
        if (assistantCaptureWritePos >= cap)
            assistantCapturing.store (false, std::memory_order_release);
    }

    // Click-free loudness-matched Reference A/B monitoring (bit-exact bypass when off and fade tail finished).
    const bool listenRef = referenceListen.load (std::memory_order_acquire);
    if (listenRef && referenceAb.hasTrack())
        referenceFadeTailSamples = static_cast<int> (sessionRate * 0.015) + 64;

    if (listenRef || referenceFadeTailSamples > 0)
    {
        const int frameWidth = juce::jmin (2, channels);
        const bool matchOn = referenceLoudnessMatch.load (std::memory_order_relaxed);
        const float liveLufs = getOutputLufs();
        float* lPtr = block.getChannelPointer (0);
        float* rPtr = frameWidth > 1 ? block.getChannelPointer (1) : nullptr;
        for (int i = 0; i < samples; ++i)
        {
            float l = lPtr[i];
            float r = rPtr != nullptr ? rPtr[i] : l;
            referenceAb.processFrame (l, r, frameWidth, listenRef, matchOn, liveLufs, 0);
            lPtr[i] = l;
            if (rPtr != nullptr)
                rPtr[i] = r;
        }
        if (! listenRef)
            referenceFadeTailSamples = juce::jmax (0, referenceFadeTailSamples - samples);
    }

}

bool FirstAudioProcessor::processIrStage (juce::dsp::AudioBlock<float>& block,
                                         int channels, int samples, float irMix)
{
    auto& irStage = activeIrStage();
    if (irMix <= 1.0e-5f || ! irStage.hasIr.load (std::memory_order_acquire)
        || channels > postFxScratch.getNumChannels()
        || samples > postFxScratch.getNumSamples())
        return false;

    for (int c = 0; c < channels; ++c)
        postFxScratch.copyFrom (c, 0, block.getChannelPointer (static_cast<std::size_t> (c)),
                                samples);
    irStage.process (postFxScratch, channels, samples, true);
    return true;
}

bool FirstAudioProcessor::processReverbAndVinylStages (juce::dsp::AudioBlock<float>& block,
                                                       const BlockContext& context,
                                                       float irMix, bool irActive)
{
    const auto channels = context.channels;
    const auto samples = context.samples;
    const bool reverbActive = reverbMixPostSmoothed.getCurrentValue() > 1.0e-5f
                              || reverbMixPostSmoothed.getTargetValue() > 1.0e-5f;
    const bool vinylActive = vinylMixPostSmoothed.getCurrentValue() > 1.0e-5f
                             || vinylMixPostSmoothed.getTargetValue() > 1.0e-5f;
    if (! reverbActive && ! vinylActive && ! irActive)
        return false;

    DattorroRoom::Settings reverbSettings;
    reverbSettings.preDelayMs = reverbPreDelayParam != nullptr ? reverbPreDelayParam->load() : 20.0f;
    reverbSettings.damping = reverbDampParam != nullptr ? reverbDampParam->load() : 0.45f;
    reverbSettings.width = reverbWidthParam != nullptr ? reverbWidthParam->load() : 1.0f;
    reverbSettings.lowCutHz = reverbLowCutParam != nullptr ? reverbLowCutParam->load() : 120.0f;
    reverbSettings.duckAmount01 = juce::jlimit (
        0.0f, 1.0f, reverbDuckParam != nullptr ? reverbDuckParam->load (std::memory_order_relaxed) : 0.0f);
    reverbSettings.duckThresholdDb = reverbDuckThreshParam != nullptr
                                         ? reverbDuckThreshParam->load (std::memory_order_relaxed)
                                         : -24.0f;

    const auto frameWidth = juce::jmin (2, channels);
    float frame[2] {};

    const auto* noisePrint = noiseLoader.active();
    vinylL.noisePrint = noisePrint;
    vinylR.noisePrint = noisePrint;
    const double printStep = (noisePrint != nullptr && ! noisePrint->empty())
        ? (1.0 / static_cast<double> (juce::jmax (1.0f, oversamplingRateFactor)))
        : 1.0;
    vinylL.noisePrintStep = printStep;
    vinylR.noisePrintStep = printStep;

    const float ampCabScale = coreAmpCabMixSmoothed.getCurrentValue();
    const float noiseLevel = noiseLvlSmoothed.getCurrentValue() * noiseTrimSmoothed.getCurrentValue();

    const auto mutedCore = mutedCoreMask.load (std::memory_order_acquire);
    const bool ampCabAgOn = ((mutedCore & (std::uint64_t { 1 } << static_cast<unsigned> (mibox::ModuleKind::ampCab))) == 0u)
                            && isCoreAutoGainOn (mibox::ModuleKind::ampCab);
    const bool spaceAgOn = ((mutedCore & (std::uint64_t { 1 } << static_cast<unsigned> (mibox::ModuleKind::space))) == 0u)
                           && isCoreAutoGainOn (mibox::ModuleKind::space);
    const bool vinylAgOn = ((mutedCore & (std::uint64_t { 1 } << static_cast<unsigned> (mibox::ModuleKind::vinyl))) == 0u)
                           && isCoreAutoGainOn (mibox::ModuleKind::vinyl);
    const float ampCabLink = loadCoreStLink (mibox::ModuleKind::ampCab);
    const float spaceLink = loadCoreStLink (mibox::ModuleKind::space);
    const float vinylLink = loadCoreStLink (mibox::ModuleKind::vinyl);
    auto& spaceAg = coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::space)];
    auto& vinylAg = coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::vinyl)];
    auto& spaceSl = coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::space)];
    auto& vinylSl = coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::vinyl)];

    for (int i = 0; i < samples; ++i)
    {
        const float coreSpaceMixNow = coreSpaceMixSmoothed.getNextValue();
        const float coreVinylMixNow = coreVinylMixSmoothed.getNextValue();
        const float irMixNow = irActive ? (irMixPostSmoothed.getNextValue() * ampCabScale) : 0.0f;
        const float reverbMixNow = reverbMixPostSmoothed.getNextValue();
        const float reverbSizeNow = reverbSizePostSmoothed.getNextValue();
        const float vinylMixNow = vinylMixPostSmoothed.getNextValue();
        const float crackleNow = vinylCracklePostSmoothed.getNextValue();
        const float rumbleNow = vinylRumblePostSmoothed.getNextValue();
        juce::ignoreUnused (irMix);

        float preIr[2] {};
        for (int c = 0; c < frameWidth; ++c)
        {
            auto* data = block.getChannelPointer (static_cast<std::size_t> (c));
            auto value = data[i];
            preIr[c] = value;
            if (irActive)
                value += (postFxScratch.getSample (c, i) - value) * irMixNow;
            frame[c] = value;
        }
        if (irActive && frameWidth >= 2 && ampCabLink < 0.999f)
            ampCabIrStereoLink.processSample (preIr[0], preIr[1], frame[0], frame[1], frameWidth, ampCabLink);
        if ((irActive && ampCabAgOn) || ampCabIrAutoGain.isActive())
        {
            float dummyR = 0.0f;
            ampCabIrAutoGain.processSample (preIr[0], preIr[1], frame[0],
                                            frameWidth >= 2 ? frame[1] : dummyR,
                                            frameWidth, irActive && ampCabAgOn, ampCabLink);
        }

        const float preSpace[2] { frame[0], frame[1] };
        const bool spActive = reverbMixNow > 1.0e-5f;
        if (spActive)
        {
            reverbSettings.mix = reverbMixNow;
            reverbSettings.size = reverbSizeNow;
            activeReverb().processFrame (frame, frameWidth, reverbSettings);
            if (coreSpaceMixNow < 0.999999f)
                for (int c = 0; c < frameWidth; ++c)
                    frame[c] = preSpace[c] + (frame[c] - preSpace[c]) * coreSpaceMixNow;
        }
        if (spActive && coreSpaceMixNow > 1.0e-5f && frameWidth >= 2 && spaceLink < 0.999f)
            spaceSl.processSample (preSpace[0], preSpace[1], frame[0], frame[1], frameWidth, spaceLink);
        if ((spActive && spaceAgOn && coreSpaceMixNow > 1.0e-5f) || spaceAg.isActive())
        {
            float dummyR = 0.0f;
            spaceAg.processSample (preSpace[0], preSpace[1], frame[0],
                                   frameWidth >= 2 ? frame[1] : dummyR,
                                   frameWidth, spActive && spaceAgOn && coreSpaceMixNow > 1.0e-5f, spaceLink);
        }

        const float preVinyl[2] { frame[0], frame[1] };
        const bool vnActive = vinylMixNow > 1.0e-5f && coreVinylMixNow > 1.0e-5f;
        for (int c = 0; c < frameWidth; ++c)
        {
            auto value = frame[c];
            if (vinylMixNow > 1.0e-5f)
            {
                const float dryV = value;
                auto& stage = c == 0 ? vinylL : vinylR;
                value = stage.process (value, c, crackleNow * vinylMixNow * noiseLevel,
                                       rumbleNow * vinylMixNow * noiseLevel, vinylMixNow,
                                       vinylRumbleCoefficient, vinylWarmthCoefficient, vinylNoiseState,
                                       noiseLevel * vinylMixNow);
                if (coreVinylMixNow < 0.999999f)
                    value = dryV + (value - dryV) * coreVinylMixNow;
            }
            frame[c] = value;
        }
        if (vnActive && frameWidth >= 2 && vinylLink < 0.999f)
            vinylSl.processSample (preVinyl[0], preVinyl[1], frame[0], frame[1], frameWidth, vinylLink);
        if ((vnActive && vinylAgOn) || vinylAg.isActive())
        {
            float dummyR = 0.0f;
            vinylAg.processSample (preVinyl[0], preVinyl[1], frame[0],
                                   frameWidth >= 2 ? frame[1] : dummyR,
                                   frameWidth, vnActive && vinylAgOn, vinylLink);
        }
        for (int c = 0; c < frameWidth; ++c)
            block.getChannelPointer (static_cast<std::size_t> (c))[i] = frame[c];
    }
    if (reverbActive)
        reverbDuckGainPublished.store (activeReverb().getDuckGain(), std::memory_order_relaxed);
    else
        reverbDuckGainPublished.store (1.0f, std::memory_order_relaxed);
    return true;
}

void FirstAudioProcessor::sanitizePostEffectsBlock (juce::dsp::AudioBlock<float>& block,
                                                    int channels, int samples)
{
    const auto frameWidth = juce::jmin (2, channels);
    for (int c = 0; c < frameWidth; ++c)
    {
        auto* data = block.getChannelPointer (static_cast<std::size_t> (c));
        for (int i = 0; i < samples; ++i)
            if (! std::isfinite (data[i]))
                data[i] = 0.0f;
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
    const int activeCh = juce::jlimit (0, 2, channels);
    bool anyUsable = false;
    float bestConfidence = -1.0f;
    float bestDetected = 0.0f;
    float bestTargetHz = 0.0f;
    float bestCents = 0.0f;
    float highestRawConfidence = 0.0f;

    for (int channel = 0; channel < activeCh; ++channel)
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
        if (confidence > highestRawConfidence)
            highestRawConfidence = confidence;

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
            autoTunePeriodHintsFor[i] = autoTuneLastPeriodHint[i];
            continue;
        }

        const auto targetHz = autoTuneTargetFrequency (detected, tonic, mode);
        if (confidence > bestConfidence)
        {
            anyUsable = true;
            bestConfidence = confidence;
            bestDetected = detected;
            bestTargetHz = targetHz;
            bestCents = (detected > 20.0f && targetHz > 20.0f)
                            ? (1200.0f * std::log2 (detected / targetHz))
                            : 0.0f;
        }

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

    autoTuneConfidencePublished.store (highestRawConfidence, std::memory_order_relaxed);
    if (anyUsable)
    {
        autoTuneDetectedHzPublished.store (bestDetected, std::memory_order_relaxed);
        autoTuneTargetHzPublished.store (bestTargetHz, std::memory_order_relaxed);
        autoTuneCentsPublished.store (juce::jlimit (-50.0f, 50.0f, bestCents),
                                      std::memory_order_relaxed);
    }
    else
    {
        autoTuneDetectedHzPublished.store (0.0f, std::memory_order_relaxed);
        autoTuneTargetHzPublished.store (0.0f, std::memory_order_relaxed);
        autoTuneCentsPublished.store (0.0f, std::memory_order_relaxed);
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

    // GR telemetry: combine active insert compressors and LIMITER module.
    const float compAct = juce::jlimit (0.0f, 1.0f, -inputPeakReductionDb / 12.0f);
    const float totalAct = juce::jlimit (0.0f, 1.0f, -peakReductionDb / 12.0f);
    inputGainReductionDb.store (inputPeakReductionDb, std::memory_order_relaxed);
    outputGainReductionDb.store (peakReductionDb, std::memory_order_relaxed);
    inputCompressorActivity.store (compAct, std::memory_order_relaxed);
    outputCompressorActivity.store (totalAct, std::memory_order_relaxed);
    compressorActivity.store (totalAct, std::memory_order_relaxed);
    juce::ignoreUnused (inputEnvelopeActivity);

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
    const float compActFrame = juce::jlimit (0.0f, 1.0f, -inputPeakReductionDb / 12.0f);
    const float totalActFrame = juce::jlimit (0.0f, 1.0f, -peakReductionDb / 12.0f);
    frame.inputCompressorActivity = compActFrame;
    frame.outputCompressorActivity = totalActFrame;
    frame.compressorActivity = totalActFrame;
    juce::ignoreUnused (inputEnvelopeActivity);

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
    frame.autoTuneDetectedHz = autoTuneDetectedHzPublished.load (std::memory_order_relaxed);
    frame.autoTuneTargetHz = autoTuneTargetHzPublished.load (std::memory_order_relaxed);
    frame.autoTuneCentsOffset = autoTuneCentsPublished.load (std::memory_order_relaxed);
    frame.autoTuneConfidence = autoTuneConfidencePublished.load (std::memory_order_relaxed);
    frame.autoTuneEngaged = autoTuneEngagedPublished.load (std::memory_order_relaxed);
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

//==============================================================================
//  Two pieces of processTapeEngine()'s block setup, taken out as their own
//  functions so the engine reads as a sequence of stages: the host tempo
//  read (one virtual call into the host, before anything derived from it)
//  and the tone coefficients' refresh (rebuilt only when TONE, the
//  character or the rate actually moved). Each keeps its original prose
//  and its original order of reads.
//==============================================================================

bool FirstAudioProcessor::readHostTempo (bool& hostRolling) noexcept
{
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

    hostRollingPublished.store (hostRolling, std::memory_order_relaxed);
    return hostRolling;
}

void FirstAudioProcessor::refreshToneCoefficientsIfNeeded (const j37params::Values& snapshot,
                                                           float engineSampleRate) noexcept
{
    if (std::abs (snapshot.tone - previousTone) > 1.0e-5f
        || std::abs (snapshot.character - previousCharacter) > 1.0e-5f
        || std::abs (engineSampleRate - previousToneSampleRate) > 0.5f)
        updateToneCoefficients (snapshot.tone, engineSampleRate);
}

//==============================================================================
//  Two more stages of the engine's block setup, taken out the same way:
//  publishing the corrector's latency when it changed, and flushing the
//  transport request the rig settled on. Same order, same prose.
//==============================================================================

void FirstAudioProcessor::publishCorrectorLatencyIfChanged (float autoTuneStrength) noexcept
{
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
    const auto autotuneMuted = (mutedCoreMask.load (std::memory_order_acquire)
                                & (std::uint64_t { 1 } << static_cast<unsigned> (mibox::ModuleKind::autotune))) != 0u;
    const auto correctorLatencyEngine = (! autotuneMuted && autoTuneStrength > 1.0e-5f)
                                            ? activeCorrector().latencyFrames()
                                                  + activeAutoTuneInputDelay().frames()
                                            : 0;
    const auto correctorLatency = static_cast<int> (
        std::lround (static_cast<double> (correctorLatencyEngine)
                     / static_cast<double> (juce::jmax (1.0f, oversamplingRateFactor))));

    if (correctorLatency != publishedCorrectorLatencySamples.load (std::memory_order_relaxed))
    {
        publishedCorrectorLatencySamples.store (correctorLatency, std::memory_order_release);
        publishReportedLatency();
    }
}

void FirstAudioProcessor::flushTransportStateRequest() noexcept
{
    if (const auto requestedTransportState = transport.takeRequestedState();
        requestedTransportState >= 0)
    {
        transportHostSyncState.store (requestedTransportState, std::memory_order_relaxed);
        transportHostSyncRequested.store (true, std::memory_order_release);
    }
}

bool FirstAudioProcessor::prepareTapeBlock (juce::dsp::AudioBlock<float>& block,
                                            EngineBlockContext& state, int& numSamples,
                                            BlockContext& blockContext)
{
    numSamples = static_cast<int> (block.getNumSamples());
    state.engineSampleRate = juce::jmax (1.0f, sampleRate * oversamplingRateFactor);

    // Host automation and editor gestures both update this cached raw parameter;
    // sample it once at the block boundary for the transport engine.
    j37switches::storeSpindownHeld (spindownParam, spindownHeld);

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

    blockContext = { numSamples, activeInputChannels, state.engineSampleRate };
    if (processBypassedBlock (block, blockContext))
        return false;

    bypassActive.store (false, std::memory_order_relaxed);
    mixOscillatorIntoInput (block, state.engineSampleRate, activeInputChannels);
    return true;
}

j37params::Values FirstAudioProcessor::readTapeBlockParameters() const
{
    return j37params::read ({
        .tapeType = tapeTypeParam,                 .speed = speedParam,
        .drive = driveParam,                        .bias = biasParam,
        .tone = toneParam,                          .character = characterParam,
        .wow = wowParam,                            .flutter = flutterParam,
        .mix = mixParam,                            .outputDb = outputDbParam,
        .inputDb = inputDbParam,                    .width = widthParam,
        .autoTuneAmount = autoTuneAmountParam,      .antiPhaseGuard = antiPhaseGuardParam,
        .tracks = tracksParam,                      .polarity = polarityParam,
        .bypass = bypassParam,                      .delta = deltaParam,
        .delayTime = delayTimeParam,                .delayFeedback = delayFeedbackParam,
        .delayPingPong = delayPingPongParam,        .delayTone = delayToneParam,
        .delayLowCut = delayLowCutParam,            .delayDamp = delayDampParam,
        .delaySync = delaySyncParam,                .stOffset = stOffsetParam,
        .transportState = transportParam,           .cabinet = cabinetParam,
        .vinylSpeed = vinylSpeedParam,              .vinylGeneration = vinylGenerationParam,
        .vinylTurntable = vinylTurntableParam,      .vinylCartridge = vinylCartridgeParam,
        .vinylDust = vinylDustParam,                .vinylScratch = vinylScratchParam,
        .vinylWarp = vinylWarpParam,                .vinylElectrical = vinylElectricalParam,
        .vinylClicks = vinylClicksParam,            .diPad = diPadParam,
        .subFundamental = subFundamentalParam });
}

void FirstAudioProcessor::processTapeSamples (juce::dsp::AudioBlock<float>& block,
                                             EngineBlockContext& state, int numSamples,
                                             const BlockContext& blockContext)
{
    const auto mutedCore = mutedCoreMask.load (std::memory_order_acquire);
    auto loadCoreMix = [mutedCore] (const std::atomic<float>* p, mibox::ModuleKind kind) noexcept -> float
    {
        if ((mutedCore & (std::uint64_t { 1 } << static_cast<unsigned> (kind))) != 0u)
            return 0.0f;
        return p != nullptr ? juce::jlimit (0.0f, 1.0f, p->load (std::memory_order_relaxed) * 0.01f)
                            : 1.0f;
    };
    corePreampMixSmoothed.setTargetValue (loadCoreMix (corePreampMixParam, mibox::ModuleKind::preamp));
    coreDiBoxMixSmoothed.setTargetValue (loadCoreMix (coreDiBoxMixParam, mibox::ModuleKind::diBox));
    for (std::size_t i = 0; i < mibox::saturationFlavorCount; ++i)
    {
        const auto kind = static_cast<mibox::ModuleKind> (
            static_cast<int> (mibox::ModuleKind::satValve) + static_cast<int> (i));
        coreSatMixSmoothers[i].setTargetValue (loadCoreMix (coreSatMixParams[i], kind));
    }
    coreAmpCabMixSmoothed.setTargetValue (loadCoreMix (coreAmpCabMixParam, mibox::ModuleKind::ampCab));
    coreTapeMixSmoothed.setTargetValue (loadCoreMix (coreTapeMixParam, mibox::ModuleKind::tape));
    coreDelayMixSmoothed.setTargetValue (loadCoreMix (coreDelayMixParam, mibox::ModuleKind::delay));
    coreDynamicsMixSmoothed.setTargetValue (loadCoreMix (coreDynamicsMixParam, mibox::ModuleKind::dynamics));
    for (std::size_t i = 0; i < mibox::fxModuleCount; ++i)
    {
        const auto kind = static_cast<mibox::ModuleKind> (
            static_cast<int> (mibox::ModuleKind::fxChorus) + static_cast<int> (i));
        coreFxMixSmoothers[i].setTargetValue (loadCoreMix (coreFxMixParams[i], kind));
    }
    coreAutotuneMixSmoothed.setTargetValue (loadCoreMix (coreAutotuneMixParam, mibox::ModuleKind::autotune));
    coreSpaceMixSmoothed.setTargetValue (loadCoreMix (coreSpaceMixParam, mibox::ModuleKind::space));
    coreVinylMixSmoothed.setTargetValue (loadCoreMix (coreVinylMixParam, mibox::ModuleKind::vinyl));
    coreRiderMixSmoothed.setTargetValue (loadCoreMix (coreRiderMixParam, mibox::ModuleKind::rider));
    coreCleanupMixSmoothed.setTargetValue (loadCoreMix (coreCleanupMixParam, mibox::ModuleKind::cleanup));
    coreLimiterMixSmoothed.setTargetValue (loadCoreMix (coreLimiterMixParam, mibox::ModuleKind::limiter));
    coreClipperMixSmoothed.setTargetValue (loadCoreMix (coreClipperMixParam, mibox::ModuleKind::clipper));
    coreSubfundMixSmoothed.setTargetValue (loadCoreMix (coreSubfundMixParam, mibox::ModuleKind::subfund));
    coreGateMixSmoothed.setTargetValue (loadCoreMix (coreGateMixParam, mibox::ModuleKind::gate));
    coreUtilityMixSmoothed.setTargetValue (loadCoreMix (coreUtilityMixParam, mibox::ModuleKind::utility));
    coreStereoControlMixSmoothed.setTargetValue (loadCoreMix (coreStereoControlMixParam, mibox::ModuleKind::stereoControl));

    // Sync modular insert parameters ONCE per block (never per sample in MID zone).
    insertRackEngine.syncFromParameters();
    const int insLat = insertRackEngine.activeLatencySamples();
    if (insLat != lastInsertLatencySamples)
    {
        lastInsertLatencySamples = insLat;
        publishReportedLatency();
    }

    // Capture pre-machine dry input before PRE inserts for full-chain BYPASS/DELTA.
    if (bypassDryScratch.getNumSamples() >= numSamples && state.activeChannels > 0)
    {
        const int dryCh = juce::jmin (2, state.activeChannels);
        for (int c = 0; c < dryCh; ++c)
            bypassDryScratch.copyFrom (c, 0, block.getChannelPointer (static_cast<std::size_t> (c)),
                                       numSamples);
    }

    // Unified planar ChainGraph execution (PRE inserts -> core engine -> POST stages/inserts).
    if (state.activeChannels > 0 && numSamples > 0)
    {
        const int viewCh = juce::jmin (2, state.activeChannels);
        float* ptrs[2] {
            block.getChannelPointer (0),
            viewCh > 1 ? block.getChannelPointer (1) : block.getChannelPointer (0)
        };
        const double tempoBpm = hostTempoBpm.load (std::memory_order_relaxed);
        modulationEngine.processBlock (ptrs[0], viewCh > 1 ? ptrs[1] : nullptr,
                                       numSamples, blockContext.sampleRate, tempoBpm);
        mibox::ModulationFrame liveModFrame;
        liveModFrame.macros = modulationEngine.macros();
        liveModFrame.offsets = std::span<const float> (modulationEngine.offsets().data(),
                                                       modulationEngine.offsets().size());
        liveModFrame.creativeIntensity = modulationEngine.getCreativeIntensity();

        activeMasterRunState = { this, &block, &state, &blockContext, numSamples };
        juce::AudioBuffer<float> masterView (ptrs, viewCh, numSamples);
        mibox::ProcessContext masterCtx { masterView, state.midiMessages, &liveModFrame,
                                          blockContext.sampleRate, tempoBpm,
                                          hostRollingPublished.load (std::memory_order_relaxed),
                                          activeSidechainBuffer,
                                          activeSidechainBuffer != nullptr, 0 };
        masterChainGraph.process (masterCtx);
        activeMasterRunState = {};
    }
    else
    {
        for (int sample = 0; sample < numSamples; ++sample)
            processOneSample (state, sample);
        processPostMachineStages (block, blockContext, state.midiMessages);
    }
}

void FirstAudioProcessor::finishTapeEngineBlock (EngineBlockContext& state,
                                                 const BlockContext& blockContext,
                                                 int numSamples)
{
    const auto measuredSamples = static_cast<double> (numSamples)
                               * static_cast<double> (juce::jmax (1, state.activeChannels));
    const float inputRms = measuredSamples > 0.0
        ? static_cast<float> (std::sqrt (state.meters.inputSquares / measuredSamples)) : 0.0f;
    const float outputRms = measuredSamples > 0.0
        ? static_cast<float> (std::sqrt (state.meters.outputSquares / measuredSamples)) : 0.0f;

    const float driveInto = juce::jlimit (0.0f, 1.0f, inputRms * inputGainSmoothed.getCurrentValue()
                                                          * (0.5f + state.machine.driveCurve));
    const auto& activeRider = activeRiderProcessor();
    riderMeasuredDbPublished.store (activeRider.getLastMeasuredDb(), std::memory_order_relaxed);
    riderGainDbPublished.store (activeRider.getLastAppliedGainDb(), std::memory_order_relaxed);
    auto& activeLim = activeLimiterProcessor();
    activeLim.finishBlockMeters();
    limiterModuleGrDbPublished.store (activeLim.getLastGainReductionDb(), std::memory_order_relaxed);
    limiterModuleOutDbPublished.store (activeLim.getLastOutputPeakDb(), std::memory_order_relaxed);
    auto& activeClip = activeClipperProcessor();
    activeClip.finishBlockMeters();
    clipperModuleClipDbPublished.store (activeClip.getLastClipDb(), std::memory_order_relaxed);
    clipperModuleInDbPublished.store (activeClip.getLastInputPeakDb(), std::memory_order_relaxed);
    auto& activeGate = activeGateProcessor();
    activeGate.finishBlockMeters();
    gateModuleGrDbPublished.store (activeGate.getLastGainReductionDb(), std::memory_order_relaxed);
    gateModuleInDbPublished.store (activeGate.getLastInputPeakDb(), std::memory_order_relaxed);
    gateModuleStatePublished.store (static_cast<int> (activeGate.getLastGateState()), std::memory_order_relaxed);
    const bool stereoCtrlActive = ((mutedCoreMask.load (std::memory_order_acquire)
                                    & (std::uint64_t { 1 } << static_cast<unsigned> (mibox::ModuleKind::stereoControl))) == 0u)
                                  && coreStereoControlMixSmoothed.getCurrentValue() > 1.0e-5f;
    stereoCtrlCorrelationPublished.store (
        stereoCtrlActive ? activeStereoControlProcessor().getCorrelation() : 1.0f,
        std::memory_order_relaxed);

    const float compGr = juce::jlimit (
        -24.0f, 0.0f,
        std::min (0.0f, insertRackEngine.getCompGainReductionDb (1))
        + std::min (0.0f, insertRackEngine.getCompGainReductionDb (2)));
    const float limGr = std::min (0.0f, limiterModuleGrDbPublished.load (std::memory_order_relaxed));
    const float totalGr = juce::jlimit (-24.0f, 0.0f, compGr + limGr);
    const float compAct = juce::jlimit (0.0f, 1.0f, -compGr / 12.0f);

    publishBlockTelemetry (blockContext, state.meters.inputPeak, inputRms, state.meters.outputPeak, outputRms,
                           compGr, totalGr, compAct, state.meters.driftAccumulator,
                           state.meters.clippingThisBlock, state.meters.inputClippingThisBlock,
                           state.meters.currentLufs, state.meters.currentInputLufs, driveInto);

#if ! defined (J37_DSP_HARNESS) && defined (J37_ENABLE_HOTPATH_PROBE)
    hotPathThisBlockActive.store (hotPathThisSampleActive.load());
    if (hotPathThisSampleActive.load())
        ++hotPathActiveSampleCount;
#endif
}

void FirstAudioProcessor::processTapeEngine (juce::dsp::AudioBlock<float> block,
                                             juce::MidiBuffer& midiMessages)
{
    // The block state lives for exactly this host block; setup fills it before the
    // sample machine runs, and the telemetry tail reads its accumulated results.
    EngineBlockContext state;
    state.midiMessages = &midiMessages;

    int numSamples = 0;
    BlockContext blockContext;
    if (! prepareTapeBlock (block, state, numSamples, blockContext))
        return;

    // Bit-exact empty-chain passthrough: when every core module is removed/muted,
    // no inserts are active, and master gain/polarity/osc/delta are neutral,
    // pass audio untouched (0.0 sample diff) while updating meters.
    {
        constexpr std::uint64_t allCoreMask = (std::uint64_t { 1 } << mibox::coreKindCount) - 1u;
        const bool allCoreMuted = (mutedCoreMask.load (std::memory_order_acquire) & allCoreMask) == allCoreMask;
        const bool noInserts = ! insertRackEngine.hasActivePre()
                               && ! insertRackEngine.hasActiveMid()
                               && ! insertRackEngine.hasActivePost();
        const bool neutralMaster = (inputDbParam == nullptr || std::abs (inputDbParam->load (std::memory_order_relaxed)) < 1.0e-5f)
                                   && (outputDbParam == nullptr || std::abs (outputDbParam->load (std::memory_order_relaxed)) < 1.0e-5f)
                                   && (polarityParam == nullptr || polarityParam->load (std::memory_order_relaxed) < 0.5f)
                                   && (deltaParam == nullptr || deltaParam->load (std::memory_order_relaxed) < 0.5f)
                                   && (oscOnParam == nullptr || oscOnParam->load (std::memory_order_relaxed) < 0.5f)
                                   && ! inputGainSmoothed.isSmoothing()
                                   && ! outputGainSmoothed.isSmoothing()
                                   && ! bypassSmoothed.isSmoothing()
                                   && ! deltaListenSmoothed.isSmoothing();
        if (allCoreMuted && noInserts && neutralMaster)
        {
            const auto metrics = computeBypassPeakAndRms (block, blockContext);
            const auto peakDb = juce::Decibels::gainToDecibels (metrics.peak, -70.0f);
            const auto rmsDb = juce::Decibels::gainToDecibels (metrics.rms, -70.0f);
            const auto combined = peakDb * 0.25f + rmsDb * 0.75f;
            preservePeak (inputPeakLevel, metrics.peak);
            preservePeak (outputPeakLevel, metrics.peak);
            inputRmsLevel.store (metrics.rms, std::memory_order_relaxed);
            outputRmsLevel.store (metrics.rms, std::memory_order_relaxed);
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
            inputClipping.store (metrics.peak > 1.0f, std::memory_order_relaxed);
            outputClipping.store (metrics.peak > 1.0f, std::memory_order_relaxed);
            inputGainReductionDb.store (0.0f, std::memory_order_relaxed);
            outputGainReductionDb.store (0.0f, std::memory_order_relaxed);
            return;
        }
    }

    neuralL.adoptPendingModel();
    neuralR.adoptPendingModel();

    //  THE BLOCK'S SNAPSHOT: every parameter this block reads, read ONCE, here.
    //
    //  Forty-odd scalars, each with the default a missing parameter means and each
    //  clamped where its control is bounded, plus the switches that were read further
    //  down (the delay's sync pair, CABINET, the vinyl selectors, the DI pad and SUB
    //  FUNDAMENTAL). They used to be locals scattered through this preamble; they are
    //  one struct now, Source/DSP/ParameterSnapshot.h, so that "what this block is set
    //  up as" is one place a reader can look - and so a harness can hand the stage
    //  values and check what it produces (section 20 of tests/dsp/subfund_test.cpp).
    const auto snapshot = readTapeBlockParameters();

    state.riderSettings.manualGainDb = riderGainParam != nullptr
                                           ? juce::jlimit (-24.0f, 24.0f, riderGainParam->load (std::memory_order_relaxed))
                                           : 0.0f;
    state.riderSettings.targetDb = riderTargetParam != nullptr
                                       ? juce::jlimit (-48.0f, 0.0f, riderTargetParam->load (std::memory_order_relaxed))
                                       : -18.0f;
    state.riderSettings.speed01 = riderSpeedParam != nullptr
                                      ? juce::jlimit (0.0f, 1.0f, riderSpeedParam->load (std::memory_order_relaxed))
                                      : 0.5f;
    state.riderSettings.rangeDb = riderRangeParam != nullptr
                                      ? juce::jlimit (0.0f, 24.0f, riderRangeParam->load (std::memory_order_relaxed))
                                      : 12.0f;
    state.riderSettings.autoEnabled = riderAutoParam != nullptr
                                      && riderAutoParam->load (std::memory_order_relaxed) >= 0.5f;
    state.riderSettings.mode = static_cast<j37dsp::RiderProcessor::MeasureMode> (
        riderModeParam != nullptr
            ? juce::jlimit (0, 3, static_cast<int> (std::lround (riderModeParam->load (std::memory_order_relaxed))))
            : 0);
    state.riderSettings.stereoLink01 = loadCoreStLink (mibox::ModuleKind::rider);
    state.riderAutoAlpha = j37dsp::RiderProcessor::makeAutoAlpha (
        state.engineSampleRate, state.riderSettings.speed01);

    state.limiterSettings.inputGainDb = limiterGainParam != nullptr
                                            ? juce::jlimit (0.0f, 24.0f, limiterGainParam->load (std::memory_order_relaxed))
                                            : 0.0f;
    state.limiterSettings.ceilingDb = limiterCeilingParam != nullptr
                                          ? juce::jlimit (-12.0f, 0.0f, limiterCeilingParam->load (std::memory_order_relaxed))
                                          : -0.3f;
    state.limiterSettings.releaseMs = limiterReleaseParam != nullptr
                                          ? juce::jlimit (10.0f, 500.0f, limiterReleaseParam->load (std::memory_order_relaxed))
                                          : 80.0f;
    state.limiterSettings.lookaheadMs = limiterLookaheadParam != nullptr
                                            ? juce::jlimit (0.0f, 5.0f, limiterLookaheadParam->load (std::memory_order_relaxed))
                                            : 1.5f;
    state.limiterSettings.mode = static_cast<j37dsp::LimiterProcessor::Mode> (
        limiterModeParam != nullptr
            ? juce::jlimit (0, 2, static_cast<int> (std::lround (limiterModeParam->load (std::memory_order_relaxed))))
            : 0);
    state.limiterSettings.channelLink01 = loadCoreStLink (mibox::ModuleKind::limiter);
    state.limiterCoeffs = j37dsp::LimiterProcessor::computeBlockCoeffs (
        state.engineSampleRate, state.limiterSettings);

    // Fixed-latency active-playback PDC: latch limiter lookahead when stopped,
    // offline, or transitioning active <-> inactive so live drags never cause
    // CLAP restart storms or VST3 kLatencyChanged dropouts during playback.
    {
        const bool limiterActive = ((mutedCoreMask.load (std::memory_order_acquire)
                                     & (std::uint64_t { 1 } << static_cast<unsigned> (mibox::ModuleKind::limiter))) == 0u)
                                   && (coreLimiterMixParam == nullptr
                                       || coreLimiterMixParam->load (std::memory_order_relaxed) > 0.01f);
        const bool rolling = hostRollingPublished.load (std::memory_order_relaxed);
        const bool shouldUpdatePdc = (! rolling) || isNonRealtime()
                                     || (limiterActive != lastPublishedLimiterActive);
        if (shouldUpdatePdc)
        {
            const int limSessionLat = limiterActive
                                          ? j37dsp::LimiterProcessor::lookaheadSamplesFor (
                                                static_cast<double> (juce::jmax (1.0f, sampleRate)),
                                                state.limiterSettings.lookaheadMs)
                                          : 0;
            if (limSessionLat != publishedLimiterLatencySamples.load (std::memory_order_relaxed)
                || limiterActive != lastPublishedLimiterActive)
            {
                publishedLimiterLatencySamples.store (limSessionLat, std::memory_order_release);
                lastPublishedLimiterActive = limiterActive;
                publishReportedLatency();
            }
        }
    }

    state.clipperSettings.driveDb = clipperDriveParam != nullptr
                                        ? juce::jlimit (0.0f, 24.0f, clipperDriveParam->load (std::memory_order_relaxed))
                                        : 0.0f;
    state.clipperSettings.ceilingDb = clipperCeilingParam != nullptr
                                          ? juce::jlimit (-18.0f, 0.0f, clipperCeilingParam->load (std::memory_order_relaxed))
                                          : 0.0f;
    state.clipperSettings.knee01 = clipperKneeParam != nullptr
                                       ? juce::jlimit (0.0f, 1.0f, clipperKneeParam->load (std::memory_order_relaxed))
                                       : 0.5f;
    state.clipperSettings.outputDb = clipperOutParam != nullptr
                                         ? juce::jlimit (-18.0f, 18.0f, clipperOutParam->load (std::memory_order_relaxed))
                                         : 0.0f;
    state.clipperSettings.softMode = clipperSoftModeParam != nullptr
                                         && clipperSoftModeParam->load (std::memory_order_relaxed) >= 0.5f;
    state.clipperSettings.curve = static_cast<j37dsp::ClipperProcessor::SoftCurve> (
        clipperCurveParam != nullptr
            ? juce::jlimit (0, 3, static_cast<int> (std::lround (clipperCurveParam->load (std::memory_order_relaxed))))
            : 0);
    state.clipperCoeffs = j37dsp::ClipperProcessor::computeBlockCoeffs (
        state.engineSampleRate, state.clipperSettings);

    state.gateSettings.thresholdDb = gateThresholdParam != nullptr
                                         ? juce::jlimit (-80.0f, 0.0f, gateThresholdParam->load (std::memory_order_relaxed))
                                         : -80.0f;
    state.gateSettings.rangeDb = gateRangeParam != nullptr
                                     ? juce::jlimit (-90.0f, 0.0f, gateRangeParam->load (std::memory_order_relaxed))
                                     : -60.0f;
    state.gateSettings.hysteresisDb = gateHysteresisParam != nullptr
                                          ? juce::jlimit (0.0f, 24.0f, gateHysteresisParam->load (std::memory_order_relaxed))
                                          : 4.0f;
    state.gateSettings.attackMs = gateAttackParam != nullptr
                                      ? juce::jlimit (0.05f, 100.0f, gateAttackParam->load (std::memory_order_relaxed))
                                      : 0.5f;
    state.gateSettings.holdMs = gateHoldParam != nullptr
                                    ? juce::jlimit (0.0f, 500.0f, gateHoldParam->load (std::memory_order_relaxed))
                                    : 20.0f;
    state.gateSettings.releaseMs = gateReleaseParam != nullptr
                                       ? juce::jlimit (5.0f, 2000.0f, gateReleaseParam->load (std::memory_order_relaxed))
                                       : 80.0f;
    state.gateSettings.scHpfHz = gateScHpfParam != nullptr
                                     ? juce::jlimit (20.0f, 2000.0f, gateScHpfParam->load (std::memory_order_relaxed))
                                     : 20.0f;
    state.gateSettings.scLpfHz = gateScLpfParam != nullptr
                                     ? juce::jlimit (500.0f, 20000.0f, gateScLpfParam->load (std::memory_order_relaxed))
                                     : 20000.0f;
    state.gateSettings.lookaheadMs = gateLookaheadParam != nullptr
                                         ? juce::jlimit (0.0f, 10.0f, gateLookaheadParam->load (std::memory_order_relaxed))
                                         : 0.0f;
    state.gateSettings.mode = static_cast<j37dsp::GateProcessor::Mode> (
        gateModeParam != nullptr
            ? juce::jlimit (0, 2, static_cast<int> (std::lround (gateModeParam->load (std::memory_order_relaxed))))
            : 0);
    state.gateSettings.flipListen = gateFlipParam != nullptr
                                    && gateFlipParam->load (std::memory_order_relaxed) >= 0.5f;
    state.gateSettings.stereoLink01 = loadCoreStLink (mibox::ModuleKind::gate);
    state.gateCoeffs = j37dsp::GateProcessor::computeBlockCoeffs (
        state.engineSampleRate, state.gateSettings);

    state.utilitySettings.trimDb = utilTrimParam != nullptr
                                       ? juce::jlimit (-48.0f, 48.0f, utilTrimParam->load (std::memory_order_relaxed))
                                       : 0.0f;
    state.utilitySettings.pan = utilPanParam != nullptr
                                    ? juce::jlimit (-1.0f, 1.0f, utilPanParam->load (std::memory_order_relaxed) * 0.01f)
                                    : 0.0f;
    state.utilitySettings.balance = utilBalanceParam != nullptr
                                        ? juce::jlimit (-1.0f, 1.0f, utilBalanceParam->load (std::memory_order_relaxed) * 0.01f)
                                        : 0.0f;
    state.utilitySettings.invertL = utilInvertLParam != nullptr && utilInvertLParam->load (std::memory_order_relaxed) >= 0.5f;
    state.utilitySettings.invertR = utilInvertRParam != nullptr && utilInvertRParam->load (std::memory_order_relaxed) >= 0.5f;
    state.utilitySettings.monoFold = utilMonoParam != nullptr && utilMonoParam->load (std::memory_order_relaxed) >= 0.5f;
    state.utilitySettings.swapLR = utilSwapLrParam != nullptr && utilSwapLrParam->load (std::memory_order_relaxed) >= 0.5f;
    state.utilitySettings.msMode = static_cast<j37dsp::UtilityProcessor::MsMode> (
        utilMsModeParam != nullptr
            ? juce::jlimit (0, 2, static_cast<int> (std::lround (utilMsModeParam->load (std::memory_order_relaxed))))
            : 0);
    state.utilitySettings.dcBlock = utilDcBlockParam != nullptr && utilDcBlockParam->load (std::memory_order_relaxed) >= 0.5f;
    state.utilityCoeffs = j37dsp::UtilityProcessor::computeBlockCoeffs (
        state.engineSampleRate, state.utilitySettings);

    state.stereoControlSettings.lowWidth = stereoLowWidthParam != nullptr
                                               ? juce::jlimit (0.0f, 2.0f, stereoLowWidthParam->load (std::memory_order_relaxed) * 0.01f)
                                               : 1.0f;
    state.stereoControlSettings.midWidth = stereoMidWidthParam != nullptr
                                               ? juce::jlimit (0.0f, 2.0f, stereoMidWidthParam->load (std::memory_order_relaxed) * 0.01f)
                                               : 1.0f;
    state.stereoControlSettings.highWidth = stereoHighWidthParam != nullptr
                                                ? juce::jlimit (0.0f, 2.0f, stereoHighWidthParam->load (std::memory_order_relaxed) * 0.01f)
                                                : 1.0f;
    state.stereoControlSettings.lowSplitHz = stereoLowSplitParam != nullptr
                                                 ? juce::jlimit (40.0f, 2000.0f, stereoLowSplitParam->load (std::memory_order_relaxed))
                                                 : 250.0f;
    state.stereoControlSettings.highSplitHz = stereoHighSplitParam != nullptr
                                                  ? juce::jlimit (500.0f, 16000.0f, stereoHighSplitParam->load (std::memory_order_relaxed))
                                                  : 3500.0f;
    state.stereoControlSettings.bassMonoHz = stereoBassMonoParam != nullptr
                                                 ? juce::jlimit (0.0f, 400.0f, stereoBassMonoParam->load (std::memory_order_relaxed))
                                                 : 0.0f;
    state.stereoControlSettings.minCorrelation = stereoMinCorrParam != nullptr
                                                     ? juce::jlimit (-1.0f, 1.0f, stereoMinCorrParam->load (std::memory_order_relaxed))
                                                     : -1.0f;
    state.stereoControlSettings.multiband = stereoMultibandParam != nullptr
                                            && stereoMultibandParam->load (std::memory_order_relaxed) >= 0.5f;
    state.stereoControlCoeffs = j37dsp::StereoControl::computeBlockCoeffs (
        state.engineSampleRate, state.stereoControlSettings);

    state.ditherSettings.enabled = ditherOnParam != nullptr
                                   && ditherOnParam->load (std::memory_order_relaxed) >= 0.5f;
    state.ditherSettings.bitDepth = (ditherBitsParam != nullptr
                                     && ditherBitsParam->load (std::memory_order_relaxed) < 0.5f)
                                        ? j37dsp::DitherProcessor::BitDepth::bit16
                                        : j37dsp::DitherProcessor::BitDepth::bit24;
    state.ditherSettings.shaping = static_cast<j37dsp::DitherProcessor::ShapingMode> (
        ditherShapingParam != nullptr
            ? juce::jlimit (0, 4, static_cast<int> (std::lround (ditherShapingParam->load (std::memory_order_relaxed))))
            : 1);
    {
        const bool gateActive = ((mutedCoreMask.load (std::memory_order_acquire)
                                  & (std::uint64_t { 1 } << static_cast<unsigned> (mibox::ModuleKind::gate))) == 0u)
                                && (coreGateMixParam == nullptr
                                    || coreGateMixParam->load (std::memory_order_relaxed) > 0.01f);
        const int gateSessionLat = gateActive
                                       ? j37dsp::GateProcessor::lookaheadSamplesFor (
                                             static_cast<double> (juce::jmax (1.0f, sampleRate)),
                                             state.gateSettings.lookaheadMs)
                                       : 0;
        const int prevGateLat = publishedGateLatencySamples.load (std::memory_order_relaxed);
        const bool lookaheadToggled = (gateSessionLat > 0) != (prevGateLat > 0);
        const bool rolling = hostRollingPublished.load (std::memory_order_relaxed);
        const bool shouldUpdatePdc = (! rolling) || isNonRealtime()
                                     || (gateActive != lastPublishedGateActive)
                                     || lookaheadToggled;
        if (shouldUpdatePdc
            && (gateSessionLat != prevGateLat || gateActive != lastPublishedGateActive))
        {
            publishedGateLatencySamples.store (gateSessionLat, std::memory_order_release);
            lastPublishedGateActive = gateActive;
            publishReportedLatency();
        }
    }
    state.autoTuneStrength = snapshot.autoTuneStrength;
    state.antiPhaseGuardOn = snapshot.antiPhaseGuardOn;
    state.polaritySign = snapshot.polaritySign;
    {
        const auto mutedCore = mutedCoreMask.load (std::memory_order_acquire);
        for (std::size_t k = 0; k < mibox::coreKindCount; ++k)
        {
            const bool muted = (mutedCore & (std::uint64_t { 1 } << k)) != 0u;
            const auto* p = coreAutoGainParams[k];
            state.coreAutoGainOn[k] = ! muted && p != nullptr && p->load (std::memory_order_relaxed) >= 0.5f;
            const auto* lp = coreStLinkParams[k];
            state.coreStLink[k] = (! muted && lp != nullptr)
                                      ? juce::jlimit (0.0f, 1.0f, lp->load (std::memory_order_relaxed) * 0.01f)
                                      : 1.0f;
        }
    }

    // -------------------------------------------------------------------------
    // -------------------------------------------------------------------------
    //  THE CREATIVE EFFECTS RACK: twenty-five amounts, read ONCE per block.
    //
    //  The amounts and the read are Source/DSP/FxTargets.h now; the prose that
    //  explained them moved with them.
    // -------------------------------------------------------------------------
    fxTargets = j37dsp::readFxTargets ({
        .wah = fxWahParam,             .gate = nullptr,
        .bitcrusher = fxBitcrusherParam, .rateCrusher = fxRateCrusherParam,
        .ringMod = fxRingModParam,     .octaver = fxOctaverParam,
        .pitch = fxPitchParam,         .comb = fxCombParam,
        .formant = fxFormantParam,         .deHarsh = fxDeHarshParam,
        .deBox = fxDeBoxParam,             .mouthDeClick = fxMouthDeClickParam,
        .antiSpike = fxAntiSpikeParam,     .deEsser = fxDeEsserParam,
        .chorus = fxChorusParam,
        .flanger = fxFlangerParam,     .phaser = fxPhaserParam,
        .tremolo = fxTremoloParam,     .vibrato = fxVibratoParam,
        .rotary = fxRotaryParam,       .vocoder = fxVocoderParam,
        .granular = fxGranularParam,   .spectral = nullptr,
        .speed = fxSpeedParam,         .stutter = fxStutterParam });
    activeFxRack().setTargets (fxTargets);
    publishCorrectorLatencyIfChanged (state.autoTuneStrength);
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
    //       2-track        2+3 (4-track used as 2)     3-track
    //       widest/tightest spacing,       widest spacing,        narrowest tracks,
    //       least crosstalk                least crosstalk        most crosstalk
    // The same geometry table is shared by the state fields and the floor scale.
    const float trackNoiseScale = configureTrackGeometry (state, snapshot.tracksIndex,
                                                           tracksBleedBufferLength);

    // The one-sample floor keeps the bleed line valid at every engine rate.

    // Output-stage switches are read once per block. Polarity is applied to each
    // final sample, after the clean-mono diagnostics.
    inputGainSmoothed.setTargetValue (snapshot.inputGain);
    outputGainSmoothed.setTargetValue (snapshot.outputGain);
    mixSmoothed.setTargetValue (snapshot.mix);
    widthSmoothed.setTargetValue (snapshot.stereoWidth);
    // BYPASS and DELTA are read here as plain flags for the smoother targets;
    // processBypassedBlock above read them for its own early-out.
    bypassSmoothed.setTargetValue (snapshot.bypassRequested ? 0.0f : 1.0f);
    deltaListenSmoothed.setTargetValue (snapshot.deltaRequested ? 1.0f : 0.0f);

    // Delay, stereo offset, noise trim and transport state are all in the snapshot above
    // and fed to smoothers from here, so none of them can step the signal. The two the
    // per-sample loop reads as plain numbers live in the block state.
    state.delay.tone = snapshot.delayTone;
    state.delay.damp = snapshot.delayDamp;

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
    bool hostRolling = true;
    readHostTempo (hostRolling);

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
    // The delay head's time: the DELAY control when free-running, or the host tempo
    // scaled by the RATE note choice when synced. The note table, its clamp and the
    // tempo conversion are a pure function of four numbers, so they are
    // Source/DSP/DelayTime.h - a header the DSP harness calls directly.
    const float effectiveDelayMs = juce::jlimit (
        0.0f, 1000.0f,
        j37delay::effectiveDelayMs (snapshot.delayMs, snapshot.delaySyncOn, hostTempoBpm));

    delaySamplesSmoothed.setTargetValue (
        juce::jlimit (0.0f, static_cast<float> (juce::jmax (0, delayBufferLength - 1)),
                      effectiveDelayMs * 0.001f * state.engineSampleRate));
    delayFeedbackSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, snapshot.delayFeedback));
    pingPongSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, snapshot.delayPingPong));

    // The repeat's tone is a fixed 2.5 kHz tilt; LOW CUT is a one-pole high-pass
    // in the standard DC-blocker form, rebuilt once per block from the rate. Both
    // are cheap and neither allocates on the audio thread.
    state.delay.toneCoefficient = onePoleCoefficientHz (2500.0f, state.engineSampleRate);
    state.delay.feedbackHpR = juce::jlimit (
        0.5f, 0.9999f,
        1.0f - (juce::MathConstants<float>::twoPi * snapshot.delayLowCut) / state.engineSampleRate);
    state.delay.controlCoefficient = onePoleCoefficient (20.0f, state.engineSampleRate);

    // DLY DAMP is a low-pass in the FEEDBACK path only. 0 % is bypassed outright
    // (the branch below keeps the old repeat bit-for-bit); above it the cutoff
    // falls from 20 kHz to 500 Hz, so each pass loses a little more top end.
    state.delay.feedbackDampCoefficient = onePoleCoefficientHz (
        juce::jlimit (500.0f, 20000.0f, 20000.0f * std::pow (0.025f, snapshot.delayDamp)),
        state.engineSampleRate);

    // ST OFFSET is given in microseconds and converted to samples the same way. Only
    // the magnitude is the read offset; the sign decides WHICH channel is delayed, so
    // a negative value lags the left channel instead of the right.
    const float stOffsetSamples = std::abs (snapshot.stOffsetUs) * 1.0e-6f * state.engineSampleRate;
    // The history has to cover the control's whole travel at THIS engine rate:
    // the delay is a time, and in samples it grows with the rate, so a fixed
    // 64-sample history lost the top of ST OFFSET to oversampling (500 us
    // became 161 us at 8x). 48 kHz is still 64 samples, unchanged.
    stOffsetSamplesSmoothed.setTargetValue (
        juce::jlimit (0.0f,
                      static_cast<float> (stOffsetBuffer.length - 2),
                      stOffsetSamples));
    state.offsetRightChannel = snapshot.stOffsetUs >= 0.0f;

    // -----------------------------------------------------------------------
    //  The saturation mix and the amp voicing.
    //
    //  All nine SOURCE amounts are read once per block and fed to smoothers,
    //  so none of them can step the curve. The weights themselves are applied
    //  inside the core from the SMOOTHED values, so moving a SOURCE knob morphs
    //  the harmonics continuously rather than switching between nine curves.
    // -----------------------------------------------------------------------
    // Every one of the block's smoother targets - the nine SOURCE amounts and the
    // four voicing controls, the transient and neural mixes, the condition and vinyl
    // controls, the DI box, the two equalisers' band gains and the noise department - is
    // read, defaulted and clamped by one stage: Source/DSP/TapeSmootherTargets.h. It
    // carries the prose these sections used to hold, and a harness hands it values and
    // checks every clamp, so a target cannot drift from its control without a failure.
    const auto targets = j37targets::readSmootherTargets ({
        .sag = sagParam,
        .presence = presenceParam,                 .cabinet = cabinetParam,
        .ampBias = ampBiasParam,                   .transientAttack = transientAttackParam,
        .transientSustain = transientSustainParam, .transientMix = transientMixParam,
        .transientAttackTime = transientAttackTimeParam,
        .transientReleaseTime = transientReleaseTimeParam,
        .neuralMix = neuralMixParam,
        .irMix = irMixParam,
        .preamp = preampParam,                     .distortion = distortionParam,
        .flux = fluxParam,                         .wear = wearParam,
        .mechanics = mechanicsParam,               .reverbMix = reverbParam,
        .reverbSize = reverbSizeParam,             .vinyl = vinylParam,
        .vinylCrackle = vinylCrackleParam,         .vinylRumble = vinylRumbleParam,
        .di = diParam,                             .diLoad = diLoadParam,
        .diTransformer = diTransformerParam,
        .noise = noiseParam,                       .noiseLevel = noiseLvlParam });

    sagSmoothed.setTargetValue (targets.sag);
    presenceSmoothed.setTargetValue (targets.presence);
    cabinetSmoothed.setTargetValue (targets.cabinet);
    ampBiasSmoothed.setTargetValue (targets.ampBias);

    // -----------------------------------------------------------------------
    //  Transient shaper and neural stage.
    //
    //  Four controls, read once per block and fed to smoothers like the rest.
    //  The transient stage's two DETECTOR poles are the only rate-dependent
    //  numbers here, and they are block-rate constants for the same reason every
    //  other coefficient is: they cannot change within a block. The stage's own
    //  gain smoother is one of them, so it costs no exp() in the loop.
    // -----------------------------------------------------------------------
    transientAttackSmoothed.setTargetValue (targets.transientAttack);
    transientSustainSmoothed.setTargetValue (targets.transientSustain);
    transientMixSmoothed.setTargetValue (targets.transientMix);
    transientAttackTimeSmoothed.setTargetValue (targets.transientAttackTime);
    transientReleaseTimeSmoothed.setTargetValue (targets.transientReleaseTime);
    neuralMixSmoothed.setTargetValue (targets.neuralMix);
    irMixSmoothed.setTargetValue (targets.irMix);

    // The fast window against the slow reference: the ratio of the two is what
    // the detector reads as an edge, so the gap between them is the effect's
    // whole time constant. Both knobs are smoothed in milliseconds, so a sweep
    // moves the poles continuously instead of stepping them. 30 ms on the
    // applied gain keeps the ride a ride rather than a per-sample multiply of
    // the envelope's own wobble.
    transientFastCoefficient = onePoleCoefficient (transientAttackTimeSmoothed.getCurrentValue(),
                                                   state.engineSampleRate);
    transientSlowCoefficient = onePoleCoefficient (transientReleaseTimeSmoothed.getCurrentValue(),
                                                   state.engineSampleRate);
    transientGainCoefficient = onePoleCoefficient (30.0f, state.engineSampleRate);

    // -----------------------------------------------------------------------
    //  Preamp, distortion, tape condition, reverb, vinyl and the two modes.
    //
    //  All read once per block and fed to smoothers, so none of them can step
    //  the signal. The modes are read as plain bools because they change the
    //  MACHINE's voicing rather than a per-sample coefficient, and a mode is not
    //  something a user sweeps.
    // -----------------------------------------------------------------------
    preampSmoothed.setTargetValue (targets.preamp);
    distortionSmoothed.setTargetValue (targets.distortion);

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
    diSmoothed.setTargetValue (targets.di);
    diLoadSmoothed.setTargetValue (targets.diLoad);
    diTransformerSmoothed.setTargetValue (targets.diTransformer);

    diPadDb = j37params::diPadDb (snapshot);

    // The load's own bandwidth: a very high input impedance is effectively
    // transparent (12 kHz at the neutral end), and a heavy load damps the
    // source's top octave. The LOAD control then scales this further inside the
    // stage, so the two together give the full range from "no load" to "heavy".
    diLoadCoefficient = onePoleCoefficientHz (12000.0f, state.engineSampleRate);
    // The DI transformer's own low split: small transformers bloom the bottom of
    // their band, and 200 Hz is where that starts being audible as "thickness".
    diTransformerCoefficient = onePoleCoefficientHz (200.0f, state.engineSampleRate);
    diHumIncrement = 50.0f / state.engineSampleRate;
    fluxSmoothed.setTargetValue (targets.flux);
    wearSmoothed.setTargetValue (targets.wear);
    mechanicsSmoothed.setTargetValue (targets.mechanics);
    reverbMixSmoothed.setTargetValue (targets.reverbMix);
    reverbSizeSmoothed.setTargetValue (targets.reverbSize);
    vinylSmoothed.setTargetValue (targets.vinyl);
    vinylCrackleSmoothed.setTargetValue (targets.vinylCrackle);
    vinylRumbleSmoothed.setTargetValue (targets.vinylRumble);

    // The two mode switches, the delay character and the seven type caches,
    // read once per block: Source/DSP/EngineSwitches.h now.
    const auto switches = j37switches::read ({
        .modernMode = modernModeParam,       .lofiMode = lofiModeParam,
        .delayType = delayTypeParam,         .valveType = valveTypeParam,
        .pentodeType = pentodeTypeParam,     .triodeType = triodeTypeParam,
        .transistorType = transistorTypeParam, .transformerType = transformerTypeParam,
        .digitalType = digitalTypeParam,     .vinylType = vinylTypeParam });
    modernMode = switches.modernMode;
    lofiMode = switches.lofiMode;
    delayTypeCached = switches.delayType;
    valveTypeCached = switches.valveType;
    pentodeTypeCached = switches.pentodeType;
    triodeTypeCached = switches.triodeType;
    transistorTypeCached = switches.transistorType;
    transformerTypeCached = switches.transformerType;
    digitalTypeCached = switches.digitalType;
    vinylTypeCached = switches.vinylType;

    // The vinyl stages' setup, as one stage: the type voices, the platter, the five
    // record faults and the three selectors that re-voice the playback chain, with the
    // prose and the three voicing tables they used to carry, are
    // Source/DSP/VinylSetup.h. The switch values are this block's to read, so they are
    // snapshotted here and the header applies them.
    const j37vinyl::Setup vinylSetup {
        vinylTypeCached,
        snapshot.vinylSpeed, snapshot.vinylGeneration,
        snapshot.vinylTurntable, snapshot.vinylCartridge,
        snapshot.vinylDust, snapshot.vinylScratch, snapshot.vinylWarp,
        snapshot.vinylElectrical, snapshot.vinylClicks };

    // The noise department's single gain, read from the smoothers at the point the
    // stage is configured - which is before this block feeds them, exactly as the
    // lambda read them.
    const auto recordNoiseLevel = juce::jlimit (
        0.0f, 2.0f,
        noiseLvlSmoothed.getCurrentValue() * noiseTrimSmoothed.getCurrentValue());

    j37vinyl::configureStages (vinylL, vinylR, state.engineSampleRate, vinylSetup,
                               recordNoiseLevel);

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
    // The block-rate stage takes CABINET as it is rather than through the smoother
    // targets: it is a shaping term inside the coefficients, not a target of its own.
    configureBlockRateCoefficients (state.engineSampleRate, snapshot.cabinetAmount);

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
    transport.beginBlock (snapshot.transportState, spindownNow, hostRolling, state.engineSampleRate,
                          snapshot.speed, snapshot.vinylSpeedChoice, hostTempoBpm);

    // The arm is published with the request rather than inside the per-frame loop:
    // it is block-granular state (the host rolls or it does not, for the whole
    // block), and the panel reads it to tell a START that is WAITING FOR THE DAW
    // from the two ways the machine can be at rest. Relaxed store, like the ramps
    // beside it: this is an advisory UI value.
    transportArmedPublished.store (transport.armedForHost, std::memory_order_relaxed);

    flushTransportStateRequest();

    // The machine's own rate and its four shaping curves, as one stage: the drive,
    // bias, wow and flutter curves, the SPEED control's scale on the platter, and the
    // two wander rates. It is a pure function of seven numbers, so it is
    // Source/DSP/TapeModulation.h - a header the DSP harness calls directly, which is
    // what makes the prose it carries (the tempo lock, the clamp, the speed mapping)
    // checkable rather than only readable. The names below are the ones the per-sample
    // loop captures.
    const auto modulation = j37mod::makeTapeModulation (snapshot.drive, snapshot.bias, snapshot.wow, snapshot.flutter, snapshot.speed,
                                                        transport.platter(), hostTempoBpm);
    state.machine.driveCurve = modulation.driveCurve;
    const auto biasCurve = modulation.biasCurve;
    const auto wowCurve = modulation.wowCurve;
    const auto flutterCurve = modulation.flutterCurve;
    const auto speedScale = modulation.speedScale;
    state.machine.wowFreq = modulation.wowFreq;
    state.machine.flutterFreq = modulation.flutterFreq;

    // MIX carries no shaping curve of its own: its smoothed value IS the blend
    // position, converted to the raised-cosine dry/wet gains per sample below. Any
    // extra curve on it would only make the blend disagree with its own readout.
    state.machine.twoPi = juce::MathConstants<float>::twoPi;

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
    static_assert (j37voice::tapeModelCount == tapeStockCount,
                   "Source/DSP/TapeVoicing.h's model count must match tapeStockCount");
    jassert (snapshot.tapeType >= 0 && snapshot.tapeType < tapeStockCount);

    const auto voicing = j37voice::makeTapeVoicing (snapshot.character, snapshot.tapeType);
    state.machine.tapeCurve = voicing.tapeCurve;
    float tapeAsymmetry = voicing.tapeAsymmetry;
    state.machine.tapeHiss = voicing.tapeHiss;
    float headDampingHz = voicing.headDampingHz;
    float hysteresis = voicing.hysteresis;

    //  Tape-type change: the detector and the switch ramp it starts, with the prose
    //  that used to sit here (why the memory is faded rather than zeroed, and why only
    //  a formula change pays for the slow ramp), are Source/DSP/TapeTypeSwitch.h - a
    //  header the DSP harness calls directly. What is left at the call site is the
    //  processor's own memory, handed to it.
    j37tapetype::update ({ activeTapeType, tapeTypeChangeCountdown, state.machine.tapeTypeSwitching,
                           hystL, hystR },
                         { snapshot.tapeType, state.engineSampleRate, numSamples });

    // DRIVE has no floor. It used to start at 0.28, which meant the signal was pushed
    // 38 % harder into the saturator even with the control at zero - a large part of why
    //    the plugin sounded overdriven at every setting. Now zero drive means unity gain
    // into the record head, so the machine is clean until the control asks it not to be.
    //
    // Compressor-coupled saturation: the smoothed squeeze of both glue stages (updated
    // once per block, see the end of processBlock) adds drive on top of the DRIVE
    // control. The harder the compressors work, the hotter the record head is run and
    // the harder the tape saturates - how a compressed signal hits a real machine.
    const float driveAmount = j37dsp::tapeDriveAmount (state.machine.driveCurve, 0.0f);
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
                                                                1.0f);
    state.machine.wowDepth = modulationDepths.wowDepth;
    state.machine.flutterDepth = modulationDepths.flutterDepth;
    state.machine.speedBias = modulationDepths.speedBias;

    // The device couplings, as one stage: where one control changes what another one
    // MEANS - a worn capstan deepens the wow, a hot head hisses louder, a dark gap
    // hides modulation, a loaded platter loses speed before signal. It is a pure
    // function of the signals it couples, so it is Source/DSP/TapeCouplings.h - a
    // header the DSP harness calls directly.
    const auto couplings = j37coupling::makeTapeCouplings (mechanicsSmoothed.getCurrentValue(),
                                                           wearSmoothed.getCurrentValue(),
                                                           driveAmount, snapshot.tone, wowCurve, flutterCurve);
    state.machine.wearWowCoupling = couplings.wearWowCoupling;
    const float driveHissCoupling = couplings.driveHissCoupling;
    state.machine.headGapModulationMask = couplings.headGapModulationMask;
    state.machine.platterPitchExponent = couplings.platterPitchExponent;
    state.platterGateExponent = couplings.platterGateExponent;
    state.machine.loadInducedSpeedError = couplings.loadInducedSpeedError;
    state.machine.transportActivityGate = couplings.transportActivityGate;

    // Tone tilt: 0 = warm/soft, 1 = open/bright. The coefficients are cached by
    // updateToneCoefficients, which also derives the TONE-macro machine-state scalars
    // (head gap, pre-bias, flutter scale). They are rebuilt whenever either control
    // moves, and also whenever the sample rate changes (see
    // resetSampleRateDependentState and setOversamplingFactor).
    refreshToneCoefficientsIfNeeded (snapshot, state.engineSampleRate);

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
    const auto shaperDriveTarget = j37dsp::tapeShaperDrive (state.machine.driveCurve,
                                                            state.machine.tapeCurve, hysteresis,
                                                            0.0f);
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
    // The playback head's two poles, with the prose that used to sit above them (the
    // TONE crossfade, SPEED's damping, MODERN's opening of the losses), are
    // Source/DSP/TapeHeadPoles.h - a header the DSP harness calls directly.
    const auto headPoles = j37head::makeHeadPoles (headGapHz, headDampingHz, speedScale,
                                                  modernHeadGapScale, state.engineSampleRate);
    const float headGapCoefficient = headPoles.headGapCoefficient;
    const float hfPostCoefficient = headPoles.hfPostCoefficient;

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
    // The floor's density and its transport-gated version, with the prose that used to
    // sit around them (the band limit, the missing sqrt(rate) term, MODERN's lower
    // floor, the track-width scaling and the gate), are Source/DSP/TapeHeadPoles.h.
    const auto hissGains = j37head::makeHissGains (state.machine.tapeHiss, modernHissScale,
                                                   noiseLvlSmoothed.getCurrentValue(),
                                                   trackNoiseScale,
                                                   state.machine.transportActivityGate,
                                                   driveHissCoupling);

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
    const float gatedHissGain = hissGains.gatedGain;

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
    noiseTrimSmoothed.setTargetValue (targets.noiseTrim);
    noiseLvlSmoothed.setTargetValue (targets.noiseLevel);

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
    subFundamentalSmoothed.setTargetValue (snapshot.subFundamental);

    // -----------------------------------------------------------------------
    //  Noise floor.
    //
    //  The hiss is a constant, band-limited floor - the sound of the medium. It is
    //  deliberately NOT programme-dependent: tracking the signal would make the
    //  noise breathe with the music, and the hiss must sound the same in a pause as
    //  under the programme.
    // -----------------------------------------------------------------------

    // The noise floor's band limit, the playback AC coupling and the static output
    // calibration are one group: three coefficients, each a pure function of numbers
    // this block already holds, so they are Source/DSP/TapeOutputStage.h - a header the
    // DSP harness calls directly. It carries the prose these statements used to: why
    // the 16 kHz corner is converted to a time constant before onePoleCoefficient sees
    // it, why the DC blocker's corner is 8 Hz, and why the output trim is close to
    // unity now that the shaper only compresses when it is pushed.
    state.outputStage = j37out::makeTapeOutputStage (state.machine.driveCurve, speedScale,
                                                     state.engineSampleRate);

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
    initialiseBlockMeasurements (state, block, blockContext.channels);

    // VU ballistics (300 ms) for the input and output meters. The coefficient is a
    // constant for the whole block - it depends only on the sample rate - so it is
    // computed once here instead of re-evaluating an exp() twice per sample inside
    // the loop below.
    // 300 ms, stated as a duration rather than as a reciprocal.
    state.meters.vuBallisticCoefficient = onePoleCoefficient (300.0f, state.engineSampleRate);

    // The K-weighted meters' 400 ms window coefficients, same reasoning: a function
    // of the rate alone, so two std::exp calls per frame per meter become two per
    // block.
    state.meters.outputLoudnessCoefficient = LoudnessMeter::makeWindowCoefficient (state.engineSampleRate);
    state.meters.inputLoudnessCoefficient = LoudnessMeter::makeWindowCoefficient (state.engineSampleRate);

    processTapeSamples (block, state, numSamples, blockContext);
    finishTapeEngineBlock (state, blockContext, numSamples);
}

//==============================================================================
//  The machine, one sample at a time.
//
    //  This was the per-sample machine body inside processTapeEngine(). It takes
    //  explicit block state, and all sample-clock reads remain in their original order.
    //==============================================================================
FirstAudioProcessor::SampleInputContext FirstAudioProcessor::prepareSampleInput (
    const EngineBlockContext& state, int sample, float inputGain) noexcept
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

void FirstAudioProcessor::processOneSample (EngineBlockContext& state, int sample) noexcept
{
    std::array<float, 2> delayFeedbackWriteFrame {};
    std::array<float, 2> delayWriteFrame {};

    const auto frame = readSampleFrameControls (state);
    const auto inputContext = prepareSampleInput (state, sample, frame.inputGain);

    std::array<float, 2> xFrame {};
    std::array<float, 2> machineDryInput {};
    std::array<float, 2> undertoneOutput {};

    for (int channel = 0; channel < state.activeChannels; ++channel)
    {
        const auto index = static_cast<std::size_t> (channel);
        const float rawInput = state.channelData[index][sample];
        state.meters.inputPeak = juce::jmax (state.meters.inputPeak, std::abs (rawInput));
        state.meters.inputSquares += static_cast<double> (rawInput) * rawInput;
        state.meters.inputChainHistory[index] = rawInput;
        inputVuAverage += (std::abs (rawInput) - inputVuAverage) * state.meters.vuBallisticCoefficient;
        if (std::abs (rawInput) > 1.0f)
            state.meters.inputClippingThisBlock = true;
        xFrame[index] = inputContext.trimmedByChannel[index];
    }

    // DI BOX (stereo-linked per-module Auto Gain)
    {
        const bool diAgOn = state.coreAutoGainOn[static_cast<std::size_t> (mibox::ModuleKind::diBox)];
        auto& diAg = coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::diBox)];
        const bool diActive = frame.coreDiBoxMix > 1.0e-5f && frame.diNow > 1.0e-5f;
        const std::array<float, 2> preDi = xFrame;
        if (diActive)
        {
            for (int channel = 0; channel < state.activeChannels; ++channel)
            {
                const auto index = static_cast<std::size_t> (channel);
                auto& inputStage = channel == 0 ? inputStageL : inputStageR;
                const float diOut = inputStage.processDiBox (xFrame[index], frame.diNow, frame.diLoadNow,
                                                             diPadDb, 0.0f,
                                                             diLoadCoefficient, diTransformerCoefficient,
                                                             diHumIncrement, frame.diTransformerNow);
                xFrame[index] = (frame.coreDiBoxMix < 0.999999f)
                    ? (preDi[index] + (diOut - preDi[index]) * frame.coreDiBoxMix)
                    : diOut;
            }
        }
        const float diLink = state.coreStLink[static_cast<std::size_t> (mibox::ModuleKind::diBox)];
        if (diActive && state.activeChannels >= 2 && diLink < 0.999f)
            coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::diBox)].processSample (
                preDi[0], preDi[1], xFrame[0], xFrame[1], state.activeChannels, diLink);
        if (diAgOn || diAg.isActive())
        {
            float dummyR = 0.0f;
            diAg.processSample (preDi[0], preDi[1], xFrame[0],
                                state.activeChannels >= 2 ? xFrame[1] : dummyR,
                                state.activeChannels, diAgOn && diActive, diLink);
        }
    }

    // PREAMP (stereo-linked per-module Auto Gain)
    {
        const bool preAgOn = state.coreAutoGainOn[static_cast<std::size_t> (mibox::ModuleKind::preamp)];
        auto& preAg = coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::preamp)];
        const bool preActive = frame.corePreampMix > 1.0e-5f
                               && (frame.distortionNow > 1.0e-5f || frame.preampNow > 1.0e-5f);
        const std::array<float, 2> preAmp = xFrame;
        if (preActive)
        {
            for (int channel = 0; channel < state.activeChannels; ++channel)
            {
                const auto index = static_cast<std::size_t> (channel);
                auto& inputStage = channel == 0 ? inputStageL : inputStageR;
                float ampOut = xFrame[index];
                if (frame.distortionNow > 1.0e-5f)
                    ampOut = inputStage.processDistortion (ampOut, frame.distortionNow);
                if (frame.preampNow > 1.0e-5f)
                    ampOut = inputStage.processPreamp (ampOut, frame.preampNow, preampLowCutCoefficient);
                xFrame[index] = (frame.corePreampMix < 0.999999f)
                    ? (preAmp[index] + (ampOut - preAmp[index]) * frame.corePreampMix)
                    : ampOut;
            }
        }
        const float preLink = state.coreStLink[static_cast<std::size_t> (mibox::ModuleKind::preamp)];
        if (preActive && state.activeChannels >= 2 && preLink < 0.999f)
            coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::preamp)].processSample (
                preAmp[0], preAmp[1], xFrame[0], xFrame[1], state.activeChannels, preLink);
        if (preAgOn || preAg.isActive())
        {
            float dummyR = 0.0f;
            preAg.processSample (preAmp[0], preAmp[1], xFrame[0],
                                 state.activeChannels >= 2 ? xFrame[1] : dummyR,
                                 state.activeChannels, preAgOn && preActive, preLink);
        }
    }

    machineDryInput = xFrame;

    // Modulation + tape saturation + modular saturation flavors + amp/cab + playback losses
    std::array<float, 2> preDriveFrame {};
    std::array<float, 2> wowModFrame { 1.0f, 1.0f };
    std::array<float, 2> flutterModFrame { 1.0f, 1.0f };
    std::array<float, 2> grainModFrame { 1.0f, 1.0f };
    std::array<float, 2> voicedFrame = xFrame;

    for (int channel = 0; channel < state.activeChannels; ++channel)
    {
        const auto index = static_cast<std::size_t> (channel);
        auto& wowPhase = channel == 0 ? wowPhaseL : wowPhaseR;
        auto& flutterPhase = channel == 0 ? flutterPhaseL : flutterPhaseR;
        const float wowLfo = std::sin (wowPhase);
        const float flutterLfo = std::sin (flutterPhase);
        const float grainLfo = std::sin (wowPhase * 0.8f + flutterPhase * 1.3f
                                         + static_cast<float> (channel) * 2.4f);
        wowPhase += (state.machine.twoPi * state.machine.wowFreq) / state.engineSampleRate;
        flutterPhase += (state.machine.twoPi * state.machine.flutterFreq) / state.engineSampleRate;
        wowPhase = std::fmod (wowPhase, state.machine.twoPi);
        flutterPhase = std::fmod (flutterPhase, state.machine.twoPi);
        if (channel == 0)
            state.meters.driftAccumulator = wowLfo * state.machine.wowDepth
                                          + flutterLfo * state.machine.flutterDepth;
        const float mechanicsNow = mechanicsSmoothed.getCurrentValue();
        const float wearNowMod = wearSmoothed.getCurrentValue();
        const float irregularDepth = j37mod::irregularDepth (state.machine.wowDepth, mechanicsNow,
                                                             wearNowMod, state.machine.wearWowCoupling);
        const float irregularOffset = j37mod::irregularOffset (
            (channel == 0 ? tapeConditionL : tapeConditionR).driftState, mechanicsNow);
        wowModFrame[index] = j37mod::wowModulation (wowLfo, irregularDepth, irregularOffset,
                                                    state.machine.headGapModulationMask,
                                                    frame.transport.speedError);
        flutterModFrame[index] = j37mod::flutterModulation (
            flutterLfo, state.machine.flutterDepth, flutterScaleSmoothed.getCurrentValue(),
            state.machine.headGapModulationMask, frame.transport.speedError);
        grainModFrame[index] = j37mod::grainModulation (state.machine.tapeHiss,
                                                        state.machine.transportActivityGate, grainLfo);
        preDriveFrame[index] = j37dsp::tapePreDrive (xFrame[index], driveAmountSmoothed.getCurrentValue(),
                                                     state.machine.speedBias,
                                                     preDriveGainSmoothed.getCurrentValue());
    }

    // Tape magnetic shaper (stereo-linked per-module Auto Gain)
    {
        const auto preTape = voicedFrame;
        const bool tapeAgOn = state.coreAutoGainOn[static_cast<std::size_t> (mibox::ModuleKind::tape)]
                              && transport.atSpeed();
        auto& tapeAg = coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::tape)];
        const float sagAmountNow = sagSmoothed.getCurrentValue();
        for (int channel = 0; channel < state.activeChannels; ++channel)
        {
            const auto index = static_cast<std::size_t> (channel);
            auto& saturation = channel == 0 ? saturationL : saturationR;
            auto& amp = channel == 0 ? ampL : ampR;
            saturation.setWeights (1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
            saturation.setAmpBiasAmount (ampBiasSmoothed.getCurrentValue());
            const float demand = std::abs (preDriveFrame[index]);
            const float sagCoefficient = demand > amp.sagEnvelope ? sagAttackCoefficient : sagReleaseCoefficient;
            amp.sagEnvelope += (demand - amp.sagEnvelope) * sagCoefficient;
            amp.sagGain = (frame.coreAmpCabMix > 1.0e-5f)
                ? j37dsp::tapeSagGain (sagAmountNow * frame.coreAmpCabMix, amp.sagEnvelope)
                : 1.0f;
            const float driveWithSag = frame.driveNow * amp.sagGain;
            float v = saturation.process (preDriveFrame[index], driveWithSag, frame.asymmetryNow);
            if (frame.coreTapeMix < 0.999999f)
                v = preTape[index] + (v - preTape[index]) * frame.coreTapeMix;
            voicedFrame[index] = v;
        }
        const float tapeLink = state.coreStLink[static_cast<std::size_t> (mibox::ModuleKind::tape)];
        if (frame.coreTapeMix > 1.0e-5f && state.activeChannels >= 2 && tapeLink < 0.999f)
            coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::tape)].processSample (
                preTape[0], preTape[1], voicedFrame[0], voicedFrame[1], state.activeChannels, tapeLink);
        if (tapeAgOn || tapeAg.isActive())
        {
            float dummyR = 0.0f;
            tapeAg.processSample (preTape[0], preTape[1], voicedFrame[0],
                                  state.activeChannels >= 2 ? voicedFrame[1] : dummyR,
                                  state.activeChannels, tapeAgOn && frame.coreTapeMix > 1.0e-5f, tapeLink);
        }
    }

    // Dedicated modular saturation stages (each with stereo-linked Auto Gain)
    {
        const std::array<int, mibox::saturationFlavorCount> voiceChoices {
            valveTypeCached, pentodeTypeCached, triodeTypeCached, transistorTypeCached,
            transformerTypeCached, 0, 0, digitalTypeCached
        };
        for (std::size_t i = 0; i < mibox::saturationFlavorCount; ++i)
        {
            const auto kindIdx = static_cast<std::size_t> (
                static_cast<int> (mibox::ModuleKind::satValve) + static_cast<int> (i));
            const bool satAgOn = state.coreAutoGainOn[kindIdx];
            auto& satAg = coreAutoGain[kindIdx];
            const float slotMix = frame.coreSatMix[i];
            const float sDrive = satDriveParams[i] != nullptr ? satDriveParams[i]->load (std::memory_order_relaxed) : 0.35f;
            const bool satActive = slotMix > 1.0e-5f && sDrive > 1.0e-5f;
            const auto preSat = voicedFrame;
            if (satActive)
            {
                const float sBias = satBiasParams[i] != nullptr ? satBiasParams[i]->load (std::memory_order_relaxed) : 0.50f;
                const float sTone = satToneParams[i] != nullptr ? satToneParams[i]->load (std::memory_order_relaxed) : 0.50f;
                auto& stage = satStages[i];
                stage.setVoice (voiceChoices[i]);
                for (int channel = 0; channel < state.activeChannels; ++channel)
                {
                    const auto index = static_cast<std::size_t> (channel);
                    const float voicedCore = voicedFrame[index];
                    voicedFrame[index] = stage.processSample (channel, voicedCore, sDrive, sBias, sTone, slotMix);
                }
            }
            const float satLink = state.coreStLink[kindIdx];
            if (satActive && state.activeChannels >= 2 && satLink < 0.999f)
                coreStereoLink[kindIdx].processSample (
                    preSat[0], preSat[1], voicedFrame[0], voicedFrame[1], state.activeChannels, satLink);
            if (satAgOn || satAg.isActive())
            {
                float dummyR = 0.0f;
                satAg.processSample (preSat[0], preSat[1], voicedFrame[0],
                                     state.activeChannels >= 2 ? voicedFrame[1] : dummyR,
                                     state.activeChannels, satAgOn && satActive, satLink);
            }
        }
    }

    // Power-amp voicing, bias, presence & cabinet (stereo-linked Auto Gain)
    {
        const auto preAmpCab = voicedFrame;
        const bool acAgOn = state.coreAutoGainOn[static_cast<std::size_t> (mibox::ModuleKind::ampCab)];
        auto& acAg = coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::ampCab)];
        const bool acActive = frame.coreAmpCabMix > 1.0e-5f;
        if (acActive)
        {
            const float ampBiasDelta = ampBiasSmoothed.getCurrentValue() - 0.5f;
            const float cabAmt = cabinetSmoothed.getCurrentValue();
            const float presAmt = (presenceSmoothed.getCurrentValue() - 0.5f) * 2.0f * 0.6f;
            for (int channel = 0; channel < state.activeChannels; ++channel)
            {
                const auto index = static_cast<std::size_t> (channel);
                float v = voicedFrame[index];
                if (std::abs (ampBiasDelta) > 1.0e-4f)
                {
                    const float biasOff = ampBiasDelta * 0.30f;
                    const float slope = 1.25f;
                    const float shaped = (j37Tanh ((v + biasOff) * slope) - j37Tanh (biasOff * slope)) / slope;
                    v = v + (shaped - v) * frame.coreAmpCabMix;
                }
                if (cabAmt > 1.0e-4f || std::abs (presAmt) > 1.0e-4f)
                {
                    auto& amp = channel == 0 ? ampL : ampR;
                    const float voiced = amp.process (v, cabinetLowCoefficient, cabinetPeakCoefficient,
                                                      presenceCoefficient, presAmt, cabAmt);
                    v = v + (voiced - v) * frame.coreAmpCabMix;
                }
                voicedFrame[index] = v;
            }
        }
        const float acLink = state.coreStLink[static_cast<std::size_t> (mibox::ModuleKind::ampCab)];
        if (acActive && state.activeChannels >= 2 && acLink < 0.999f)
            coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::ampCab)].processSample (
                preAmpCab[0], preAmpCab[1], voicedFrame[0], voicedFrame[1], state.activeChannels, acLink);
        if (acAgOn || acAg.isActive())
        {
            float dummyR = 0.0f;
            acAg.processSample (preAmpCab[0], preAmpCab[1], voicedFrame[0],
                                state.activeChannels >= 2 ? voicedFrame[1] : dummyR,
                                state.activeChannels, acAgOn && acActive, acLink);
        }
    }

    const auto afterSatAndAmp = voicedFrame;
    std::array<float, 2> dcBlockedFrame {};
    for (int channel = 0; channel < state.activeChannels; ++channel)
    {
        const auto index = static_cast<std::size_t> (channel);
        auto& hysteresisMemory = channel == 0 ? hystL : hystR;
        hysteresisMemory[2] = hysteresisMemory[1];
        hysteresisMemory[1] = hysteresisMemory[0];
        hysteresisMemory[0] = voicedFrame[index];

        auto& subharmonic = channel == 0 ? subharmonicL : subharmonicR;
        const float subDepth = subFundamentalSmoothed.getCurrentValue();
        const bool subMonitor = (channel == 0)
                                && subfundMonitorRequested.load (std::memory_order_relaxed);
        const float subInput = (subMonitor && subDepth <= 1.0e-5f && state.activeChannels >= 2)
                                   ? (0.5f * (voicedFrame[0] + voicedFrame[1]))
                                   : voicedFrame[index];
        undertoneOutput[index] = subharmonic.process (subInput, driveAmountSmoothed.getCurrentValue(),
                                                      subDepth, state.engineSampleRate, subMonitor);
        if (channel == 0)
        {
            harmonicAnalyser.analyse (preDriveFrame[0], voicedFrame[0], state.engineSampleRate);
            spectrumAnalyser.process (&voicedFrame[0], 1);
        }

        auto& highFreqMemory = channel == 0 ? highFreqL : highFreqR;
        highFreqMemory[1] += (voicedFrame[index] - highFreqMemory[1]) * toneLpSmoothed.getCurrentValue();
        const float afterTapeLoss = highFreqMemory[1];
        const float dampingCoefficient = state.machine.tapeTypeSwitching
            ? headDampingSwitchSmoothed.getCurrentValue()
            : hfPostSmoothed.getCurrentValue();
        if (state.machine.tapeTypeSwitching)
            hfPostSmoothed.getCurrentValue();
        else
            headDampingSwitchSmoothed.getCurrentValue();
        highFreqMemory[2] += (afterTapeLoss - highFreqMemory[2]) * dampingCoefficient;
        const float dampedLoss = highFreqMemory[2];
        highFreqMemory[0] += (dampedLoss - highFreqMemory[0]) * headGapSmoothed.getCurrentValue();
        const float headLoss = highFreqMemory[0];
        highFreqMemory[1] = afterTapeLoss;

        const float widthTilt = j37dsp::trackWidthTilt (state.trackGeometry.widthScale);
        const float compensation = state.machine.tapeCurve / 1.30f * widthTilt;
        const float shapedLevel = std::abs (voicedFrame[index]);
        const float shaperLoss = juce::jlimit (0.0f, 1.0f,
                                               state.machine.driveCurve * 0.22f * (1.0f - shapedLevel * 0.7f));
        const float driveCompensation = 1.0f + shaperLoss;
        const float compressedBias = headLoss * (1.0f - 0.18f * headLoss * headLoss)
                                   / juce::jmax (0.35f, compensation)
                                   * juce::jlimit (0.8f, 1.35f, driveCompensation);

        auto& hissLowPass = channel == 0 ? hissLowPassL : hissLowPassR;
        const float rawHiss = nextNoise (noiseState) * hissGainSmoothed.getCurrentValue();
        hissLowPass += (rawHiss - hissLowPass) * state.outputStage.hissBandLimit;
        const float bandLimitCompensation =
            1.0f / std::sqrt (juce::jmax (0.05f, state.outputStage.hissBandLimit));
        const float noiseFloor = hissLowPass * bandLimitCompensation
                               * noiseTrimSmoothed.getCurrentValue();
        const float motioned = (compressedBias + noiseFloor)
                               * wowModFrame[index] * flutterModFrame[index] * grainModFrame[index];
        float dcBlocked = processChannelTapeLossesAndPlayback (state, channel, motioned);
        if (frame.coreTapeMix < 0.999999f)
            dcBlocked = afterSatAndAmp[index] + (dcBlocked - afterSatAndAmp[index]) * frame.coreTapeMix;
        dcBlockedFrame[index] = dcBlocked;
    }

    // Tape playback EQ/loss Auto Gain
    {
        const bool tpAgOn = state.coreAutoGainOn[static_cast<std::size_t> (mibox::ModuleKind::tape)]
                            && transport.atSpeed() && frame.coreTapeMix > 1.0e-5f;
        const float tpLink = state.coreStLink[static_cast<std::size_t> (mibox::ModuleKind::tape)];
        if (frame.coreTapeMix > 1.0e-5f && state.activeChannels >= 2 && tpLink < 0.999f)
            tapePlaybackStereoLink.processSample (
                afterSatAndAmp[0], afterSatAndAmp[1], dcBlockedFrame[0], dcBlockedFrame[1],
                state.activeChannels, tpLink);
        if (tpAgOn || tapePlaybackAutoGain.isActive())
        {
            float dummyR = 0.0f;
            tapePlaybackAutoGain.processSample (afterSatAndAmp[0], afterSatAndAmp[1],
                                                dcBlockedFrame[0],
                                                state.activeChannels >= 2 ? dcBlockedFrame[1] : dummyR,
                                                state.activeChannels, tpAgOn, tpLink);
        }
    }

    std::array<float, 2> tapeOutput {};
    for (int channel = 0; channel < state.activeChannels; ++channel)
    {
        const auto index = static_cast<std::size_t> (channel);
        tapeOutput[index] = processChannelDelayAndCrossfade (
            state, channel, dcBlockedFrame[index], machineDryInput[index], frame,
            delayFeedbackWriteFrame, delayWriteFrame);
    }

    // Delay Auto Gain (only when delay tap is engaged)
    {
        const bool delayAgOn = state.coreAutoGainOn[static_cast<std::size_t> (mibox::ModuleKind::delay)]
                               && transport.atSpeed()
                               && frame.coreDelayMix > 1.0e-5f
                               && delaySamplesSmoothed.getCurrentValue() > 0.0f;
        auto& delayAg = coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::delay)];
        const float dlyLink = state.coreStLink[static_cast<std::size_t> (mibox::ModuleKind::delay)];
        if (frame.coreDelayMix > 1.0e-5f && delaySamplesSmoothed.getCurrentValue() > 0.0f
            && state.activeChannels >= 2 && dlyLink < 0.999f)
            coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::delay)].processSample (
                dcBlockedFrame[0], dcBlockedFrame[1], tapeOutput[0], tapeOutput[1],
                state.activeChannels, dlyLink);
        if (delayAgOn || delayAg.isActive())
        {
            float dummyR = 0.0f;
            delayAg.processSample (dcBlockedFrame[0], dcBlockedFrame[1],
                                   tapeOutput[0],
                                   state.activeChannels >= 2 ? tapeOutput[1] : dummyR,
                                   state.activeChannels, delayAgOn, dlyLink);
        }
    }

    std::array<float, 2> outputSignal {};
    std::array<float, 2> machineDry {};
    processPostTapeSyncAndSubfund (state, frame, tapeOutput,
                                   machineDryInput, undertoneOutput,
                                   outputSignal, machineDry);

    if (insertRackEngine.hasActiveMid() && state.activeChannels > 0)
    {
        const int midCh = juce::jmin (2, state.activeChannels);
        float* ptrs[2] { &outputSignal[0], midCh > 1 ? &outputSignal[1] : &outputSignal[0] };
        juce::AudioBuffer<float> midView (ptrs, midCh, 1);
        const int scOff = (activeSidechainBuffer != nullptr && activeSidechainBuffer->getNumSamples() > 0)
                              ? juce::jlimit (0, activeSidechainBuffer->getNumSamples() - 1,
                                              static_cast<int> (static_cast<float> (sample)
                                                                / juce::jmax (1.0f, oversamplingRateFactor)))
                              : 0;
        mibox::ProcessContext midCtx { midView, state.midiMessages, nullptr,
                                       static_cast<double> (state.engineSampleRate),
                                       hostTempoBpm.load (std::memory_order_relaxed),
                                       hostRollingPublished.load (std::memory_order_relaxed),
                                       activeSidechainBuffer,
                                       activeSidechainBuffer != nullptr, scOff };
        insertRackEngine.processMid (midCtx);
    }

    processOutputEffectsAndProtection (state, sample, frame, outputSignal, machineDry);
}

FirstAudioProcessor::SampleFrameControls FirstAudioProcessor::readSampleFrameControls (
    EngineBlockContext& state) noexcept
{
    SampleFrameControls frame;

    frame.inputGain = inputGainSmoothed.getNextValue();
    frame.outputGain = outputGainSmoothed.getCurrentValue();
    frame.loFiModeForFrame = lofiMode;
    frame.currentWidth = widthSmoothed.getCurrentValue();
    frame.mixNow = j37dsp::MixCrossfader::clampMix (mixSmoothed.getCurrentValue());
    frame.mixGains = j37dsp::MixCrossfader::gainsFor (frame.mixNow);
    frame.bypassMix = bypassSmoothed.getCurrentValue();
    frame.deltaMix = deltaListenSmoothed.getCurrentValue();
    frame.driveNow = shaperDriveSmoothed.getCurrentValue();
    frame.asymmetryNow = shaperAsymmetrySmoothed.getCurrentValue();
    frame.diNow = diSmoothed.getCurrentValue();
    frame.diLoadNow = diLoadSmoothed.getCurrentValue();
    frame.diTransformerNow = diTransformerSmoothed.getCurrentValue();
    frame.distortionNow = distortionSmoothed.getCurrentValue();
    frame.preampNow = preampSmoothed.getCurrentValue();
    juce::ignoreUnused (state);

#if ! defined (J37_DSP_HARNESS) && defined (J37_ENABLE_HOTPATH_PROBE)
    ++hotPathSampleCount;
    hotPathThisSampleActive = (frame.mixNow > 1.0e-5f)
                             || (frame.driveNow > 1.0e-5f)
                             || (subFundamentalSmoothed.getCurrentValue() > 1.0e-5f);
#endif

    transport.advanceFrame();
    frame.transport = j37dsp::tapeTransportFrame (transport.platter(),
                                                  transport.spindown,
                                                  state.machine.platterPitchExponent,
                                                  state.platterGateExponent,
                                                  state.machine.loadInducedSpeedError);

    transportRampPublished.store (frame.transport.platterSpeed, std::memory_order_relaxed);
    spindownRampPublished.store (frame.transport.spindown, std::memory_order_relaxed);

    frame.corePreampMix = corePreampMixSmoothed.getNextValue();
    frame.coreDiBoxMix = coreDiBoxMixSmoothed.getNextValue();
    frame.coreTapeMix = coreTapeMixSmoothed.getNextValue();
    for (std::size_t i = 0; i < mibox::saturationFlavorCount; ++i)
        frame.coreSatMix[i] = coreSatMixSmoothers[i].getNextValue();
    frame.coreAmpCabMix = coreAmpCabMixSmoothed.getNextValue();
    frame.coreDelayMix = coreDelayMixSmoothed.getNextValue();
    frame.coreDynamicsMix = coreDynamicsMixSmoothed.getNextValue();
    for (std::size_t i = 0; i < mibox::fxModuleCount; ++i)
        frame.coreFxMix[i] = coreFxMixSmoothers[i].getNextValue();
    frame.coreRiderMix = coreRiderMixSmoothed.getNextValue();
    frame.coreCleanupMix = coreCleanupMixSmoothed.getNextValue();
    frame.coreLimiterMix = coreLimiterMixSmoothed.getNextValue();
    frame.coreClipperMix = coreClipperMixSmoothed.getNextValue();
    frame.coreSubfundMix = coreSubfundMixSmoothed.getNextValue();
    frame.coreGateMix = coreGateMixSmoothed.getNextValue();
    frame.coreUtilityMix = coreUtilityMixSmoothed.getNextValue();
    frame.coreStereoControlMix = coreStereoControlMixSmoothed.getNextValue();
    return frame;
}

float FirstAudioProcessor::processChannelTapeLossesAndPlayback (
    EngineBlockContext& state, int channel, float motioned) noexcept
{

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
    const float dcBlocked = conditioned - dcX + state.outputStage.dcBlockR * dcY;
    dcX = conditioned;
    dcY = dcBlocked;
    return dcBlocked;
}

float FirstAudioProcessor::processChannelDelayAndCrossfade (
    EngineBlockContext& state, int channel, float dcBlocked, float machineDryInputChannel,
    const SampleFrameControls& frame,
    std::array<float, 2>& delayFeedbackWriteFrame,
    std::array<float, 2>& delayWriteFrame) noexcept
{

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
        delayToneCurrent += (state.delay.tone - delayToneCurrent) * state.delay.controlCoefficient;
        delayFeedbackHpRCurrent += (state.delay.feedbackHpR - delayFeedbackHpRCurrent)
                                   * state.delay.controlCoefficient;
    }

    auto& delayHpX = delayHpXState[static_cast<std::size_t> (channel)];
    auto& delayHpY = delayHpYState[static_cast<std::size_t> (channel)];
    delayHpY = delayed - delayHpX + delayFeedbackHpRCurrent * delayHpY;
    delayHpX = delayed;
    const float delayedLowCut = delayHpY;

    auto& damp = delayDampState[static_cast<std::size_t> (channel)];
    float delayCharacter = delayedLowCut;

    if (delayTypeCached == 0)
    {
        damp += (delayedLowCut - damp) * delayDampCoefficient;
        delayCharacter = damp;
    }
    else if (delayTypeCached == 1)
    {
        auto& bbdLow = channel == 0 ? bbdLowL : bbdLowR;
        auto& bbdNoise = channel == 0 ? bbdNoiseStateL : bbdNoiseStateR;

        if (channel == 0 && --bbdCoefficientCountdown <= 0)
        {
            bbdCoefficientCountdown = bbdCoefficientStride;

            const float delaySamplesNow = juce::jmax (1.0f, delaySamplesSmoothed.getCurrentValue());
            const float clockRate = state.engineSampleRate / delaySamplesNow;
            const float bbdBandwidthHz = juce::jlimit (800.0f, 6000.0f, clockRate * 0.22f);
            bbdLowCoefficient = onePoleCoefficientHz (bbdBandwidthHz, state.engineSampleRate);
        }

        bbdLow += (delayedLowCut - bbdLow) * bbdLowCoefficient;

        bbdNoise = bbdNoise * 1664525u + 1013904223u;
        const float clockNoise = delayEnabled
            ? ((static_cast<float> ((bbdNoise >> 8) & 0x00ffffffu)
                * (1.0f / 8388608.0f) - 1.0f) * 0.006f)
            : 0.0f;

        delayCharacter = bbdLow + clockNoise;
        damp = bbdLow;
    }
    else
    {
        damp += (delayedLowCut - damp) * delayDampCoefficient;
        delayCharacter = delayedLowCut;
    }

    auto& delayToneLp = delayToneLpState[static_cast<std::size_t> (channel)];
    delayToneLp += (delayCharacter - delayToneLp) * state.delay.toneCoefficient;
    const float tilt = (delayToneCurrent - 0.5f) * 2.0f;
    const float voiced = delayCharacter + tilt * (delayToneLp - delayCharacter);

    const float delayAmount = delayFeedbackSmoothed.getCurrentValue();
    const float delayTap = voiced * delayAmount;

    if (delayBufferLength > 0)
    {
        auto& feedbackDamp = delayFeedbackDampState[static_cast<std::size_t> (channel)];
        float feedbackSignal = delayCharacter;

        if (state.delay.damp > 1.0e-4f)
        {
            feedbackDamp += (delayCharacter - feedbackDamp)
                            * state.delay.feedbackDampCoefficient;
            feedbackSignal = feedbackDamp;
        }

        const float feedbackAmount = delayAmount * feedbackSignal;
        const float pingPongNow = pingPongSmoothed.getCurrentValue();
        StereoDelayFeedback::accumulate (delayFeedbackWriteFrame, channel,
                                         state.activeChannels, feedbackAmount,
                                         pingPongNow, delayEnabled);
    }

    const float withDelay = (frame.coreDelayMix < 0.999999f)
        ? (dcBlocked + delayTap * frame.coreDelayMix)
        : (dcBlocked + delayTap);

    delayWriteFrame[static_cast<std::size_t> (channel)] = dcBlocked;
    if (channel + 1 == state.activeChannels && delayBufferLength > 0)
        for (int writeChannel = 0; writeChannel < state.activeChannels; ++writeChannel)
            delayBuffer.getWritePointer (writeChannel)[delayWritePosition] =
                delayWriteFrame[static_cast<std::size_t> (writeChannel)]
                + delayFeedbackWriteFrame[static_cast<std::size_t> (writeChannel)];

    float aligned = withDelay;
    stOffsetBuffer.write (channel, withDelay);
    const bool offsetThisChannel = (channel == 1) == state.offsetRightChannel;
    if (offsetThisChannel && state.activeChannels > 1)
        aligned = stOffsetBuffer.readInterpolated (
            channel, stOffsetSamplesSmoothed.getCurrentValue());

    const float wetMix = j37dsp::MixCrossfader::wetLeg (aligned, frame.mixGains,
                                                        frame.transport.platterGate);
    const float dryMix = j37dsp::MixCrossfader::dryLeg (
        machineDryInputChannel, frame.mixGains, frame.transport.platterGate);
    return dryMix + wetMix;
}

void FirstAudioProcessor::processPostTapeSyncAndSubfund (
    EngineBlockContext& state, const SampleFrameControls& frame,
    std::array<float, 2>& tapeOutput,
    const std::array<float, 2>& machineDryInput,
    const std::array<float, 2>& undertoneOutput,
    std::array<float, 2>& outputSignal,
    std::array<float, 2>& machineDry) noexcept
{
    activeRepitchStage().processFrame (tapeOutput, state.activeChannels, frame.transport.platterSpeed);

    if (state.activeChannels == 2)
    {
        const float errorL = subharmonicL.getOctavePhaseError();
        const float errorR = subharmonicR.getOctavePhaseError();

        float octaveError = errorL - errorR;
        if (octaveError > 0.5f)  octaveError -= 1.0f;
        if (octaveError < -0.5f) octaveError += 1.0f;

        if (std::abs (octaveError) > 0.05f)
            subharmonicR.nudgeMasterPhase (-octaveError * 0.02f);
    }

    if (delayBufferLength > 0)
        delayWritePosition = (delayWritePosition + 1) % delayBufferLength;
    stOffsetBuffer.advanceFrame();
    tracksBleedWritePosition = (tracksBleedWritePosition + 1) % tracksBleedBufferLength;

    const float stageGain = 1.0f + (state.outputStage.finalOutputGain - 1.0f) * frame.coreTapeMix;

    for (int channel = 0; channel < state.activeChannels; ++channel)
    {
        const auto index = static_cast<std::size_t> (channel);
        outputSignal[index] = tapeOutput[index] * stageGain;
        machineDry[index] = machineDryInput[index] * stageGain * frame.transport.platterSpeed;
    }

    const auto preSub = outputSignal;
    for (int channel = 0; channel < state.activeChannels; ++channel)
        outputSignal[static_cast<std::size_t> (channel)] +=
            undertoneOutput[static_cast<std::size_t> (channel)] * frame.mixGains.wet
            * frame.coreSubfundMix
            * stageGain * frame.transport.platterSpeed;

    const bool subAgOn = state.coreAutoGainOn[static_cast<std::size_t> (mibox::ModuleKind::subfund)]
                         && transport.atSpeed()
                         && frame.coreSubfundMix > 1.0e-5f
                         && subFundamentalSmoothed.getCurrentValue() > 1.0e-5f;
    auto& subAg = coreAutoGain[static_cast<std::size_t> (mibox::ModuleKind::subfund)];
    const float subLink = state.coreStLink[static_cast<std::size_t> (mibox::ModuleKind::subfund)];
    if (frame.coreSubfundMix > 1.0e-5f && subFundamentalSmoothed.getCurrentValue() > 1.0e-5f
        && state.activeChannels >= 2 && subLink < 0.999f)
        coreStereoLink[static_cast<std::size_t> (mibox::ModuleKind::subfund)].processSample (
            preSub[0], preSub[1], outputSignal[0], outputSignal[1], state.activeChannels, subLink);
    if (subAgOn || subAg.isActive())
    {
        float dummyR = 0.0f;
        subAg.processSample (preSub[0], preSub[1], outputSignal[0],
                             state.activeChannels >= 2 ? outputSignal[1] : dummyR,
                             state.activeChannels, subAgOn, subLink);
    }
}

void FirstAudioProcessor::processOutputEffectsAndProtection (
    EngineBlockContext& state, int sample, const SampleFrameControls& frame,
    std::array<float, 2>& outputSignal, const std::array<float, 2>& machineDry) noexcept
{
    const auto applyCoreSampleAutoGain = [this, &state, &outputSignal] (
        mibox::ModuleKind kind, float preL, float preR, bool stageActive) noexcept
    {
        const auto idx = static_cast<std::size_t> (kind);
        const bool agOn = state.coreAutoGainOn[idx];
        const float stLink = state.coreStLink[idx];
        const bool nativeLinked = (kind == mibox::ModuleKind::rider
                                   || kind == mibox::ModuleKind::limiter
                                   || kind == mibox::ModuleKind::gate);
        if (! nativeLinked && stageActive && state.activeChannels >= 2 && stLink < 0.999f)
            coreStereoLink[idx].processSample (
                preL, preR, outputSignal[0], outputSignal[1], state.activeChannels, stLink);
        auto& ag = coreAutoGain[idx];
        if (! agOn && ! ag.isActive())
            return;
        float dummyR = 0.0f;
        ag.processSample (preL, preR, outputSignal[0],
                          state.activeChannels >= 2 ? outputSignal[1] : dummyR,
                          state.activeChannels, agOn && stageActive, stLink);
    };

    const auto runNeural = [&]() noexcept
    {
        const float neuralMixNow = neuralMixSmoothed.getCurrentValue() * frame.coreAmpCabMix;
        const bool active = neuralMixNow > 1.0e-5f && (neuralL.isActive() || neuralR.isActive());
        const float preL = outputSignal[0];
        const float preR = state.activeChannels >= 2 ? outputSignal[1] : preL;
        if (neuralMixNow > 1.0e-5f)
        {
            for (int channel = 0; channel < state.activeChannels; ++channel)
            {
                const auto idx = static_cast<std::size_t> (channel);
                const float dryN = outputSignal[idx];
                auto& neural = channel == 0 ? neuralL : neuralR;
                if (neural.isActive())
                    outputSignal[idx] = neural.process (dryN, neuralMixNow);
            }
        }
        const auto idx = static_cast<std::size_t> (mibox::ModuleKind::ampCab);
        const bool agOn = state.coreAutoGainOn[idx];
        const float acLink = state.coreStLink[idx];
        if (active && state.activeChannels >= 2 && acLink < 0.999f)
            ampCabNeuralStereoLink.processSample (
                preL, preR, outputSignal[0], outputSignal[1], state.activeChannels, acLink);
        if (agOn || ampCabNeuralAutoGain.isActive())
        {
            float dummyR = 0.0f;
            ampCabNeuralAutoGain.processSample (preL, preR, outputSignal[0],
                                                state.activeChannels >= 2 ? outputSignal[1] : dummyR,
                                                state.activeChannels, agOn && active, acLink);
        }
    };

    const auto runTransient = [&]() noexcept
    {
        const float transientMixNow = transientMixSmoothed.getCurrentValue();
        const float transientAttackNow = transientAttackSmoothed.getCurrentValue();
        const float transientSustainNow = transientSustainSmoothed.getCurrentValue();
        const bool active = transientMixNow > 1.0e-5f
                            && frame.coreDynamicsMix > 1.0e-5f
                            && (std::abs (transientAttackNow) > 1.0e-5f || std::abs (transientSustainNow) > 1.0e-5f);
        const float preL = outputSignal[0];
        const float preR = state.activeChannels >= 2 ? outputSignal[1] : preL;
        if (active)
        {
            for (int channel = 0; channel < state.activeChannels; ++channel)
            {
                auto& shaper = channel == 0 ? transientL : transientR;
                const auto index = static_cast<std::size_t> (channel);
                const float dryT = outputSignal[index];

                const float shaped = shaper.process (dryT,
                                                     transientAttackNow, transientSustainNow,
                                                     transientFastCoefficient,
                                                     transientSlowCoefficient,
                                                     transientGainCoefficient);
                const float wetT = dryT + (shaped - dryT) * transientMixNow;
                outputSignal[index] = (frame.coreDynamicsMix < 0.999999f)
                    ? (dryT + (wetT - dryT) * frame.coreDynamicsMix)
                    : wetT;
            }
        }
        applyCoreSampleAutoGain (mibox::ModuleKind::dynamics, preL, preR, active);
    };

    const auto runFxModule = [&] (mibox::ModuleKind fxKind) noexcept
    {
        if (fxKind == mibox::ModuleKind::fxSpectral)
            return; // handled by session-rate SpectralBlur STFT block stage
        auto& rack = activeFxRack();
        const auto fi = static_cast<std::size_t> (
            static_cast<int> (fxKind) - static_cast<int> (mibox::ModuleKind::fxChorus));
        const float mix = frame.coreFxMix[fi];
        const bool active = rack.isActive() && mix > 1.0e-5f;
        const float preL = outputSignal[0];
        const float preR = state.activeChannels >= 2 ? outputSignal[1] : preL;
        if (active)
        {
            float monoR = state.activeChannels >= 2 ? outputSignal[1] : outputSignal[0];
            float& outR = state.activeChannels >= 2 ? outputSignal[1] : monoR;
            switch (fxKind)
            {
                case mibox::ModuleKind::fxChorus:   rack.processChorus   (outputSignal[0], outR, mix); break;
                case mibox::ModuleKind::fxFlanger:  rack.processFlanger  (outputSignal[0], outR, mix); break;
                case mibox::ModuleKind::fxPhaser:   rack.processPhaser   (outputSignal[0], outR, mix); break;
                case mibox::ModuleKind::fxTremolo:  rack.processTremolo  (outputSignal[0], outR, mix); break;
                case mibox::ModuleKind::fxVibrato:  rack.processVibrato  (outputSignal[0], outR, mix); break;
                case mibox::ModuleKind::fxRotary:   rack.processRotary   (outputSignal[0], outR, mix); break;
                case mibox::ModuleKind::fxWah:      rack.processWah      (outputSignal[0], outR, mix); break;
                case mibox::ModuleKind::fxComb:     rack.processComb     (outputSignal[0], outR, mix); break;
                case mibox::ModuleKind::fxFormant:  rack.processFormant  (outputSignal[0], outR, mix); break;
                case mibox::ModuleKind::fxCrusher:  rack.processCrusher  (outputSignal[0], outR, mix); break;
                case mibox::ModuleKind::fxRingMod:  rack.processRingMod  (outputSignal[0], outR, mix); break;
                case mibox::ModuleKind::fxPitch:    rack.processPitch    (outputSignal[0], outR, mix); break;
                case mibox::ModuleKind::fxVocoder:  rack.processVocoder  (outputSignal[0], outR, mix); break;
                case mibox::ModuleKind::fxGranular: rack.processGranular (outputSignal[0], outR, mix); break;
                case mibox::ModuleKind::fxSpectral:
                case mibox::ModuleKind::tape:
                case mibox::ModuleKind::delay:
                case mibox::ModuleKind::dynamics:
                case mibox::ModuleKind::autotune:
                case mibox::ModuleKind::space:
                case mibox::ModuleKind::vinyl:
                case mibox::ModuleKind::preamp:
                case mibox::ModuleKind::diBox:
                case mibox::ModuleKind::satValve:
                case mibox::ModuleKind::satPentode:
                case mibox::ModuleKind::satTriode:
                case mibox::ModuleKind::satTransistor:
                case mibox::ModuleKind::satTransformer:
                case mibox::ModuleKind::satFold:
                case mibox::ModuleKind::satGlass:
                case mibox::ModuleKind::satDigital:
                case mibox::ModuleKind::ampCab:
                case mibox::ModuleKind::rider:
                case mibox::ModuleKind::cleanup:
                case mibox::ModuleKind::limiter:
                case mibox::ModuleKind::clipper:
                case mibox::ModuleKind::subfund:
                case mibox::ModuleKind::antiResonant:
                case mibox::ModuleKind::gate:
                case mibox::ModuleKind::utility:
                case mibox::ModuleKind::stereoControl:
                case mibox::ModuleKind::exciter:
                case mibox::ModuleKind::unmask:
                case mibox::ModuleKind::vocalVoices:
                case mibox::ModuleKind::masterAutoEq:
                case mibox::ModuleKind::insertEq:
                case mibox::ModuleKind::insertComp:
                case mibox::ModuleKind::insertFilter:
                    break;
            }
        }
        applyCoreSampleAutoGain (fxKind, preL, preR, active);
    };

    const auto runCleanup = [&]() noexcept
    {
        auto& rack = activeFxRack();
        const bool active = rack.isActive() && frame.coreCleanupMix > 1.0e-5f;
        const float preL = outputSignal[0];
        const float preR = state.activeChannels >= 2 ? outputSignal[1] : preL;
        if (active)
        {
            float monoR = state.activeChannels >= 2 ? outputSignal[1] : outputSignal[0];
            float& outR = state.activeChannels >= 2 ? outputSignal[1] : monoR;
            rack.processCleanup (outputSignal[0], outR, frame.coreCleanupMix);
        }
        applyCoreSampleAutoGain (mibox::ModuleKind::cleanup, preL, preR, active);
    };

    const auto runRider = [&]() noexcept
    {
        const float preL = outputSignal[0];
        const float preR = state.activeChannels >= 2 ? outputSignal[1] : preL;
        float monoR = state.activeChannels >= 2 ? outputSignal[1] : outputSignal[0];
        float& outR = state.activeChannels >= 2 ? outputSignal[1] : monoR;
        activeRiderProcessor().processFrame (outputSignal[0], outR, state.activeChannels,
                                             state.riderSettings, frame.coreRiderMix,
                                             state.riderAutoAlpha);
        applyCoreSampleAutoGain (mibox::ModuleKind::rider, preL, preR, frame.coreRiderMix > 1.0e-5f);
    };

    const auto runClipper = [&]() noexcept
    {
        const float preL = outputSignal[0];
        const float preR = state.activeChannels >= 2 ? outputSignal[1] : preL;
        float monoR = state.activeChannels >= 2 ? outputSignal[1] : outputSignal[0];
        float& outR = state.activeChannels >= 2 ? outputSignal[1] : monoR;
        activeClipperProcessor().processFrame (outputSignal[0], outR, state.activeChannels,
                                               state.clipperSettings, frame.coreClipperMix,
                                               state.clipperCoeffs);
        applyCoreSampleAutoGain (mibox::ModuleKind::clipper, preL, preR, frame.coreClipperMix > 1.0e-5f);
    };

    const auto runLimiter = [&]() noexcept
    {
        const float preL = outputSignal[0];
        const float preR = state.activeChannels >= 2 ? outputSignal[1] : preL;
        float monoR = state.activeChannels >= 2 ? outputSignal[1] : outputSignal[0];
        float& outR = state.activeChannels >= 2 ? outputSignal[1] : monoR;
        activeLimiterProcessor().processFrame (outputSignal[0], outR, state.activeChannels,
                                               state.limiterSettings, frame.coreLimiterMix,
                                               state.limiterCoeffs);
        applyCoreSampleAutoGain (mibox::ModuleKind::limiter, preL, preR, frame.coreLimiterMix > 1.0e-5f);
    };

    const auto runGate = [&]() noexcept
    {
        const float preL = outputSignal[0];
        const float preR = state.activeChannels >= 2 ? outputSignal[1] : preL;
        float monoR = state.activeChannels >= 2 ? outputSignal[1] : outputSignal[0];
        float& outR = state.activeChannels >= 2 ? outputSignal[1] : monoR;
        activeGateProcessor().processFrame (outputSignal[0], outR, state.activeChannels,
                                            state.gateSettings, frame.coreGateMix,
                                            state.gateCoeffs);
        applyCoreSampleAutoGain (mibox::ModuleKind::gate, preL, preR, frame.coreGateMix > 1.0e-5f);
    };

    const auto runUtility = [&]() noexcept
    {
        const bool active = frame.coreUtilityMix > 1.0e-5f;
        const float preL = outputSignal[0];
        const float preR = state.activeChannels >= 2 ? outputSignal[1] : preL;
        if (active)
        {
            const float dryL = outputSignal[0];
            const float dryR = state.activeChannels >= 2 ? outputSignal[1] : dryL;
            float wetL = dryL;
            float wetR = dryR;
            activeUtilityProcessor().processFrame (wetL, wetR, state.activeChannels,
                                                   state.utilitySettings, state.utilityCoeffs);
            if (frame.coreUtilityMix < 0.999999f)
            {
                outputSignal[0] = dryL + (wetL - dryL) * frame.coreUtilityMix;
                if (state.activeChannels >= 2)
                    outputSignal[1] = dryR + (wetR - dryR) * frame.coreUtilityMix;
            }
            else
            {
                outputSignal[0] = wetL;
                if (state.activeChannels >= 2)
                    outputSignal[1] = wetR;
            }
        }
        applyCoreSampleAutoGain (mibox::ModuleKind::utility, preL, preR, active);
    };

    const auto runStereoControl = [&]() noexcept
    {
        const bool active = frame.coreStereoControlMix > 1.0e-5f;
        const float preL = outputSignal[0];
        const float preR = state.activeChannels >= 2 ? outputSignal[1] : preL;
        if (active)
        {
            const float dryL = outputSignal[0];
            const float dryR = state.activeChannels >= 2 ? outputSignal[1] : dryL;
            float wetL = dryL;
            float wetR = dryR;
            activeStereoControlProcessor().processFrame (wetL, wetR, state.activeChannels,
                                                         state.stereoControlSettings, state.stereoControlCoeffs);
            if (frame.coreStereoControlMix < 0.999999f)
            {
                outputSignal[0] = dryL + (wetL - dryL) * frame.coreStereoControlMix;
                if (state.activeChannels >= 2)
                    outputSignal[1] = dryR + (wetR - dryR) * frame.coreStereoControlMix;
            }
            else
            {
                outputSignal[0] = wetL;
                if (state.activeChannels >= 2)
                    outputSignal[1] = wetR;
            }
        }
        applyCoreSampleAutoGain (mibox::ModuleKind::stereoControl, preL, preR, active);
    };

    const auto runDither = [&]() noexcept
    {
        if (! state.ditherSettings.enabled)
            return;
        float wetL = outputSignal[0];
        float wetR = state.activeChannels >= 2 ? outputSignal[1] : wetL;
        activeDitherProcessor().processFrame (wetL, wetR, state.activeChannels, state.ditherSettings);
        outputSignal[0] = wetL;
        if (state.activeChannels >= 2)
            outputSignal[1] = wetR;
    };

    const auto runOutputTrimStage = [&]() noexcept
    {
        if (state.activeChannels == 2)
        {
            tracksBleedBuffer[0][static_cast<std::size_t> (tracksBleedWritePosition)]
                = outputSignal[0];
            tracksBleedBuffer[1][static_cast<std::size_t> (tracksBleedWritePosition)]
                = outputSignal[1];

            int bleedReadPosition = tracksBleedWritePosition - state.trackGeometry.bleedDelaySamples;
            if (bleedReadPosition < 0)
                bleedReadPosition += tracksBleedBufferLength;

            const float bleedToLeft  = tracksBleedBuffer[1][static_cast<std::size_t> (bleedReadPosition)];
            const float bleedToRight = tracksBleedBuffer[0][static_cast<std::size_t> (bleedReadPosition)];

            if (j37dsp::MixCrossfader::isOpen (frame.mixNow) && frame.coreTapeMix > 1.0e-5f)
            {
                const auto bleed = j37dsp::trackBleedFrame (outputSignal[0], outputSignal[1],
                                                            bleedToLeft, bleedToRight,
                                                            state.trackGeometry.crosstalk);
                outputSignal[0] = bleed.left;
                outputSignal[1] = bleed.right;
            }

            const float frameMid = outputSignal[0] + outputSignal[1];
            const float frameSide = outputSignal[0] - outputSignal[1];

            antiPhaseProduct = j37dsp::antiPhaseTrackEnergy (
                antiPhaseProduct, j37dsp::antiPhaseFrameEnergy (frameMid, frameSide),
                antiPhaseCoefficient);
            antiPhaseProductMagnitude = j37dsp::antiPhaseTrackMagnitude (
                antiPhaseProductMagnitude, j37dsp::antiPhaseFrameMagnitude (frameMid, frameSide),
                antiPhaseCoefficient);

            const float opposition = j37dsp::antiPhaseOpposition (antiPhaseProduct,
                                                                  antiPhaseProductMagnitude);
            antiPhaseCorrection = j37dsp::antiPhaseEngage (antiPhaseCorrection, opposition,
                                                           antiPhaseCoefficient,
                                                           state.antiPhaseGuardOn);
            antiPhaseAmount.store (state.antiPhaseGuardOn ? antiPhaseCorrection : 0.0f,
                                   std::memory_order_relaxed);

            if (j37dsp::antiPhaseIsEngaged (antiPhaseCorrection)
                && j37dsp::MixCrossfader::isOpen (frame.mixNow))
            {
                antiPhaseGuard.process (outputSignal[0], outputSignal[1],
                                        juce::jlimit (0.0f, 1.0f, antiPhaseCorrection));
            }

            const auto widened = j37dsp::stereoWidthFrame (outputSignal[0], outputSignal[1],
                                                           frame.currentWidth);
            outputSignal[0] = widened.left;
            outputSignal[1] = widened.right;
        }
        else
        {
            antiPhaseCorrection += (0.0f - antiPhaseCorrection) * antiPhaseCoefficient;
            antiPhaseAmount.store (0.0f, std::memory_order_relaxed);
        }

        for (int channel = 0; channel < state.activeChannels; ++channel)
            outputSignal[static_cast<std::size_t> (channel)] *= frame.outputGain;
    };

    if (! customCoreOrderActive.load (std::memory_order_acquire))
    {
        runUtility();
        runNeural();
        runTransient();
        runGate();
        runCleanup();
        for (std::size_t i = 0; i < mibox::fxModuleCount; ++i)
            runFxModule (static_cast<mibox::ModuleKind> (
                static_cast<int> (mibox::ModuleKind::fxChorus) + static_cast<int> (i)));
        runRider();
        runStereoControl();
        runClipper();
        runLimiter();
        runDither();
        runOutputTrimStage();
    }
    else
    {
        // P11 custom free-chain order across in-loop post-tape atomic stages;
        // output tail (LoFi + NaN/Inf sanitizer + Polarity) always runs last.
        for (std::size_t slot = 0; slot < mibox::coreKindCount; ++slot)
        {
            const auto kind = static_cast<mibox::ModuleKind> (
                coreOrderKinds[slot].load (std::memory_order_relaxed));
            if (mibox::isFxModuleKind (kind))
            {
                runFxModule (kind);
                continue;
            }
            switch (kind)
            {
                case mibox::ModuleKind::ampCab:
                    runNeural();
                    break;
                case mibox::ModuleKind::dynamics:
                    runTransient();
                    break;
                case mibox::ModuleKind::cleanup:
                    runCleanup();
                    break;
                case mibox::ModuleKind::rider:
                    runRider();
                    break;
                case mibox::ModuleKind::clipper:
                    runClipper();
                    break;
                case mibox::ModuleKind::limiter:
                    runLimiter();
                    break;
                case mibox::ModuleKind::gate:
                    runGate();
                    break;
                case mibox::ModuleKind::utility:
                    runUtility();
                    break;
                case mibox::ModuleKind::stereoControl:
                    runStereoControl();
                    break;
                case mibox::ModuleKind::subfund:
                case mibox::ModuleKind::antiResonant:
                case mibox::ModuleKind::exciter:
                case mibox::ModuleKind::unmask:
                case mibox::ModuleKind::vocalVoices:
                case mibox::ModuleKind::masterAutoEq:
                case mibox::ModuleKind::tape:
                case mibox::ModuleKind::delay:
                case mibox::ModuleKind::space:
                case mibox::ModuleKind::vinyl:
                case mibox::ModuleKind::autotune:
                case mibox::ModuleKind::preamp:
                case mibox::ModuleKind::diBox:
                case mibox::ModuleKind::satValve:
                case mibox::ModuleKind::satPentode:
                case mibox::ModuleKind::satTriode:
                case mibox::ModuleKind::satTransistor:
                case mibox::ModuleKind::satTransformer:
                case mibox::ModuleKind::satFold:
                case mibox::ModuleKind::satGlass:
                case mibox::ModuleKind::satDigital:
                case mibox::ModuleKind::fxChorus:
                case mibox::ModuleKind::fxFlanger:
                case mibox::ModuleKind::fxPhaser:
                case mibox::ModuleKind::fxTremolo:
                case mibox::ModuleKind::fxVibrato:
                case mibox::ModuleKind::fxRotary:
                case mibox::ModuleKind::fxWah:
                case mibox::ModuleKind::fxComb:
                case mibox::ModuleKind::fxFormant:
                case mibox::ModuleKind::fxSpectral:
                case mibox::ModuleKind::fxCrusher:
                case mibox::ModuleKind::fxRingMod:
                case mibox::ModuleKind::fxPitch:
                case mibox::ModuleKind::fxVocoder:
                case mibox::ModuleKind::fxGranular:
                case mibox::ModuleKind::insertEq:
                case mibox::ModuleKind::insertComp:
                case mibox::ModuleKind::insertFilter:
                    break;
            }
        }
        runDither();
        runOutputTrimStage();
    }

    const bool captureLofiSample = frame.loFiModeForFrame
                                && loFiHoldClock.beginFrame (lofiHoldSamples);

    for (int channel = 0; channel < state.activeChannels; ++channel)
    {
        const auto index = static_cast<std::size_t> (channel);
        auto& destination = state.channelData[index][sample];

        if (machineDryScratch.getNumSamples() > sample && channel < 2)
            machineDryScratch.setSample (channel, sample, machineDry[index] * state.polaritySign);

        float modeProcessed = outputSignal[index];
        if (std::abs (modeProcessed) > 0.985f)
            state.meters.clippingThisBlock = true;

        if (lofiMode)
        {
            auto& lofiLow = channel == 0 ? lofiLowL : lofiLowR;
            auto& lofiHold = channel == 0 ? lofiHoldL : lofiHoldR;
            lofiLow += (modeProcessed - lofiLow) * lofiLowCoefficient;
            if (captureLofiSample)
                lofiHold = lofiLow;
            modeProcessed = lofiHold;
        }

        const auto safeOut = std::isfinite (modeProcessed) ? modeProcessed : 0.0f;
        const auto limitedOut = safeOut * state.polaritySign;
        destination = limitedOut;
        state.meters.outputPeak = juce::jmax (state.meters.outputPeak, std::abs (limitedOut));
        state.meters.outputSquares += static_cast<double> (limitedOut) * limitedOut;
        vuAverage += (std::abs (limitedOut) - vuAverage) * state.meters.vuBallisticCoefficient;
    }

    updateSampleLoudnessMeters (state, sample);
}

void FirstAudioProcessor::updateSampleLoudnessMeters (EngineBlockContext& state, int sample) noexcept
{
    if (state.activeChannels == 2)
    {
        state.meters.currentLufs = outputLoudness.processFrame (state.channelData[0][sample],
                                                                state.channelData[1][sample],
                                                                state.meters.outputLoudnessCoefficient);
        state.meters.currentInputLufs = inputLoudness.processFrame (state.meters.inputChainHistory[0],
                                                                    state.meters.inputChainHistory[1],
                                                                    state.meters.inputLoudnessCoefficient);
    }
    else if (state.activeChannels == 1)
    {
        state.meters.currentLufs = outputLoudness.processFrame (state.channelData[0][sample],
                                                                state.channelData[0][sample],
                                                                state.meters.outputLoudnessCoefficient);
        state.meters.currentInputLufs = inputLoudness.processFrame (state.meters.inputChainHistory[0],
                                                                    state.meters.inputChainHistory[0],
                                                                    state.meters.inputLoudnessCoefficient);
    }
}
