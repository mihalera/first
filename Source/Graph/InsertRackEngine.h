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
            feedback.store (juce::jlimit (0.0f, 0.92f, next.feedback), std::memory_order_relaxed);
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
        }

        void process (ProcessContext& ctx) noexcept override
        {
            const int ringLen = ring.getNumSamples();
            const int n = ctx.audio.getNumSamples();
            const int chs = juce::jmin (2, ctx.audio.getNumChannels());
            if (ringLen <= 8 || n <= 0 || chs <= 0)
                return;

            const float fb = feedback.load (std::memory_order_relaxed);
            const float dmp = damp.load (std::memory_order_relaxed);
            const bool pp = pingPong.load (std::memory_order_relaxed) && chs == 2;
            const int delaySamples = juce::jlimit (
                1, ringLen - 2,
                static_cast<int> (timeMs.load (std::memory_order_relaxed) * 0.001 * sampleRate));

            auto* rL = ring.getWritePointer (0);
            auto* rR = ring.getWritePointer (1);
            auto* dL = ctx.audio.getWritePointer (0);
            auto* dR = (chs > 1) ? ctx.audio.getWritePointer (1) : nullptr;

            int w = writePos;
            for (int i = 0; i < n; ++i)
            {
                const int rd = (w - delaySamples + ringLen) % ringLen;
                const float tapL = rL[rd];
                const float tapR = rR[rd];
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
        std::atomic<float> timeMs { 250.0f };
        std::atomic<float> feedback { 0.35f };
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
                case ModuleKind::input:
                case ModuleKind::tape:
                case ModuleKind::saturation:
                case ModuleKind::delay:
                case ModuleKind::space:
                case ModuleKind::vinyl:
                case ModuleKind::dynamics:
                case ModuleKind::rack:
                case ModuleKind::autotune:
                case ModuleKind::output:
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

        std::atomic<bool> hasPre { false };
        std::atomic<bool> hasMid { false };
        std::atomic<bool> hasPost { false };
        ChainState chainState {};
    };
}
