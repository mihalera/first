// =============================================================================
//  Mix Box real-time audio graph contract (Stage 0 / P6 / P6c / P11 / §13b).
//
//  Defines ProcessContext (Audio + MIDI + reserved ModulationFrame),
//  SynthVoiceContract (future generator seam), ChainNode, per-sample smoothed
//  MixNode with latency-aligned dry ring, and non-owning ChainGraph.
//
//  Real-time safety contract:
//    * prepare() allocates buffers and resets smoothers off the audio thread.
//    * process() performs zero heap allocations, locks, or I/O.
// =============================================================================
#pragma once

#include "ChainModel.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <memory>
#include <span>
#include <vector>

namespace mibox
{
    inline constexpr std::size_t reservedMacroCount = 8;

    struct ModulationFrame
    {
        std::array<float, reservedMacroCount> macros {};
        std::span<const float> offsets {};
    };

    struct ProcessContext
    {
        juce::AudioBuffer<float>& audio;
        const juce::MidiBuffer* midi = nullptr;
        const ModulationFrame* mod = nullptr;
        double engineSampleRate = 48000.0;
        double hostTempoBpm = 120.0;
        bool hostRolling = true;
    };

    // Header-only sound-source seam reserved for future MiBoX Synth target (§13b).
    struct SynthVoiceContract
    {
        virtual ~SynthVoiceContract() = default;
        virtual void noteOn (int midiChannel, int midiNote, float velocity) noexcept = 0;
        virtual void noteOff (int midiChannel, int midiNote, float velocity) noexcept = 0;
        virtual void renderNextBlock (ProcessContext& ctx) noexcept = 0;
    };

    struct ChainNode
    {
        virtual ~ChainNode() = default;
        virtual SlotKind slotKind() const noexcept { return SlotKind::effect; }
        virtual void prepare (double sampleRate, int maxBlockSize, int numChannels) = 0;
        virtual void reset() noexcept = 0;
        virtual void process (ProcessContext& ctx) noexcept = 0;
        virtual int latencySamples() const noexcept { return 0; }

        std::atomic<bool> bypass { false };
    };

    class MixNode final : public ChainNode
    {
    public:
        explicit MixNode (std::unique_ptr<ChainNode> innerNode, int maxLatencySamplesIn = 0)
            : inner (std::move (innerNode)), maxLatency (juce::jmax (0, maxLatencySamplesIn))
        {
        }

        void setMix (float normalizedMix) noexcept
        {
            mixTarget.store (juce::jlimit (0.0f, 1.0f, normalizedMix), std::memory_order_relaxed);
        }

        float getMixTarget() const noexcept
        {
            return mixTarget.load (std::memory_order_relaxed);
        }

        void prepare (double sampleRate, int maxBlockSize, int numChannels) override
        {
            if (inner != nullptr)
                inner->prepare (sampleRate, maxBlockSize, numChannels);

            const int ch = juce::jmax (1, numChannels);
            const int block = juce::jmax (1, maxBlockSize);
            dry.setSize (ch, block, false, true, true);

            if (maxLatency > 0)
                dryDelayRing.setSize (ch, maxLatency + 1, false, true, true);
            else
                dryDelayRing.setSize (0, 0, false, false, true);

            dryDelayWritePos = 0;
            mixSmoothed.reset (sampleRate > 0.0 ? sampleRate : 48000.0, 0.02);
            mixSmoothed.setCurrentAndTargetValue (mixTarget.load (std::memory_order_relaxed));
        }

        void reset() noexcept override
        {
            if (inner != nullptr)
                inner->reset();
            dry.clear();
            dryDelayRing.clear();
            dryDelayWritePos = 0;
            mixSmoothed.setCurrentAndTargetValue (mixTarget.load (std::memory_order_relaxed));
        }

