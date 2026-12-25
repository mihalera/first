// =============================================================================
//  The saved-state format: the marker a written state carries, canonical
//  format-14 chain normalization on load, and the capture helper the writer
//  goes through.
//
//  Shared between PluginProcessor.cpp (getStateInformation / setStateInformation)
//  and ProcessorPresets.cpp (captureState / preset recall), and cut directly
//  out of this file by tests/state/extract.py. Pre-release migrations (< 14)
//  were retired in Stage 7 once zero shipping sessions relied on them.
//
//  The block below intentionally sits in an anonymous namespace to keep
//  internal linkage per translation unit for these pure helpers and constants.
// =============================================================================
#pragma once

#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>

#include <array>

#include "Graph/ChainModel.h"


namespace
{
    // ==========================================================================
    //  Saved-state format
    //
    //  Format 14 is the current pre-release modular schema (370 parameters,
    //  miboxChain with pre/mid/post/order/removed zones). States stamped with
    //  currentStateFormat or a newer version pass through untouched. Older or
    //  unversioned/hand-edited states receive missing miboxChain zones and a
    //  deduplicated canonical core order without mutating parameter values.
    // ==========================================================================
    constexpr const char* stateFormatProperty = "nonlinStateFormat";
    constexpr int currentStateFormat = 14;

    void migrateStateFormat (juce::ValueTree& tree)
    {
        const auto sourceFormat = static_cast<int> (tree.getProperty (stateFormatProperty, 0));
        if (sourceFormat >= currentStateFormat)
            return;

        auto chain = tree.getChildWithName ("miboxChain");
        if (! chain.isValid())
        {
            chain = juce::ValueTree ("miboxChain");
            chain.addChild (juce::ValueTree ("pre"), -1, nullptr);
            chain.addChild (juce::ValueTree ("mid"), -1, nullptr);
            chain.addChild (juce::ValueTree ("post"), -1, nullptr);
            chain.addChild (juce::ValueTree ("order"), -1, nullptr);
            chain.addChild (juce::ValueTree ("removed"), -1, nullptr);
            tree.addChild (chain, -1, nullptr);
        }
        else
        {
            for (const char* zoneName : { "pre", "mid", "post", "order", "removed" })
                if (! chain.getChildWithName (zoneName).isValid())
                    chain.addChild (juce::ValueTree (zoneName), -1, nullptr);
        }

        chain.setProperty ("schema", currentStateFormat, nullptr);

        if (auto order = chain.getChildWithName ("order"); order.isValid() && order.getNumChildren() > 0)
        {
            std::array<bool, mibox::coreKindCount> seen {};
            for (int i = order.getNumChildren() - 1; i >= 0; --i)
            {
                const auto kStr = order.getChild (i).getProperty ("kind", "").toString();
                mibox::ModuleKind k = mibox::ModuleKind::tape;
                if (! mibox::parseModuleKind (kStr.toRawUTF8(), k) || ! mibox::isCoreKind (k))
                    order.removeChild (i, nullptr);
            }

            for (int i = 0; i < order.getNumChildren(); )
            {
                const auto kStr = order.getChild (i).getProperty ("kind", "").toString();
                mibox::ModuleKind k = mibox::ModuleKind::tape;
                if (mibox::parseModuleKind (kStr.toRawUTF8(), k) && mibox::isCoreKind (k))
                {
                    const auto idx = static_cast<std::size_t> (k);
                    if (seen[idx])
                    {
                        order.removeChild (i, nullptr);
                        continue;
                    }
                    seen[idx] = true;
                }
                ++i;
            }

            for (const int rawK : mibox::canonicalAudioOrder)
            {
                const auto idx = static_cast<std::size_t> (rawK);
                if (! seen[idx])
                {
                    juce::ValueTree slot ("slot");
                    slot.setProperty ("kind", mibox::moduleKindName (static_cast<mibox::ModuleKind> (rawK)), nullptr);
                    slot.setProperty ("instance", 0, nullptr);
                    slot.setProperty ("bypass", false, nullptr);
                    order.addChild (slot, -1, nullptr);
                }
            }
        }

        tree.setProperty (stateFormatProperty, currentStateFormat, nullptr);
    }

    /** copyState() with the format marker attached, for writing out. */
    juce::ValueTree captureState (juce::AudioProcessorValueTreeState& parameters)
    {
        auto tree = parameters.copyState();
        tree.setProperty (stateFormatProperty, currentStateFormat, nullptr);
        return tree;
    }
}
