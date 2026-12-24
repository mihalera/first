// =============================================================================
//  Mix Box chain topology ValueTree serialization (Stage 0 / P6 / P11).
//
//  Format 6 stores ordered PRE / MID / POST zone lists beside APVTS values.
//  Format 7 (P11) adds the unified full chain order list.
//  Unknown insert kinds or higher instance indices from newer builds are
//  skipped cleanly while reporting a non-fatal compatibility warning flag.
// =============================================================================
#pragma once

#include "ChainModel.h"

#include <juce_data_structures/juce_data_structures.h>

namespace mibox
{
    inline constexpr const char* chainRootId = "miboxChain";
    inline constexpr const char* zonePreId = "pre";
    inline constexpr const char* zoneMidId = "mid";
    inline constexpr const char* zonePostId = "post";
    inline constexpr const char* orderListId = "order";
    inline constexpr const char* removedListId = "removed";
    inline constexpr const char* bypassedListId = "bypassed";
    inline constexpr const char* slotNodeId = "slot";

    inline juce::ValueTree entriesToTree (const char* listType,
                                          const std::vector<ChainEntry>& entries)
    {
        juce::ValueTree list { listType };
        for (const auto& entry : entries)
        {
            juce::ValueTree node { slotNodeId };
            node.setProperty ("kind", moduleKindName (entry.kind), nullptr);
            node.setProperty ("instance", entry.instance, nullptr);
            node.setProperty ("bypass", entry.bypass, nullptr);
            list.addChild (node, -1, nullptr);
        }
        return list;
    }

    inline juce::ValueTree chainStateToTree (const ChainState& state)
    {
        juce::ValueTree root { chainRootId };
        root.setProperty ("schema", 10, nullptr);
        root.addChild (entriesToTree (zonePreId, state.pre), -1, nullptr);
        root.addChild (entriesToTree (zoneMidId, state.mid), -1, nullptr);
        root.addChild (entriesToTree (zonePostId, state.post), -1, nullptr);
        if (! state.order.empty())
            root.addChild (entriesToTree (orderListId, state.order), -1, nullptr);
        auto addKindList = [&root] (const char* listType, const std::vector<ModuleKind>& kinds)
        {
            if (kinds.empty())
                return;
            juce::ValueTree list { listType };
            for (const auto k : kinds)
            {
                juce::ValueTree node { slotNodeId };
                node.setProperty ("kind", moduleKindName (k), nullptr);
                list.addChild (node, -1, nullptr);
            }
            root.addChild (list, -1, nullptr);
        };
        addKindList (removedListId, state.removedCore);
        addKindList (bypassedListId, state.bypassedCore);
        return root;
    }

    struct ChainDecodeResult
    {
        ChainState state {};
        bool skippedUnknownOrFutureSlot = false;
    };

    inline void decodeEntryList (const juce::ValueTree& list,
                                 std::vector<ChainEntry>& out,
                                 int maxSupportedInstance,
                                 bool& skippedFlag)
    {
        out.clear();
        if (! list.isValid())
            return;

        for (int i = 0; i < list.getNumChildren(); ++i)
        {
            const auto child = list.getChild (i);
            if (! child.hasType (slotNodeId))
                continue;

            const auto kindStr = child.getProperty ("kind", "").toString();
            ModuleKind kind = ModuleKind::tape;
            if (! parseModuleKind (kindStr.toRawUTF8(), kind))
            {
                skippedFlag = true;
                continue;
            }

            const int instance = static_cast<int> (child.getProperty ("instance", 0));
            if (isInsertKind (kind) && (instance < 1 || instance > maxSupportedInstance))
            {
                skippedFlag = true;
                continue;
            }

            const bool bypass = static_cast<bool> (child.getProperty ("bypass", false));
            out.push_back ({ kind, instance, bypass });
        }
    }

    inline ChainDecodeResult chainStateFromTree (const juce::ValueTree& root,
                                                 int maxSupportedInstance = maxLaunchInsertInstances)
    {
        ChainDecodeResult result {};
        const auto chainNode = root.hasType (chainRootId)
                                   ? root
                                   : root.getChildWithName (chainRootId);
        if (! chainNode.isValid())
            return result;

        decodeEntryList (chainNode.getChildWithName (zonePreId), result.state.pre,
                         maxSupportedInstance, result.skippedUnknownOrFutureSlot);
        decodeEntryList (chainNode.getChildWithName (zoneMidId), result.state.mid,
                         maxSupportedInstance, result.skippedUnknownOrFutureSlot);
        decodeEntryList (chainNode.getChildWithName (zonePostId), result.state.post,
                         maxSupportedInstance, result.skippedUnknownOrFutureSlot);
        decodeEntryList (chainNode.getChildWithName (orderListId), result.state.order,
                         maxSupportedInstance, result.skippedUnknownOrFutureSlot);
        auto decodeKindList = [&] (const char* listType, std::vector<ModuleKind>& out)
        {
            out.clear();
            const auto list = chainNode.getChildWithName (listType);
            if (! list.isValid())
                return;
            for (int i = 0; i < list.getNumChildren(); ++i)
            {
                const auto child = list.getChild (i);
                if (! child.hasType (slotNodeId))
                    continue;
                ModuleKind k = ModuleKind::tape;
                if (parseModuleKind (child.getProperty ("kind", "").toString().toRawUTF8(), k)
                    && isCoreKind (k))
                {
                    if (std::find (out.begin(), out.end(), k) == out.end())
                        out.push_back (k);
                }
            }
        };
        decodeKindList (removedListId, result.state.removedCore);
        decodeKindList (bypassedListId, result.state.bypassedCore);

        const int schema = static_cast<int> (chainNode.getProperty ("schema", 7));
        if (schema < 10)
        {
            for (int k = static_cast<int> (baseCoreKindCount);
                 k < static_cast<int> (coreKindCount); ++k)
            {
                const auto kind = static_cast<ModuleKind> (k);
                const bool inOrder = std::any_of (result.state.order.begin(), result.state.order.end(),
                                                  [kind] (const ChainEntry& e) { return e.kind == kind; });
                if (! inOrder && ! result.state.isCoreRemoved (kind))
                    result.state.removedCore.push_back (kind);
            }
        }
        return result;
    }
}