        void process (ProcessContext& ctx) noexcept override
        {
            if (inner == nullptr || bypass.load (std::memory_order_relaxed))
                return;

            const int numSamples = juce::jmin (ctx.audio.getNumSamples(), dry.getNumSamples());
            const int numChannels = juce::jmin (ctx.audio.getNumChannels(), dry.getNumChannels());
            if (numSamples <= 0 || numChannels <= 0)
                return;

            const int lat = juce::jlimit (0, maxLatency, inner->latencySamples());
            const float target = mixTarget.load (std::memory_order_relaxed);
            mixSmoothed.setTargetValue (target);

            // Bit-exact zero-latency passthrough when settled at 100 % wet.
            // When lat > 0, keep pumping dryDelayRing so automating MIX downward
            // never reads unprimed zeros from the alignment ring.
            if (lat == 0 && target >= 1.0f && ! mixSmoothed.isSmoothing())
            {
                inner->process (ctx);
                return;
            }

            // Capture dry leg (phase-aligned when lat > 0).
            const int ringLen = dryDelayRing.getNumSamples();
            for (int ch = 0; ch < numChannels; ++ch)
            {
                if (lat == 0 || ringLen <= lat)
                {
                    dry.copyFrom (ch, 0, ctx.audio, ch, 0, numSamples);
                }
                else
                {
                    auto* ring = dryDelayRing.getWritePointer (ch);
                    auto* dst = dry.getWritePointer (ch);
                    const auto* src = ctx.audio.getReadPointer (ch);
                    int w = dryDelayWritePos;
                    for (int i = 0; i < numSamples; ++i)
                    {
                        ring[w] = src[i];
                        const int r = (w - lat + ringLen) % ringLen;
                        dst[i] = ring[r];
                        w = (w + 1) % ringLen;
                    }
                }
            }

            if (lat > 0 && ringLen > lat)
                dryDelayWritePos = (dryDelayWritePos + numSamples) % ringLen;

            // Bit-exact dry when settled at 0 % wet (still run dry capture above).
            if (target <= 0.0f && ! mixSmoothed.isSmoothing())
            {
                inner->process (ctx);
                for (int ch = 0; ch < numChannels; ++ch)
                    ctx.audio.copyFrom (ch, 0, dry, ch, 0, numSamples);
                return;
            }

            inner->process (ctx);

            for (int i = 0; i < numSamples; ++i)
            {
                const float m = mixSmoothed.getNextValue();
                const float invM = 1.0f - m;
                for (int ch = 0; ch < numChannels; ++ch)
                {
                    auto* wet = ctx.audio.getWritePointer (ch);
                    wet[i] = dry.getSample (ch, i) * invM + wet[i] * m;
                }
            }
        }

        int latencySamples() const noexcept override
        {
            if (inner == nullptr || bypass.load (std::memory_order_relaxed))
                return 0;
            return inner->latencySamples();
        }

        ChainNode* getInner() noexcept { return inner.get(); }
        const ChainNode* getInner() const noexcept { return inner.get(); }

    private:
        std::unique_ptr<ChainNode> inner;
        std::atomic<float> mixTarget { 1.0f };
        juce::LinearSmoothedValue<float> mixSmoothed;
        juce::AudioBuffer<float> dry;
        juce::AudioBuffer<float> dryDelayRing;
        int maxLatency = 0;
        int dryDelayWritePos = 0;
    };

    class ChainGraph
    {
    public:
        void setNodes (std::vector<ChainNode*> activeNodes)
        {
            nodes = std::move (activeNodes);
        }

        void prepare (double sampleRate, int maxBlockSize, int numChannels)
        {
            for (auto* node : nodes)
                if (node != nullptr)
                    node->prepare (sampleRate, maxBlockSize, numChannels);
        }

        void reset() noexcept
        {
            for (auto* node : nodes)
                if (node != nullptr)
                    node->reset();
        }

        void process (ProcessContext& ctx) noexcept
        {
            for (auto* node : nodes)
                if (node != nullptr && ! node->bypass.load (std::memory_order_relaxed))
                    node->process (ctx);
        }

        int latencySamples() const noexcept
        {
            int total = 0;
            for (const auto* node : nodes)
                if (node != nullptr && ! node->bypass.load (std::memory_order_relaxed))
                    total += node->latencySamples();
            return total;
        }

        std::size_t size() const noexcept { return nodes.size(); }
        const std::vector<ChainNode*>& nodeList() const noexcept { return nodes; }

    private:
        std::vector<ChainNode*> nodes;
    };
}
