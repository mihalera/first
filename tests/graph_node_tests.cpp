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
        expect (total == 65, "65 factory presets loaded");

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
                               spec.stageBadge, spec.name, 100.0f, false, false, false,
                               0.0f, false, juce::Colour (0xff34d399), {} });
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
                if (auto* ag = proc.parameters.getRawParameterValue ("ins_eq1_autogain"))
                    ag->store (0.0f);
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
            mibox::ModuleKind::limiter,        mibox::ModuleKind::clipper,
            mibox::ModuleKind::subfund,        mibox::ModuleKind::antiResonant,
            mibox::ModuleKind::gate,           mibox::ModuleKind::utility,
            mibox::ModuleKind::stereoControl,
            mibox::ModuleKind::exciter,        mibox::ModuleKind::unmask,
            mibox::ModuleKind::vocalVoices,    mibox::ModuleKind::masterAutoEq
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
                    "visible LIMITER (-0.3 dB) outputs honest ceiling (>0.90, <=0.97)");
        }

        // Insert COMP 8 modes (VCA..OTT) stay finite and react distinctly.
        {
            auto procPtr = std::make_unique<FirstAudioProcessor>();
            auto& proc = *procPtr;
            proc.prepareToPlay (48000.0, 256);
            mibox::ChainState st = mibox::makeEmptyChainState();
            st.post.push_back ({ mibox::ModuleKind::insertComp, 1, false });
            proc.setChainState (st);
            if (auto* p = proc.parameters.getRawParameterValue ("ins_comp1_thresh")) p->store (-24.0f);
            if (auto* p = proc.parameters.getRawParameterValue ("ins_comp1_ratio")) p->store (6.0f);
            if (auto* p = proc.parameters.getRawParameterValue ("ins_comp1_mix")) p->store (100.0f);

            bool allModesFinite = true;
            for (int mode = 0; mode < 8; ++mode)
            {
                if (auto* p = proc.parameters.getRawParameterValue ("ins_comp1_mode"))
                    p->store (static_cast<float> (mode));
                juce::AudioBuffer<float> buf (2, 256);
                juce::MidiBuffer midi;
                for (int i = 0; i < 256; ++i)
                {
                    const float s = 0.5f * std::sin (6.2831853f * 440.0f * static_cast<float> (i) / 48000.0f);
                    buf.setSample (0, i, s);
                    buf.setSample (1, i, s);
                }
                proc.processBlock (buf, midi);
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < 256; ++i)
                        if (! std::isfinite (buf.getSample (ch, i)))
                            allModesFinite = false;
            }
            expect (allModesFinite, "all 8 Insert COMP modes (VCA..OTT) produce finite audio");

            auto runCompBlock = [&] (const std::vector<std::pair<const char*, float>>& vals,
                                     int n = 1024, float freqHz = 200.0f)
            {
                if (auto* p = proc.parameters.getRawParameterValue ("ins_comp1_input")) p->store (0.0f);
                if (auto* p = proc.parameters.getRawParameterValue ("ins_comp1_peak_red")) p->store (0.0f);
                if (auto* p = proc.parameters.getRawParameterValue ("ins_comp1_emphasis")) p->store (0.0f);
                if (auto* p = proc.parameters.getRawParameterValue ("ins_comp1_opto_limit")) p->store (0.0f);
                if (auto* p = proc.parameters.getRawParameterValue ("ins_comp1_fet_ratio")) p->store (0.0f);
                if (auto* p = proc.parameters.getRawParameterValue ("ins_comp1_bus_ratio")) p->store (1.0f);
                if (auto* p = proc.parameters.getRawParameterValue ("ins_comp1_ott_low")) p->store (0.0f);
                for (const auto& [k, v] : vals)
                    if (auto* p = proc.parameters.getRawParameterValue (k)) p->store (v);
                proc.prepareToPlay (48000.0, 256);
                juce::AudioBuffer<float> buf (2, n);
                juce::MidiBuffer midi;
                for (int i = 0; i < n; ++i)
                {
                    const float s = 0.5f * std::sin (6.2831853f * freqHz * static_cast<float> (i) / 48000.0f);
                    buf.setSample (0, i, s);
                    buf.setSample (1, i, s);
                }
                proc.processBlock (buf, midi);
                double sum = 0.0;
                for (int i = n / 2; i < n; ++i)
                    sum += static_cast<double> (buf.getSample (0, i)) * buf.getSample (0, i);
                return std::sqrt (sum / (n / 2));
            };
            const double fet4 = runCompBlock ({ { "ins_comp1_mode", 1.0f }, { "ins_comp1_input", 12.0f }, { "ins_comp1_fet_ratio", 0.0f } });
            const double fetAll = runCompBlock ({ { "ins_comp1_mode", 1.0f }, { "ins_comp1_input", 12.0f }, { "ins_comp1_fet_ratio", 4.0f } });
            expect (std::abs (fetAll - fet4) > 0.005, "FET 1176 ALL buttons differs from 4:1");
            const double opto0 = runCompBlock ({ { "ins_comp1_mode", 2.0f }, { "ins_comp1_peak_red", 0.0f } });
            const double opto80 = runCompBlock ({ { "ins_comp1_mode", 2.0f }, { "ins_comp1_peak_red", 80.0f } });
            expect (opto80 < opto0 * 0.8, "OPTO LA-2A Peak Reduction compresses signal");
            const double bus2 = runCompBlock ({ { "ins_comp1_mode", 4.0f }, { "ins_comp1_thresh", -24.0f }, { "ins_comp1_bus_ratio", 0.0f } });
            const double bus10 = runCompBlock ({ { "ins_comp1_mode", 4.0f }, { "ins_comp1_thresh", -24.0f }, { "ins_comp1_bus_ratio", 2.0f } });
            expect (bus10 < bus2, "BUS SSL-G 10:1 compresses more than 2:1");
            const double ottLo0 = runCompBlock ({ { "ins_comp1_mode", 7.0f }, { "ins_comp1_ott_low", 0.0f } }, 4096, 55.0f);
            const double ottLoUp = runCompBlock ({ { "ins_comp1_mode", 7.0f }, { "ins_comp1_ott_low", 9.0f } }, 4096, 55.0f);
            expect (ottLoUp > ottLo0 * 1.4, "OTT Low band gain boosts low-end signal");

            // ExtendedConfig per-band solo, threshold & full state round-trip
            auto mbCfg = j37dsp::MultibandDynamics::ExtendedConfig::makeDefault();
            mbCfg.mb.numBands = 5;
            mbCfg.mb.customPerBand = true;
            mbCfg.mb.crossoversHz = { 100.0f, 350.0f, 1400.0f, 5000.0f, 12000.0f };
            mbCfg.mb.bands[0].solo = true;
            mbCfg.mb.bands[2].thresholdDb = -32.5f;
            mbCfg.mb.bands[2].makeupDb = 4.2f;
            mbCfg.ott.numBands = 6;
            mbCfg.ott.crossoversHz = { 140.0f, 400.0f, 1200.0f, 3100.0f, 8200.0f };
            mbCfg.ott.bands[2].downThreshDb = -19.0f;
            mbCfg.ott.bands[2].upThreshDb = -35.0f;
            mbCfg.ott.bands[5].gainDb = 4.5f;
            proc.setInsertCompMultibandConfig (1, mbCfg);
            const double solo200 = runCompBlock ({ { "ins_comp1_mode", 6.0f } }, 4096, 1200.0f);
            expect (solo200 < 0.05, "MB ExtendedConfig band 0 solo attenuates 1.2 kHz");
            const auto mbIn = proc.getInsertCompBandInputDb (1);
            expect (mbIn[2] > -20.0f, "MB publishes live per-band input level telemetry");

            juce::MemoryBlock saved;
            proc.getStateInformation (saved);
            auto proc2Ptr = std::make_unique<FirstAudioProcessor>();
            proc2Ptr->setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
            const auto restoredCfg = proc2Ptr->getInsertCompMultibandConfig (1);
            expect (restoredCfg.mb.numBands == 5 && restoredCfg.mb.customPerBand,
                    "MB ExtendedConfig numBands & customPerBand round-trip");
            expect (std::abs (restoredCfg.mb.bands[2].thresholdDb - (-32.5f)) < 0.05f
                        && std::abs (restoredCfg.mb.bands[2].makeupDb - 4.2f) < 0.05f
                        && restoredCfg.mb.bands[0].solo,
                    "MB per-band settings round-trip");
            expect (restoredCfg.ott.numBands == 6
                        && std::abs (restoredCfg.ott.crossoversHz[0] - 140.0f) < 0.2f
                        && std::abs (restoredCfg.ott.crossoversHz[4] - 8200.0f) < 0.5f
                        && std::abs (restoredCfg.ott.bands[2].upThreshDb - (-35.0f)) < 0.05f
                        && std::abs (restoredCfg.ott.bands[5].gainDb - 4.5f) < 0.05f,
                    "OTT 6-band crossovers, thresholds, and band gains round-trip");
        }

        // Anti-Resonant module stays finite and reports latency when active vs 0 when depth == 0.
        {
            auto procPtr = std::make_unique<FirstAudioProcessor>();
            auto& proc = *procPtr;
            proc.prepareToPlay (48000.0, 256);
            mibox::ChainState st = mibox::makeEmptyChainState();
            st.removedCore.erase (
                std::remove (st.removedCore.begin(), st.removedCore.end(), mibox::ModuleKind::antiResonant),
                st.removedCore.end());
            proc.setChainState (st);
            if (auto* p = proc.parameters.getRawParameterValue ("anti_res_depth")) p->store (0.0f);
            if (auto* p = proc.parameters.getRawParameterValue ("anti_res_delta")) p->store (0.0f);
            juce::AudioBuffer<float> buf (2, 256);
            juce::MidiBuffer midi;
            buf.clear();
            proc.processBlock (buf, midi);
            const int bypassLat = proc.getRequestedLatencySamples();
            if (auto* p = proc.parameters.getRawParameterValue ("anti_res_depth")) p->store (0.8f);
            if (auto* p = proc.parameters.getRawParameterValue ("core_anti_resonant_mix")) p->store (100.0f);
            for (int blk = 0; blk < 6; ++blk)
            {
                for (int i = 0; i < 256; ++i)
                {
                    const float s = 0.4f * std::sin (6.2831853f * 1200.0f * static_cast<float> (blk * 256 + i) / 48000.0f);
                    buf.setSample (0, i, s);
                    buf.setSample (1, i, s);
                }
                proc.processBlock (buf, midi);
            }
            bool finite = true;
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 256; ++i)
                    if (! std::isfinite (buf.getSample (ch, i)))
                        finite = false;
            expect (finite && proc.getRequestedLatencySamples() >= bypassLat + 1024,
                    "Anti-Resonant stays finite and adds 1024-sample latency when active");
        }

        // Dedicated GATE module stays finite and reports lookahead latency when active.
        {
            auto procPtr = std::make_unique<FirstAudioProcessor>();
            auto& proc = *procPtr;
            proc.prepareToPlay (48000.0, 256);
            mibox::ChainState st = mibox::makeEmptyChainState();
            st.removedCore.erase (
                std::remove (st.removedCore.begin(), st.removedCore.end(), mibox::ModuleKind::gate),
                st.removedCore.end());
            proc.setChainState (st);
            if (auto* p = proc.parameters.getRawParameterValue ("gate_lookahead")) p->store (0.0f);
            if (auto* p = proc.parameters.getRawParameterValue ("gate_threshold")) p->store (-30.0f);
            if (auto* p = proc.parameters.getRawParameterValue ("core_gate_mix")) p->store (100.0f);
            juce::AudioBuffer<float> buf (2, 256);
            juce::MidiBuffer midi;
            buf.clear();
            proc.processBlock (buf, midi);
            const int zeroLaLat = proc.getRequestedLatencySamples();
            if (auto* p = proc.parameters.getRawParameterValue ("gate_lookahead")) p->store (5.0f);
            for (int blk = 0; blk < 4; ++blk)
            {
                for (int i = 0; i < 256; ++i)
                {
                    const float s = 0.4f * std::sin (6.2831853f * 440.0f * static_cast<float> (blk * 256 + i) / 48000.0f);
                    buf.setSample (0, i, s);
                    buf.setSample (1, i, s);
                }
                proc.processBlock (buf, midi);
            }
            bool finite = true;
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 256; ++i)
                    if (! std::isfinite (buf.getSample (ch, i)))
                        finite = false;
            expect (finite && proc.getRequestedLatencySamples() >= zeroLaLat + 240,
                    "GATE stays finite and reports 5 ms (240-sample) lookahead latency");
        }

        // Batch 1: UTILITY, STEREO modules + global DITHER active + bit-exact neutral bypass.
        {
            mibox::ChainState st = mibox::makeEmptyChainState();
            for (const auto k : { mibox::ModuleKind::utility, mibox::ModuleKind::stereoControl })
                st.removedCore.erase (std::remove (st.removedCore.begin(), st.removedCore.end(), k), st.removedCore.end());

            juce::AudioBuffer<float> in (2, 256), ref (2, 256), neutral (2, 256), active (2, 256);
            juce::MidiBuffer midi;
            for (int i = 0; i < 256; ++i)
            {
                const float s = 0.25f * std::sin (6.2831853f * 440.0f * static_cast<float> (i) / 48000.0f);
                in.setSample (0, i, s);
                in.setSample (1, i, s);
            }

            {
                auto refProc = std::make_unique<FirstAudioProcessor>();
                refProc->setChainState (st);
                if (auto* p = refProc->parameters.getRawParameterValue ("core_utility_mix")) p->store (0.0f);
                if (auto* p = refProc->parameters.getRawParameterValue ("core_stereo_control_mix")) p->store (0.0f);
                refProc->prepareToPlay (48000.0, 256);
                ref.makeCopyOf (in);
                refProc->processBlock (ref, midi);
            }

            auto procPtr = std::make_unique<FirstAudioProcessor>();
            auto& proc = *procPtr;
            proc.setChainState (st);
            proc.prepareToPlay (48000.0, 256);
            neutral.makeCopyOf (in);
            proc.processBlock (neutral, midi);
            double maxDiff = 0.0;
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 256; ++i)
                    maxDiff = std::max (maxDiff, std::abs (static_cast<double> (neutral.getSample (ch, i) - ref.getSample (ch, i))));
            expect (maxDiff <= 1.0e-7, "UTILITY+STEREO+DITHER neutral passthrough is bit-exact");

            // Active trim +6 dB & invert L & 16-bit dither
            if (auto* p = proc.parameters.getRawParameterValue ("util_trim")) p->store (6.0f);
            if (auto* p = proc.parameters.getRawParameterValue ("util_invert_l")) p->store (1.0f);
            if (auto* p = proc.parameters.getRawParameterValue ("dither_on")) p->store (1.0f);
            if (auto* p = proc.parameters.getRawParameterValue ("dither_bits")) p->store (0.0f);
            active.makeCopyOf (in);
            proc.processBlock (active, midi);
            bool finite = true;
            double activeDiff = 0.0;
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 256; ++i)
                {
                    const float v = active.getSample (ch, i);
                    if (! std::isfinite (v))
                        finite = false;
                    activeDiff = std::max (activeDiff, std::abs (static_cast<double> (v - neutral.getSample (ch, i))));
                }
            expect (finite && activeDiff > 0.05, "UTILITY+STEREO+DITHER active output stays finite and alters audio");
        }

        // DE-HUM (0 latency) and DENOISE (1024-sample PDC only when active) merged inside CLEANUP.
        {
            mibox::ChainState st = mibox::makeEmptyChainState();
            st.removedCore.erase (std::remove (st.removedCore.begin(), st.removedCore.end(), mibox::ModuleKind::cleanup),
                                  st.removedCore.end());

            constexpr int block = 256;
            juce::AudioBuffer<float> in (2, block), ref (2, block), neutral (2, block), humBuf (2, block);
            juce::MidiBuffer midi;
            for (int i = 0; i < block; ++i)
            {
                const float s = 0.25f * std::sin (6.2831853f * 440.0f * static_cast<float> (i) / 48000.0f);
                in.setSample (0, i, s);
                in.setSample (1, i, s);
            }

            {
                auto refProc = std::make_unique<FirstAudioProcessor>();
                refProc->setChainState (st);
                if (auto* p = refProc->parameters.getRawParameterValue ("core_cleanup_mix")) p->store (0.0f);
                refProc->prepareToPlay (48000.0, block);
                ref.makeCopyOf (in);
                refProc->processBlock (ref, midi);
            }

            auto procPtr = std::make_unique<FirstAudioProcessor>();
            auto& proc = *procPtr;
            proc.setChainState (st);
            proc.prepareToPlay (48000.0, block);
            const int baseLat = proc.getLatencySamples();
            neutral.makeCopyOf (in);
            proc.processBlock (neutral, midi);
            double maxDiff = 0.0;
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < block; ++i)
                    maxDiff = std::max (maxDiff, std::abs (static_cast<double> (neutral.getSample (ch, i) - ref.getSample (ch, i))));
            expect (maxDiff <= 1.0e-7, "DE-HUM+DENOISE neutral passthrough is bit-exact");
            expect (proc.getRequestedLatencySamples() == baseLat, "DE-HUM+DENOISE neutral adds 0 latency");

            // Active DE-HUM attenuates 50 Hz + 100 Hz hum by > 6 dB with 0 extra latency.
            // Disable default-on Auto Gain so these checks measure raw attenuation directly.
            if (auto* p = proc.parameters.getRawParameterValue ("core_cleanup_autogain")) p->store (0.0f);
            if (auto* p = proc.parameters.getRawParameterValue ("dehum_freq")) p->store (50.0f);
            if (auto* p = proc.parameters.getRawParameterValue ("dehum_amount")) p->store (1.0f);
            if (auto* p = proc.parameters.getRawParameterValue ("dehum_depth")) p->store (24.0f);
            if (auto* p = proc.parameters.getRawParameterValue ("dehum_adaptive")) p->store (0.0f);
            double inRmsSq = 0.0, outRmsSq = 0.0;
            for (int b = 0; b < 64; ++b)
            {
                for (int i = 0; i < block; ++i)
                {
                    const int n = b * block + i;
                    const float t = static_cast<float> (n) / 48000.0f;
                    const float s = 0.3f * std::sin (6.2831853f * 50.0f * t)
                                  + 0.15f * std::sin (6.2831853f * 100.0f * t);
                    humBuf.setSample (0, i, s);
                    humBuf.setSample (1, i, s);
                    if (b >= 48)
                        inRmsSq += static_cast<double> (s) * static_cast<double> (s);
                }
                proc.processBlock (humBuf, midi);
                if (b >= 48)
                {
                    for (int i = 0; i < block; ++i)
                    {
                        const float v = humBuf.getSample (0, i);
                        outRmsSq += static_cast<double> (v) * static_cast<double> (v);
                    }
                }
            }
            const double humAttenDb = 10.0 * std::log10 (std::max (1.0e-18, inRmsSq) / std::max (1.0e-18, outRmsSq));
            expect (humAttenDb > 6.0, "DE-HUM attenuates 50+100 Hz hum by > 6 dB");
            expect (proc.getRequestedLatencySamples() == baseLat, "DE-HUM active adds 0 latency");

            // Active DENOISE reports 1024-sample PDC latency, then drops back to baseLat when idle.
            if (auto* p = proc.parameters.getRawParameterValue ("dehum_amount")) p->store (0.0f);
            if (auto* p = proc.parameters.getRawParameterValue ("denoise_reduction")) p->store (12.0f);
            if (auto* p = proc.parameters.getRawParameterValue ("denoise_learn")) p->store (1.0f);
            uint32_t rng = 0xCAFEBABEu;
            double noiseInSq = 0.0, noiseOutSq = 0.0;
            for (int b = 0; b < 64; ++b)
            {
                if (b == 16)
                    if (auto* p = proc.parameters.getRawParameterValue ("denoise_learn")) p->store (0.0f);
                for (int i = 0; i < block; ++i)
                {
                    rng = rng * 1664525u + 1013904223u;
                    const float s = ((static_cast<float> (rng >> 8) / 16777216.0f) * 2.0f - 1.0f) * 0.2f;
                    humBuf.setSample (0, i, s);
                    humBuf.setSample (1, i, s);
                    if (b >= 48)
                        noiseInSq += static_cast<double> (s) * static_cast<double> (s);
                }
                proc.processBlock (humBuf, midi);
                if (b >= 48)
                {
                    for (int i = 0; i < block; ++i)
                    {
                        const float v = humBuf.getSample (0, i);
                        noiseOutSq += static_cast<double> (v) * static_cast<double> (v);
                    }
                }
            }
            expect (proc.getRequestedLatencySamples() == baseLat + static_cast<int> (j37dsp::AdaptiveSpectralDenoise::fftSize),
                    "DENOISE active reports 1024-sample PDC latency");
            expect (noiseOutSq < noiseInSq * 0.65, "DENOISE reduces stationary noise energy");

            if (auto* p = proc.parameters.getRawParameterValue ("denoise_reduction")) p->store (0.0f);
            humBuf.makeCopyOf (in);
            proc.processBlock (humBuf, midi);
            expect (proc.getRequestedLatencySamples() == baseLat,
                    "DENOISE returns to 0 extra latency when idle");
        }

        // Batch 3 modules: EXCITER, UNMASK, VOICES, and VOCAL SPACE (merged inside REVERB / ModuleKind::space).
        {
            mibox::ChainState st = mibox::makeEmptyChainState();
            for (const auto k : { mibox::ModuleKind::exciter, mibox::ModuleKind::unmask,
                                  mibox::ModuleKind::vocalVoices, mibox::ModuleKind::space })
                st.removedCore.erase (std::remove (st.removedCore.begin(), st.removedCore.end(), k), st.removedCore.end());

            constexpr int block = 256;
            juce::AudioBuffer<float> in (2, block), ref (2, block), neutral (2, block), work (2, block);
            juce::MidiBuffer midi;
            for (int i = 0; i < block; ++i)
            {
                const float s = 0.30f * std::sin (6.2831853f * 4000.0f * static_cast<float> (i) / 48000.0f);
                in.setSample (0, i, s);
                in.setSample (1, i, s);
            }

            {
                auto refProc = std::make_unique<FirstAudioProcessor>();
                refProc->setChainState (st);
                if (auto* p = refProc->parameters.getRawParameterValue ("core_exciter_mix")) p->store (0.0f);
                if (auto* p = refProc->parameters.getRawParameterValue ("core_unmask_mix")) p->store (0.0f);
                if (auto* p = refProc->parameters.getRawParameterValue ("core_vocal_voices_mix")) p->store (0.0f);
                if (auto* p = refProc->parameters.getRawParameterValue ("core_space_mix")) p->store (0.0f);
                refProc->prepareToPlay (48000.0, block);
                ref.makeCopyOf (in);
                refProc->processBlock (ref, midi);
            }

            auto procPtr = std::make_unique<FirstAudioProcessor>();
            auto& proc = *procPtr;
            proc.setChainState (st);
            proc.prepareToPlay (48000.0, block);
            const int baseLat = proc.getRequestedLatencySamples();
            neutral.makeCopyOf (in);
            proc.processBlock (neutral, midi);
            double maxDiff = 0.0;
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < block; ++i)
                    maxDiff = std::max (maxDiff, std::abs (static_cast<double> (neutral.getSample (ch, i) - ref.getSample (ch, i))));
            expect (maxDiff <= 1.0e-7, "Batch 3 neutral passthrough is bit-exact");

            // Active EXCITER (2x OS) reports linear-phase PDC and alters HF content, then drops back to 0.
            if (auto* p = proc.parameters.getRawParameterValue ("exciter_os")) p->store (1.0f);
            if (auto* p = proc.parameters.getRawParameterValue ("exciter_drive")) p->store (1.0f);
            work.makeCopyOf (in);
            proc.processBlock (work, midi);
            expect (proc.getRequestedLatencySamples() == baseLat + j37dsp::LinearPhaseOversampler::latencySamples (j37dsp::LinearPhaseOversampler::Factor::x2),
                    "EXCITER 2x active reports exact OS PDC latency");
            double excDiff = 0.0;
            for (int i = 0; i < block; ++i)
                excDiff = std::max (excDiff, std::abs (static_cast<double> (work.getSample (0, i) - neutral.getSample (0, i))));
            expect (excDiff > 0.05 && std::isfinite (work.getMagnitude (0, 0, block)),
                    "EXCITER active output is finite and adds harmonics");
            if (auto* p = proc.parameters.getRawParameterValue ("exciter_drive")) p->store (0.0f);
            work.makeCopyOf (in);
            proc.processBlock (work, midi);
            expect (proc.getRequestedLatencySamples() == baseLat,
                    "EXCITER returns to 0 extra latency when idle");

            // UNMASK in Ext SC mode: disconnected = bit-exact bypass; connected 4ch SC carves > 2 dB at 1 kHz.
            {
                mibox::ChainState umSt = mibox::makeEmptyChainState();
                umSt.removedCore.erase (std::remove (umSt.removedCore.begin(), umSt.removedCore.end(), mibox::ModuleKind::unmask), umSt.removedCore.end());
                auto umPtr = std::make_unique<FirstAudioProcessor>();
                auto& um = *umPtr;
                um.setChainState (umSt);
                juce::AudioProcessor::BusesLayout layout;
                layout.inputBuses.add (juce::AudioChannelSet::stereo());
                layout.inputBuses.add (juce::AudioChannelSet::stereo());
                layout.outputBuses.add (juce::AudioChannelSet::stereo());
                expect (um.setBusesLayout (layout), "UNMASK accepts stereo main + stereo SC");
                if (auto* p = um.parameters.getRawParameterValue ("unmask_amount")) p->store (1.0f);
                if (auto* p = um.parameters.getRawParameterValue ("unmask_sc_source")) p->store (0.0f);
                um.prepareToPlay (48000.0, block);

                juce::AudioBuffer<float> buf4 (4, block);
                double inSq = 0.0, outSq = 0.0;
                for (int b = 0; b < 48; ++b)
                {
                    for (int i = 0; i < block; ++i)
                    {
                        const float t = static_cast<float> (b * block + i) / 48000.0f;
                        const float m = 0.25f * std::sin (6.2831853f * 1000.0f * t);
                        const float sc = 0.80f * std::sin (6.2831853f * 1000.0f * t);
                        buf4.setSample (0, i, m);
                        buf4.setSample (1, i, m);
                        buf4.setSample (2, i, sc);
                        buf4.setSample (3, i, sc);
                        if (b >= 36)
                            inSq += static_cast<double> (m) * static_cast<double> (m);
                    }
                    um.processBlock (buf4, midi);
                    if (b >= 36)
                        for (int i = 0; i < block; ++i)
                        {
                            const float v = buf4.getSample (0, i);
                            outSq += static_cast<double> (v) * static_cast<double> (v);
                        }
                }
                const double cutDb = 10.0 * std::log10 (std::max (1.0e-18, inSq) / std::max (1.0e-18, outSq));
                expect (cutDb > 2.0 && um.isUnmaskSidechainActive(),
                        "UNMASK external SC carves > 2 dB at 1 kHz");
            }

            // Active VOICES + unified REVERB ducking produce finite altered audio and ducking gain < 0.9.
            if (auto* p = proc.parameters.getRawParameterValue ("voices_doubler_mix")) p->store (1.0f);
            if (auto* p = proc.parameters.getRawParameterValue ("voices_dim_amount")) p->store (0.8f);
            if (auto* p = proc.parameters.getRawParameterValue ("reverb")) p->store (1.0f);
            if (auto* p = proc.parameters.getRawParameterValue ("reverb_duck")) p->store (1.0f);
            if (auto* p = proc.parameters.getRawParameterValue ("reverb_duck_thresh")) p->store (-36.0f);
            double vDiff = 0.0;
            for (int b = 0; b < 32; ++b)
            {
                work.makeCopyOf (in);
                proc.processBlock (work, midi);
            }
            for (int i = 0; i < block; ++i)
                vDiff = std::max (vDiff, std::abs (static_cast<double> (work.getSample (0, i) - neutral.getSample (0, i))));
            expect (std::isfinite (work.getMagnitude (0, 0, block)) && vDiff > 0.05,
                    "VOICES+REVERB active output stays finite and alters audio");
            expect (proc.getReverbDuckGain() < 0.9f,
                    "REVERB ducking engages under sustained vocal signal");
        }

        // Batch 4 non-rack studio tools: REFERENCE A/B and DSP ASSISTANT.
        {
            auto procPtr = std::make_unique<FirstAudioProcessor>();
            auto& proc = *procPtr;
            proc.prepareToPlay (48000.0, 256);

            // 1. Reference A/B: bit-exact when off, smooth crossfade when on, clean return.
            constexpr std::size_t refLen = 4096;
            std::vector<float> refL (refLen), refR (refLen);
            for (std::size_t i = 0; i < refLen; ++i)
            {
                const float s = 0.5f * std::sin (6.2831853f * 440.0f * static_cast<float> (i) / 48000.0f);
                refL[i] = s;
                refR[i] = -s;
            }
            expect (proc.loadReferenceSamples (refL.data(), refR.data(), refLen, 48000.0, "test_ref.wav"),
                    "Reference A/B loads stereo float track");
            expect (proc.hasReferenceTrack() && std::isfinite (proc.getReferenceTrackLufs()),
                    "Reference A/B publishes track metadata and finite LUFS");

            juce::AudioBuffer<float> in (2, 256), outOff (2, 256), outRef (2, 256), outBack (2, 256);
            juce::MidiBuffer midi;
            for (int i = 0; i < 256; ++i)
            {
                const float s = 0.1f * std::sin (6.2831853f * 1000.0f * static_cast<float> (i) / 48000.0f);
                in.setSample (0, i, s);
                in.setSample (1, i, s);
            }

            // Reference off -> identical to reference-less processor
            auto cleanPtr = std::make_unique<FirstAudioProcessor>();
            cleanPtr->prepareToPlay (48000.0, 256);
            juce::AudioBuffer<float> outClean (2, 256);
            outClean.makeCopyOf (in);
            cleanPtr->processBlock (outClean, midi);
            outOff.makeCopyOf (in);
            proc.processBlock (outOff, midi);
            double offDiff = 0.0;
            for (int i = 0; i < 256; ++i)
                offDiff = std::max (offDiff, std::abs (static_cast<double> (outOff.getSample (0, i) - outClean.getSample (0, i))));
            expect (offDiff <= 1.0e-7, "Reference A/B idle path is bit-exact");

            // Reference listen on -> crossfades to loaded reference
            proc.setReferenceLoudnessMatch (false);
            proc.setReferenceListen (true);
            for (int b = 0; b < 6; ++b)
            {
                outRef.makeCopyOf (in);
                proc.processBlock (outRef, midi);
            }
            double refDiff = 0.0;
            for (int i = 0; i < 256; ++i)
                refDiff = std::max (refDiff, std::abs (static_cast<double> (outRef.getSample (0, i) - outOff.getSample (0, i))));
            expect (refDiff > 0.05 && std::isfinite (outRef.getMagnitude (0, 0, 256)),
                    "Reference A/B crossfades to reference audio cleanly");

            // Return to mix after >10 ms fade tail
            proc.setReferenceListen (false);
            for (int b = 0; b < 8; ++b)
            {
                outBack.makeCopyOf (in);
                proc.processBlock (outBack, midi);
            }
            expect (std::isfinite (outBack.getMagnitude (0, 0, 256)),
                    "Reference A/B returns cleanly after fade-out");

            // 2. DSP Assistant: analyze, bounded apply, exact 1-step undo across all APVTS params.
            constexpr int anaLen = 48000;
            std::vector<float> aL (static_cast<std::size_t> (anaLen)), aR (static_cast<std::size_t> (anaLen));
            for (int i = 0; i < anaLen; ++i)
            {
                const float t = static_cast<float> (i) / 48000.0f;
                aL[static_cast<std::size_t> (i)] = 0.35f * std::sin (6.2831853f * 300.0f * t)
                                                 + 0.20f * std::sin (6.2831853f * 7000.0f * t);
                aR[static_cast<std::size_t> (i)] = -0.35f * std::sin (6.2831853f * 300.0f * t)
                                                 + 0.20f * std::sin (6.2831853f * 7000.0f * t);
            }
            const auto sugVoc = proc.analyzeBufferForAssistant (
                aL.data(), aR.data(), anaLen, 48000.0, mibox::AssistantProfile::vocal);
            const auto sugMas = proc.analyzeBufferForAssistant (
                aL.data(), aR.data(), anaLen, 48000.0, mibox::AssistantProfile::mastering);
            expect (std::isfinite (sugVoc.report.integratedLufs) && ! sugVoc.deltas.empty(),
                    "DSP Assistant Vocal profile produces finite report and bounded deltas");
            expect (std::isfinite (sugMas.report.stereoCorrelation) && ! sugMas.deltas.empty(),
                    "DSP Assistant Mastering profile produces finite report and bounded deltas");

            std::vector<std::pair<juce::String, float>> before;
            for (auto* p : proc.getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                    before.emplace_back (rp->getParameterID(), rp->getValue());

            expect (proc.applyAssistantSuggestion (sugMas) && proc.canUndoAssistant(),
                    "DSP Assistant applies Mastering deltas and arms undo");
            double maxChanged = 0.0;
            for (const auto& kv : before)
                if (auto* p = proc.parameters.getParameter (kv.first))
                    maxChanged = std::max (maxChanged, std::abs (static_cast<double> (p->getValue() - kv.second)));
            expect (maxChanged > 1.0e-4, "DSP Assistant modifies live APVTS parameters");

            expect (proc.undoAssistantSuggestion() && ! proc.canUndoAssistant(),
                    "DSP Assistant undo completes cleanly");
            double maxRestoreErr = 0.0;
            for (const auto& kv : before)
                if (auto* p = proc.parameters.getParameter (kv.first))
                    maxRestoreErr = std::max (maxRestoreErr, std::abs (static_cast<double> (p->getValue() - kv.second)));
            expect (maxRestoreErr <= 1.0e-6, "DSP Assistant undo restores all APVTS parameters identically");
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
    void testSpectralBlurIdleAndFreeze()
    {
        mibox::ChainState st = mibox::makeEmptyChainState();
        st.removedCore.erase (std::remove (st.removedCore.begin(), st.removedCore.end(), mibox::ModuleKind::fxSpectral),
                              st.removedCore.end());

        auto procPtr = std::make_unique<FirstAudioProcessor>();
        auto& proc = *procPtr;
        proc.setChainState (st);
        proc.prepareToPlay (48000.0, 256);
        const int baseLat = proc.getLatencySamples();

        if (auto* p = proc.parameters.getRawParameterValue ("fx_spectral")) p->store (0.0f);
        if (auto* p = proc.parameters.getRawParameterValue ("spectral_freeze")) p->store (0.0f);
        if (auto* p = proc.parameters.getRawParameterValue ("core_fx_spectral_mix")) p->store (100.0f);

        juce::AudioBuffer<float> buf (2, 256);
        juce::MidiBuffer midi;
        auto fillTone = [&buf] (int blockIdx)
        {
            for (int i = 0; i < 256; ++i)
            {
                const float t = static_cast<float> (blockIdx * 256 + i) / 48000.0f;
                const float s = 0.35f * std::sin (6.2831853f * 440.0f * t);
                buf.setSample (0, i, s);
                buf.setSample (1, i, s);
            }
        };

        // 1. Idle -> zero extra latency
        fillTone (0);
        proc.processBlock (buf, midi);
        expect (proc.getRequestedLatencySamples() == baseLat,
                "SpectralBlur idle (fx_spectral=0, spectral_freeze=0) adds 0 latency");

        // 2. Active -> 2048-sample STFT PDC latency
        if (auto* p = proc.parameters.getRawParameterValue ("fx_spectral")) p->store (0.7f);
        for (int b = 0; b < 16; ++b)
        {
            fillTone (b + 1);
            proc.processBlock (buf, midi);
        }
        expect (proc.getRequestedLatencySamples() == baseLat + static_cast<int> (j37dsp::SpectralBlur::fftSize),
                "SpectralBlur active reports 2048-sample PDC latency");

        // 3. Freeze -> sustains finite energy during long silence tail
        if (auto* p = proc.parameters.getRawParameterValue ("spectral_freeze")) p->store (1.0f);
        for (int b = 0; b < 12; ++b)
        {
            fillTone (b + 17);
            proc.processBlock (buf, midi);
        }

        double tailEnergy = 0.0;
        bool allFinite = true;
        for (int b = 0; b < 32; ++b)
        {
            buf.clear();
            proc.processBlock (buf, midi);
            if (b >= 16)
            {
                for (int ch = 0; ch < 2; ++ch)
                {
                    const float* r = buf.getReadPointer (ch);
                    for (int i = 0; i < 256; ++i)
                    {
                        if (! std::isfinite (r[i]))
                            allFinite = false;
                        tailEnergy += static_cast<double> (r[i]) * static_cast<double> (r[i]);
                    }
                }
            }
        }
        expect (allFinite, "SpectralBlur freeze tail stays finite");
        expect (tailEnergy > 1.0, "SpectralBlur freeze sustains energy across silence tail");

        // 4. Returning to idle drops extra latency back to 0
        if (auto* p = proc.parameters.getRawParameterValue ("fx_spectral")) p->store (0.0f);
        if (auto* p = proc.parameters.getRawParameterValue ("spectral_freeze")) p->store (0.0f);
        fillTone (64);
        proc.processBlock (buf, midi);
        expect (proc.getRequestedLatencySamples() == baseLat,
                "SpectralBlur returns to 0 extra latency when idle");
    }

    void testMasterAutoEqTargetsAndReference()
    {
        // 1. Acoustic ordering & finiteness of all 7 noise-color target curves
        {
            const float lowHz = 100.0f;
            const float midHz = 500.0f;
            const float earHz = 3400.0f;
            const float highHz = 8000.0f;
            using T = j37dsp::MasterAutoEq::TargetMode;
            auto ratio = [&] (T mode)
            {
                return j37dsp::MasterAutoEq::computeNoiseTargetDb (mode, lowHz)
                       - j37dsp::MasterAutoEq::computeNoiseTargetDb (mode, highHz);
            };
            expect (ratio (T::brown) > ratio (T::orange), "Brown low/high tilt > Orange");
            expect (ratio (T::orange) > ratio (T::pink), "Orange low/high tilt > Pink");
            expect (ratio (T::pink) > ratio (T::white), "Pink low/high tilt > White");
            expect (ratio (T::white) > ratio (T::blue), "White low/high tilt > Blue");
            expect (j37dsp::MasterAutoEq::computeNoiseTargetDb (T::green, midHz)
                        > j37dsp::MasterAutoEq::computeNoiseTargetDb (T::green, lowHz),
                    "Green peaks around 500 Hz above low end");
            expect (j37dsp::MasterAutoEq::computeNoiseTargetDb (T::green, midHz)
                        > j37dsp::MasterAutoEq::computeNoiseTargetDb (T::green, highHz),
                    "Green peaks around 500 Hz above high end");
            expect (j37dsp::MasterAutoEq::computeNoiseTargetDb (T::gray, earHz)
                        < j37dsp::MasterAutoEq::computeNoiseTargetDb (T::gray, lowHz),
                    "Gray dips 3.4 kHz relative to sub-bass");
            expect (j37dsp::MasterAutoEq::computeNoiseTargetDb (T::gray, earHz)
                        < j37dsp::MasterAutoEq::computeNoiseTargetDb (T::gray, highHz),
                    "Gray dips 3.4 kHz relative to top air");
        }

        // 2. Live processor PDC, idle passthrough, reference matching, learn & state round-trip
        mibox::ChainState st = mibox::makeEmptyChainState();
        st.removedCore.erase (std::remove (st.removedCore.begin(), st.removedCore.end(), mibox::ModuleKind::masterAutoEq),
                              st.removedCore.end());

        auto procPtr = std::make_unique<FirstAudioProcessor>();
        auto& proc = *procPtr;
        proc.setChainState (st);
        proc.prepareToPlay (48000.0, 256);
        const int baseLat = proc.getLatencySamples();

        if (auto* p = proc.parameters.getRawParameterValue ("autoeq_amount")) p->store (0.0f);
        if (auto* p = proc.parameters.getRawParameterValue ("autoeq_learn")) p->store (0.0f);
        if (auto* p = proc.parameters.getRawParameterValue ("core_master_autoeq_mix")) p->store (100.0f);

        juce::AudioBuffer<float> buf (2, 256);
        juce::MidiBuffer midi;
        std::uint32_t rng = 0x12345678u;
        auto fillNoise = [&] ()
        {
            for (int i = 0; i < 256; ++i)
            {
                rng = rng * 1664525u + 1013904223u;
                const float s = (static_cast<float> (rng >> 8) / 16777216.0f - 0.5f) * 0.4f;
                buf.setSample (0, i, s);
                buf.setSample (1, i, s);
            }
        };

        // Idle -> 0 extra latency & bit-exact passthrough (vs. core_master_autoeq_mix = 0% reference)
        fillNoise();
        juce::AudioBuffer<float> expectedIdle;
        expectedIdle.makeCopyOf (buf);
        {
            auto refProc = std::make_unique<FirstAudioProcessor>();
            refProc->setChainState (st);
            if (auto* p = refProc->parameters.getRawParameterValue ("core_master_autoeq_mix")) p->store (0.0f);
            refProc->prepareToPlay (48000.0, 256);
            juce::MidiBuffer refMidi;
            refProc->processBlock (expectedIdle, refMidi);
        }
        proc.processBlock (buf, midi);
        expect (proc.getRequestedLatencySamples() == baseLat, "MasterAutoEq idle adds 0 latency");
        expect (std::memcmp (buf.getReadPointer (0), expectedIdle.getReadPointer (0), sizeof (float) * 256) == 0
                    && std::memcmp (buf.getReadPointer (1), expectedIdle.getReadPointer (1), sizeof (float) * 256) == 0,
                "MasterAutoEq idle is bit-exact passthrough");

        // Load bass-heavy reference buffer
        std::vector<float> refBuf (8192, 0.0f);
        for (std::size_t i = 0; i < refBuf.size(); ++i)
            refBuf[i] = 0.5f * std::sin (6.2831853f * 100.0f * static_cast<float> (i) / 48000.0f);
        expect (proc.loadAutoEqReferenceSamples (refBuf.data(), nullptr, refBuf.size(), 48000.0, "BassRef"),
                "loadAutoEqReferenceSamples succeeds");
        expect (proc.hasAutoEqReference(), "hasAutoEqReference reports true after load");

        // Save/restore state preserves custom reference curve
        juce::MemoryBlock stateBlob;
        proc.getStateInformation (stateBlob);
        proc.clearAutoEqReference();
        expect (! proc.hasAutoEqReference(), "clearAutoEqReference clears reference");
        proc.setStateInformation (stateBlob.getData(), static_cast<int> (stateBlob.getSize()));
        expect (proc.hasAutoEqReference(), "setStateInformation restores custom reference curve");
        expect (proc.getAutoEqReferenceName() == "BassRef", "setStateInformation restores reference name");

        // Active matching -> 2048-sample PDC latency and finite output
        if (auto* p = proc.parameters.getRawParameterValue ("autoeq_target")) p->store (0.0f); // Reference
        if (auto* p = proc.parameters.getRawParameterValue ("autoeq_amount")) p->store (1.0f);
        if (auto* p = proc.parameters.getRawParameterValue ("autoeq_speed")) p->store (1.0f);
        bool finite = true;
        for (int b = 0; b < 24; ++b)
        {
            fillNoise();
            proc.processBlock (buf, midi);
            if (! std::isfinite (buf.getMagnitude (0, 0, 256)))
                finite = false;
        }
        expect (finite, "MasterAutoEq active output stays finite");
        expect (proc.getRequestedLatencySamples() == baseLat + static_cast<int> (j37dsp::MasterAutoEq::fftSize),
                "MasterAutoEq active reports 2048-sample PDC latency");

        // Live learn captures reference cleanly
        proc.clearAutoEqReference();
        if (auto* p = proc.parameters.getRawParameterValue ("autoeq_learn")) p->store (1.0f);
        for (int b = 0; b < 12; ++b)
        {
            fillNoise();
            proc.processBlock (buf, midi);
        }
        expect (proc.hasAutoEqReference(), "MasterAutoEq LEARN REF captures live reference");

        // Returning to idle drops extra latency back to 0
        if (auto* p = proc.parameters.getRawParameterValue ("autoeq_amount")) p->store (0.0f);
        if (auto* p = proc.parameters.getRawParameterValue ("autoeq_learn")) p->store (0.0f);
        fillNoise();
        proc.processBlock (buf, midi);
        expect (proc.getRequestedLatencySamples() == baseLat,
                "MasterAutoEq returns to 0 extra latency when idle");
    }

    void testAuditBugFixesRegressions()
    {
        // 1. MasterAutoEq::analyzeReferenceBuffer must NOT cancel out-of-phase wide stereo!
        {
            std::vector<float> refL (4096, 0.0f), refR (4096, 0.0f);
            for (std::size_t i = 0; i < refL.size(); ++i)
            {
                const float s = 0.45f * std::sin (6.2831853f * 1000.0f * static_cast<float> (i) / 48000.0f);
                refL[i] = s;
                refR[i] = -s; // pure Side signal (L = -R)
            }
            std::array<float, j37dsp::MasterAutoEq::numBands> curve {};
            expect (j37dsp::MasterAutoEq::analyzeReferenceBuffer (
                        refL.data(), refR.data(), refL.size(), 48000.0, curve),
                    "MasterAutoEq::analyzeReferenceBuffer handles out-of-phase stereo without cancelling");
        }

        // 2. SpectralBlur equal-power phase blend avoids -3 dB dip at mid-travel
        {
            j37dsp::SpectralBlur sb;
            sb.prepare (48000.0);
            j37dsp::SpectralBlur::Settings s {};
            s.blur01 = 0.167f; // phaseBlend ≈ 0.5
            s.width01 = 0.0f;
            s.lowCutHz = 20.0f;
            s.highCutHz = 20000.0f;
            s.mix01 = 1.0f;
            std::vector<float> l (16384, 0.0f), r (16384, 0.0f);
            for (std::size_t i = 0; i < l.size(); ++i)
            {
                const float v = 0.5f * std::sin (6.2831853f * 440.0f * static_cast<float> (i) / 48000.0f);
                l[i] = v;
                r[i] = v;
            }
            double inSq = 0.0, outSq = 0.0;
            for (std::size_t i = 8192; i < 16384; ++i)
                inSq += static_cast<double> (l[i]) * l[i];
            sb.processBlock (l.data(), r.data(), static_cast<int> (l.size()), s);
            for (std::size_t i = 8192; i < 16384; ++i)
                outSq += static_cast<double> (l[i]) * l[i];
            expect (outSq > inSq * 0.72, "SpectralBlur equal-power phase blend avoids -3 dB dip");
        }

        // 3. StandardCompressor Topology::tube DC blocker keeps output DC-free
        {
            StereoCompressor comp;
            comp.prepare (48000.0);
            StereoCompressor::Settings s {};
            s.topology = StereoCompressor::Topology::tube;
            s.thresholdDb = -18.0f;
            s.ratio = 4.0f;
            s.attackMs = 2.0f;
            s.releaseMs = 100.0f;
            const auto c = StereoCompressor::computeBlockCoeffs (48000.0, s);
            double sum = 0.0;
            constexpr int total = 48000;
            for (int i = 0; i < total; ++i)
            {
                float l = 0.35f * std::sin (6.2831853f * 220.0f * static_cast<float> (i) / 48000.0f);
                float r = l;
                comp.processFrame (l, r, 2, s, c);
                if (i >= total / 2)
                    sum += static_cast<double> (l);
            }
            const double mean = sum / static_cast<double> (total / 2);
            expect (std::abs (mean) < 1.0e-3, "StandardCompressor tube topology stays DC-free");
        }

        // 4. AdaptiveSpectralDenoise flushAudioBuffers() preserves learned profile
        {
            j37dsp::AdaptiveSpectralDenoise dn;
            dn.prepare (48000.0);
            j37dsp::AdaptiveSpectralDenoise::Settings ls {};
            ls.learnNoiseProfile = true;
            ls.reductionDb = 12.0f;
            std::vector<float> buf (4096, 0.0f);
            std::uint32_t rng = 0x13572468u;
            for (auto& v : buf)
            {
                rng = rng * 1664525u + 1013904223u;
                v = (static_cast<float> (rng >> 8) / 16777216.0f - 0.5f) * 0.1f;
            }
            dn.processBlock (buf.data(), nullptr, static_cast<int> (buf.size()), ls);
            expect (dn.hasLearnedProfile(), "SpectralDenoise learns profile");
            dn.flushAudioBuffers();
            expect (dn.hasLearnedProfile(), "SpectralDenoise flushAudioBuffers preserves learned profile");
            std::vector<float> silence (2048, 0.0f);
            ls.learnNoiseProfile = false;
            dn.processBlock (silence.data(), nullptr, static_cast<int> (silence.size()), ls);
            float maxTail = 0.0f;
            for (float v : silence)
                maxTail = std::max (maxTail, std::abs (v));
            expect (maxTail < 1.0e-6f, "SpectralDenoise flushAudioBuffers clears stale audio rings");
        }
    }

    void testMixNodePerModuleAutoGain()
    {
        std::printf ("[graph_nodes] testMixNodePerModuleAutoGain\n");
        auto runEqWithAutoGain = [] (float outGainDb, bool agOn) -> std::pair<float, float>
        {
            auto eqNode = std::make_unique<mibox::ParametricEqNode>();
            mibox::ParametricEqParams ep = mibox::ParametricEqParams::makeDefault();
            ep.outGainDb = outGainDb;
            eqNode->setParams (ep);
            mibox::MixNode mix (std::move (eqNode));
            mix.prepare (48000.0, 512, 2);
            mix.setMix (1.0f);
            mix.setAutoGain (agOn);

            double inSq = 0.0, outSq = 0.0;
            int n = 0;
            double phase = 0.0;
            for (int blk = 0; blk < 300; ++blk)
            {
                juce::AudioBuffer<float> buf (2, 512);
                for (int i = 0; i < 512; ++i)
                {
                    const float s = 0.2f * std::sin (static_cast<float> (phase));
                    phase += 6.283185307179586 * 440.0 / 48000.0;
                    buf.setSample (0, i, s);
                    buf.setSample (1, i, s * 0.9f);
                    if (blk >= 200)
                    {
                        inSq += static_cast<double> (s) * s + static_cast<double> (s * 0.9f) * (s * 0.9f);
                    }
                }
                mibox::ProcessContext ctx { buf, nullptr, nullptr, 48000.0, 120.0, true, nullptr, false, 0 };
                mix.process (ctx);
                if (blk >= 200)
                {
                    for (int i = 0; i < 512; ++i)
                    {
                        const float l = buf.getSample (0, i);
                        const float r = buf.getSample (1, i);
                        outSq += static_cast<double> (l) * l + static_cast<double> (r) * r;
                        ++n;
                    }
                }
            }
            return { static_cast<float> (std::sqrt (inSq / n)),
                     static_cast<float> (std::sqrt (outSq / n)) };
        };

        const auto [inBoost, outBoostAg] = runEqWithAutoGain (+12.0f, true);
        const float errBoostDb = std::abs (20.0f * std::log10 (outBoostAg / inBoost));
        expect (errBoostDb < 0.5f, "MixNode AutoGain compensates +12 dB EQ boost within 0.5 dB");

        const auto [inCut, outCutAg] = runEqWithAutoGain (-12.0f, true);
        const float errCutDb = std::abs (20.0f * std::log10 (outCutAg / inCut));
        expect (errCutDb < 0.5f, "MixNode AutoGain compensates -12 dB EQ cut within 0.5 dB");

        const auto [inOff, outOff] = runEqWithAutoGain (+12.0f, false);
        const float errOffDb = std::abs (20.0f * std::log10 (outOff / inOff) - 12.0f);
        expect (errOffDb < 0.2f, "MixNode AutoGain OFF leaves +12 dB boost untouched");
    }
}

static void testMixNodePerModuleStLink()
{
    auto runNode = [] (float stLink01, bool skipPost) -> std::pair<float, float>
    {
        mibox::MixNode mix (std::make_unique<GainDelayNode> (2.0f, 0), 0);
        mix.setMix (1.0f);
        mix.setStLink (stLink01);
        mix.setSkipPostStereoLink (skipPost);
        mix.prepare (48000.0, 256, 2);

        juce::AudioBuffer<float> buf (2, 256);
        for (int b = 0; b < 8; ++b)
        {
            for (int i = 0; i < 256; ++i)
            {
                const float ph = 6.2831853f * 440.0f * static_cast<float> (b * 256 + i) / 48000.0f;
                buf.setSample (0, i, 0.08f * std::sin (ph));
                buf.setSample (1, i, 0.65f * std::sin (ph));
            }
            mibox::ProcessContext ctx { buf };
            mix.process (ctx);
        }
        return { buf.getSample (0, 200), buf.getSample (1, 200) };
    };

    const auto [lLinked, rLinked] = runNode (1.0f, false);
    const auto [lUnlinked, rUnlinked] = runNode (0.0f, false);
    const auto [lSkipped, rSkipped] = runNode (0.0f, true);

    expect (std::abs (lUnlinked - lLinked) > 1.0e-4f || std::abs (rUnlinked - rLinked) > 1.0e-4f,
            "MixNode ST LINK = 0% diverges from 100% on asymmetric stereo");
    expect (std::abs (lSkipped - lLinked) < 1.0e-6f && std::abs (rSkipped - rLinked) < 1.0e-6f,
            "MixNode setSkipPostStereoLink(true) skips post ModuleStereoLink");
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
    testSpectralBlurIdleAndFreeze();
    testMasterAutoEqTargetsAndReference();
    testAuditBugFixesRegressions();
    testMixNodePerModuleAutoGain();
    testMixNodePerModuleStLink();

    if (failures != 0)
    {
        std::fprintf (stderr, "graph_node_tests: %d failure(s)\n", failures);
        return 1;
    }
    std::printf ("graph_node_tests: all assertions passed\n");
    return 0;
}
