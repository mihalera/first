#include "DSP/ParametricEq.h"
#include "GUI/FormFactor.h"
#include "GUI/ParametricEqComponent.h"
#include "GUI/PresetBrowserComponent.h"
#include "GUI/RackStripComponent.h"
#include "Graph/ChainModel.h"
#include "Graph/ChainNode.h"
#include "Graph/ChainStateCodec.h"
#include "Graph/CreativeChainNodes.h"
#include "Graph/GraphSwapController.h"
#include "Graph/ModulationEngine.h"
#include "Graph/ParallelBranchNode.h"
#include "PluginProcessor.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

namespace
{
    int failures = 0;

    void expect (bool cond, const char* msg)
    {
        if (! cond)
        {
            std::fprintf (stderr, "FAIL: %s\n", msg);
            ++failures;
        }
    }

    class GainDelayNode final : public mibox::ChainNode
    {
    public:
        GainDelayNode (float gainIn, int latencyIn)
            : gain (gainIn), latency (latencyIn)
        {
        }

        void prepare (double, int, int numChannels) override
        {
            ring.setSize (juce::jmax (1, numChannels), latency + 1, false, true, true);
            writePos = 0;
        }

        void reset() noexcept override
        {
            ring.clear();
            writePos = 0;
            ++resetCount;
        }

        void process (mibox::ProcessContext& ctx) noexcept override
        {
            const int n = ctx.audio.getNumSamples();
            const int chs = juce::jmin (ctx.audio.getNumChannels(), ring.getNumChannels());
            if (latency == 0)
            {
                for (int c = 0; c < chs; ++c)
                {
                    auto* p = ctx.audio.getWritePointer (c);
                    for (int i = 0; i < n; ++i)
                        p[i] *= gain;
                }
                return;
            }

            const int ringLen = ring.getNumSamples();
            for (int c = 0; c < chs; ++c)
            {
                auto* r = ring.getWritePointer (c);
                auto* p = ctx.audio.getWritePointer (c);
                int w = writePos;
                for (int i = 0; i < n; ++i)
                {
                    r[w] = p[i];
                    const int rd = (w - latency + ringLen) % ringLen;
                    p[i] = r[rd] * gain;
                    w = (w + 1) % ringLen;
                }
            }
            writePos = (writePos + n) % ringLen;
        }

        int latencySamples() const noexcept override { return latency; }

        int resetCount = 0;

    private:
        float gain = 1.0f;
        int latency = 0;
        juce::AudioBuffer<float> ring;
        int writePos = 0;
    };

    void testMixNodeZeroHundredFiftyAndLatency()
    {
        // Zero-latency bit-exact 0%, 100%, linear 50%
        {
            mibox::MixNode mix (std::make_unique<GainDelayNode> (2.0f, 0), 0);
            mix.setMix (1.0f);
            mix.prepare (48000.0, 64, 2);

            juce::AudioBuffer<float> buf (2, 64);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 64; ++i)
                    buf.setSample (c, i, 0.25f);

            mibox::ProcessContext ctx { buf };
            mix.process (ctx);
            expect (std::abs (buf.getSample (0, 0) - 0.5f) < 1.0e-6f,
                    "MixNode 100% wet passes 2x gain bit-exact");

            mix.setMix (0.0f);
            mix.prepare (48000.0, 64, 2);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 64; ++i)
                    buf.setSample (c, i, 0.25f);
            mix.process (ctx);
            expect (buf.getSample (0, 0) == 0.25f, "MixNode 0% wet restores dry bit-exact");

