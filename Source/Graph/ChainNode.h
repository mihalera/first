// =============================================================================
//  Mix Box real-time audio graph contract (Stage 0 / P6 / P6c / P11 / §13b).
//
//  Defines ProcessContext (Audio + MIDI + reserved ModulationFrame),
//  SynthVoiceContract (future generator seam), ChainNode, per-sample smoothed
//  MixNode with latency-aligned dry ring, and non-owning ChainGraph.
//
//  Real-time safety contract:
//    * prepare() allocates and pre-touches buffers off the audio thread.
//    * process() / processBypassed() perform zero heap allocations, locks, or I/O.
//    * Bypassed latency-bearing nodes run processBypassed() to keep PDC intact.
// =============================================================================
#pragma once

#include "ChainModel.h"
#include "DSP/ModuleAutoGain.h"
#include "DSP/ModuleStereoLink.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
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
        float creativeIntensity = 1.0f;

        float offsetFor (std::size_t targetIndex) const noexcept
        {
            return targetIndex < offsets.size() ? offsets[targetIndex] : 0.0f;
        }
    };

    struct ProcessContext
    {
        juce::AudioBuffer<float>& audio;
        const juce::MidiBuffer* midi = nullptr;
        const ModulationFrame* mod = nullptr;
        double engineSampleRate = 48000.0;
        double hostTempoBpm = 120.0;
        bool hostRolling = true;
        const juce::AudioBuffer<float>* sidechain = nullptr;
        bool sidechainConnected = false;
        int sidechainOffset = 0;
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
        virtual void processBypassed (ProcessContext& ctx) noexcept { juce::ignoreUnused (ctx); }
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

        void setAutoGain (bool enabled) noexcept
        {
            autoGainEnabled.store (enabled, std::memory_order_relaxed);
        }

        bool getAutoGain() const noexcept
        {
            return autoGainEnabled.load (std::memory_order_relaxed);
        }

        void setStLink (float stLink01) noexcept
        {
            stLinkTarget.store (juce::jlimit (0.0f, 1.0f, stLink01), std::memory_order_relaxed);
        }

        float getStLink() const noexcept
        {
            return stLinkTarget.load (std::memory_order_relaxed);
        }

        void setSkipPostStereoLink (bool skip) noexcept
        {
            skipPostStereoLink = skip;
        }

        void prepare (double sampleRate, int maxBlockSize, int numChannels) override
        {
            if (inner != nullptr)
                inner->prepare (sampleRate, maxBlockSize, numChannels);

            const int ch = juce::jmax (1, numChannels);
            const int block = juce::jmax (1, maxBlockSize);
            dry.setSize (ch, block, false, true, true);
            dry.clear();

            if (maxLatency > 0)
            {
                dryDelayRing.setSize (ch, maxLatency + 1, false, true, true);
                dryDelayRing.clear();
            }
            else
            {
                dryDelayRing.setSize (0, 0, false, false, true);
            }

            dryDelayWritePos = 0;
            mixSmoothed.reset (sampleRate > 0.0 ? sampleRate : 48000.0, 0.02);
            mixSmoothed.setCurrentAndTargetValue (mixTarget.load (std::memory_order_relaxed));
            autoGainSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
            autoGain.prepare (autoGainSampleRate);
            stereoLink.prepare (autoGainSampleRate);
        }

        void reset() noexcept override
        {
            if (inner != nullptr)
                inner->reset();
            dry.clear();
            dryDelayRing.clear();
            dryDelayWritePos = 0;
            mixSmoothed.setCurrentAndTargetValue (mixTarget.load (std::memory_order_relaxed));
            autoGain.reset();
            stereoLink.reset();
        }

        void processBypassed (ProcessContext& ctx) noexcept override
        {
            if (inner == nullptr)
                return;

            const int lat = juce::jlimit (0, maxLatency, inner->latencySamples());
            const int ringLen = dryDelayRing.getNumSamples();
            const int numSamples = ctx.audio.getNumSamples();
            const int numChannels = juce::jmin (ctx.audio.getNumChannels(), dryDelayRing.getNumChannels());
            if (lat <= 0 || ringLen <= lat || numSamples <= 0 || numChannels <= 0)
                return;

            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto* ring = dryDelayRing.getWritePointer (ch);
                auto* data = ctx.audio.getWritePointer (ch);
                int w = dryDelayWritePos;
                for (int i = 0; i < numSamples; ++i)
                {
                    const float in = data[i];
                    ring[w] = in;
                    const int r = (w - lat + ringLen) % ringLen;
                    data[i] = ring[r];
                    w = (w + 1) % ringLen;
                }
            }
            dryDelayWritePos = (dryDelayWritePos + numSamples) % ringLen;
        }

        void process (ProcessContext& ctx) noexcept override
        {
            if (inner == nullptr)
                return;

            if (bypass.load (std::memory_order_relaxed))
            {
                processBypassed (ctx);
                return;
            }

            const int totalSamples = ctx.audio.getNumSamples();
            const int maxChunk = dry.getNumSamples();
            if (totalSamples <= 0 || maxChunk <= 0)
                return;

            if (totalSamples > maxChunk)
            {
                const int viewCh = juce::jmin (2, ctx.audio.getNumChannels());
                for (int offset = 0; offset < totalSamples; offset += maxChunk)
                {
                    const int chunk = std::min (maxChunk, totalSamples - offset);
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

        int latencySamples() const noexcept override
        {
            return inner != nullptr ? inner->latencySamples() : 0;
        }

        ChainNode* getInner() noexcept { return inner.get(); }
        const ChainNode* getInner() const noexcept { return inner.get(); }

    private:
        void processSingleChunk (ProcessContext& ctx) noexcept
        {
            const int numSamples = ctx.audio.getNumSamples();
            const int numChannels = juce::jmin (ctx.audio.getNumChannels(), dry.getNumChannels());
            if (numSamples <= 0 || numChannels <= 0)
                return;

            const int lat = juce::jlimit (0, maxLatency, inner->latencySamples());
            const float target = mixTarget.load (std::memory_order_relaxed);
            const bool agOn = autoGainEnabled.load (std::memory_order_relaxed);
            const float stLink = stLinkTarget.load (std::memory_order_relaxed);
            const bool needAg = agOn || autoGain.isActive();
            const bool needLink = ! skipPostStereoLink && numChannels >= 2 && stLink < 0.999f;
            if (ctx.engineSampleRate > 0.0 && std::abs (ctx.engineSampleRate - autoGainSampleRate) > 1.0)
            {
                autoGainSampleRate = ctx.engineSampleRate;
                autoGain.setSampleRate (autoGainSampleRate);
                stereoLink.setSampleRate (autoGainSampleRate);
            }
            mixSmoothed.setTargetValue (target);

            // Bit-exact zero-latency passthrough when settled at 100 % wet.
            // When lat > 0, keep pumping dryDelayRing so automating MIX downward
            // never reads unprimed zeros from the alignment ring.
            if (lat == 0 && target >= 1.0f && ! mixSmoothed.isSmoothing() && ! needAg && ! needLink)
            {
                inner->process (ctx);
                return;
            }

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
                if (needAg)
                    autoGain.processBlock (dry.getReadPointer (0),
                                           numChannels > 1 ? dry.getReadPointer (1) : nullptr,
                                           ctx.audio.getWritePointer (0),
                                           numChannels > 1 ? ctx.audio.getWritePointer (1) : nullptr,
                                           numSamples, numChannels, false, stLink);
                return;
            }

            inner->process (ctx);

            if (target >= 1.0f && ! mixSmoothed.isSmoothing())
            {
                // 100% wet with auto-gain active/fading: skip wet/dry blend.
            }
            else
            {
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

            if (needLink)
            {
                stereoLink.processBlock (dry.getReadPointer (0),
                                         dry.getReadPointer (1),
                                         ctx.audio.getWritePointer (0),
                                         ctx.audio.getWritePointer (1),
                                         numSamples, numChannels, stLink);
            }

            if (needAg)
            {
                autoGain.processBlock (dry.getReadPointer (0),
                                       numChannels > 1 ? dry.getReadPointer (1) : nullptr,
                                       ctx.audio.getWritePointer (0),
                                       numChannels > 1 ? ctx.audio.getWritePointer (1) : nullptr,
                                       numSamples, numChannels, agOn, stLink);
            }
        }

        std::unique_ptr<ChainNode> inner;
        std::atomic<float> mixTarget { 1.0f };
        std::atomic<bool> autoGainEnabled { false };
        std::atomic<float> stLinkTarget { 1.0f };
        bool skipPostStereoLink = false;
        j37dsp::ModuleAutoGain autoGain;
        j37dsp::ModuleStereoLink stereoLink;
        double autoGainSampleRate = 48000.0;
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
            {
                if (node == nullptr)
                    continue;
                if (node->bypass.load (std::memory_order_relaxed))
                    node->processBypassed (ctx);
                else
                    node->process (ctx);
            }
        }

        int latencySamples() const noexcept
        {
            int total = 0;
            for (const auto* node : nodes)
                if (node != nullptr)
                    total += node->latencySamples();
            return total;
        }

        std::size_t size() const noexcept { return nodes.size(); }
        const std::vector<ChainNode*>& nodeList() const noexcept { return nodes; }

    private:
        std::vector<ChainNode*> nodes;
    };
}
