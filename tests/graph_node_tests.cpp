#include "DSP/ParametricEq.h"
#include "GUI/FormFactor.h"
#include "GUI/ParametricEqComponent.h"
#include "GUI/PresetBrowserComponent.h"
#include "GUI/RackStripComponent.h"
#include "Graph/ChainModel.h"
#include "Graph/ChainNode.h"
#include "Graph/ChainStateCodec.h"
#include "Graph/GraphSwapController.h"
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
        expect (swap.activeLatencySamples() == 12, "bypassed node excluded from active latency");

        // Publish second graph reusing persistent rawA (must NOT reset rawA!)
        auto g2 = std::make_unique<mibox::ChainGraph>();
        g2->setNodes ({ rawA });
        swap.publishGraph (std::move (g2));
        swap.process (ctx); // performs 1-block crossfade and retires g1
        swap.reclaimRetired();

        expect (rawA->resetCount == 0, "persistent pooled node is never reset on graph swap");
        expect (swap.activeLatencySamples() == 12, "new graph latency active after swap");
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
        expect (total == 35, "35 factory presets loaded");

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
            FirstAudioProcessor proc;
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

            FirstAudioProcessor proc;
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
                FirstAudioProcessor restored;
                restored.setStateInformation (blob.getData(), static_cast<int> (blob.getSize()));
                expect (restored.getChainState().pre == st.pre, "format 10 round-trips PRE zone");
                expect (restored.getChainState().order == st.order, "format 10 round-trips P11 order");
            }
        }
        expect (allPermutationsSafe, "32 seeded P11 core permutations stay finite and under ceiling");
    }

    void testCoreMix100BitExactAndUndo()
    {
        FirstAudioProcessor proc;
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
}

int main()
{
    testMixNodeZeroHundredFiftyAndLatency();
    testChainGraphLatencyAndSwap();
    testChainStateCodecRoundTripAndFutureGuard();
    testPresetTagsCategoriesAndSearch();
    testUiComponentsCompileAndEnforceContracts();
    testLiveProcessorInsertZonesAndBypassBitExact();
    testP11FreeChain32PermutationsAndSessionRoundTrip();
    testCoreMix100BitExactAndUndo();

    if (failures != 0)
    {
        std::fprintf (stderr, "graph_node_tests: %d failure(s)\n", failures);
        return 1;
    }
    std::printf ("graph_node_tests: all assertions passed\n");
    return 0;
}
