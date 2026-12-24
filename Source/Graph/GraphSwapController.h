// =============================================================================
//  Zero-reset, lock-free off-thread ChainGraph swapper (Stage 0 / P6 / P11).
//
//  All ChainNode instances live in a persistent pool owned outside the graph so
//  reordering or adding one module never resets unrelated Reverb/Delay/Neural
//  tails. Graphs are built on the message thread, published atomically via
//  release/acquire, crossfaded over one audio block on swap via pre-allocated
//  fadeScratch, and retired back to the message thread via a fixed-capacity
//  lock-free SPSC ring (zero audio-thread allocations or deletions).
// =============================================================================
#pragma once

#include "ChainNode.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <memory>

namespace mibox
{
    class GraphSwapController
    {
    public:
        static constexpr std::size_t retireRingCapacity = 32;

        GraphSwapController() = default;

        ~GraphSwapController()
        {
            reclaimRetired();
            if (auto* pending = readyToSwap.exchange (nullptr, std::memory_order_acq_rel))
                delete pending;
            if (auto* active = activeGraph.exchange (nullptr, std::memory_order_acq_rel))
                delete active;
        }

        GraphSwapController (const GraphSwapController&) = delete;
        GraphSwapController& operator= (const GraphSwapController&) = delete;

        void prepare (int maxBlockSize, int numChannels)
        {
            const int ch = juce::jmax (1, numChannels);
            const int blk = juce::jmax (1, maxBlockSize);
            fadeScratch.setSize (ch, blk, false, true, true);
        }

        // Message thread: safely reclaim retired graphs from audio thread.
        void reclaimRetired() noexcept
        {
            auto readIdx = retireRead.load (std::memory_order_relaxed);
            const auto writeIdx = retireWrite.load (std::memory_order_acquire);
            while (readIdx != writeIdx)
            {
                auto* oldGraph = retireRing[readIdx % retireRingCapacity];
                retireRing[readIdx % retireRingCapacity] = nullptr;
                delete oldGraph;
                ++readIdx;
            }
            retireRead.store (readIdx, std::memory_order_release);
        }

        // Message thread: publish a newly built graph (non-owning node pointers).
        void publishGraph (std::unique_ptr<ChainGraph> next) noexcept
        {
            reclaimRetired();
            auto* raw = next.release();
            if (auto* unconsumed = readyToSwap.exchange (raw, std::memory_order_acq_rel))
                delete unconsumed; // audio thread never observed it
        }

        // Audio thread: wait-free process with 1-block linear crossfade on topology swap.
        void process (ProcessContext& ctx) noexcept
        {
            auto* current = activeGraph.load (std::memory_order_relaxed);
            auto* incoming = readyToSwap.exchange (nullptr, std::memory_order_acquire);

            if (incoming == nullptr)
            {
                if (current != nullptr)
                    current->process (ctx);
                return;
            }

            const int numSamples = juce::jmin (ctx.audio.getNumSamples(), fadeScratch.getNumSamples());
            const int numChannels = juce::jmin (ctx.audio.getNumChannels(), fadeScratch.getNumChannels());

            bool sharesNode = false;
            if (current != nullptr)
            {
                const auto& curNodes = current->nodeList();
                const auto& nextNodes = incoming->nodeList();
                for (auto* a : curNodes)
                {
                    if (a == nullptr)
                        continue;
                    for (auto* b : nextNodes)
                    {
                        if (a == b)
                        {
                            sharesNode = true;
                            break;
                        }
                    }
                    if (sharesNode)
                        break;
                }
            }

            if (current != nullptr && ! sharesNode && numSamples > 1 && numChannels > 0)
            {
                float* oldPtrs[2] {};
                const int viewCh = juce::jmin (2, numChannels);
                for (int ch = 0; ch < viewCh; ++ch)
                {
                    fadeScratch.copyFrom (ch, 0, ctx.audio, ch, 0, numSamples);
                    oldPtrs[ch] = fadeScratch.getWritePointer (ch);
                }

                juce::AudioBuffer<float> oldView (oldPtrs, viewCh, numSamples);
                ProcessContext oldCtx { oldView, ctx.midi, ctx.mod,
                                        ctx.engineSampleRate, ctx.hostTempoBpm, ctx.hostRolling };
                current->process (oldCtx);
                incoming->process (ctx);

                const float invN = 1.0f / static_cast<float> (numSamples);
                for (int i = 0; i < numSamples; ++i)
                {
                    const float w = static_cast<float> (i + 1) * invN;
                    const float invW = 1.0f - w;
                    for (int ch = 0; ch < viewCh; ++ch)
                    {
                        auto* dst = ctx.audio.getWritePointer (ch);
                        dst[i] = fadeScratch.getSample (ch, i) * invW + dst[i] * w;
                    }
                }
            }
            else
            {
                incoming->process (ctx);
            }

            activeGraph.store (incoming, std::memory_order_release);
            if (current != nullptr)
                pushRetired (current);
        }

        int activeLatencySamples() const noexcept
        {
            const auto* current = activeGraph.load (std::memory_order_acquire);
            return current != nullptr ? current->latencySamples() : 0;
        }

    private:
        void pushRetired (ChainGraph* oldGraph) noexcept
        {
            const auto writeIdx = retireWrite.load (std::memory_order_relaxed);
            const auto readIdx = retireRead.load (std::memory_order_acquire);
            if (writeIdx - readIdx < retireRingCapacity)
            {
                retireRing[writeIdx % retireRingCapacity] = oldGraph;
                retireWrite.store (writeIdx + 1, std::memory_order_release);
            }
            // Ring capacity is 32 pending swaps; message thread drains on every edit/timer tick.
        }

        std::atomic<ChainGraph*> activeGraph { nullptr };
        std::atomic<ChainGraph*> readyToSwap { nullptr };
        std::array<ChainGraph*, retireRingCapacity> retireRing {};
        std::atomic<std::size_t> retireRead { 0 };
        std::atomic<std::size_t> retireWrite { 0 };
        juce::AudioBuffer<float> fadeScratch;
    };
}
