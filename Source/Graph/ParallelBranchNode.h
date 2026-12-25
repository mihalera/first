// =============================================================================
//  ParallelBranchNode: acyclic parallel split-and-merge ChainNode (Stage 5).
//
//  Features:
//    * Up to 4 parallel branches with per-branch gain, mute, and solo
//    * Selectable mix law: sum, average (1/N), or equal-power (1/sqrt(N))
//    * Cycle validation (rejects self-cycles and nested mutual cycles)
//    * Pre-allocated delay alignment rings aligning every branch to
//      max(branchLatency) so parallel splits null cleanly with zero phase comb
//    * Oversized block chunking and PDC-invariant bypass
// =============================================================================
#pragma once

#include "ChainNode.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace mibox
{
    enum class ParallelMixLaw : int
    {
        sum = 0,
        average = 1,
        equalPower = 2
    };

    struct ParallelBranch
    {
        ChainNode* node = nullptr;
        float gain = 1.0f;
        bool muted = false;
        bool solo = false;
    };

    class ParallelBranchNode final : public ChainNode
    {
    public:
        static constexpr std::size_t maxBranches = 4;
        static constexpr int maxAlignLatency = 4096;

        void setMixLaw (ParallelMixLaw law) noexcept { mixLaw = law; }
        ParallelMixLaw getMixLaw() const noexcept { return mixLaw; }

        /** Sets parallel branches after verifying the graph remains acyclic.
            Returns false (leaving existing configuration unchanged) on cycle. */
        bool setBranches (const std::array<ParallelBranch, maxBranches>& branchesIn,
                          std::size_t countIn) noexcept
        {
            const std::size_t n = std::min (countIn, maxBranches);
            for (std::size_t i = 0; i < n; ++i)
            {
                if (containsNode (branchesIn[i].node, this, 0))
                    return false;
            }
            branches = branchesIn;
            branchCount = n;
            return true;
        }

        std::size_t getBranchCount() const noexcept { return branchCount; }

        void prepare (double sampleRate, int maxBlockSize, int numChannels) override
        {
            preparedBlockSize = juce::jmax (1, maxBlockSize);
            preparedChannels = juce::jmax (1, numChannels);
            accumBuf.setSize (preparedChannels, preparedBlockSize, false, true, true);
            accumBuf.clear();

            for (std::size_t b = 0; b < maxBranches; ++b)
            {
                branchWork[b].setSize (preparedChannels, preparedBlockSize, false, true, true);
                branchWork[b].clear();
                branchDelayRings[b].setSize (preparedChannels, maxAlignLatency + 1, false, true, true);
                branchDelayRings[b].clear();
                ringWritePos[b] = 0;
                if (b < branchCount && branches[b].node != nullptr)
                    branches[b].node->prepare (sampleRate, preparedBlockSize, preparedChannels);
            }
        }

        void reset() noexcept override
        {
            accumBuf.clear();
            for (std::size_t b = 0; b < maxBranches; ++b)
            {
                branchWork[b].clear();
                branchDelayRings[b].clear();
                ringWritePos[b] = 0;
                if (b < branchCount && branches[b].node != nullptr)
                    branches[b].node->reset();
            }
        }

        int latencySamples() const noexcept override
        {
            int maxLat = 0;
            for (std::size_t b = 0; b < branchCount; ++b)
            {
                if (branches[b].node != nullptr)
                    maxLat = std::max (maxLat, branches[b].node->latencySamples());
            }
            return std::min (maxLat, maxAlignLatency);
        }

        void processBypassed (ProcessContext& ctx) noexcept override
        {
            const int lat = latencySamples();
            if (lat <= 0)
                return;
            applyDelay (ctx.audio, 0, lat);
        }

        void process (ProcessContext& ctx) noexcept override
        {
            if (bypass.load (std::memory_order_relaxed))
            {
                processBypassed (ctx);
                return;
            }

            const int totalSamples = ctx.audio.getNumSamples();
            if (totalSamples <= 0 || preparedBlockSize <= 0)
                return;

            if (totalSamples > preparedBlockSize)
            {
                const int viewCh = juce::jmin (preparedChannels, ctx.audio.getNumChannels());
                for (int offset = 0; offset < totalSamples; offset += preparedBlockSize)
                {
                    const int chunk = std::min (preparedBlockSize, totalSamples - offset);
                    float* subPtrs[2] {};
                    for (int ch = 0; ch < viewCh; ++ch)
                        subPtrs[ch] = ctx.audio.getWritePointer (ch) + offset;
                    juce::AudioBuffer<float> subView (subPtrs, viewCh, chunk);
                    ProcessContext subCtx { subView, ctx.midi, ctx.mod,
                                            ctx.engineSampleRate, ctx.hostTempoBpm, ctx.hostRolling,
                                            ctx.sidechain, ctx.sidechainConnected,
                                            ctx.sidechainOffset + offset };
                    processSingleChunk (subCtx);
                }
                return;
            }

            processSingleChunk (ctx);
        }

    private:
        static bool containsNode (const ChainNode* candidate,
                                  const ParallelBranchNode* target, int depth) noexcept
        {
            if (candidate == nullptr || depth > 16)
                return false;
            if (candidate == target)
                return true;
            if (const auto* nested = dynamic_cast<const ParallelBranchNode*> (candidate))
            {
                for (std::size_t i = 0; i < nested->branchCount; ++i)
                    if (containsNode (nested->branches[i].node, target, depth + 1))
                        return true;
            }
            return false;
        }

        void applyDelay (juce::AudioBuffer<float>& buf, std::size_t branchIdx, int delaySamples) noexcept
        {
            const int ringLen = branchDelayRings[branchIdx].getNumSamples();
            const int n = buf.getNumSamples();
            const int chs = std::min (buf.getNumChannels(), branchDelayRings[branchIdx].getNumChannels());
            if (delaySamples <= 0 || ringLen <= delaySamples || n <= 0 || chs <= 0)
                return;

            const int startW = ringWritePos[branchIdx];
            for (int ch = 0; ch < chs; ++ch)
            {
                auto* ring = branchDelayRings[branchIdx].getWritePointer (ch);
                auto* data = buf.getWritePointer (ch);
                int w = startW;
                for (int i = 0; i < n; ++i)
                {
                    ring[w] = data[i];
                    const int r = (w - delaySamples + ringLen) % ringLen;
                    data[i] = ring[r];
                    w = (w + 1) % ringLen;
                }
            }
            ringWritePos[branchIdx] = (startW + n) % ringLen;
        }

        void processSingleChunk (ProcessContext& ctx) noexcept
        {
            const int n = ctx.audio.getNumSamples();
            const int chs = std::min (ctx.audio.getNumChannels(), preparedChannels);
            if (n <= 0 || chs <= 0 || branchCount == 0)
                return;

            bool anySolo = false;
            int activeCount = 0;
            for (std::size_t b = 0; b < branchCount; ++b)
                if (branches[b].node != nullptr && branches[b].solo)
                    anySolo = true;

            for (std::size_t b = 0; b < branchCount; ++b)
            {
                const auto& br = branches[b];
                if (br.node == nullptr)
                    continue;
                const bool active = anySolo ? br.solo : ! br.muted;
                if (active)
                    ++activeCount;
            }

            if (activeCount == 0)
            {
                ctx.audio.clear();
                return;
            }

            float lawGain = 1.0f;
            if (mixLaw == ParallelMixLaw::average)
                lawGain = 1.0f / static_cast<float> (activeCount);
            else if (mixLaw == ParallelMixLaw::equalPower)
                lawGain = 1.0f / std::sqrt (static_cast<float> (activeCount));

            const int maxLat = latencySamples();
            accumBuf.clear (0, n);

            for (std::size_t b = 0; b < branchCount; ++b)
            {
                const auto& br = branches[b];
                if (br.node == nullptr)
                    continue;
                const bool active = anySolo ? br.solo : ! br.muted;
                if (! active)
                    continue;

                float* workPtrs[2] {};
                for (int ch = 0; ch < chs; ++ch)
                {
                    branchWork[b].copyFrom (ch, 0, ctx.audio, ch, 0, n);
                    workPtrs[ch] = branchWork[b].getWritePointer (ch);
                }

                juce::AudioBuffer<float> workView (workPtrs, chs, n);
                ProcessContext subCtx { workView, ctx.midi, ctx.mod,
                                        ctx.engineSampleRate, ctx.hostTempoBpm, ctx.hostRolling,
                                        ctx.sidechain, ctx.sidechainConnected, ctx.sidechainOffset };
                br.node->process (subCtx);

                const int pad = std::max (0, maxLat - std::min (br.node->latencySamples(), maxAlignLatency));
                if (pad > 0)
                    applyDelay (workView, b, pad);

                const float scale = br.gain * lawGain;
                for (int ch = 0; ch < chs; ++ch)
                    accumBuf.addFrom (ch, 0, workView, ch, 0, n, scale);
            }

            for (int ch = 0; ch < chs; ++ch)
                ctx.audio.copyFrom (ch, 0, accumBuf, ch, 0, n);
        }

        ParallelMixLaw mixLaw = ParallelMixLaw::average;
        std::array<ParallelBranch, maxBranches> branches {};
        std::size_t branchCount = 0;
        int preparedBlockSize = 0;
        int preparedChannels = 0;
        juce::AudioBuffer<float> accumBuf;
        std::array<juce::AudioBuffer<float>, maxBranches> branchWork;
        std::array<juce::AudioBuffer<float>, maxBranches> branchDelayRings;
        std::array<int, maxBranches> ringWritePos {};
    };
} // namespace mibox
