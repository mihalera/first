// =============================================================================
//  Mix Box modular insert engine (P6 / P6b / P6c).
//
//  Owns a persistent keyed pool of 12 MixNode-wrapped insert stages
//  (6 types x 2 launch instances: EQ, COMP, DRIVE, FILTER, DELAY, SPACE) and
//  three GraphSwapController zones (PRE, MID, POST).
//
//  Real-time guarantees:
//    * All nodes, delay lines, biquads, and fade buffers are allocated in
//      prepare() off the audio thread.
//    * Changing one zone reuses existing pool nodes so unrelated Reverb/Delay
//      tails are never reset.
//    * Empty zones short-circuit on a single atomic bool (bit-exact bypass).
// =============================================================================
#pragma once

#include "DSP/DattorroRoom.h"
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
    };

    struct InsertDriveParams
    {
        float drive = 0.0f; // 0..1 (neutral at 0)
        float tone = 0.5f;  // 0..1 tilt
    };

    struct InsertFilterParams
    {
        float cutoffHz = 20000.0f;
        float resonance = 0.707f;
        int mode = 0; // 0 = LP, 1 = HP, 2 = BP
    };

    struct InsertDelayParams
    {
        float timeMs = 250.0f;
        float feedback = 0.35f;
        float tone = 0.5f;
        float lowCutHz = 80.0f;
        float damp = 0.25f;
        bool pingPong = false;
    };

    struct InsertSpaceParams
    {
        float size = 0.5f;
        float preDelayMs = 20.0f;
        float damp = 0.45f;
        float width = 1.0f;
        float lowCutHz = 120.0f;
    };

    class ParametricEqNode final : public ChainNode
    {
    public:
        void setParams (const ParametricEqParams& next) noexcept
        {
            pendingParams = next;
            dirty.store (true, std::memory_order_release);
        }

        void prepare (double sr, int, int) override
        {
            eq.prepare (sr);
            eq.setParams (pendingParams, true);
            dirty.store (false, std::memory_order_release);
        }

        void reset() noexcept override { eq.reset(); }

        void process (ProcessContext& ctx) noexcept override
        {
            if (dirty.exchange (false, std::memory_order_acquire))
                eq.setParams (pendingParams, false);
            eq.processBlock (ctx.audio.getArrayOfWritePointers(),
                             ctx.audio.getNumChannels(),
                             ctx.audio.getNumSamples());
        }

    private:
        ParametricEq eq;
        ParametricEqParams pendingParams = ParametricEqParams::makeDefault();
        std::atomic<bool> dirty { false };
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
        }

        void prepare (double sr, int, int) override
        {
            sampleRate = sr > 0.0 ? static_cast<float> (sr) : 48000.0f;
            reset();
        }

        void reset() noexcept override
        {
            compL.reset();
            compR.reset();
        }

        void process (ProcessContext& ctx) noexcept override
        {
            const int n = ctx.audio.getNumSamples();
            const int chs = juce::jmin (2, ctx.audio.getNumChannels());
            if (n <= 0 || chs <= 0)
                return;

            const float thr = thresholdDb.load (std::memory_order_relaxed);
            const float rat = juce::jlimit (1.0f, 20.0f, ratio.load (std::memory_order_relaxed));
            const float att = attackMs.load (std::memory_order_relaxed);
            const float rel = releaseMs.load (std::memory_order_relaxed);
            const float mk = makeupDb.load (std::memory_order_relaxed);
            if (rat <= 1.0001f && std::abs (mk) < 1.0e-4f)
                return;

            const auto coeffs = StandardCompressor::makeCoefficients (sampleRate, att, rel);
            for (int c = 0; c < chs; ++c)
            {
                auto& comp = (c == 0) ? compL : compR;
                auto* data = ctx.audio.getWritePointer (c);
                for (int i = 0; i < n; ++i)
                    data[i] = comp.process (data[i], thr, rat, 3.0f, mk, coeffs);
            }
        }

    private:
        float sampleRate = 48000.0f;
        StandardCompressor compL, compR;
        std::atomic<float> thresholdDb { -18.0f };
        std::atomic<float> ratio { 2.0f };
        std::atomic<float> attackMs { 10.0f };
        std::atomic<float> releaseMs { 100.0f };
        std::atomic<float> makeupDb { 0.0f };
    };

    class InsertDriveNode final : public ChainNode
    {
    public:
        void setParams (const InsertDriveParams& next) noexcept
        {
            driveParam.store (juce::jlimit (0.0f, 1.0f, next.drive), std::memory_order_relaxed);
            toneParam.store (juce::jlimit (0.0f, 1.0f, next.tone), std::memory_order_relaxed);
        }

        void prepare (double sr, int, int) override
        {
            sampleRate = sr > 0.0 ? sr : 48000.0;
            reset();
        }

        void reset() noexcept override { lpState = { 0.0f, 0.0f }; }

        void process (ProcessContext& ctx) noexcept override
        {
            const float drv = driveParam.load (std::memory_order_relaxed);
            if (drv <= 1.0e-5f)
                return;

            const float tone = toneParam.load (std::memory_order_relaxed);
            const float gain = 1.0f + drv * 6.0f;
            const float norm = 1.0f / std::tanh (gain);
            const float lpCutHz = 1200.0f + tone * 14000.0f;
            const float lpAlpha = static_cast<float> (
                1.0 - std::exp (-6.283185307179586 * lpCutHz / sampleRate));

            const int n = ctx.audio.getNumSamples();
            const int chs = juce::jmin (2, ctx.audio.getNumChannels());
            for (int c = 0; c < chs; ++c)
            {
                auto* data = ctx.audio.getWritePointer (c);
                float z = lpState[static_cast<std::size_t> (c)];
                for (int i = 0; i < n; ++i)
                {
                    const float shaped = std::tanh (data[i] * gain) * norm;
                    z += lpAlpha * (shaped - z);
                    data[i] = z;
                }
                lpState[static_cast<std::size_t> (c)] = z;
            }
        }

    private:
        double sampleRate = 48000.0;
        std::array<float, 2> lpState { 0.0f, 0.0f };
        std::atomic<float> driveParam { 0.0f };
        std::atomic<float> toneParam { 0.5f };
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
            reset();
        }

        void reset() noexcept override
        {
            ic1eq = { 0.0, 0.0 };
            ic2eq = { 0.0, 0.0 };
        }

        void process (ProcessContext& ctx) noexcept override
        {
            const int m = mode.load (std::memory_order_relaxed);
            const double fc = std::min (static_cast<double> (cutoffHz.load (std::memory_order_relaxed)),
                                        sampleRate * 0.45);
            if (m == 0 && fc >= 19950.0)
                return;
            if (m == 1 && fc <= 20.5)
                return;

            const double g = std::tan (3.14159265358979323846 * fc / sampleRate);
            const double k = 1.0 / static_cast<double> (resonance.load (std::memory_order_relaxed));
            const double a1 = 1.0 / (1.0 + g * (g + k));
            const double a2 = g * a1;
            const double a3 = g * a2;

            const int n = ctx.audio.getNumSamples();
            const int chs = juce::jmin (2, ctx.audio.getNumChannels());
            for (int c = 0; c < chs; ++c)
            {
                auto* data = ctx.audio.getWritePointer (c);
                double s1 = ic1eq[static_cast<std::size_t> (c)];
                double s2 = ic2eq[static_cast<std::size_t> (c)];
                for (int i = 0; i < n; ++i)
                {
                    const double v0 = static_cast<double> (data[i]);
                    const double v3 = v0 - s2;
                    const double v1 = a1 * s1 + a2 * v3;
                    const double v2 = s2 + a2 * s1 + a3 * v3;
                    s1 = 2.0 * v1 - s1;
                    s2 = 2.0 * v2 - s2;
                    const double out = (m == 0) ? v2 : (m == 1 ? (v0 - k * v1 - v2) : v1);
                    data[i] = static_cast<float> (out);
                }
                ic1eq[static_cast<std::size_t> (c)] = s1;
                ic2eq[static_cast<std::size_t> (c)] = s2;
            }
        }

    private:
        double sampleRate = 48000.0;
        std::array<double, 2> ic1eq { 0.0, 0.0 };
        std::array<double, 2> ic2eq { 0.0, 0.0 };
        std::atomic<float> cutoffHz { 20000.0f };
        std::atomic<float> resonance { 0.707f };
        std::atomic<int> mode { 0 };
    };

    class InsertDelayNode final : public ChainNode
    {
    public:
        void setParams (const InsertDelayParams& next) noexcept
        {
            timeMs.store (juce::jlimit (1.0f, 1500.0f, next.timeMs), std::memory_order_relaxed);
            feedback.store (juce::jlimit (0.0f, 0.95f, next.feedback), std::memory_order_relaxed);
            tone.store (juce::jlimit (0.0f, 1.0f, next.tone), std::memory_order_relaxed);
            lowCutHz.store (juce::jlimit (20.0f, 1000.0f, next.lowCutHz), std::memory_order_relaxed);
            damp.store (juce::jlimit (0.0f, 0.95f, next.damp), std::memory_order_relaxed);
            pingPong.store (next.pingPong, std::memory_order_relaxed);
        }

        void prepare (double sr, int, int numChannels) override
        {
            sampleRate = sr > 0.0 ? sr : 48000.0;
            const int maxSamples = static_cast<int> (std::ceil (sampleRate * 1.6)) + 8;
            ring.setSize (juce::jmax (2, numChannels), maxSamples, false, true, true);
            reset();
        }

        void reset() noexcept override
        {
            ring.clear();
            writePos = 0;
            dampState = { 0.0f, 0.0f };
            toneState = { 0.0f, 0.0f };
            hpState = { 0.0f, 0.0f };
            hpPrevIn = { 0.0f, 0.0f };
        }

        void process (ProcessContext& ctx) noexcept override
        {
            const int ringLen = ring.getNumSamples();
            const int n = ctx.audio.getNumSamples();
            const int chs = juce::jmin (2, ctx.audio.getNumChannels());
            if (ringLen <= 8 || n <= 0 || chs <= 0)
                return;

            const float fb = feedback.load (std::memory_order_relaxed);
            const float tn = tone.load (std::memory_order_relaxed);
            const float lcHz = lowCutHz.load (std::memory_order_relaxed);
            const float dmp = damp.load (std::memory_order_relaxed);
            const bool pp = pingPong.load (std::memory_order_relaxed) && chs == 2;
            const int delaySamples = juce::jlimit (
                1, ringLen - 2,
                static_cast<int> (timeMs.load (std::memory_order_relaxed) * 0.001 * sampleRate));

            const float toneCut = 800.0f + tn * 15000.0f;
            const float toneAlpha = static_cast<float> (
                1.0 - std::exp (-6.283185307179586 * static_cast<double> (toneCut) / sampleRate));
            const float hpR = static_cast<float> (
                std::exp (-6.283185307179586 * static_cast<double> (lcHz) / sampleRate));

            auto* rL = ring.getWritePointer (0);
            auto* rR = ring.getWritePointer (1);
            auto* dL = ctx.audio.getWritePointer (0);
            auto* dR = (chs > 1) ? ctx.audio.getWritePointer (1) : nullptr;

            int w = writePos;
            for (int i = 0; i < n; ++i)
            {
                const int rd = (w - delaySamples + ringLen) % ringLen;
                const float rawTapL = rL[rd];
                const float rawTapR = rR[rd];

                hpState[0] = rawTapL - hpPrevIn[0] + hpR * hpState[0];
                hpPrevIn[0] = rawTapL;
                hpState[1] = rawTapR - hpPrevIn[1] + hpR * hpState[1];
                hpPrevIn[1] = rawTapR;

                toneState[0] += toneAlpha * (hpState[0] - toneState[0]);
                toneState[1] += toneAlpha * (hpState[1] - toneState[1]);

                const float tapL = toneState[0];
                const float tapR = toneState[1];

                dampState[0] = tapL * (1.0f - dmp) + dampState[0] * dmp;
                dampState[1] = tapR * (1.0f - dmp) + dampState[1] * dmp;

                const float inL = dL[i];
                const float inR = dR != nullptr ? dR[i] : inL;

                if (pp)
                {
                    rL[w] = inL + dampState[1] * fb;
                    rR[w] = inR + dampState[0] * fb;
                }
                else
                {
                    rL[w] = inL + dampState[0] * fb;
                    rR[w] = inR + dampState[1] * fb;
                }

                dL[i] = tapL;
                if (dR != nullptr)
                    dR[i] = tapR;
                w = (w + 1) % ringLen;
            }
            writePos = w;
        }

    private:
        double sampleRate = 48000.0;
        juce::AudioBuffer<float> ring;
        int writePos = 0;
        std::array<float, 2> dampState { 0.0f, 0.0f };
        std::array<float, 2> toneState { 0.0f, 0.0f };
        std::array<float, 2> hpState { 0.0f, 0.0f };
        std::array<float, 2> hpPrevIn { 0.0f, 0.0f };
        std::atomic<float> timeMs { 250.0f };
        std::atomic<float> feedback { 0.35f };
        std::atomic<float> tone { 0.6f };
        std::atomic<float> lowCutHz { 80.0f };
        std::atomic<float> damp { 0.25f };
        std::atomic<bool> pingPong { false };
    };

    class InsertSpaceNode final : public ChainNode
    {
    public:
        void setParams (const InsertSpaceParams& next) noexcept
        {
            size.store (juce::jlimit (0.0f, 1.0f, next.size), std::memory_order_relaxed);
            preDelayMs.store (juce::jlimit (0.0f, 200.0f, next.preDelayMs), std::memory_order_relaxed);
            damp.store (juce::jlimit (0.0f, 1.0f, next.damp), std::memory_order_relaxed);
            width.store (juce::jlimit (0.0f, 1.0f, next.width), std::memory_order_relaxed);
            lowCutHz.store (juce::jlimit (20.0f, 1000.0f, next.lowCutHz), std::memory_order_relaxed);
        }

        void prepare (double sr, int, int) override
        {
            room.prepare (sr > 0.0 ? sr : 48000.0);
        }

        void reset() noexcept override { room.reset(); }

        void process (ProcessContext& ctx) noexcept override
        {
            const int n = ctx.audio.getNumSamples();
            const int chs = juce::jmin (2, ctx.audio.getNumChannels());
            if (n <= 0 || chs <= 0)
                return;

            DattorroRoom::Settings s {};
            s.size = size.load (std::memory_order_relaxed);
            s.mix = 1.0f; // Outer MixNode owns dry/wet blend
            s.preDelayMs = preDelayMs.load (std::memory_order_relaxed);
            s.damping = damp.load (std::memory_order_relaxed);
            s.width = width.load (std::memory_order_relaxed);
            s.lowCutHz = lowCutHz.load (std::memory_order_relaxed);

            float frame[2] {};
            for (int i = 0; i < n; ++i)
            {
                for (int c = 0; c < chs; ++c)
                    frame[c] = ctx.audio.getSample (c, i);
                room.processFrame (frame, chs, s);
                for (int c = 0; c < chs; ++c)
                    ctx.audio.setSample (c, i, frame[c]);
            }
        }

    private:
        DattorroRoom room;
        std::atomic<float> size { 0.5f };
        std::atomic<float> preDelayMs { 20.0f };
        std::atomic<float> damp { 0.45f };
        std::atomic<float> width { 1.0f };
        std::atomic<float> lowCutHz { 120.0f };
    };

    class InsertRackEngine
    {
    public:
        static constexpr std::size_t instancesPerType = static_cast<std::size_t> (maxLaunchInsertInstances);

        InsertRackEngine()
        {
            for (std::size_t i = 0; i < instancesPerType; ++i)
            {
                eqPool[i] = std::make_unique<MixNode> (std::make_unique<ParametricEqNode>());
                compPool[i] = std::make_unique<MixNode> (std::make_unique<InsertCompNode>());
                drivePool[i] = std::make_unique<MixNode> (std::make_unique<InsertDriveNode>());
                filterPool[i] = std::make_unique<MixNode> (std::make_unique<InsertFilterNode>());
                delayPool[i] = std::make_unique<MixNode> (std::make_unique<InsertDelayNode>());
                spacePool[i] = std::make_unique<MixNode> (std::make_unique<InsertSpaceNode>());
            }
        }

        void prepare (double engineSampleRate, int maxBlockSize, int numChannels)
        {
            for (std::size_t i = 0; i < instancesPerType; ++i)
            {
                eqPool[i]->prepare (engineSampleRate, maxBlockSize, numChannels);
                compPool[i]->prepare (engineSampleRate, maxBlockSize, numChannels);
                drivePool[i]->prepare (engineSampleRate, maxBlockSize, numChannels);
                filterPool[i]->prepare (engineSampleRate, maxBlockSize, numChannels);
                delayPool[i]->prepare (engineSampleRate, maxBlockSize, numChannels);
                spacePool[i]->prepare (engineSampleRate, maxBlockSize, numChannels);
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
                drivePool[i]->reset();
                filterPool[i]->reset();
                delayPool[i]->reset();
                spacePool[i]->reset();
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
                case ModuleKind::insertDrive:  return drivePool[idx].get();
                case ModuleKind::insertFilter: return filterPool[idx].get();
                case ModuleKind::insertDelay:  return delayPool[idx].get();
                case ModuleKind::insertSpace:  return spacePool[idx].get();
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
            {
                syncFromParameters();
                preSwap.process (ctx);
            }
        }

        void processMid (ProcessContext& ctx) noexcept
        {
            if (hasMid.load (std::memory_order_acquire))
            {
                syncFromParameters();
                midSwap.process (ctx);
            }
        }

        void processPost (ProcessContext& ctx) noexcept
        {
            if (hasPost.load (std::memory_order_acquire))
            {
                syncFromParameters();
                postSwap.process (ctx);
            }
        }

        // Binds all 152 modular insert APVTS raw parameter atomics once in the
        // processor constructor (off the audio thread).
        void bindParameters (juce::AudioProcessorValueTreeState& apvts)
        {
            // COMP x2
            compHandles[0] = {
                apvts.getRawParameterValue ("ins_comp1_thresh"),
                apvts.getRawParameterValue ("ins_comp1_ratio"),
                apvts.getRawParameterValue ("ins_comp1_attack"),
                apvts.getRawParameterValue ("ins_comp1_release"),
                apvts.getRawParameterValue ("ins_comp1_makeup"),
                apvts.getRawParameterValue ("ins_comp1_mix")
            };
            compHandles[1] = {
                apvts.getRawParameterValue ("ins_comp2_thresh"),
                apvts.getRawParameterValue ("ins_comp2_ratio"),
                apvts.getRawParameterValue ("ins_comp2_attack"),
                apvts.getRawParameterValue ("ins_comp2_release"),
                apvts.getRawParameterValue ("ins_comp2_makeup"),
                apvts.getRawParameterValue ("ins_comp2_mix")
            };

            // DRIVE x2
            driveHandles[0] = {
                apvts.getRawParameterValue ("ins_drive1_drive"),
                apvts.getRawParameterValue ("ins_drive1_tone"),
                apvts.getRawParameterValue ("ins_drive1_mix")
            };
            driveHandles[1] = {
                apvts.getRawParameterValue ("ins_drive2_drive"),
                apvts.getRawParameterValue ("ins_drive2_tone"),
                apvts.getRawParameterValue ("ins_drive2_mix")
            };

            // FILTER x2
            filterHandles[0] = {
                apvts.getRawParameterValue ("ins_filter1_cutoff"),
                apvts.getRawParameterValue ("ins_filter1_resonance"),
                apvts.getRawParameterValue ("ins_filter1_mode"),
                apvts.getRawParameterValue ("ins_filter1_mix")
            };
            filterHandles[1] = {
                apvts.getRawParameterValue ("ins_filter2_cutoff"),
                apvts.getRawParameterValue ("ins_filter2_resonance"),
                apvts.getRawParameterValue ("ins_filter2_mode"),
                apvts.getRawParameterValue ("ins_filter2_mix")
            };

            // DELAY x2
            delayHandles[0] = {
                apvts.getRawParameterValue ("ins_delay1_time"),
                apvts.getRawParameterValue ("ins_delay1_feedback"),
                apvts.getRawParameterValue ("ins_delay1_tone"),
                apvts.getRawParameterValue ("ins_delay1_low_cut"),
                apvts.getRawParameterValue ("ins_delay1_damp"),
                apvts.getRawParameterValue ("ins_delay1_ping_pong"),
                apvts.getRawParameterValue ("ins_delay1_mix")
            };
            delayHandles[1] = {
                apvts.getRawParameterValue ("ins_delay2_time"),
                apvts.getRawParameterValue ("ins_delay2_feedback"),
                apvts.getRawParameterValue ("ins_delay2_tone"),
                apvts.getRawParameterValue ("ins_delay2_low_cut"),
                apvts.getRawParameterValue ("ins_delay2_damp"),
                apvts.getRawParameterValue ("ins_delay2_ping_pong"),
                apvts.getRawParameterValue ("ins_delay2_mix")
            };

            // SPACE x2
            spaceHandles[0] = {
                apvts.getRawParameterValue ("ins_space1_size"),
                apvts.getRawParameterValue ("ins_space1_pre_delay"),
                apvts.getRawParameterValue ("ins_space1_damp"),
                apvts.getRawParameterValue ("ins_space1_width"),
                apvts.getRawParameterValue ("ins_space1_low_cut"),
                apvts.getRawParameterValue ("ins_space1_mix")
            };
            spaceHandles[1] = {
                apvts.getRawParameterValue ("ins_space2_size"),
                apvts.getRawParameterValue ("ins_space2_pre_delay"),
                apvts.getRawParameterValue ("ins_space2_damp"),
                apvts.getRawParameterValue ("ins_space2_width"),
                apvts.getRawParameterValue ("ins_space2_low_cut"),
                apvts.getRawParameterValue ("ins_space2_mix")
            };

            // EQ1 bands 1..12 + mix/out_gain
            eqHandles[0].bands = {{
                { apvts.getRawParameterValue ("ins_eq1_b1_freq"),  apvts.getRawParameterValue ("ins_eq1_b1_gain"),  apvts.getRawParameterValue ("ins_eq1_b1_q"),  apvts.getRawParameterValue ("ins_eq1_b1_type") },
                { apvts.getRawParameterValue ("ins_eq1_b2_freq"),  apvts.getRawParameterValue ("ins_eq1_b2_gain"),  apvts.getRawParameterValue ("ins_eq1_b2_q"),  apvts.getRawParameterValue ("ins_eq1_b2_type") },
                { apvts.getRawParameterValue ("ins_eq1_b3_freq"),  apvts.getRawParameterValue ("ins_eq1_b3_gain"),  apvts.getRawParameterValue ("ins_eq1_b3_q"),  apvts.getRawParameterValue ("ins_eq1_b3_type") },
                { apvts.getRawParameterValue ("ins_eq1_b4_freq"),  apvts.getRawParameterValue ("ins_eq1_b4_gain"),  apvts.getRawParameterValue ("ins_eq1_b4_q"),  apvts.getRawParameterValue ("ins_eq1_b4_type") },
                { apvts.getRawParameterValue ("ins_eq1_b5_freq"),  apvts.getRawParameterValue ("ins_eq1_b5_gain"),  apvts.getRawParameterValue ("ins_eq1_b5_q"),  apvts.getRawParameterValue ("ins_eq1_b5_type") },
                { apvts.getRawParameterValue ("ins_eq1_b6_freq"),  apvts.getRawParameterValue ("ins_eq1_b6_gain"),  apvts.getRawParameterValue ("ins_eq1_b6_q"),  apvts.getRawParameterValue ("ins_eq1_b6_type") },
                { apvts.getRawParameterValue ("ins_eq1_b7_freq"),  apvts.getRawParameterValue ("ins_eq1_b7_gain"),  apvts.getRawParameterValue ("ins_eq1_b7_q"),  apvts.getRawParameterValue ("ins_eq1_b7_type") },
                { apvts.getRawParameterValue ("ins_eq1_b8_freq"),  apvts.getRawParameterValue ("ins_eq1_b8_gain"),  apvts.getRawParameterValue ("ins_eq1_b8_q"),  apvts.getRawParameterValue ("ins_eq1_b8_type") },
                { apvts.getRawParameterValue ("ins_eq1_b9_freq"),  apvts.getRawParameterValue ("ins_eq1_b9_gain"),  apvts.getRawParameterValue ("ins_eq1_b9_q"),  apvts.getRawParameterValue ("ins_eq1_b9_type") },
                { apvts.getRawParameterValue ("ins_eq1_b10_freq"), apvts.getRawParameterValue ("ins_eq1_b10_gain"), apvts.getRawParameterValue ("ins_eq1_b10_q"), apvts.getRawParameterValue ("ins_eq1_b10_type") },
                { apvts.getRawParameterValue ("ins_eq1_b11_freq"), apvts.getRawParameterValue ("ins_eq1_b11_gain"), apvts.getRawParameterValue ("ins_eq1_b11_q"), apvts.getRawParameterValue ("ins_eq1_b11_type") },
                { apvts.getRawParameterValue ("ins_eq1_b12_freq"), apvts.getRawParameterValue ("ins_eq1_b12_gain"), apvts.getRawParameterValue ("ins_eq1_b12_q"), apvts.getRawParameterValue ("ins_eq1_b12_type") }
            }};
            eqHandles[0].mix = apvts.getRawParameterValue ("ins_eq1_mix");
            eqHandles[0].outGain = apvts.getRawParameterValue ("ins_eq1_out_gain");

            // EQ2 bands 1..12 + mix/out_gain
            eqHandles[1].bands = {{
                { apvts.getRawParameterValue ("ins_eq2_b1_freq"),  apvts.getRawParameterValue ("ins_eq2_b1_gain"),  apvts.getRawParameterValue ("ins_eq2_b1_q"),  apvts.getRawParameterValue ("ins_eq2_b1_type") },
                { apvts.getRawParameterValue ("ins_eq2_b2_freq"),  apvts.getRawParameterValue ("ins_eq2_b2_gain"),  apvts.getRawParameterValue ("ins_eq2_b2_q"),  apvts.getRawParameterValue ("ins_eq2_b2_type") },
                { apvts.getRawParameterValue ("ins_eq2_b3_freq"),  apvts.getRawParameterValue ("ins_eq2_b3_gain"),  apvts.getRawParameterValue ("ins_eq2_b3_q"),  apvts.getRawParameterValue ("ins_eq2_b3_type") },
                { apvts.getRawParameterValue ("ins_eq2_b4_freq"),  apvts.getRawParameterValue ("ins_eq2_b4_gain"),  apvts.getRawParameterValue ("ins_eq2_b4_q"),  apvts.getRawParameterValue ("ins_eq2_b4_type") },
                { apvts.getRawParameterValue ("ins_eq2_b5_freq"),  apvts.getRawParameterValue ("ins_eq2_b5_gain"),  apvts.getRawParameterValue ("ins_eq2_b5_q"),  apvts.getRawParameterValue ("ins_eq2_b5_type") },
                { apvts.getRawParameterValue ("ins_eq2_b6_freq"),  apvts.getRawParameterValue ("ins_eq2_b6_gain"),  apvts.getRawParameterValue ("ins_eq2_b6_q"),  apvts.getRawParameterValue ("ins_eq2_b6_type") },
                { apvts.getRawParameterValue ("ins_eq2_b7_freq"),  apvts.getRawParameterValue ("ins_eq2_b7_gain"),  apvts.getRawParameterValue ("ins_eq2_b7_q"),  apvts.getRawParameterValue ("ins_eq2_b7_type") },
                { apvts.getRawParameterValue ("ins_eq2_b8_freq"),  apvts.getRawParameterValue ("ins_eq2_b8_gain"),  apvts.getRawParameterValue ("ins_eq2_b8_q"),  apvts.getRawParameterValue ("ins_eq2_b8_type") },
                { apvts.getRawParameterValue ("ins_eq2_b9_freq"),  apvts.getRawParameterValue ("ins_eq2_b9_gain"),  apvts.getRawParameterValue ("ins_eq2_b9_q"),  apvts.getRawParameterValue ("ins_eq2_b9_type") },
                { apvts.getRawParameterValue ("ins_eq2_b10_freq"), apvts.getRawParameterValue ("ins_eq2_b10_gain"), apvts.getRawParameterValue ("ins_eq2_b10_q"), apvts.getRawParameterValue ("ins_eq2_b10_type") },
                { apvts.getRawParameterValue ("ins_eq2_b11_freq"), apvts.getRawParameterValue ("ins_eq2_b11_gain"), apvts.getRawParameterValue ("ins_eq2_b11_q"), apvts.getRawParameterValue ("ins_eq2_b11_type") },
                { apvts.getRawParameterValue ("ins_eq2_b12_freq"), apvts.getRawParameterValue ("ins_eq2_b12_gain"), apvts.getRawParameterValue ("ins_eq2_b12_q"), apvts.getRawParameterValue ("ins_eq2_b12_type") }
            }};
            eqHandles[1].mix = apvts.getRawParameterValue ("ins_eq2_mix");
            eqHandles[1].outGain = apvts.getRawParameterValue ("ins_eq2_out_gain");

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
                if (auto* node = dynamic_cast<InsertCompNode*> (compPool[i]->getInner()))
                {
                    const auto& h = compHandles[i];
                    node->setParams ({
                        loadOr (h.thresh, 0.0f),
                        loadOr (h.ratio, 2.0f),
                        loadOr (h.attack, 10.0f),
                        loadOr (h.release, 120.0f),
                        loadOr (h.makeup, 0.0f)
                    });
                    compPool[i]->setMix (loadOr (h.mix, 100.0f) * 0.01f);
                }

                // DRIVE
                if (auto* node = dynamic_cast<InsertDriveNode*> (drivePool[i]->getInner()))
                {
                    const auto& h = driveHandles[i];
                    node->setParams ({
                        loadOr (h.drive, 0.0f),
                        loadOr (h.tone, 0.5f)
                    });
                    drivePool[i]->setMix (loadOr (h.mix, 100.0f) * 0.01f);
                }

                // FILTER
                if (auto* node = dynamic_cast<InsertFilterNode*> (filterPool[i]->getInner()))
                {
                    const auto& h = filterHandles[i];
                    node->setParams ({
                        loadOr (h.cutoff, 18000.0f),
                        loadOr (h.resonance, 0.71f),
                        static_cast<int> (std::lround (loadOr (h.mode, 0.0f)))
                    });
                    filterPool[i]->setMix (loadOr (h.mix, 100.0f) * 0.01f);
                }

                // DELAY
                if (auto* node = dynamic_cast<InsertDelayNode*> (delayPool[i]->getInner()))
                {
                    const auto& h = delayHandles[i];
                    node->setParams ({
                        loadOr (h.time, 250.0f),
                        loadOr (h.feedback, 0.25f),
                        loadOr (h.tone, 0.6f),
                        loadOr (h.lowCut, 80.0f),
                        loadOr (h.damp, 0.3f),
                        loadOr (h.pingPong, 0.0f) >= 0.5f
                    });
                    delayPool[i]->setMix (loadOr (h.mix, 100.0f) * 0.01f);
                }

                // SPACE
                if (auto* node = dynamic_cast<InsertSpaceNode*> (spacePool[i]->getInner()))
                {
                    const auto& h = spaceHandles[i];
                    node->setParams ({
                        loadOr (h.size, 0.5f),
                        loadOr (h.preDelay, 12.0f),
                        loadOr (h.damp, 0.4f),
                        loadOr (h.width, 1.0f),
                        loadOr (h.lowCut, 80.0f)
                    });
                    spacePool[i]->setMix (loadOr (h.mix, 100.0f) * 0.01f);
                }

                // EQ (sync all 12 bands only when any APVTS value moved)
                if (auto* node = dynamic_cast<ParametricEqNode*> (eqPool[i]->getInner()))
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
                        next.bands[b] = { f, g, q, t };

                        const auto& pb = prev.bands[b];
                        if (std::abs (f - pb.freqHz) > 1.0e-4f
                            || std::abs (g - pb.gainDb) > 1.0e-4f
                            || std::abs (q - pb.q) > 1.0e-4f
                            || t != pb.type)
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
        std::array<std::unique_ptr<MixNode>, instancesPerType> drivePool;
        std::array<std::unique_ptr<MixNode>, instancesPerType> filterPool;
        std::array<std::unique_ptr<MixNode>, instancesPerType> delayPool;
        std::array<std::unique_ptr<MixNode>, instancesPerType> spacePool;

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
            std::atomic<float>* mix = nullptr;
        };
        struct DriveHandles
        {
            std::atomic<float>* drive = nullptr;
            std::atomic<float>* tone = nullptr;
            std::atomic<float>* mix = nullptr;
        };
        struct FilterHandles
        {
            std::atomic<float>* cutoff = nullptr;
            std::atomic<float>* resonance = nullptr;
            std::atomic<float>* mode = nullptr;
            std::atomic<float>* mix = nullptr;
        };
        struct DelayHandles
        {
            std::atomic<float>* time = nullptr;
            std::atomic<float>* feedback = nullptr;
            std::atomic<float>* tone = nullptr;
            std::atomic<float>* lowCut = nullptr;
            std::atomic<float>* damp = nullptr;
            std::atomic<float>* pingPong = nullptr;
            std::atomic<float>* mix = nullptr;
        };
        struct SpaceHandles
        {
            std::atomic<float>* size = nullptr;
            std::atomic<float>* preDelay = nullptr;
            std::atomic<float>* damp = nullptr;
            std::atomic<float>* width = nullptr;
            std::atomic<float>* lowCut = nullptr;
            std::atomic<float>* mix = nullptr;
        };
        struct EqBandHandles
        {
            std::atomic<float>* freq = nullptr;
            std::atomic<float>* gain = nullptr;
            std::atomic<float>* q = nullptr;
            std::atomic<float>* type = nullptr;
        };
        struct EqHandles
        {
            std::array<EqBandHandles, maxEqBands> bands {};
            std::atomic<float>* mix = nullptr;
            std::atomic<float>* outGain = nullptr;
        };

        std::array<CompHandles, instancesPerType> compHandles {};
        std::array<DriveHandles, instancesPerType> driveHandles {};
        std::array<FilterHandles, instancesPerType> filterHandles {};
        std::array<DelayHandles, instancesPerType> delayHandles {};
        std::array<SpaceHandles, instancesPerType> spaceHandles {};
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