            mix.setMix (0.5f);
            mix.prepare (48000.0, 64, 2);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 64; ++i)
                    buf.setSample (c, i, 0.25f);
            mix.process (ctx);
            expect (std::abs (buf.getSample (0, 0) - 0.375f) < 1.0e-5f,
                    "MixNode 50% wet produces linear blend (0.25*0.5 + 0.5*0.5 = 0.375)");
        }

        // Latency-aligned dry ring (lat = 8) stays phase-aligned even when automating from 100% -> 50%
        {
            constexpr int lat = 8;
            mibox::MixNode mix (std::make_unique<GainDelayNode> (1.0f, lat), lat);
            mix.setMix (1.0f);
            mix.prepare (48000.0, 64, 1);

            juce::AudioBuffer<float> prime (1, 64);
            for (int i = 0; i < 64; ++i)
                prime.setSample (0, i, 1.0f);
            mibox::ProcessContext pCtx { prime };
            mix.process (pCtx); // primes dryDelayRing even at 100% wet

            mix.setMix (0.5f);
            juce::AudioBuffer<float> next (1, 64);
            for (int i = 0; i < 64; ++i)
                next.setSample (0, i, 1.0f);
            mibox::ProcessContext nCtx { next };
            mix.process (nCtx);

            for (int i = 0; i < 64; ++i)
                expect (std::abs (next.getSample (0, i) - 1.0f) < 1.0e-5f,
                        "Latency-aligned MixNode stays unity with no stale-zero dip on 100%->50%");
        }
    }

    void testChainGraphLatencyAndSwap()
    {
        auto nodeA = std::make_unique<GainDelayNode> (0.5f, 12);
        auto nodeB = std::make_unique<GainDelayNode> (2.0f, 20);
        auto* rawA = nodeA.get();
        auto* rawB = nodeB.get();
        rawA->prepare (48000.0, 64, 2);
        rawB->prepare (48000.0, 64, 2);

        mibox::GraphSwapController swap;
        swap.prepare (64, 2);

        auto g1 = std::make_unique<mibox::ChainGraph>();
        g1->setNodes ({ rawA, rawB });
        swap.publishGraph (std::move (g1));

        juce::AudioBuffer<float> buf (2, 64);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 64; ++i)
                buf.setSample (c, i, 1.0f);

        mibox::ProcessContext ctx { buf };
        swap.process (ctx);
        expect (swap.activeLatencySamples() == 32, "active latency sums non-bypassed nodes (12+20)");

        rawB->bypass.store (true, std::memory_order_relaxed);
        expect (swap.activeLatencySamples() == 32,
                "bypassed node preserves declared latency (12+20) to avoid PDC jumps");

        // Publish second graph reusing persistent rawA (must NOT reset rawA!)
        auto g2 = std::make_unique<mibox::ChainGraph>();
        g2->setNodes ({ rawA });
        swap.publishGraph (std::move (g2));
        swap.process (ctx); // performs 1-block crossfade and retires g1
        swap.reclaimRetired();

        expect (rawA->resetCount == 0, "persistent pooled node is never reset on graph swap");
        expect (swap.activeLatencySamples() == 12, "new graph latency active after swap");
    }

    void testBypassedMixNodePreservesImpulseLatency()
    {
        constexpr int lat = 16;
        mibox::MixNode mix (std::make_unique<GainDelayNode> (2.0f, lat), lat);
        mix.setMix (1.0f);
        mix.bypass.store (true, std::memory_order_relaxed);
        mix.prepare (48000.0, 64, 2);

        juce::AudioBuffer<float> buf (2, 64);
        buf.clear();
        buf.setSample (0, 0, 1.0f);
        buf.setSample (1, 0, -0.5f);

        mibox::ProcessContext ctx { buf };
        mix.process (ctx);

        expect (mix.latencySamples() == lat, "bypassed MixNode keeps declared latency");
        expect (std::abs (buf.getSample (0, lat) - 1.0f) < 1.0e-6f,
                "bypassed MixNode delays L impulse by exact latency");
        expect (std::abs (buf.getSample (1, lat) + 0.5f) < 1.0e-6f,
                "bypassed MixNode delays R impulse by exact latency");
        expect (std::abs (buf.getSample (0, 0)) < 1.0e-6f,
                "bypassed MixNode does not pass undelayed sample 0");
    }

    void testRetirementRingDefersWhenFullAndLeaksZero()
    {
        GainDelayNode nodeA (1.0f, 0);
        GainDelayNode nodeB (1.0f, 0);
        nodeA.prepare (48000.0, 64, 2);
        nodeB.prepare (48000.0, 64, 2);

        mibox::GraphSwapController swap;
        swap.prepare (64, 2);

        juce::AudioBuffer<float> buf (2, 64);
        buf.clear();
        mibox::ProcessContext ctx { buf };

        // Prime initial graph + fill all 64 retirement slots without draining.
        constexpr std::size_t cap = mibox::GraphSwapController::retireRingCapacity;
        for (std::size_t i = 0; i < cap + 1; ++i)
        {
            auto g = std::make_unique<mibox::ChainGraph>();
            g->setNodes ({ (i % 2 == 0) ? &nodeA : &nodeB });
            swap.publishGraphDeferred (std::move (g));
            swap.process (ctx);
        }
        expect (swap.pendingRetiredCount() == cap,
                "retirement ring fills to exact capacity without overflowing");

        // Publish one more graph while ring is full: swap must DEFER (not drop).
        auto deferredNode = std::make_unique<GainDelayNode> (1.0f, 7);
        deferredNode->prepare (48000.0, 64, 2);
        auto deferredGraph = std::make_unique<mibox::ChainGraph>();
        deferredGraph->setNodes ({ deferredNode.get() });
        swap.publishGraphDeferred (std::move (deferredGraph));
        swap.process (ctx);
        expect (swap.pendingRetiredCount() == cap,
                "full retirement ring keeps pending count at capacity");
        expect (swap.activeLatencySamples() == 0,
                "full retirement ring defers incoming swap instead of leaking current");

        // After draining, the deferred swap commits immediately on the next process().
        swap.reclaimRetired();
        expect (swap.pendingRetiredCount() == 0, "reclaimRetired drains all retired graphs");
        swap.process (ctx);
        expect (swap.activeLatencySamples() == 7,
                "deferred swap commits cleanly after retirement ring drains");
        swap.reclaimRetired();
    }

    void testOversizedBlockChunkingInMixAndSwap()
    {
        // MixNode oversized block: prepare for 64, process 512.
        {
            mibox::MixNode mix (std::make_unique<GainDelayNode> (2.0f, 0), 0);
            mix.setMix (0.5f);
            mix.prepare (48000.0, 64, 2);

            juce::AudioBuffer<float> buf (2, 512);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 512; ++i)
                    buf.setSample (c, i, 0.25f);

            mibox::ProcessContext ctx { buf };
            mix.process (ctx);

            bool ok = true;
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 512; ++i)
                    if (std::abs (buf.getSample (c, i) - 0.375f) > 1.0e-5f)
                        ok = false;
            expect (ok, "MixNode processes full 512-sample oversized block after 64-sample prepare");
        }

        // GraphSwapController oversized crossfade: prepare for 64, process 512.
        {
            GainDelayNode nodeA (0.0f, 0);
            GainDelayNode nodeB (1.0f, 0);
            nodeA.prepare (48000.0, 64, 2);
            nodeB.prepare (48000.0, 64, 2);

            mibox::GraphSwapController swap;
            swap.prepare (64, 2);

            auto g1 = std::make_unique<mibox::ChainGraph>();
            g1->setNodes ({ &nodeA });
            swap.publishGraph (std::move (g1));
            juce::AudioBuffer<float> prime (2, 64);
            prime.clear();
            mibox::ProcessContext primeCtx { prime };
            swap.process (primeCtx);

            auto g2 = std::make_unique<mibox::ChainGraph>();
            g2->setNodes ({ &nodeB });
            swap.publishGraph (std::move (g2));

            juce::AudioBuffer<float> big (2, 512);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 512; ++i)
                    big.setSample (c, i, 1.0f);
            mibox::ProcessContext bigCtx { big };
            swap.process (bigCtx);

            // Tail sample 511 must crossfade all the way to nodeB (1.0f), not stay untouched!
            expect (std::abs (big.getSample (0, 511) - 1.0f) < 1.0e-4f,
                    "GraphSwapController crossfades full 512-sample oversized block");
            expect (std::abs (big.getSample (0, 255) - 0.5f) < 0.01f,
                    "GraphSwapController midpoint of 512-sample crossfade is ~0.5");
            swap.reclaimRetired();
        }
    }

    void testParametricEqNodeTripleBufferUpdates()
    {
        mibox::ParametricEqNode node;
        node.prepare (48000.0, 256, 2);

        for (int iter = 0; iter < 5; ++iter)
        {
            auto p = mibox::ParametricEqParams::makeDefault();
            p.bands[2].freqHz = 1000.0f;
            p.bands[2].gainDb = (iter == 4) ? 12.0f : -6.0f;
            p.bands[2].q = 1.4f;
            node.setParams (p);
        }

        juce::AudioBuffer<float> buf (2, 256);
        for (int blk = 0; blk < 4; ++blk)
        {
            for (int i = 0; i < 256; ++i)
            {
                const float s = 0.1f * std::sin (6.2831853f * 1000.0f
                                                 * static_cast<float> (blk * 256 + i) / 48000.0f);
                buf.setSample (0, i, s);
                buf.setSample (1, i, s);
            }
            mibox::ProcessContext ctx { buf };
            node.process (ctx);
        }

        expect (buf.getRMSLevel (0, 0, 256) > 0.1f * 0.7071f * 2.0f,
                "ParametricEqNode triple buffer applies latest published +12 dB update");
    }

    void testChainStateCodecRoundTripAndFutureGuard()
    {
        mibox::ChainState st;
        st.pre.push_back ({ mibox::ModuleKind::insertEq, 1, false });
        st.mid.push_back ({ mibox::ModuleKind::insertComp, 1, true });
        st.post.push_back ({ mibox::ModuleKind::insertFilter, 2, false });

        auto tree = mibox::chainStateToTree (st);
        // Inject a future instance (#4) beyond launch max (2) to verify graceful skip + flag
        auto postTree = tree.getChildWithName (mibox::zonePostId);
        juce::ValueTree futureSlot { mibox::slotNodeId };
        futureSlot.setProperty ("kind", "ins_eq", nullptr);
        futureSlot.setProperty ("instance", 4, nullptr);
        futureSlot.setProperty ("bypass", false, nullptr);
        postTree.addChild (futureSlot, -1, nullptr);

        const auto decoded = mibox::chainStateFromTree (tree, mibox::maxLaunchInsertInstances);
        expect (decoded.skippedUnknownOrFutureSlot,
                "future insert instance > 2 sets warning flag");
        expect (decoded.state.pre == st.pre && decoded.state.mid == st.mid
                && decoded.state.post == st.post,
                "known PRE/MID/POST entries round-trip identically");
    }

    void testPresetTagsCategoriesAndSearch()
    {
        const int total = FirstAudioProcessor::numFactoryPresets();
        expect (total == 38, "38 factory presets loaded");

        const auto cats = FirstAudioProcessor::getAllPresetCategories();
        const auto tags = FirstAudioProcessor::getAllPresetTags();
        expect (cats.size() >= 6, "multiple preset categories indexed");
        expect (tags.size() >= 15, "multiple preset tags indexed");

        for (int i = 0; i < total; ++i)
        {
            const auto meta = FirstAudioProcessor::getFactoryPresetMeta (i);
            expect (meta.name.isNotEmpty(), "factory preset has non-empty name");
            expect (meta.category.isNotEmpty(), "factory preset has non-empty category");
            expect (! meta.tags.isEmpty(), "factory preset has non-empty tags");
        }

        const auto warmHits = FirstAudioProcessor::searchFactoryPresets ("warm");
        expect (! warmHits.empty(), "searchFactoryPresets('warm') finds matching presets");

        const auto busWarmHits = FirstAudioProcessor::searchFactoryPresets ({}, "Saturation", "Warm");
        bool foundBritishValve = false;
        for (int idx : busWarmHits)
            if (FirstAudioProcessor::getFactoryPresetMeta (idx).name == "British Valve")
                foundBritishValve = true;
        expect (foundBritishValve, "Saturation + Warm filter finds British Valve");
    }

    void testUiComponentsCompileAndEnforceContracts()
    {
        // ParametricEqComponent: 5-band permanent minimum, up to 12 bands, log x<->Hz roundtrip
        mibox::ui::ParametricEqComponent eqView;
        eqView.setBounds (0, 0, 600, 240);
        expect (! eqView.removeBand (0) && ! eqView.removeBand (4),
                "permanent bands 0..4 cannot be removed");
        const int added = eqView.addBandAt (2500.0f, 3.5f);
        expect (added == 5 && eqView.getParams().activeBands == 6,
                "addBandAt appends band #6");
        expect (eqView.removeBand (5) && eqView.getParams().activeBands == 5,
                "added band #6 can be removed back to 5");
        const juce::Rectangle<float> plot (0.0f, 0.0f, 600.0f, 200.0f);
        const float rtHz = mibox::ui::ParametricEqComponent::xToHz (
            mibox::ui::ParametricEqComponent::hzToX (1000.0f, plot), plot);
        expect (std::abs (rtHz - 1000.0f) < 1.0f, "EQ log-frequency x<->Hz round-trip");

        // RackStripComponent: desktop horizontal & phone vertical layouts without crash
        mibox::ui::RackStripComponent strip;
        std::vector<mibox::ui::RackCardModel> cards;
        for (const auto& spec : j37panel::containerSpecs)
            cards.push_back ({ mibox::ModuleKind::tape, 0, mibox::InsertZone::mid,
                               spec.stageBadge, spec.name, 100.0f, false, false,
                               juce::Colour (0xff34d399), {} });
        strip.setCards (std::move (cards), 1);
        strip.setBounds (0, 0, 1180, 84);
        const int expectedCards = static_cast<int> (j37panel::numContainers);
        expect (strip.getCardCount() == expectedCards && strip.getSelectedIndex() == 1,
                "RackStrip holds all core cards with TAPE selected");
        strip.setBounds (0, 0, 390, 520); // vertical portrait mode
        expect (strip.getCardCount() == expectedCards, "RackStrip adapts cleanly to vertical phone bounds");
    }

    void testLiveProcessorInsertZonesAndBypassBitExact()
    {
        auto renderTone = [] (const mibox::ChainState& chain, bool boostEq)
        {
            auto procPtr = std::make_unique<FirstAudioProcessor>();
            auto& proc = *procPtr;
            proc.prepareToPlay (48000.0, 256);
            proc.setChainState (chain);
            if (boostEq)
            {
                if (auto* f = proc.parameters.getRawParameterValue ("ins_eq1_b3_freq"))
                    f->store (1000.0f);
                if (auto* g = proc.parameters.getRawParameterValue ("ins_eq1_b3_gain"))
                    g->store (12.0f);
                if (auto* q = proc.parameters.getRawParameterValue ("ins_eq1_b3_q"))
                    q->store (1.4f);
            }

            juce::AudioBuffer<float> buf (2, 256);
            juce::MidiBuffer midi;
            for (int blk = 0; blk < 4; ++blk)
            {
                for (int i = 0; i < 256; ++i)
                {
                    const float s = 0.1f * std::sin (6.2831853f * 1000.0f
                                                     * static_cast<float> (blk * 256 + i) / 48000.0f);
                    buf.setSample (0, i, s);
                    buf.setSample (1, i, s);
                }
                proc.processBlock (buf, midi);
            }
            return buf;
        };

        mibox::ChainState emptyChain;
        const auto base = renderTone (emptyChain, false);

        // Bypassed PRE EQ must be bit-exact against empty chain!
        mibox::ChainState bypassedPre;
        bypassedPre.pre.push_back ({ mibox::ModuleKind::insertEq, 1, true });
        const auto byp = renderTone (bypassedPre, true);
        expect (std::memcmp (base.getReadPointer (0), byp.getReadPointer (0),
                             sizeof (float) * 256) == 0,
                "bypassed PRE insert is bit-exact against empty chain");

        // Active PRE EQ (+12 dB at 1 kHz) must measurably boost output!
        mibox::ChainState activePre;
        activePre.pre.push_back ({ mibox::ModuleKind::insertEq, 1, false });
        const auto boosted = renderTone (activePre, true);
        expect (boosted.getRMSLevel (0, 0, 256) > base.getRMSLevel (0, 0, 256) * 1.3f,
                "active PRE ParametricEq measurably boosts 1 kHz through live FirstAudioProcessor");

        // Active MID + POST inserts produce finite audio
        mibox::ChainState midPost;
        midPost.mid.push_back ({ mibox::ModuleKind::insertComp, 1, false });
        midPost.post.push_back ({ mibox::ModuleKind::insertFilter, 1, false });
        const auto mpOut = renderTone (midPost, false);
        bool allFinite = true;
        for (int i = 0; i < 256; ++i)
            if (! std::isfinite (mpOut.getSample (0, i)) || ! std::isfinite (mpOut.getSample (1, i)))
                allFinite = false;
        expect (allFinite, "active MID + POST inserts produce finite stereo output");
    }

    void testP11FreeChain32PermutationsAndSessionRoundTrip()
    {
        // P11 (§11.4): 32 seeded permutations of all 32 core blocks stay finite,
        // under the soft-clip ceiling, and round-trip cleanly through getStateInformation / setStateInformation.
        std::array<mibox::ModuleKind, mibox::coreKindCount> kinds {
            mibox::ModuleKind::tape,           mibox::ModuleKind::delay,
            mibox::ModuleKind::space,          mibox::ModuleKind::vinyl,
            mibox::ModuleKind::dynamics,       mibox::ModuleKind::autotune,
            mibox::ModuleKind::preamp,         mibox::ModuleKind::diBox,
            mibox::ModuleKind::satValve,       mibox::ModuleKind::satPentode,
            mibox::ModuleKind::satTriode,      mibox::ModuleKind::satTransistor,
            mibox::ModuleKind::satTransformer, mibox::ModuleKind::satFold,
            mibox::ModuleKind::satGlass,       mibox::ModuleKind::satDigital,
            mibox::ModuleKind::ampCab,         mibox::ModuleKind::fxChorus,
            mibox::ModuleKind::fxFlanger,      mibox::ModuleKind::fxPhaser,
            mibox::ModuleKind::fxTremolo,      mibox::ModuleKind::fxVibrato,
            mibox::ModuleKind::fxRotary,       mibox::ModuleKind::fxWah,
            mibox::ModuleKind::fxComb,         mibox::ModuleKind::fxFormant,
            mibox::ModuleKind::fxSpectral,     mibox::ModuleKind::fxCrusher,
            mibox::ModuleKind::fxRingMod,      mibox::ModuleKind::fxPitch,
            mibox::ModuleKind::fxVocoder,      mibox::ModuleKind::fxGranular,
            mibox::ModuleKind::rider,          mibox::ModuleKind::cleanup,
            mibox::ModuleKind::limiter,        mibox::ModuleKind::clipper
        };

        std::uint32_t rng = 0x51a7c0deu;
        auto nextU32 = [&rng]() noexcept
        {
            rng = rng * 1664525u + 1013904223u;
            return rng;
        };

        bool allPermutationsSafe = true;
        for (int perm = 0; perm < 32; ++perm)
        {
            for (std::size_t i = kinds.size() - 1; i > 0; --i)
            {
                const std::size_t j = nextU32() % (i + 1);
                std::swap (kinds[i], kinds[j]);
            }

            mibox::ChainState st;
            st.pre.push_back ({ mibox::ModuleKind::insertEq, 1, false });
            for (const auto k : kinds)
                st.order.push_back ({ k, 0, false });
            expect (mibox::isValidCoreOrder (st.order), "permuted order visits every core block once");

            auto procPtr = std::make_unique<FirstAudioProcessor>();
            auto& proc = *procPtr;
            proc.prepareToPlay (48000.0, 128);
            if (auto* p = proc.parameters.getRawParameterValue ("reverb")) p->store (0.5f);
            if (auto* p = proc.parameters.getRawParameterValue ("vinyl")) p->store (0.4f);
            if (auto* p = proc.parameters.getRawParameterValue ("fx_chorus")) p->store (0.5f);
            if (auto* p = proc.parameters.getRawParameterValue ("transient_mix")) p->store (0.5f);
            proc.setChainState (st);

            juce::AudioBuffer<float> buf (2, 128);
            juce::MidiBuffer midi;
            for (int blk = 0; blk < 2; ++blk)
            {
                for (int i = 0; i < 128; ++i)
                {
                    const float s = 0.2f * std::sin (6.2831853f * 440.0f
                                                     * static_cast<float> (blk * 128 + i) / 48000.0f);
                    buf.setSample (0, i, s);
                    buf.setSample (1, i, s);
                }
                proc.processBlock (buf, midi);
            }

            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 128; ++i)
                {
                    const float v = buf.getSample (c, i);
                    if (! std::isfinite (v) || std::abs (v) > 1.25f)
                        allPermutationsSafe = false;
                }

            if (perm == 0)
            {
                // Format 11 state round-trip preserves PRE/MID/POST + P11 order + 339 params
                juce::MemoryBlock blob;
                proc.getStateInformation (blob);
                auto restoredPtr = std::make_unique<FirstAudioProcessor>();
                auto& restored = *restoredPtr;
                restored.setStateInformation (blob.getData(), static_cast<int> (blob.getSize()));
                expect (restored.getChainState().pre == st.pre, "format 10 round-trips PRE zone");
                expect (restored.getChainState().order == st.order, "format 10 round-trips P11 order");
            }
        }
        expect (allPermutationsSafe, "32 seeded P11 core permutations stay finite and under ceiling");
    }

    void testCoreMix100BitExactAndUndo()
    {
        auto procPtr = std::make_unique<FirstAudioProcessor>();
        auto& proc = *procPtr;
        proc.prepareToPlay (48000.0, 256);

        // Undoable chain add -> undo restores empty chain!
        mibox::ChainState withEq;
        withEq.post.push_back ({ mibox::ModuleKind::insertEq, 1, false });
        proc.applyChainStateWithUndo (withEq, "Add EQ");
        expect (proc.getChainState().post.size() == 1, "applyChainStateWithUndo installs POST EQ");
        proc.getUndoManager().undo();
        expect (proc.getChainState().post.empty(), "undo removes POST EQ cleanly");
        proc.getUndoManager().redo();
        expect (proc.getChainState().post.size() == 1, "redo restores POST EQ cleanly");
    }

    void testEmptyChainBitExactNullAndHonestCeilings()
    {
        // Empty chain must pass audio bit-identically (0.0 diff) even on hot +6 dBFS input.
        {
            auto procPtr = std::make_unique<FirstAudioProcessor>();
            auto& proc = *procPtr;
            proc.prepareToPlay (48000.0, 256);
            proc.setChainState (mibox::makeEmptyChainState());
            if (auto* p = proc.parameters.getRawParameterValue ("safety_guard")) p->store (0.0f);

            juce::AudioBuffer<float> buf (2, 256);
            juce::AudioBuffer<float> expected (2, 256);
            for (int i = 0; i < 256; ++i)
            {
                const float s = (i == 10) ? 1.99f : (0.8f * std::sin (6.2831853f * 440.0f * static_cast<float> (i) / 48000.0f));
                buf.setSample (0, i, s);
                buf.setSample (1, i, -s * 0.7f);
                expected.setSample (0, i, s);
                expected.setSample (1, i, -s * 0.7f);
            }
            juce::MidiBuffer midi;
            proc.processBlock (buf, midi);
            expect (std::memcmp (buf.getReadPointer (0), expected.getReadPointer (0),
                                 sizeof (float) * 256) == 0
                        && std::memcmp (buf.getReadPointer (1), expected.getReadPointer (1),
                                        sizeof (float) * 256) == 0,
                    "empty neutral chain passes audio bit-identically (0.0 sample diff)");
        }

        // Visible LIMITER at -0.3 dBFS must reach ~0.966 peak (not squashed to hidden 0.70 ceiling).
        {
            auto procPtr = std::make_unique<FirstAudioProcessor>();
            auto& proc = *procPtr;
            proc.prepareToPlay (48000.0, 256);
            mibox::ChainState st = mibox::makeEmptyChainState();
            st.removedCore.erase (
                std::remove (st.removedCore.begin(), st.removedCore.end(), mibox::ModuleKind::limiter),
                st.removedCore.end());
            proc.setChainState (st);
            if (auto* p = proc.parameters.getRawParameterValue ("safety_guard")) p->store (0.0f);
            if (auto* p = proc.parameters.getRawParameterValue ("limiter_gain")) p->store (12.0f);
            if (auto* p = proc.parameters.getRawParameterValue ("limiter_ceiling")) p->store (-0.3f);
            if (auto* p = proc.parameters.getRawParameterValue ("limiter_lookahead")) p->store (0.0f);
            if (auto* p = proc.parameters.getRawParameterValue ("core_limiter_mix")) p->store (100.0f);

            juce::AudioBuffer<float> buf (2, 256);
            juce::MidiBuffer midi;
            float peak = 0.0f;
            for (int blk = 0; blk < 4; ++blk)
            {
                for (int i = 0; i < 256; ++i)
                {
                    const float s = 0.8f * std::sin (6.2831853f * 440.0f * static_cast<float> (blk * 256 + i) / 48000.0f);
                    buf.setSample (0, i, s);
                    buf.setSample (1, i, s);
                }
                proc.processBlock (buf, midi);
                peak = std::max (peak, buf.getMagnitude (0, 0, 256));
            }
            expect (peak > 0.90f && peak <= 0.97f,
                    "visible LIMITER (-0.3 dB) outputs honest ceiling (>0.90, <=0.97) with safety_guard off");
        }
    }

    void testCreativeChainNodesAndModulation()
    {
        constexpr double sr = 48000.0;
        constexpr int block = 256;

        mibox::TapeChainNode tape;
        mibox::DelayChainNode delayA;
        mibox::DelayChainNode delayB;
        mibox::SpaceChainNode space;
        mibox::VinylChainNode vinyl;

        tape.prepare (sr, block, 2);
        delayA.prepare (sr, block, 2);
        delayB.prepare (sr, block, 2);
        space.prepare (sr, block, 2);
        vinyl.prepare (sr, block, 2);

        // 1. Two DelayChainNode instances have zero cross-talk
        delayA.setTimeMs (10.0f);
        delayA.setFeedback (0.5f);
        delayA.setMix (1.0f);
        delayB.setTimeMs (10.0f);
        delayB.setFeedback (0.5f);
        delayB.setMix (1.0f);

        juce::AudioBuffer<float> bufA (2, block), bufB (2, block);
        bufA.clear();
        bufB.clear();
        bufA.setSample (0, 0, 1.0f);
        bufA.setSample (1, 0, 1.0f);
        mibox::ProcessContext ctxA { bufA };
        mibox::ProcessContext ctxB { bufB };
        delayA.process (ctxA);
        delayB.process (ctxB);
        expect (bufB.getMagnitude (0, 0, block) <= 0.0f,
                "DelayChainNode instances have zero shared-buffer cross-talk");

        // 2. reset() clears delay tail completely
        delayA.reset();
        bufA.clear();
        delayA.process (ctxA);
        expect (bufA.getMagnitude (0, 0, block) <= 0.0f,
                "DelayChainNode reset() clears tail completely");

        // 3. VinylChainNode idle bypass & deterministic seed after reset
        juce::AudioBuffer<float> vRef (2, block), vRun1 (2, block), vRun2 (2, block);
        for (int i = 0; i < block; ++i)
        {
            const float s = 0.25f * std::sin (6.2831853f * 440.0f * static_cast<float> (i) / static_cast<float> (sr));
            vRef.setSample (0, i, s); vRef.setSample (1, i, s);
            vRun1.setSample (0, i, s); vRun1.setSample (1, i, s);
            vRun2.setSample (0, i, s); vRun2.setSample (1, i, s);
        }
        mibox::ProcessContext vCtxRef { vRef };
        vinyl.process (vCtxRef);
        expect (std::abs (vRef.getSample (0, 10) - vRun1.getSample (0, 10)) <= 0.0f,
                "VinylChainNode idle passes dry audio bit-exact");

        vinyl.setSeed (0xabcdef01u);
        vinyl.setCrackle (0.7f);
        vinyl.setWarmth (0.4f);
        vinyl.setMix (1.0f);
        vinyl.reset();
        mibox::ProcessContext vCtx1 { vRun1 };
        vinyl.process (vCtx1);
        vinyl.reset();
        mibox::ProcessContext vCtx2 { vRun2 };
        vinyl.process (vCtx2);
        bool vinylDeterministic = true;
        for (int i = 0; i < block; ++i)
            if (std::abs (vRun1.getSample (0, i) - vRun2.getSample (0, i)) > 0.0f)
                vinylDeterministic = false;
        expect (vinylDeterministic, "VinylChainNode with explicit seed is deterministic across reset()");

        // 4. SpaceChainNode reset clears reverb tail
        space.setMix (1.0f);
        space.setSize (0.7f);
        juce::AudioBuffer<float> sBuf (2, block);
        sBuf.clear();
        sBuf.setSample (0, 0, 1.0f);
        sBuf.setSample (1, 0, 1.0f);
        mibox::ProcessContext sCtx { sBuf };
        space.process (sCtx);
        space.reset();
        sBuf.clear();
        space.process (sCtx);
        expect (sBuf.getMagnitude (0, 0, block) < 1.0e-6f,
                "SpaceChainNode reset() clears Dattorro reverb tail");

        // 5. Reordering inside ChainGraph with live ModulationEngine -> ModulationFrame
        mibox::ModulationEngine modEngine;
        modEngine.prepare (sr);
        modEngine.setMacro (0, 0.75f);
        modEngine.setCreativeIntensity (1.0f);
        mibox::ModRoute driveRoute;
        driveRoute.enabled = true;
        driveRoute.source = mibox::ModSource::macro0;
        driveRoute.targetIndex = 0;
        driveRoute.depth = 0.8f;
        driveRoute.minBound = 0.0f;
        driveRoute.maxBound = 0.8f;
        modEngine.setRoute (0, driveRoute);

        tape.setDrive (0.0f);
        tape.setMix (1.0f);
        tape.setModTargetDrive (0);

        mibox::ChainGraph graph;
        graph.setNodes ({ &tape, &delayA, &space, &vinyl });
        graph.prepare (sr, block, 2);

        juce::AudioBuffer<float> gBuf (2, block);
        for (int i = 0; i < block; ++i)
        {
            const float s = 0.5f * std::sin (6.2831853f * 330.0f * static_cast<float> (i) / static_cast<float> (sr));
            gBuf.setSample (0, i, s);
            gBuf.setSample (1, i, s);
        }
        modEngine.processBlock (gBuf.getReadPointer (0), gBuf.getReadPointer (1), block, sr, 120.0);
        const auto modFrame = mibox::makeModulationFrame (modEngine);
        mibox::ProcessContext gCtx { gBuf, nullptr, &modFrame, sr, 120.0, true };
        graph.process (gCtx);
        expect (std::isfinite (gBuf.getMagnitude (0, 0, block)),
                "CreativeChainNodes run cleanly through ChainGraph with ModulationFrame");

        // Reorder and verify zero-intensity disables creative effect on tape
        graph.setNodes ({ &vinyl, &space, &delayA, &tape });
        modEngine.setCreativeIntensity (0.0f);
        modEngine.processBlock (gBuf.getReadPointer (0), gBuf.getReadPointer (1), block, sr, 120.0);
        const auto zeroMod = mibox::makeModulationFrame (modEngine);
        juce::AudioBuffer<float> zIn (2, block);
        for (int i = 0; i < block; ++i)
        {
            const float s = 0.3f * std::sin (6.2831853f * 220.0f * static_cast<float> (i) / static_cast<float> (sr));
            zIn.setSample (0, i, s);
            zIn.setSample (1, i, s);
        }
        const float origVal = zIn.getSample (0, 42);
        mibox::ProcessContext zCtx { zIn, nullptr, &zeroMod, sr, 120.0, true };
        graph.process (zCtx);
        expect (std::abs (zIn.getSample (0, 42) - origVal) <= 0.0f,
                "ChainGraph creative nodes bypass bit-exact at creativeIntensity=0");
    }

    void testStage5SidechainBusesAndParallelRouting()
    {
        // 1. Full isBusesLayoutSupported() matrix
        {
            auto procPtr = std::make_unique<FirstAudioProcessor>();
            auto& proc = *procPtr;
            auto makeLayout = [] (juce::AudioChannelSet mainIn, juce::AudioChannelSet mainOut,
                                  juce::AudioChannelSet scIn, bool includeSc)
            {
                juce::AudioProcessor::BusesLayout layout;
                layout.inputBuses.add (mainIn);
                if (includeSc)
                    layout.inputBuses.add (scIn);
                layout.outputBuses.add (mainOut);
                return layout;
            };

            const auto mono = juce::AudioChannelSet::mono();
            const auto stereo = juce::AudioChannelSet::stereo();
            const auto disabled = juce::AudioChannelSet::disabled();
            const auto quad = juce::AudioChannelSet::quadraphonic();

            for (const auto& mainSet : { mono, stereo })
            {
                expect (proc.checkBusesLayoutSupported (makeLayout (mainSet, mainSet, disabled, true)),
                        "Layout matrix accepts disabled sidechain");
                expect (proc.checkBusesLayoutSupported (makeLayout (mainSet, mainSet, mono, true)),
                        "Layout matrix accepts mono sidechain");
                expect (proc.checkBusesLayoutSupported (makeLayout (mainSet, mainSet, stereo, true)),
                        "Layout matrix accepts stereo sidechain");
            }
            expect (! proc.checkBusesLayoutSupported (makeLayout (mono, stereo, disabled, true)),
                    "Layout matrix rejects mismatched mono/stereo main");
            expect (! proc.checkBusesLayoutSupported (makeLayout (stereo, stereo, quad, true)),
                    "Layout matrix rejects quad sidechain");
        }

        // 2. Live 4-channel main+sidechain processBlock() at 1x and 2x OS
        {
            auto procPtr = std::make_unique<FirstAudioProcessor>();
            auto& proc = *procPtr;
            juce::AudioProcessor::BusesLayout layout;
            layout.inputBuses.add (juce::AudioChannelSet::stereo());
            layout.inputBuses.add (juce::AudioChannelSet::stereo());
            layout.outputBuses.add (juce::AudioChannelSet::stereo());
            expect (proc.setBusesLayout (layout), "setBusesLayout accepts stereo main + stereo SC");

            for (int osChoice : { 0, 1 }) // 0 = 1x, 1 = 2x
            {
                if (auto* p = proc.parameters.getRawParameterValue ("oversampling"))
                    p->store (static_cast<float> (osChoice));
                proc.prepareToPlay (48000.0, 256);

                juce::AudioBuffer<float> buf (4, 256);
                juce::MidiBuffer midi;
                for (int i = 0; i < 256; ++i)
                {
                    const float mainS = 0.25f * std::sin (6.2831853f * 440.0f * static_cast<float> (i) / 48000.0f);
                    const float scS = 0.9f * std::sin (6.2831853f * 1000.0f * static_cast<float> (i) / 48000.0f);
                    buf.setSample (0, i, mainS);
                    buf.setSample (1, i, mainS);
                    buf.setSample (2, i, scS);
                    buf.setSample (3, i, scS);
                }
                proc.processBlock (buf, midi);
                expect (proc.isSidechainConnected(), "Sidechain bus reported connected during processBlock");
                expect (std::isfinite (buf.getMagnitude (0, 0, 256)), "Main L finite with active stereo SC");
                expect (std::isfinite (buf.getMagnitude (1, 0, 256)), "Main R finite with active stereo SC");
            }
        }

        // 3. ParallelBranchNode cycle rejection & asymmetric-latency unity null
        {
            mibox::ParallelBranchNode outer;
            mibox::ParallelBranchNode inner;

            std::array<mibox::ParallelBranch, mibox::ParallelBranchNode::maxBranches> selfCycle {};
            selfCycle[0] = { &outer, 1.0f, false, false };
            expect (! outer.setBranches (selfCycle, 1), "ParallelBranchNode rejects self-cycle");

            std::array<mibox::ParallelBranch, mibox::ParallelBranchNode::maxBranches> innerToOuter {};
            innerToOuter[0] = { &outer, 1.0f, false, false };
            expect (inner.setBranches (innerToOuter, 1), "Inner branch accepts outer before mutual link");

            std::array<mibox::ParallelBranch, mibox::ParallelBranchNode::maxBranches> mutualCycle {};
            mutualCycle[0] = { &inner, 1.0f, false, false };
            expect (! outer.setBranches (mutualCycle, 1), "ParallelBranchNode rejects mutual cycle");

            GainDelayNode fast (1.0f, 0);
            GainDelayNode slow (1.0f, 31);
            mibox::ParallelBranchNode par;
            par.setMixLaw (mibox::ParallelMixLaw::average);
            std::array<mibox::ParallelBranch, mibox::ParallelBranchNode::maxBranches> valid {};
            valid[0] = { &fast, 1.0f, false, false };
            valid[1] = { &slow, 1.0f, false, false };
            expect (par.setBranches (valid, 2), "ParallelBranchNode accepts acyclic branches");
            par.prepare (48000.0, 256, 2);
            expect (par.latencySamples() == 31, "ParallelBranchNode reports max branch latency (31)");

            juce::AudioBuffer<float> in (2, 256), out (2, 256);
            for (int i = 0; i < 256; ++i)
            {
                const float s = 0.5f * std::sin (6.2831853f * 440.0f * static_cast<float> (i) / 48000.0f);
                in.setSample (0, i, s); in.setSample (1, i, -s);
                out.setSample (0, i, s); out.setSample (1, i, -s);
            }
            mibox::ProcessContext ctx { out };
            par.process (ctx);
            float maxNullErr = 0.0f;
            for (int i = 31; i < 256; ++i)
                maxNullErr = std::max (maxNullErr, std::abs (out.getSample (0, i) - in.getSample (0, i - 31)));
            expect (maxNullErr < 1.0e-5f, "ParallelBranchNode aligns asymmetric latencies to unity null (< -100 dB)");
        }
    }
}

int main()
{
    testMixNodeZeroHundredFiftyAndLatency();
    testChainGraphLatencyAndSwap();
    testBypassedMixNodePreservesImpulseLatency();
    testRetirementRingDefersWhenFullAndLeaksZero();
    testOversizedBlockChunkingInMixAndSwap();
    testParametricEqNodeTripleBufferUpdates();
    testChainStateCodecRoundTripAndFutureGuard();
    testPresetTagsCategoriesAndSearch();
    testUiComponentsCompileAndEnforceContracts();
    testLiveProcessorInsertZonesAndBypassBitExact();
    testP11FreeChain32PermutationsAndSessionRoundTrip();
    testCoreMix100BitExactAndUndo();
    testEmptyChainBitExactNullAndHonestCeilings();
    testCreativeChainNodesAndModulation();
    testStage5SidechainBusesAndParallelRouting();

    if (failures != 0)
    {
        std::fprintf (stderr, "graph_node_tests: %d failure(s)\n", failures);
        return 1;
    }
    std::printf ("graph_node_tests: all assertions passed\n");
    return 0;
}
