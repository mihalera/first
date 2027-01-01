// =============================================================================
//  Mix Box modular insert engine (P6 / P6b / P6c).
//
//  Owns a persistent keyed pool of 6 MixNode-wrapped insert stages
//  (3 types x 2 launch instances: EQ, COMP, FILTER) and
//  three GraphSwapController zones (PRE, MID, POST).
//
//  Real-time guarantees:
//    * All nodes, delay lines, biquads, and fade buffers are allocated in
//      prepare() off the audio thread.
//    * Changing one zone reuses existing pool nodes so unrelated states are
//      never reset.
//    * Empty zones short-circuit on a single atomic bool (bit-exact bypass).
// =============================================================================
#pragma once

#include "DSP/Fx/FxDynamics.h"
#include "DSP/MultibandDynamics.h"
#include "DSP/ParametricEq.h"
#include "DSP/StandardCompressor.h"
#include "Graph/ChainModel.h"
#include "Graph/ChainNode.h"
#include "Graph/GraphSwapController.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace mibox
{
    struct InsertCompParams
    {
        float thresholdDb = -18.0f;
        float ratio = 2.0f;
        float attackMs = 10.0f;
        float releaseMs = 100.0f;
        float makeupDb = 0.0f;
        float upward = 0.0f;
        int mode = 0; // 0=VCA, 1=FET, 2=Opto, 3=Tube, 4=Bus, 5=Clean, 6=Multiband, 7=OTT
        float kneeDb = 3.0f;
        float lookaheadMs = 0.0f;
        float scHpfHz = 0.0f;
        bool externalSidechain = false;
        float inputDb = 0.0f;
        float peakRed = 0.0f;
        float emphasis = 0.0f;
        bool optoLimit = false;
        int fetRatioIdx = 0;
        int tubeTcIdx = 0;
        int busRatioIdx = 1;
        int busAttackIdx = 4;
        int busReleaseIdx = 4;
        bool autoRelease = false;
        float mbRangeDb = 24.0f;
        float ottTimePct = 100.0f;
        float ottDownPct = 50.0f;
        float ottLowDb = 0.0f;
        float ottMidDb = 0.0f;
        float ottHighDb = 0.0f;
        float stereoLink01 = 1.0f;
    };

    struct InsertFilterParams
    {
        float cutoffHz = 20000.0f;
        float resonance = 0.707f;
        int mode = 0; // 0 = LP, 1 = HP, 2 = BP
    };

    class ParametricEqNode final : public ChainNode
    {
    public:
        // Single-writer wait-free triple buffer (eliminates data race between
        // parameter updates and process()).
        void setParams (const ParametricEqParams& next) noexcept
        {
            paramSlots[static_cast<std::size_t> (writerSlot)] = next;
            const std::uint32_t publish = static_cast<std::uint32_t> (writerSlot) | 0x4u;
            const std::uint32_t prev = publishedSlotState.exchange (publish, std::memory_order_acq_rel);
            writerSlot = static_cast<int> (prev & 0x3u);
        }

        void prepare (double sr, int, int) override
        {
            sampleRate = sr > 0.0 ? sr : 48000.0;
            eq.prepare (sampleRate);
            consumePublishedParams (true);
        }

        void setSampleRate (double sr) noexcept
        {
            const double next = sr > 0.0 ? sr : 48000.0;
            if (std::abs (next - sampleRate) < 1.0)
                return;
            sampleRate = next;
            eq.setSampleRate (sampleRate);
        }

        void reset() noexcept override { eq.reset(); }

        void process (ProcessContext& ctx) noexcept override
        {
            if (std::abs (ctx.engineSampleRate - sampleRate) > 1.0)
                setSampleRate (ctx.engineSampleRate);
            consumePublishedParams (false);
            if (ctx.sidechainConnected && ctx.sidechain != nullptr && ctx.sidechain->getNumChannels() > 0)
            {
                eq.processBlock (ctx.audio.getArrayOfWritePointers(),
                                 ctx.audio.getNumChannels(),
                                 ctx.audio.getNumSamples(),
                                 ctx.sidechain->getArrayOfReadPointers(),
                                 ctx.sidechain->getNumChannels(),
                                 ctx.sidechain->getNumSamples(),
                                 ctx.sidechainOffset);
            }
            else
            {
                eq.processBlock (ctx.audio.getArrayOfWritePointers(),
                                 ctx.audio.getNumChannels(),
                                 ctx.audio.getNumSamples());
            }
            for (std::size_t b = 0; b < maxEqBands; ++b)
                liveDynGainDb[b].store (eq.getLiveDynGainDb (b), std::memory_order_relaxed);
        }

        std::array<float, maxEqBands> getLiveDynGainDb() const noexcept
        {
            std::array<float, maxEqBands> out {};
            for (std::size_t b = 0; b < maxEqBands; ++b)
                out[b] = liveDynGainDb[b].load (std::memory_order_relaxed);
            return out;
        }

    private:
        void consumePublishedParams (bool snapImmediate) noexcept
        {
            const std::uint32_t state = publishedSlotState.load (std::memory_order_acquire);
            if ((state & 0x4u) != 0u)
            {
                const std::uint32_t prev = publishedSlotState.exchange (
                    static_cast<std::uint32_t> (readerSlot), std::memory_order_acq_rel);
                readerSlot = static_cast<int> (prev & 0x3u);
                eq.setParams (paramSlots[static_cast<std::size_t> (readerSlot)], snapImmediate);
            }
            else if (snapImmediate)
            {
                eq.setParams (paramSlots[static_cast<std::size_t> (readerSlot)], true);
            }
        }

        double sampleRate = 48000.0;
        ParametricEq eq;
        std::array<ParametricEqParams, 3> paramSlots {
            ParametricEqParams::makeDefault(),
            ParametricEqParams::makeDefault(),
            ParametricEqParams::makeDefault()
        };
        int writerSlot = 1;
        int readerSlot = 2;
        std::atomic<std::uint32_t> publishedSlotState { 0u };
        std::array<std::atomic<float>, maxEqBands> liveDynGainDb {};
    };

    class InsertCompNode final : public ChainNode
    {
    public:
        void setParams (const InsertCompParams& next) noexcept
        {
            thresholdDb.store (next.thresholdDb, std::memory_order_relaxed);
            ratio.store (next.ratio, std::memory_order_relaxed);
            attackMs.store (next.attackMs, std::memory_order_relaxed);
            releaseMs.store (next.releaseMs, std::memory_order_relaxed);
            makeupDb.store (next.makeupDb, std::memory_order_relaxed);
            upward.store (juce::jlimit (0.0f, 1.0f, next.upward), std::memory_order_relaxed);
            const int m = juce::jlimit (0, 7, next.mode);
            compMode.store (m, std::memory_order_relaxed);
            kneeDb.store (juce::jlimit (0.0f, 24.0f, next.kneeDb), std::memory_order_relaxed);
            const float la = juce::jlimit (0.0f, 5.0f, next.lookaheadMs);
            lookaheadMs.store (la, std::memory_order_relaxed);
            scHpfHz.store (juce::jlimit (0.0f, 400.0f, next.scHpfHz), std::memory_order_relaxed);
            externalSc.store (next.externalSidechain, std::memory_order_relaxed);
            inputDb.store (juce::jlimit (-12.0f, 24.0f, next.inputDb), std::memory_order_relaxed);
            peakRed.store (juce::jlimit (0.0f, 100.0f, next.peakRed), std::memory_order_relaxed);
            emphasis.store (juce::jlimit (0.0f, 100.0f, next.emphasis), std::memory_order_relaxed);
            optoLimit.store (next.optoLimit, std::memory_order_relaxed);
            fetRatioIdx.store (juce::jlimit (0, 4, next.fetRatioIdx), std::memory_order_relaxed);
            tubeTcIdx.store (juce::jlimit (0, 5, next.tubeTcIdx), std::memory_order_relaxed);
            busRatioIdx.store (juce::jlimit (0, 2, next.busRatioIdx), std::memory_order_relaxed);
            busAttackIdx.store (juce::jlimit (0, 5, next.busAttackIdx), std::memory_order_relaxed);
            busReleaseIdx.store (juce::jlimit (0, 4, next.busReleaseIdx), std::memory_order_relaxed);
            autoRelease.store (next.autoRelease, std::memory_order_relaxed);
            mbRangeDb.store (juce::jlimit (0.0f, 24.0f, next.mbRangeDb), std::memory_order_relaxed);
            ottTimePct.store (juce::jlimit (25.0f, 400.0f, next.ottTimePct), std::memory_order_relaxed);
            ottDownPct.store (juce::jlimit (0.0f, 100.0f, next.ottDownPct), std::memory_order_relaxed);
            ottLowDb.store (juce::jlimit (-12.0f, 12.0f, next.ottLowDb), std::memory_order_relaxed);
            ottMidDb.store (juce::jlimit (-12.0f, 12.0f, next.ottMidDb), std::memory_order_relaxed);
            ottHighDb.store (juce::jlimit (-12.0f, 12.0f, next.ottHighDb), std::memory_order_relaxed);
            stereoLink01.store (juce::jlimit (0.0f, 1.0f, next.stereoLink01), std::memory_order_relaxed);
            activeLatency.store (
                m == 5 ? StereoCompressor::lookaheadSamplesFor (static_cast<double> (sampleRate), la) : 0,
                std::memory_order_relaxed);
        }

        int latencySamples() const noexcept override
        {
            return activeLatency.load (std::memory_order_relaxed);
        }

        void setMultibandConfig (const j37dsp::MultibandDynamics::ExtendedConfig& next) noexcept
        {
            mbLastWritten = next;
            mbConfigSlots[static_cast<std::size_t> (mbWriterSlot)] = next;
            const std::uint32_t publish = static_cast<std::uint32_t> (mbWriterSlot) | 0x4u;
            const std::uint32_t prev = mbPublishedState.exchange (publish, std::memory_order_acq_rel);
            mbWriterSlot = static_cast<int> (prev & 0x3u);
        }

        j37dsp::MultibandDynamics::ExtendedConfig getMultibandConfig() const noexcept
        {
            return mbLastWritten;
        }

        void prepare (double sr, int, int) override
        {
            sampleRate = sr > 0.0 ? static_cast<float> (sr) : 48000.0f;
            stereoComp.prepare (static_cast<double> (sampleRate));
            updateRateCoefficients();
            consumeMbConfig();
            reset();
        }

        void setSampleRate (double sr) noexcept
        {
            const float next = sr > 0.0 ? static_cast<float> (sr) : 48000.0f;
            if (std::abs (next - sampleRate) < 1.0f)
                return;
            sampleRate = next;
            stereoComp.prepare (static_cast<double> (sampleRate));
            updateRateCoefficients();
        }

        void reset() noexcept override
        {
            stereoComp.reset();
            multibandEngine.reset();
            upwardDetector.reset();
            upwardGain = 1.0f;
            lastGainReductionDb.store (0.0f, std::memory_order_relaxed);
            for (auto& g : lastBandGrDb)
                g.store (0.0f, std::memory_order_relaxed);
            for (auto& lv : lastBandInputDb)
                lv.store (-90.0f, std::memory_order_relaxed);
        }

        float getLastGainReductionDb() const noexcept
        {
            return lastGainReductionDb.load (std::memory_order_relaxed);
        }

        std::array<float, j37dsp::MultibandDynamics::maxBands> getLastBandGrDb() const noexcept
        {
            std::array<float, j37dsp::MultibandDynamics::maxBands> out {};
            for (std::size_t b = 0; b < out.size(); ++b)
                out[b] = lastBandGrDb[b].load (std::memory_order_relaxed);
            return out;
        }

        std::array<float, j37dsp::MultibandDynamics::maxBands> getLastBandInputDb() const noexcept
        {
            std::array<float, j37dsp::MultibandDynamics::maxBands> out {};
            for (std::size_t b = 0; b < out.size(); ++b)
                out[b] = lastBandInputDb[b].load (std::memory_order_relaxed);
            return out;
        }

        void process (ProcessContext& ctx) noexcept override
        {
            if (std::abs (static_cast<float> (ctx.engineSampleRate) - sampleRate) > 1.0f)
                setSampleRate (ctx.engineSampleRate);

            const int n = ctx.audio.getNumSamples();
            const int chs = juce::jmin (2, ctx.audio.getNumChannels());
            if (n <= 0 || chs <= 0)
                return;

            const float thr = thresholdDb.load (std::memory_order_relaxed);
            const float rat = juce::jlimit (1.0f, 20.0f, ratio.load (std::memory_order_relaxed));
            const float att = attackMs.load (std::memory_order_relaxed);
            const float rel = releaseMs.load (std::memory_order_relaxed);
            const float mk = makeupDb.load (std::memory_order_relaxed);
            const float up = juce::jlimit (0.0f, 1.0f, upward.load (std::memory_order_relaxed));
            const int modeVal = juce::jlimit (0, 7, compMode.load (std::memory_order_relaxed));
            const bool isMultiband = (modeVal == 6);
            const bool isOtt = (modeVal == 7);
            const float kn = juce::jlimit (0.0f, 24.0f, kneeDb.load (std::memory_order_relaxed));
            const float la = juce::jlimit (0.0f, 5.0f, lookaheadMs.load (std::memory_order_relaxed));
            const float hp = juce::jlimit (0.0f, 400.0f, scHpfHz.load (std::memory_order_relaxed));
            const float inDb = juce::jlimit (-12.0f, 24.0f, inputDb.load (std::memory_order_relaxed));
            const float pr = juce::jlimit (0.0f, 100.0f, peakRed.load (std::memory_order_relaxed));
            const float emph = juce::jlimit (0.0f, 100.0f, emphasis.load (std::memory_order_relaxed));
            const bool optoLim = optoLimit.load (std::memory_order_relaxed);
            const int fetIdx = juce::jlimit (0, 4, fetRatioIdx.load (std::memory_order_relaxed));
            const int tubeIdx = juce::jlimit (0, 5, tubeTcIdx.load (std::memory_order_relaxed));
            const int bRatIdx = juce::jlimit (0, 2, busRatioIdx.load (std::memory_order_relaxed));
            const int bAttIdx = juce::jlimit (0, 5, busAttackIdx.load (std::memory_order_relaxed));
            const int bRelIdx = juce::jlimit (0, 4, busReleaseIdx.load (std::memory_order_relaxed));
            const bool autoRel = autoRelease.load (std::memory_order_relaxed);
            const float mbRng = juce::jlimit (0.0f, 24.0f, mbRangeDb.load (std::memory_order_relaxed));
            const float ottT = juce::jlimit (25.0f, 400.0f, ottTimePct.load (std::memory_order_relaxed));
            const float ottDn = juce::jlimit (0.0f, 100.0f, ottDownPct.load (std::memory_order_relaxed));
            const float ottL = juce::jlimit (-12.0f, 12.0f, ottLowDb.load (std::memory_order_relaxed));
            const float ottM = juce::jlimit (-12.0f, 12.0f, ottMidDb.load (std::memory_order_relaxed));
            const float ottH = juce::jlimit (-12.0f, 12.0f, ottHighDb.load (std::memory_order_relaxed));

            activeLatency.store (
                modeVal == 5 ? StereoCompressor::lookaheadSamplesFor (static_cast<double> (sampleRate), la) : 0,
                std::memory_order_relaxed);

            static constexpr StereoCompressor::Topology modeToTopo[6] {
                StereoCompressor::Topology::vca,
                StereoCompressor::Topology::fet,
                StereoCompressor::Topology::opto,
                StereoCompressor::Topology::tube,
                StereoCompressor::Topology::bus,
                StereoCompressor::Topology::clean
            };
            const auto topo = modeToTopo[juce::jlimit (0, 5, modeVal)];

            if ((modeVal == 0 || modeVal == 5) && rat <= 1.0001f && std::abs (mk) < 1.0e-4f
                && std::abs (inDb) < 1.0e-4f && up <= 1.0e-5f
                && std::abs (upwardGain - 1.0f) < 1.0e-4f && la <= 1.0e-4f)
            {
                lastGainReductionDb.store (0.0f, std::memory_order_relaxed);
                for (auto& g : lastBandGrDb)
                    g.store (0.0f, std::memory_order_relaxed);
                return;
            }

            const bool useExtSc = externalSc.load (std::memory_order_relaxed)
                               && ctx.sidechainConnected
                               && ctx.sidechain != nullptr
                               && ctx.sidechain->getNumChannels() > 0;
            const int scChs = useExtSc ? ctx.sidechain->getNumChannels() : 0;
            const int scTotal = useExtSc ? ctx.sidechain->getNumSamples() : 0;
            const int scOff = useExtSc ? juce::jlimit (0, scTotal, ctx.sidechainOffset) : 0;
            const int scLen = useExtSc ? (scTotal - scOff) : 0;
            const float* scPtrL = (useExtSc && scLen > 0) ? (ctx.sidechain->getReadPointer (0) + scOff) : nullptr;
            const float* scPtrR = (useExtSc && scLen > 0)
                                      ? ((scChs > 1 ? ctx.sidechain->getReadPointer (1) : ctx.sidechain->getReadPointer (0)) + scOff)
                                      : nullptr;

            if (isMultiband || isOtt)
            {
                consumeMbConfig();
                const float linkVal = stereoLink01.load (std::memory_order_relaxed);
                const auto ms = j37dsp::MultibandDynamics::buildSettingsFromExtended (
                    mbConfigSlots[static_cast<std::size_t> (mbReaderSlot)],
                    isOtt, thr, rat, att, rel, kn, mbRng, up, inDb, mk,
                    ottT, ottDn, ottL, ottM, ottH, linkVal);

                auto* dL = ctx.audio.getWritePointer (0);
                auto* dR = (chs > 1) ? ctx.audio.getWritePointer (1) : nullptr;
                const bool alignedSc = (useExtSc && scLen == n);
                multibandEngine.processBlock (dL, dR, n, ms,
                                              alignedSc ? scPtrL : nullptr,
                                              alignedSc ? scPtrR : nullptr);
                float minGr = 0.0f;
                for (std::size_t b = 0; b < j37dsp::MultibandDynamics::maxBands; ++b)
                {
                    const bool activeBand = (b < static_cast<std::size_t> (ms.numBands));
                    const float val = activeBand ? multibandEngine.getBandGainDb (b) : 0.0f;
                    const float inVal = activeBand ? multibandEngine.getBandInputDb (b) : -90.0f;
                    lastBandGrDb[b].store (val, std::memory_order_relaxed);
                    lastBandInputDb[b].store (inVal, std::memory_order_relaxed);
                    if (val < minGr)
                        minGr = val;
                }
                lastGainReductionDb.store (minGr, std::memory_order_relaxed);
                return;
            }

            StereoCompressor::Settings cs {};
            cs.topology = topo;
            cs.makeupDb = mk;
            cs.scHpfHz = hp;
            cs.stereoLink01 = stereoLink01.load (std::memory_order_relaxed);

            switch (modeVal)
            {
                case 0: // VCA (dbx 160 / API 2500)
                    cs.thresholdDb = thr;
                    cs.ratio = rat;
                    cs.attackMs = att;
                    cs.releaseMs = rel;
                    cs.kneeDb = kn;
                    cs.channelMode = StereoCompressor::ChannelMode::linked;
                    break;
                case 1: // FET (1176 LN)
                {
                    static constexpr float fetRatios[5] { 4.0f, 8.0f, 12.0f, 20.0f, 20.0f };
                    cs.allButtons = (fetIdx == 4);
                    cs.inputDb = inDb;
                    cs.thresholdDb = cs.allButtons ? -24.0f : -18.0f;
                    cs.ratio = fetRatios[fetIdx];
                    cs.attackMs = 0.02f + (std::clamp (att, 0.1f, 100.0f) - 0.1f) / 99.9f * 0.78f;
                    cs.releaseMs = 50.0f + (std::clamp (rel, 10.0f, 1000.0f) - 10.0f) / 990.0f * 1050.0f;
                    cs.kneeDb = cs.allButtons ? 0.5f : 1.5f;
                    cs.channelMode = StereoCompressor::ChannelMode::linked;
                    break;
                }
                case 2: // OPTO (LA-2A)
                    cs.thresholdDb = -48.0f * (pr * 0.01f);
                    cs.ratio = optoLim ? 10.0f : 3.0f;
                    cs.attackMs = 10.0f;
                    cs.releaseMs = 60.0f;
                    cs.kneeDb = optoLim ? 4.0f : 8.0f;
                    cs.scEmphasis01 = emph * 0.01f;
                    cs.autoRelease = true;
                    cs.channelMode = StereoCompressor::ChannelMode::linked;
                    break;
                case 3: // TUBE (Fairchild 670 / Vari-Mu)
                {
                    static constexpr float tubeAtt[6] { 0.2f, 0.2f, 0.4f, 0.8f, 0.4f, 0.8f };
                    static constexpr float tubeRel[6] { 300.0f, 800.0f, 2000.0f, 5000.0f, 400.0f, 1200.0f };
                    cs.inputDb = inDb;
                    cs.thresholdDb = thr;
                    cs.ratio = 8.0f;
                    cs.attackMs = tubeAtt[tubeIdx];
                    cs.releaseMs = tubeRel[tubeIdx];
                    cs.autoRelease = (tubeIdx >= 4);
                    cs.kneeDb = 6.0f;
                    cs.channelMode = StereoCompressor::ChannelMode::linked;
                    break;
                }
                case 4: // BUS (SSL 4000 G-Bus)
                {
                    static constexpr float busRatios[3] { 2.0f, 4.0f, 10.0f };
                    static constexpr float busAttacks[6] { 0.1f, 0.3f, 1.0f, 3.0f, 10.0f, 30.0f };
                    static constexpr float busReleases[5] { 100.0f, 300.0f, 600.0f, 1200.0f, 100.0f };
                    cs.thresholdDb = thr;
                    cs.ratio = busRatios[bRatIdx];
                    cs.attackMs = busAttacks[bAttIdx];
                    cs.releaseMs = busReleases[bRelIdx];
                    cs.autoRelease = (bRelIdx == 4);
                    cs.kneeDb = 2.0f;
                    cs.channelMode = StereoCompressor::ChannelMode::linked;
                    break;
                }
                case 5: // CLEAN (Pro-C 2 Clean)
                default:
                    cs.thresholdDb = thr;
                    cs.ratio = rat;
                    cs.attackMs = att;
                    cs.releaseMs = rel;
                    cs.kneeDb = kn;
                    cs.lookaheadMs = la;
                    cs.autoRelease = autoRel;
                    cs.channelMode = StereoCompressor::ChannelMode::linked;
                    break;
            }

            if (std::abs (cs.attackMs - cachedAttackMs) > 1.0e-3f
                || std::abs (cs.releaseMs - cachedReleaseMs) > 1.0e-3f
                || std::abs (cs.makeupDb - cachedMakeupDb) > 1.0e-4f
                || std::abs (cs.inputDb - cachedInputDb) > 1.0e-4f
                || std::abs (cs.kneeDb - cachedKneeDb) > 1.0e-3f
                || std::abs (cs.lookaheadMs - cachedLookaheadMs) > 1.0e-3f
                || std::abs (cs.scHpfHz - cachedScHpfHz) > 0.1f
                || std::abs (cs.scEmphasis01 - cachedScEmph01) > 1.0e-4f
                || cs.autoRelease != cachedAutoRelease
                || cs.allButtons != cachedAllButtons
                || static_cast<int> (topo) != cachedTopology)
            {
                cachedAttackMs = cs.attackMs;
                cachedReleaseMs = cs.releaseMs;
                cachedMakeupDb = cs.makeupDb;
                cachedInputDb = cs.inputDb;
                cachedKneeDb = cs.kneeDb;
                cachedLookaheadMs = cs.lookaheadMs;
                cachedScHpfHz = cs.scHpfHz;
                cachedScEmph01 = cs.scEmphasis01;
                cachedAutoRelease = cs.autoRelease;
                cachedAllButtons = cs.allButtons;
                cachedTopology = static_cast<int> (topo);
                cachedStereoCoeffs = StereoCompressor::computeBlockCoeffs (
                    static_cast<double> (sampleRate), cs);
            }

            auto* dL = ctx.audio.getWritePointer (0);
            auto* dR = (chs > 1) ? ctx.audio.getWritePointer (1) : nullptr;
            float minGainLin = 1.0f;
            for (int i = 0; i < n; ++i)
            {
                float l = std::isfinite (dL[i]) ? dL[i] : 0.0f;
                float r = (dR != nullptr) ? (std::isfinite (dR[i]) ? dR[i] : 0.0f) : l;
                if (useExtSc && scLen > 0)
                {
                    const int scIdx = (scLen != n)
                                          ? std::min ((i * scLen) / n, scLen - 1)
                                          : i;
                    stereoComp.processFrame (l, r, chs, cs, cachedStereoCoeffs,
                                             scPtrL[scIdx], scPtrR[scIdx], true);
                }
                else
                {
                    stereoComp.processFrame (l, r, chs, cs, cachedStereoCoeffs);
                }
                minGainLin = std::min (minGainLin, stereoComp.getLastGainLin());

                if (up > 1.0e-5f || std::abs (upwardGain - 1.0f) > 1.0e-4f)
                {
                    const float peak = std::max (std::abs (l), std::abs (r));
                    upwardDetector.process (peak);
                    float targetGain = 1.0f;
                    if (up > 1.0e-5f)
                    {
                        const float levelDb = j37math::fastGainToDb (
                            std::max (upwardDetector.value(), 1.0e-9f), -100.0f);
                        const float floorGate = std::clamp ((levelDb + 72.0f) / 12.0f, 0.0f, 1.0f);
                        const float deficit = std::clamp (-30.0f - levelDb, 0.0f, 18.0f) * floorGate;
                        targetGain = j37math::fastDbToGain (deficit * up);
                    }
                    const float coeff = (targetGain < upwardGain) ? upwardAttackCoeff : upwardReleaseCoeff;
                    upwardGain += (targetGain - upwardGain) * coeff;
                    upwardGain = j37dsp::fx::flushDenormal (upwardGain);
                    l *= upwardGain;
                    r *= upwardGain;
                }

                dL[i] = l;
                if (dR != nullptr)
                    dR[i] = r;
            }
            lastGainReductionDb.store (
                j37math::fastGainToDb (std::max (minGainLin, 1.0e-6f), -60.0f),
                std::memory_order_relaxed);
        }

    private:
        void consumeMbConfig() noexcept
        {
            const std::uint32_t state = mbPublishedState.load (std::memory_order_acquire);
            if ((state & 0x4u) != 0u)
            {
                const std::uint32_t prev = mbPublishedState.exchange (
                    static_cast<std::uint32_t> (mbReaderSlot), std::memory_order_acq_rel);
                mbReaderSlot = static_cast<int> (prev & 0x3u);
            }
        }

        void updateRateCoefficients() noexcept
        {
            multibandEngine.prepare (static_cast<double> (sampleRate));
            upwardDetector.setTimes (20.0f, 200.0f, static_cast<double> (sampleRate));
            upwardAttackCoeff = 1.0f - std::exp (-1.0f / (0.003f * sampleRate));
            upwardReleaseCoeff = 1.0f - std::exp (-1.0f / (0.200f * sampleRate));
            StereoCompressor::Settings cs {};
            cs.attackMs = cachedAttackMs;
            cs.releaseMs = cachedReleaseMs;
            cs.makeupDb = cachedMakeupDb;
            cs.inputDb = cachedInputDb;
            cs.kneeDb = cachedKneeDb;
            cs.lookaheadMs = cachedLookaheadMs;
            cs.scHpfHz = cachedScHpfHz;
            cs.scEmphasis01 = cachedScEmph01;
            cs.autoRelease = cachedAutoRelease;
            cs.allButtons = cachedAllButtons;
            cs.topology = static_cast<StereoCompressor::Topology> (cachedTopology);
            cachedStereoCoeffs = StereoCompressor::computeBlockCoeffs (
                static_cast<double> (sampleRate), cs);
        }

        float sampleRate = 48000.0f;
        StereoCompressor stereoComp;
        StereoCompressor::BlockCoeffs cachedStereoCoeffs {};
        float cachedAttackMs = 10.0f;
        float cachedReleaseMs = 100.0f;
        float cachedMakeupDb = 0.0f;
        float cachedInputDb = 0.0f;
        float cachedKneeDb = 3.0f;
        float cachedLookaheadMs = 0.0f;
        float cachedScHpfHz = 0.0f;
        float cachedScEmph01 = 0.0f;
        bool cachedAutoRelease = false;
        bool cachedAllButtons = false;
        int cachedTopology = 0;
        j37dsp::MultibandDynamics multibandEngine;
        j37dsp::fx::EnvelopeFollower upwardDetector;
        float upwardAttackCoeff = 0.007f;
        float upwardReleaseCoeff = 0.0001f;
        float upwardGain = 1.0f;
        std::atomic<int> activeLatency { 0 };
        std::atomic<float> lastGainReductionDb { 0.0f };
        std::array<std::atomic<float>, j37dsp::MultibandDynamics::maxBands> lastBandGrDb {};
        std::array<std::atomic<float>, j37dsp::MultibandDynamics::maxBands> lastBandInputDb {
            -90.0f, -90.0f, -90.0f, -90.0f, -90.0f, -90.0f
        };
        std::array<j37dsp::MultibandDynamics::ExtendedConfig, 3> mbConfigSlots {};
        int mbWriterSlot = 1;
        int mbReaderSlot = 2;
        std::atomic<std::uint32_t> mbPublishedState { 0u };
        j37dsp::MultibandDynamics::ExtendedConfig mbLastWritten {};
        std::atomic<float> thresholdDb { -18.0f };
        std::atomic<float> ratio { 2.0f };
        std::atomic<float> attackMs { 10.0f };
        std::atomic<float> releaseMs { 100.0f };
        std::atomic<float> makeupDb { 0.0f };
        std::atomic<float> upward { 0.0f };
        std::atomic<int> compMode { 0 };
        std::atomic<float> kneeDb { 3.0f };
        std::atomic<float> lookaheadMs { 0.0f };
        std::atomic<float> scHpfHz { 0.0f };
        std::atomic<bool> externalSc { false };
        std::atomic<float> inputDb { 0.0f };
        std::atomic<float> peakRed { 0.0f };
        std::atomic<float> emphasis { 0.0f };
        std::atomic<bool> optoLimit { false };
        std::atomic<int> fetRatioIdx { 0 };
        std::atomic<int> tubeTcIdx { 0 };
        std::atomic<int> busRatioIdx { 1 };
        std::atomic<int> busAttackIdx { 4 };
        std::atomic<int> busReleaseIdx { 4 };
        std::atomic<bool> autoRelease { false };
        std::atomic<float> mbRangeDb { 24.0f };
        std::atomic<float> ottTimePct { 100.0f };
        std::atomic<float> ottDownPct { 50.0f };
        std::atomic<float> ottLowDb { 0.0f };
        std::atomic<float> ottMidDb { 0.0f };
        std::atomic<float> ottHighDb { 0.0f };
        std::atomic<float> stereoLink01 { 1.0f };
    };

    class InsertFilterNode final : public ChainNode
    {
    public:
        void setParams (const InsertFilterParams& next) noexcept
        {
            cutoffHz.store (juce::jlimit (20.0f, 20000.0f, next.cutoffHz), std::memory_order_relaxed);
            resonance.store (juce::jlimit (0.5f, 12.0f, next.resonance), std::memory_order_relaxed);
            mode.store (juce::jlimit (0, 2, next.mode), std::memory_order_relaxed);
        }

        void prepare (double sr, int, int) override
        {
            sampleRate = sr > 0.0 ? sr : 48000.0;
            coeffSmoothAlpha = 1.0 - std::exp (-1.0 / (0.010 * sampleRate));
            reset();
        }

        void setSampleRate (double sr) noexcept
        {
            const double next = sr > 0.0 ? sr : 48000.0;
            if (std::abs (next - sampleRate) < 1.0)
                return;
            sampleRate = next;
            coeffSmoothAlpha = 1.0 - std::exp (-1.0 / (0.010 * sampleRate));
            cachedFc = -1.0f;
        }

        void reset() noexcept override
        {
            ic1eq = { 0.0, 0.0 };
            ic2eq = { 0.0, 0.0 };
            coeffsPrimed = false;
            wetMixCurrent = 0.0;
        }

        void process (ProcessContext& ctx) noexcept override
        {
            if (std::abs (ctx.engineSampleRate - sampleRate) > 1.0)
                setSampleRate (ctx.engineSampleRate);

            const int m = mode.load (std::memory_order_relaxed);
            const float rawFc = cutoffHz.load (std::memory_order_relaxed);
            const float rawQ = resonance.load (std::memory_order_relaxed);

            // Check raw cutoff BEFORE clamping to 0.45 * sampleRate so 44.1 kHz LP
            // bypass still reaches 20 kHz, and ramp wetMix smoothly to avoid clicks.
            const bool bypassTarget = (m == 0 && rawFc >= 19950.0f)
                                      || (m == 1 && rawFc <= 20.5f);
            const double wetTarget = bypassTarget ? 0.0 : 1.0;

            if (bypassTarget && wetMixCurrent < 1.0e-5)
            {
                ic1eq = { 0.0, 0.0 };
                ic2eq = { 0.0, 0.0 };
                wetMixCurrent = 0.0;
                return;
            }

            if (std::abs (rawFc - cachedFc) > 0.05f || std::abs (rawQ - cachedQ) > 1.0e-4f
                || ! coeffsPrimed)
            {
                cachedFc = rawFc;
                cachedQ = rawQ;
                const double fc = std::min (static_cast<double> (rawFc), sampleRate * 0.45);
                targetG = std::tan (3.14159265358979323846 * fc / sampleRate);
                targetK = 1.0 / static_cast<double> (rawQ);
                if (! coeffsPrimed)
                {
                    currentG = targetG;
                    currentK = targetK;
                    coeffsPrimed = true;
                }
            }

            const int n = ctx.audio.getNumSamples();
            const int chs = juce::jmin (2, ctx.audio.getNumChannels());
            if (n <= 0 || chs <= 0)
                return;

            double g = currentG;
            double k = currentK;
            double wm = wetMixCurrent;
            const double alpha = coeffSmoothAlpha;
            auto* dL = ctx.audio.getWritePointer (0);
            auto* dR = (chs > 1) ? ctx.audio.getWritePointer (1) : nullptr;

            for (int i = 0; i < n; ++i)
            {
                g += (targetG - g) * alpha;
                k += (targetK - k) * alpha;
                wm += (wetTarget - wm) * alpha;
                const double a1 = 1.0 / (1.0 + g * (g + k));
                const double a2 = g * a1;
                const double a3 = g * a2;

                for (int c = 0; c < chs; ++c)
                {
                    auto* data = (c == 0) ? dL : dR;
                    const double raw = static_cast<double> (data[i]);
                    const double v0 = std::isfinite (raw) ? raw : 0.0;
                    double s1 = ic1eq[static_cast<std::size_t> (c)];
                    double s2 = ic2eq[static_cast<std::size_t> (c)];
                    const double v3 = v0 - s2;
                    const double v1 = a1 * s1 + a2 * v3;
                    const double v2 = s2 + a2 * s1 + a3 * v3;
                    s1 = 2.0 * v1 - s1;
                    s2 = 2.0 * v2 - s2;
                    if (! std::isfinite (s1) || ! std::isfinite (s2))
                    {
                        s1 = 0.0;
                        s2 = 0.0;
                    }
                    else
                    {
                        if (std::abs (s1) < 1.0e-20) s1 = 0.0;
                        if (std::abs (s2) < 1.0e-20) s2 = 0.0;
                    }
                    ic1eq[static_cast<std::size_t> (c)] = s1;
                    ic2eq[static_cast<std::size_t> (c)] = s2;
                    const double filtered = (m == 0) ? v2 : (m == 1 ? (v0 - k * v1 - v2) : v1);
                    const double out = v0 + (filtered - v0) * wm;
                    data[i] = static_cast<float> (out);
                }
            }
            currentG = g;
            currentK = k;
            wetMixCurrent = (bypassTarget && wm < 1.0e-5) ? 0.0 : wm;
        }

    private:
        double sampleRate = 48000.0;
        double coeffSmoothAlpha = 0.002;
        double currentG = 0.5, targetG = 0.5;
        double currentK = 1.414, targetK = 1.414;
        double wetMixCurrent = 0.0;
        float cachedFc = -1.0f;
        float cachedQ = -1.0f;
        bool coeffsPrimed = false;
        std::array<double, 2> ic1eq { 0.0, 0.0 };
        std::array<double, 2> ic2eq { 0.0, 0.0 };
        std::atomic<float> cutoffHz { 20000.0f };
        std::atomic<float> resonance { 0.707f };
        std::atomic<int> mode { 0 };
    };

    class InsertRackEngine
    {
    public:
        static constexpr std::size_t instancesPerType = static_cast<std::size_t> (maxLaunchInsertInstances);

        InsertRackEngine()
        {
            for (std::size_t i = 0; i < instancesPerType; ++i)
            {
                auto eq = std::make_unique<ParametricEqNode>();
                auto comp = std::make_unique<InsertCompNode>();
                auto filter = std::make_unique<InsertFilterNode>();
                eqNodes[i] = eq.get();
                compNodes[i] = comp.get();
                filterNodes[i] = filter.get();
                eqPool[i] = std::make_unique<MixNode> (std::move (eq));
                compPool[i] = std::make_unique<MixNode> (std::move (comp), 8192);
                compPool[i]->setSkipPostStereoLink (true);
                filterPool[i] = std::make_unique<MixNode> (std::move (filter));
            }
        }

        void setSampleRate (double engineSampleRate) noexcept
        {
            for (std::size_t i = 0; i < instancesPerType; ++i)
            {
                if (eqNodes[i] != nullptr)     eqNodes[i]->setSampleRate (engineSampleRate);
                if (compNodes[i] != nullptr)   compNodes[i]->setSampleRate (engineSampleRate);
                if (filterNodes[i] != nullptr) filterNodes[i]->setSampleRate (engineSampleRate);
            }
        }

        float getCompGainReductionDb (int instance) const noexcept
        {
            if (instance < 1 || instance > static_cast<int> (instancesPerType))
                return 0.0f;
            const auto* node = compNodes[static_cast<std::size_t> (instance - 1)];
            return node != nullptr ? node->getLastGainReductionDb() : 0.0f;
        }

        std::array<float, j37dsp::MultibandDynamics::maxBands> getCompBandGrDb (int instance) const noexcept
        {
            if (instance < 1 || instance > static_cast<int> (instancesPerType))
                return {};
            const auto* node = compNodes[static_cast<std::size_t> (instance - 1)];
            return node != nullptr ? node->getLastBandGrDb() : std::array<float, j37dsp::MultibandDynamics::maxBands> {};
        }

        std::array<float, j37dsp::MultibandDynamics::maxBands> getCompBandInputDb (int instance) const noexcept
        {
            std::array<float, j37dsp::MultibandDynamics::maxBands> fallback {};
            fallback.fill (-90.0f);
            if (instance < 1 || instance > static_cast<int> (instancesPerType))
                return fallback;
            const auto* node = compNodes[static_cast<std::size_t> (instance - 1)];
            return node != nullptr ? node->getLastBandInputDb() : fallback;
        }

        void setCompMultibandConfig (int instance,
                                     const j37dsp::MultibandDynamics::ExtendedConfig& next) noexcept
        {
            if (instance < 1 || instance > static_cast<int> (instancesPerType))
                return;
            if (auto* node = compNodes[static_cast<std::size_t> (instance - 1)])
                node->setMultibandConfig (next);
        }

        j37dsp::MultibandDynamics::ExtendedConfig getCompMultibandConfig (int instance) const noexcept
        {
            if (instance < 1 || instance > static_cast<int> (instancesPerType))
                return j37dsp::MultibandDynamics::ExtendedConfig::makeDefault();
            const auto* node = compNodes[static_cast<std::size_t> (instance - 1)];
            return node != nullptr ? node->getMultibandConfig()
                                   : j37dsp::MultibandDynamics::ExtendedConfig::makeDefault();
        }

        void prepare (double engineSampleRate, int maxBlockSize, int numChannels)
        {
            for (std::size_t i = 0; i < instancesPerType; ++i)
            {
                eqPool[i]->prepare (engineSampleRate, maxBlockSize, numChannels);
                compPool[i]->prepare (engineSampleRate, maxBlockSize, numChannels);
                filterPool[i]->prepare (engineSampleRate, maxBlockSize, numChannels);
            }
            preSwap.prepare (maxBlockSize, numChannels);
            midSwap.prepare (maxBlockSize, numChannels);
            postSwap.prepare (maxBlockSize, numChannels);
        }

        void reset() noexcept
        {
            for (std::size_t i = 0; i < instancesPerType; ++i)
            {
                eqPool[i]->reset();
                compPool[i]->reset();
                filterPool[i]->reset();
            }
        }

        // Message thread: rebuilds non-owning execution lists from persistent pool.
        void setChainState (const ChainState& next)
        {
            chainState = next;
            publishZone (next.pre, preSwap, hasPre);
            publishZone (next.mid, midSwap, hasMid);
            publishZone (next.post, postSwap, hasPost);
        }

        std::array<float, maxEqBands> getInsertEqLiveDynGainDb (int instance) const noexcept
        {
            if (instance < 1 || instance > static_cast<int> (instancesPerType))
                return {};
            const auto* n = eqNodes[static_cast<std::size_t> (instance - 1)];
            return n != nullptr ? n->getLiveDynGainDb() : std::array<float, maxEqBands> {};
        }

        const ChainState& getChainState() const noexcept { return chainState; }

        MixNode* lookupNode (ModuleKind kind, int instance) noexcept
        {
            if (instance < 1 || instance > static_cast<int> (instancesPerType))
                return nullptr;
            const auto idx = static_cast<std::size_t> (instance - 1);
            switch (kind)
            {
                case ModuleKind::insertEq:     return eqPool[idx].get();
                case ModuleKind::insertComp:   return compPool[idx].get();
                case ModuleKind::insertFilter: return filterPool[idx].get();
                case ModuleKind::tape:
                case ModuleKind::delay:
                case ModuleKind::space:
                case ModuleKind::vinyl:
                case ModuleKind::dynamics:
                case ModuleKind::autotune:
                case ModuleKind::preamp:
                case ModuleKind::diBox:
                case ModuleKind::satValve:
                case ModuleKind::satPentode:
                case ModuleKind::satTriode:
                case ModuleKind::satTransistor:
                case ModuleKind::satTransformer:
                case ModuleKind::satFold:
                case ModuleKind::satGlass:
                case ModuleKind::satDigital:
                case ModuleKind::ampCab:
                case ModuleKind::fxChorus:
                case ModuleKind::fxFlanger:
                case ModuleKind::fxPhaser:
                case ModuleKind::fxTremolo:
                case ModuleKind::fxVibrato:
                case ModuleKind::fxRotary:
                case ModuleKind::fxWah:
                case ModuleKind::fxComb:
                case ModuleKind::fxFormant:
                case ModuleKind::fxSpectral:
                case ModuleKind::fxCrusher:
                case ModuleKind::fxRingMod:
                case ModuleKind::fxPitch:
                case ModuleKind::fxVocoder:
                case ModuleKind::fxGranular:
                case ModuleKind::rider:
                case ModuleKind::cleanup:
                case ModuleKind::limiter:
                case ModuleKind::clipper:
                case ModuleKind::subfund:
                case ModuleKind::antiResonant:
                case ModuleKind::gate:
                case ModuleKind::utility:
                case ModuleKind::stereoControl:
                case ModuleKind::exciter:
                case ModuleKind::unmask:
                case ModuleKind::vocalVoices:
                case ModuleKind::masterAutoEq:
                    return nullptr;
            }
            return nullptr;
        }

        bool hasActivePre() const noexcept { return hasPre.load (std::memory_order_acquire); }
        bool hasActiveMid() const noexcept { return hasMid.load (std::memory_order_acquire); }
        bool hasActivePost() const noexcept { return hasPost.load (std::memory_order_acquire); }

        void reclaimRetired() noexcept
        {
            preSwap.reclaimRetired();
            midSwap.reclaimRetired();
            postSwap.reclaimRetired();
        }

        void processPre (ProcessContext& ctx) noexcept
        {
            if (hasPre.load (std::memory_order_acquire))
                preSwap.process (ctx);
        }

        void processMid (ProcessContext& ctx) noexcept
        {
            if (hasMid.load (std::memory_order_acquire))
                midSwap.process (ctx);
        }

        void processPost (ProcessContext& ctx) noexcept
        {
            if (hasPost.load (std::memory_order_acquire))
                postSwap.process (ctx);
        }

        // Binds all modular insert APVTS raw parameter atomics once in the
        // processor constructor (off the audio thread).
        void bindParameters (juce::AudioProcessorValueTreeState& apvts)
        {
            // COMP x2 (8 authentic analog & multiband topologies)
            compHandles[0] = {
                apvts.getRawParameterValue ("ins_comp1_thresh"),
                apvts.getRawParameterValue ("ins_comp1_ratio"),
                apvts.getRawParameterValue ("ins_comp1_attack"),
                apvts.getRawParameterValue ("ins_comp1_release"),
                apvts.getRawParameterValue ("ins_comp1_makeup"),
                apvts.getRawParameterValue ("ins_comp1_upward"),
                apvts.getRawParameterValue ("ins_comp1_mode"),
                apvts.getRawParameterValue ("ins_comp1_mix"),
                apvts.getRawParameterValue ("ins_comp1_knee"),
                apvts.getRawParameterValue ("ins_comp1_sc_hpf"),
                apvts.getRawParameterValue ("ins_comp1_lookahead"),
                apvts.getRawParameterValue ("ins_comp1_input"),
                apvts.getRawParameterValue ("ins_comp1_peak_red"),
                apvts.getRawParameterValue ("ins_comp1_emphasis"),
                apvts.getRawParameterValue ("ins_comp1_opto_limit"),
                apvts.getRawParameterValue ("ins_comp1_fet_ratio"),
                apvts.getRawParameterValue ("ins_comp1_tube_tc"),
                apvts.getRawParameterValue ("ins_comp1_bus_ratio"),
                apvts.getRawParameterValue ("ins_comp1_bus_attack"),
                apvts.getRawParameterValue ("ins_comp1_bus_release"),
                apvts.getRawParameterValue ("ins_comp1_auto_rel"),
                apvts.getRawParameterValue ("ins_comp1_mb_range"),
                apvts.getRawParameterValue ("ins_comp1_ott_time"),
                apvts.getRawParameterValue ("ins_comp1_ott_down"),
                apvts.getRawParameterValue ("ins_comp1_ott_low"),
                apvts.getRawParameterValue ("ins_comp1_ott_mid"),
                apvts.getRawParameterValue ("ins_comp1_ott_high"),
                apvts.getRawParameterValue ("ins_comp1_autogain"),
                apvts.getRawParameterValue ("ins_comp1_st_link")
            };
            compHandles[1] = {
                apvts.getRawParameterValue ("ins_comp2_thresh"),
                apvts.getRawParameterValue ("ins_comp2_ratio"),
                apvts.getRawParameterValue ("ins_comp2_attack"),
                apvts.getRawParameterValue ("ins_comp2_release"),
                apvts.getRawParameterValue ("ins_comp2_makeup"),
                apvts.getRawParameterValue ("ins_comp2_upward"),
                apvts.getRawParameterValue ("ins_comp2_mode"),
                apvts.getRawParameterValue ("ins_comp2_mix"),
                apvts.getRawParameterValue ("ins_comp2_knee"),
                apvts.getRawParameterValue ("ins_comp2_sc_hpf"),
                apvts.getRawParameterValue ("ins_comp2_lookahead"),
                apvts.getRawParameterValue ("ins_comp2_input"),
                apvts.getRawParameterValue ("ins_comp2_peak_red"),
                apvts.getRawParameterValue ("ins_comp2_emphasis"),
                apvts.getRawParameterValue ("ins_comp2_opto_limit"),
                apvts.getRawParameterValue ("ins_comp2_fet_ratio"),
                apvts.getRawParameterValue ("ins_comp2_tube_tc"),
                apvts.getRawParameterValue ("ins_comp2_bus_ratio"),
                apvts.getRawParameterValue ("ins_comp2_bus_attack"),
                apvts.getRawParameterValue ("ins_comp2_bus_release"),
                apvts.getRawParameterValue ("ins_comp2_auto_rel"),
                apvts.getRawParameterValue ("ins_comp2_mb_range"),
                apvts.getRawParameterValue ("ins_comp2_ott_time"),
                apvts.getRawParameterValue ("ins_comp2_ott_down"),
                apvts.getRawParameterValue ("ins_comp2_ott_low"),
                apvts.getRawParameterValue ("ins_comp2_ott_mid"),
                apvts.getRawParameterValue ("ins_comp2_ott_high"),
                apvts.getRawParameterValue ("ins_comp2_autogain"),
                apvts.getRawParameterValue ("ins_comp2_st_link")
            };

            // FILTER x2
            filterHandles[0] = {
                apvts.getRawParameterValue ("ins_filter1_cutoff"),
                apvts.getRawParameterValue ("ins_filter1_resonance"),
                apvts.getRawParameterValue ("ins_filter1_mode"),
                apvts.getRawParameterValue ("ins_filter1_mix"),
                apvts.getRawParameterValue ("ins_filter1_autogain"),
                apvts.getRawParameterValue ("ins_filter1_st_link")
            };
            filterHandles[1] = {
                apvts.getRawParameterValue ("ins_filter2_cutoff"),
                apvts.getRawParameterValue ("ins_filter2_resonance"),
                apvts.getRawParameterValue ("ins_filter2_mode"),
                apvts.getRawParameterValue ("ins_filter2_mix"),
                apvts.getRawParameterValue ("ins_filter2_autogain"),
                apvts.getRawParameterValue ("ins_filter2_st_link")
            };

            // EQ1 bands 1..12 + mix/out_gain
            eqHandles[0].bands = {{
                { apvts.getRawParameterValue ("ins_eq1_b1_freq"),  apvts.getRawParameterValue ("ins_eq1_b1_gain"),  apvts.getRawParameterValue ("ins_eq1_b1_q"),  apvts.getRawParameterValue ("ins_eq1_b1_type"),  apvts.getRawParameterValue ("ins_eq1_b1_dyn_range"),  apvts.getRawParameterValue ("ins_eq1_b1_dyn_thresh") },
                { apvts.getRawParameterValue ("ins_eq1_b2_freq"),  apvts.getRawParameterValue ("ins_eq1_b2_gain"),  apvts.getRawParameterValue ("ins_eq1_b2_q"),  apvts.getRawParameterValue ("ins_eq1_b2_type"),  apvts.getRawParameterValue ("ins_eq1_b2_dyn_range"),  apvts.getRawParameterValue ("ins_eq1_b2_dyn_thresh") },
                { apvts.getRawParameterValue ("ins_eq1_b3_freq"),  apvts.getRawParameterValue ("ins_eq1_b3_gain"),  apvts.getRawParameterValue ("ins_eq1_b3_q"),  apvts.getRawParameterValue ("ins_eq1_b3_type"),  apvts.getRawParameterValue ("ins_eq1_b3_dyn_range"),  apvts.getRawParameterValue ("ins_eq1_b3_dyn_thresh") },
                { apvts.getRawParameterValue ("ins_eq1_b4_freq"),  apvts.getRawParameterValue ("ins_eq1_b4_gain"),  apvts.getRawParameterValue ("ins_eq1_b4_q"),  apvts.getRawParameterValue ("ins_eq1_b4_type"),  apvts.getRawParameterValue ("ins_eq1_b4_dyn_range"),  apvts.getRawParameterValue ("ins_eq1_b4_dyn_thresh") },
                { apvts.getRawParameterValue ("ins_eq1_b5_freq"),  apvts.getRawParameterValue ("ins_eq1_b5_gain"),  apvts.getRawParameterValue ("ins_eq1_b5_q"),  apvts.getRawParameterValue ("ins_eq1_b5_type"),  apvts.getRawParameterValue ("ins_eq1_b5_dyn_range"),  apvts.getRawParameterValue ("ins_eq1_b5_dyn_thresh") },
                { apvts.getRawParameterValue ("ins_eq1_b6_freq"),  apvts.getRawParameterValue ("ins_eq1_b6_gain"),  apvts.getRawParameterValue ("ins_eq1_b6_q"),  apvts.getRawParameterValue ("ins_eq1_b6_type"),  apvts.getRawParameterValue ("ins_eq1_b6_dyn_range"),  apvts.getRawParameterValue ("ins_eq1_b6_dyn_thresh") },
                { apvts.getRawParameterValue ("ins_eq1_b7_freq"),  apvts.getRawParameterValue ("ins_eq1_b7_gain"),  apvts.getRawParameterValue ("ins_eq1_b7_q"),  apvts.getRawParameterValue ("ins_eq1_b7_type"),  apvts.getRawParameterValue ("ins_eq1_b7_dyn_range"),  apvts.getRawParameterValue ("ins_eq1_b7_dyn_thresh") },
                { apvts.getRawParameterValue ("ins_eq1_b8_freq"),  apvts.getRawParameterValue ("ins_eq1_b8_gain"),  apvts.getRawParameterValue ("ins_eq1_b8_q"),  apvts.getRawParameterValue ("ins_eq1_b8_type"),  apvts.getRawParameterValue ("ins_eq1_b8_dyn_range"),  apvts.getRawParameterValue ("ins_eq1_b8_dyn_thresh") },
                { apvts.getRawParameterValue ("ins_eq1_b9_freq"),  apvts.getRawParameterValue ("ins_eq1_b9_gain"),  apvts.getRawParameterValue ("ins_eq1_b9_q"),  apvts.getRawParameterValue ("ins_eq1_b9_type"),  apvts.getRawParameterValue ("ins_eq1_b9_dyn_range"),  apvts.getRawParameterValue ("ins_eq1_b9_dyn_thresh") },
                { apvts.getRawParameterValue ("ins_eq1_b10_freq"), apvts.getRawParameterValue ("ins_eq1_b10_gain"), apvts.getRawParameterValue ("ins_eq1_b10_q"), apvts.getRawParameterValue ("ins_eq1_b10_type"), apvts.getRawParameterValue ("ins_eq1_b10_dyn_range"), apvts.getRawParameterValue ("ins_eq1_b10_dyn_thresh") },
                { apvts.getRawParameterValue ("ins_eq1_b11_freq"), apvts.getRawParameterValue ("ins_eq1_b11_gain"), apvts.getRawParameterValue ("ins_eq1_b11_q"), apvts.getRawParameterValue ("ins_eq1_b11_type"), apvts.getRawParameterValue ("ins_eq1_b11_dyn_range"), apvts.getRawParameterValue ("ins_eq1_b11_dyn_thresh") },
                { apvts.getRawParameterValue ("ins_eq1_b12_freq"), apvts.getRawParameterValue ("ins_eq1_b12_gain"), apvts.getRawParameterValue ("ins_eq1_b12_q"), apvts.getRawParameterValue ("ins_eq1_b12_type"), apvts.getRawParameterValue ("ins_eq1_b12_dyn_range"), apvts.getRawParameterValue ("ins_eq1_b12_dyn_thresh") }
            }};
            eqHandles[0].mix = apvts.getRawParameterValue ("ins_eq1_mix");
            eqHandles[0].outGain = apvts.getRawParameterValue ("ins_eq1_out_gain");
            eqHandles[0].autoGain = apvts.getRawParameterValue ("ins_eq1_autogain");
            eqHandles[0].stLink = apvts.getRawParameterValue ("ins_eq1_st_link");

            // EQ2 bands 1..12 + mix/out_gain
            eqHandles[1].bands = {{
                { apvts.getRawParameterValue ("ins_eq2_b1_freq"),  apvts.getRawParameterValue ("ins_eq2_b1_gain"),  apvts.getRawParameterValue ("ins_eq2_b1_q"),  apvts.getRawParameterValue ("ins_eq2_b1_type"),  apvts.getRawParameterValue ("ins_eq2_b1_dyn_range"),  apvts.getRawParameterValue ("ins_eq2_b1_dyn_thresh") },
                { apvts.getRawParameterValue ("ins_eq2_b2_freq"),  apvts.getRawParameterValue ("ins_eq2_b2_gain"),  apvts.getRawParameterValue ("ins_eq2_b2_q"),  apvts.getRawParameterValue ("ins_eq2_b2_type"),  apvts.getRawParameterValue ("ins_eq2_b2_dyn_range"),  apvts.getRawParameterValue ("ins_eq2_b2_dyn_thresh") },
                { apvts.getRawParameterValue ("ins_eq2_b3_freq"),  apvts.getRawParameterValue ("ins_eq2_b3_gain"),  apvts.getRawParameterValue ("ins_eq2_b3_q"),  apvts.getRawParameterValue ("ins_eq2_b3_type"),  apvts.getRawParameterValue ("ins_eq2_b3_dyn_range"),  apvts.getRawParameterValue ("ins_eq2_b3_dyn_thresh") },
                { apvts.getRawParameterValue ("ins_eq2_b4_freq"),  apvts.getRawParameterValue ("ins_eq2_b4_gain"),  apvts.getRawParameterValue ("ins_eq2_b4_q"),  apvts.getRawParameterValue ("ins_eq2_b4_type"),  apvts.getRawParameterValue ("ins_eq2_b4_dyn_range"),  apvts.getRawParameterValue ("ins_eq2_b4_dyn_thresh") },
                { apvts.getRawParameterValue ("ins_eq2_b5_freq"),  apvts.getRawParameterValue ("ins_eq2_b5_gain"),  apvts.getRawParameterValue ("ins_eq2_b5_q"),  apvts.getRawParameterValue ("ins_eq2_b5_type"),  apvts.getRawParameterValue ("ins_eq2_b5_dyn_range"),  apvts.getRawParameterValue ("ins_eq2_b5_dyn_thresh") },
                { apvts.getRawParameterValue ("ins_eq2_b6_freq"),  apvts.getRawParameterValue ("ins_eq2_b6_gain"),  apvts.getRawParameterValue ("ins_eq2_b6_q"),  apvts.getRawParameterValue ("ins_eq2_b6_type"),  apvts.getRawParameterValue ("ins_eq2_b6_dyn_range"),  apvts.getRawParameterValue ("ins_eq2_b6_dyn_thresh") },
                { apvts.getRawParameterValue ("ins_eq2_b7_freq"),  apvts.getRawParameterValue ("ins_eq2_b7_gain"),  apvts.getRawParameterValue ("ins_eq2_b7_q"),  apvts.getRawParameterValue ("ins_eq2_b7_type"),  apvts.getRawParameterValue ("ins_eq2_b7_dyn_range"),  apvts.getRawParameterValue ("ins_eq2_b7_dyn_thresh") },
                { apvts.getRawParameterValue ("ins_eq2_b8_freq"),  apvts.getRawParameterValue ("ins_eq2_b8_gain"),  apvts.getRawParameterValue ("ins_eq2_b8_q"),  apvts.getRawParameterValue ("ins_eq2_b8_type"),  apvts.getRawParameterValue ("ins_eq2_b8_dyn_range"),  apvts.getRawParameterValue ("ins_eq2_b8_dyn_thresh") },
                { apvts.getRawParameterValue ("ins_eq2_b9_freq"),  apvts.getRawParameterValue ("ins_eq2_b9_gain"),  apvts.getRawParameterValue ("ins_eq2_b9_q"),  apvts.getRawParameterValue ("ins_eq2_b9_type"),  apvts.getRawParameterValue ("ins_eq2_b9_dyn_range"),  apvts.getRawParameterValue ("ins_eq2_b9_dyn_thresh") },
                { apvts.getRawParameterValue ("ins_eq2_b10_freq"), apvts.getRawParameterValue ("ins_eq2_b10_gain"), apvts.getRawParameterValue ("ins_eq2_b10_q"), apvts.getRawParameterValue ("ins_eq2_b10_type"), apvts.getRawParameterValue ("ins_eq2_b10_dyn_range"), apvts.getRawParameterValue ("ins_eq2_b10_dyn_thresh") },
                { apvts.getRawParameterValue ("ins_eq2_b11_freq"), apvts.getRawParameterValue ("ins_eq2_b11_gain"), apvts.getRawParameterValue ("ins_eq2_b11_q"), apvts.getRawParameterValue ("ins_eq2_b11_type"), apvts.getRawParameterValue ("ins_eq2_b11_dyn_range"), apvts.getRawParameterValue ("ins_eq2_b11_dyn_thresh") },
                { apvts.getRawParameterValue ("ins_eq2_b12_freq"), apvts.getRawParameterValue ("ins_eq2_b12_gain"), apvts.getRawParameterValue ("ins_eq2_b12_q"), apvts.getRawParameterValue ("ins_eq2_b12_type"), apvts.getRawParameterValue ("ins_eq2_b12_dyn_range"), apvts.getRawParameterValue ("ins_eq2_b12_dyn_thresh") }
            }};
            eqHandles[1].mix = apvts.getRawParameterValue ("ins_eq2_mix");
            eqHandles[1].outGain = apvts.getRawParameterValue ("ins_eq2_out_gain");
            eqHandles[1].autoGain = apvts.getRawParameterValue ("ins_eq2_autogain");
            eqHandles[1].stLink = apvts.getRawParameterValue ("ins_eq2_st_link");

            parametersBound.store (true, std::memory_order_release);
            syncFromParameters();
        }

        void syncFromParameters() noexcept
        {
            if (! parametersBound.load (std::memory_order_acquire))
                return;

            const auto loadOr = [] (const std::atomic<float>* p, float fallback) noexcept
            {
                return p != nullptr ? p->load (std::memory_order_relaxed) : fallback;
            };

            for (std::size_t i = 0; i < instancesPerType; ++i)
            {
                // COMP
                if (auto* node = compNodes[i])
                {
                    const auto& h = compHandles[i];
                    InsertCompParams cp {};
                    cp.thresholdDb = loadOr (h.thresh, 0.0f);
                    cp.ratio = loadOr (h.ratio, 2.0f);
                    cp.attackMs = loadOr (h.attack, 10.0f);
                    cp.releaseMs = loadOr (h.release, 120.0f);
                    cp.makeupDb = loadOr (h.makeup, 0.0f);
                    cp.upward = loadOr (h.upward, 0.0f);
                    cp.mode = static_cast<int> (std::lround (loadOr (h.mode, 0.0f)));
                    cp.kneeDb = loadOr (h.knee, 3.0f);
                    cp.lookaheadMs = loadOr (h.lookahead, 0.0f);
                    cp.scHpfHz = loadOr (h.scHpf, 0.0f);
                    cp.inputDb = loadOr (h.input, 0.0f);
                    cp.peakRed = loadOr (h.peakRed, 0.0f);
                    cp.emphasis = loadOr (h.emphasis, 0.0f);
                    cp.optoLimit = loadOr (h.optoLimit, 0.0f) >= 0.5f;
                    cp.fetRatioIdx = static_cast<int> (std::lround (loadOr (h.fetRatio, 0.0f)));
                    cp.tubeTcIdx = static_cast<int> (std::lround (loadOr (h.tubeTc, 0.0f)));
                    cp.busRatioIdx = static_cast<int> (std::lround (loadOr (h.busRatio, 1.0f)));
                    cp.busAttackIdx = static_cast<int> (std::lround (loadOr (h.busAttack, 4.0f)));
                    cp.busReleaseIdx = static_cast<int> (std::lround (loadOr (h.busRelease, 4.0f)));
                    cp.autoRelease = loadOr (h.autoRel, 0.0f) >= 0.5f;
                    cp.mbRangeDb = loadOr (h.mbRange, 24.0f);
                    cp.ottTimePct = loadOr (h.ottTime, 100.0f);
                    cp.ottDownPct = loadOr (h.ottDown, 50.0f);
                    cp.ottLowDb = loadOr (h.ottLow, 0.0f);
                    cp.ottMidDb = loadOr (h.ottMid, 0.0f);
                    cp.ottHighDb = loadOr (h.ottHigh, 0.0f);
                    const float compLink = juce::jlimit (0.0f, 1.0f, loadOr (h.stLink, 100.0f) * 0.01f);
                    cp.stereoLink01 = compLink;
                    node->setParams (cp);
                    compPool[i]->setMix (loadOr (h.mix, 100.0f) * 0.01f);
                    compPool[i]->setAutoGain (loadOr (h.autoGain, 1.0f) >= 0.5f);
                    compPool[i]->setStLink (compLink);
                }

                // FILTER
                if (auto* node = filterNodes[i])
                {
                    const auto& h = filterHandles[i];
                    node->setParams ({
                        loadOr (h.cutoff, 18000.0f),
                        loadOr (h.resonance, 0.71f),
                        static_cast<int> (std::lround (loadOr (h.mode, 0.0f)))
                    });
                    filterPool[i]->setMix (loadOr (h.mix, 100.0f) * 0.01f);
                    filterPool[i]->setAutoGain (loadOr (h.autoGain, 1.0f) >= 0.5f);
                    filterPool[i]->setStLink (juce::jlimit (0.0f, 1.0f, loadOr (h.stLink, 100.0f) * 0.01f));
                }

                // EQ (sync all 12 bands only when any APVTS value moved)
                if (auto* node = eqNodes[i])
                {
                    const auto& h = eqHandles[i];
                    auto& prev = eqLastApvts[i];
                    bool changed = false;
                    ParametricEqParams next {};
                    next.activeBands = static_cast<int> (maxEqBands);
                    next.outGainDb = loadOr (h.outGain, 0.0f);
                    if (std::abs (next.outGainDb - prev.outGainDb) > 1.0e-6f)
                        changed = true;

                    for (std::size_t b = 0; b < maxEqBands; ++b)
                    {
                        const auto& bh = h.bands[b];
                        const float f = loadOr (bh.freq, 1000.0f);
                        const float g = loadOr (bh.gain, 0.0f);
                        const float q = loadOr (bh.q, 0.707f);
                        const auto t = static_cast<EqBandType> (
                            juce::jlimit (0, 5, static_cast<int> (std::lround (loadOr (bh.type, 0.0f)))));
                        const float dynR = loadOr (bh.dynRange, 0.0f);
                        const float dynT = loadOr (bh.dynThresh, -18.0f);
                        next.bands[b] = { f, g, q, t, true, dynR, dynT };

                        const auto& pb = prev.bands[b];
                        if (std::abs (f - pb.freqHz) > 1.0e-4f
                            || std::abs (g - pb.gainDb) > 1.0e-4f
                            || std::abs (q - pb.q) > 1.0e-4f
                            || t != pb.type
                            || std::abs (dynR - pb.dynRangeDb) > 1.0e-4f
                            || std::abs (dynT - pb.dynThresholdDb) > 1.0e-4f)
                        {
                            changed = true;
                        }
                    }

                    const float mixPct = loadOr (h.mix, 100.0f);
                    if (std::abs (mixPct - eqLastMixPct[i]) > 1.0e-4f)
                    {
                        eqLastMixPct[i] = mixPct;
                        eqPool[i]->setMix (mixPct * 0.01f);
                    }
                    eqPool[i]->setAutoGain (loadOr (h.autoGain, 1.0f) >= 0.5f);
                    eqPool[i]->setStLink (juce::jlimit (0.0f, 1.0f, loadOr (h.stLink, 100.0f) * 0.01f));

                    if (changed || ! eqApvtsPrimed[i])
                    {
                        prev = next;
                        eqApvtsPrimed[i] = true;
                        node->setParams (next);
                    }
                }
            }
        }

        int activeLatencySamples() const noexcept
        {
            return (hasPre.load (std::memory_order_relaxed) ? preSwap.activeLatencySamples() : 0)
                   + (hasMid.load (std::memory_order_relaxed) ? midSwap.activeLatencySamples() : 0)
                   + (hasPost.load (std::memory_order_relaxed) ? postSwap.activeLatencySamples() : 0);
        }

    private:
        void publishZone (const std::vector<ChainEntry>& entries,
                          GraphSwapController& controller,
                          std::atomic<bool>& activeFlag)
        {
            auto graph = std::make_unique<ChainGraph>();
            std::vector<ChainNode*> nodes;
            nodes.reserve (entries.size());

            for (const auto& entry : entries)
            {
                if (auto* node = lookupNode (entry.kind, entry.instance))
                {
                    node->bypass.store (entry.bypass, std::memory_order_relaxed);
                    nodes.push_back (node);
                }
            }

            const bool any = ! nodes.empty();
            graph->setNodes (std::move (nodes));
            controller.publishGraph (std::move (graph));
            activeFlag.store (any, std::memory_order_release);
        }

        std::array<std::unique_ptr<MixNode>, instancesPerType> eqPool;
        std::array<std::unique_ptr<MixNode>, instancesPerType> compPool;
        std::array<std::unique_ptr<MixNode>, instancesPerType> filterPool;
        std::array<ParametricEqNode*, instancesPerType> eqNodes {};
        std::array<InsertCompNode*, instancesPerType> compNodes {};
        std::array<InsertFilterNode*, instancesPerType> filterNodes {};

        GraphSwapController preSwap;
        GraphSwapController midSwap;
        GraphSwapController postSwap;

        struct CompHandles
        {
            std::atomic<float>* thresh = nullptr;
            std::atomic<float>* ratio = nullptr;
            std::atomic<float>* attack = nullptr;
            std::atomic<float>* release = nullptr;
            std::atomic<float>* makeup = nullptr;
            std::atomic<float>* upward = nullptr;
            std::atomic<float>* mode = nullptr;
            std::atomic<float>* mix = nullptr;
            std::atomic<float>* knee = nullptr;
            std::atomic<float>* scHpf = nullptr;
            std::atomic<float>* lookahead = nullptr;
            std::atomic<float>* input = nullptr;
            std::atomic<float>* peakRed = nullptr;
            std::atomic<float>* emphasis = nullptr;
            std::atomic<float>* optoLimit = nullptr;
            std::atomic<float>* fetRatio = nullptr;
            std::atomic<float>* tubeTc = nullptr;
            std::atomic<float>* busRatio = nullptr;
            std::atomic<float>* busAttack = nullptr;
            std::atomic<float>* busRelease = nullptr;
            std::atomic<float>* autoRel = nullptr;
            std::atomic<float>* mbRange = nullptr;
            std::atomic<float>* ottTime = nullptr;
            std::atomic<float>* ottDown = nullptr;
            std::atomic<float>* ottLow = nullptr;
            std::atomic<float>* ottMid = nullptr;
            std::atomic<float>* ottHigh = nullptr;
            std::atomic<float>* autoGain = nullptr;
            std::atomic<float>* stLink = nullptr;
        };
        struct FilterHandles
        {
            std::atomic<float>* cutoff = nullptr;
            std::atomic<float>* resonance = nullptr;
            std::atomic<float>* mode = nullptr;
            std::atomic<float>* mix = nullptr;
            std::atomic<float>* autoGain = nullptr;
            std::atomic<float>* stLink = nullptr;
        };
        struct EqBandHandles
        {
            std::atomic<float>* freq = nullptr;
            std::atomic<float>* gain = nullptr;
            std::atomic<float>* q = nullptr;
            std::atomic<float>* type = nullptr;
            std::atomic<float>* dynRange = nullptr;
            std::atomic<float>* dynThresh = nullptr;
        };
        struct EqHandles
        {
            std::array<EqBandHandles, maxEqBands> bands {};
            std::atomic<float>* mix = nullptr;
            std::atomic<float>* outGain = nullptr;
            std::atomic<float>* autoGain = nullptr;
            std::atomic<float>* stLink = nullptr;
        };

        std::array<CompHandles, instancesPerType> compHandles {};
        std::array<FilterHandles, instancesPerType> filterHandles {};
        std::array<EqHandles, instancesPerType> eqHandles {};
        std::array<ParametricEqParams, instancesPerType> eqLastApvts {};
        std::array<float, instancesPerType> eqLastMixPct { 100.0f, 100.0f };
        std::array<bool, instancesPerType> eqApvtsPrimed { false, false };
        std::atomic<bool> parametersBound { false };

        std::atomic<bool> hasPre { false };
        std::atomic<bool> hasMid { false };
        std::atomic<bool> hasPost { false };
        ChainState chainState = makeDefaultChainState();
    };
}
