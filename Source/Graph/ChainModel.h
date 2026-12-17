// =============================================================================
//  Mix Box chain topology model (Stage 0 / P6 / P11).
//
//  Host-agnostic value types describing core containers, modular insert slots
//  (PRE / MID / POST zones in format 6), full free-order chains (format 7), and
//  the SlotKind seam reserved for future generator/instrument modules.
// =============================================================================
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <vector>

namespace mibox
{
    enum class SlotKind : int
    {
        effect = 0,
        generator = 1 // Reserved for future MiBoX Synth sound sources (§13b)
    };

    enum class InsertZone : int
    {
        pre = 0,
        mid = 1,
        post = 2
    };

    enum class ModuleKind : int
    {
        // Ten core containers
        input = 0,
        tape = 1,
        saturation = 2,
        delay = 3,
        space = 4,
        vinyl = 5,
        dynamics = 6,
        rack = 7,
        autotune = 8,
        output = 9,

        // Six modular insert types (2 instances at launch, 4 designed)
        insertEq = 10,
        insertComp = 11,
        insertDrive = 12,
        insertFilter = 13,
        insertDelay = 14,
        insertSpace = 15
    };

    inline constexpr std::size_t coreKindCount = 10;
    inline constexpr std::size_t insertTypeCount = 6;
    inline constexpr int maxLaunchInsertInstances = 2;
    inline constexpr int maxDesignedInsertInstances = 4;

    struct ChainEntry
    {
        ModuleKind kind = ModuleKind::tape;
        int instance = 0; // 0 for core blocks, 1..4 for insert instances
        bool bypass = false;

        constexpr bool operator== (const ChainEntry& other) const noexcept
        {
            return kind == other.kind && instance == other.instance && bypass == other.bypass;
        }
    };

    struct ChainState
    {
        std::vector<ChainEntry> pre;   // Format 6: before stage 1 (input trim)
        std::vector<ChainEntry> mid;   // Format 6: between stages 21 and 22
        std::vector<ChainEntry> post;  // Format 6: after stage 38 (vinyl), before post safety limiter
        std::vector<ChainEntry> order; // Format 7 (P11): full atomic chain order
        std::vector<ModuleKind> removedCore;  // Core containers removed from the rack (dry pass-through)
        std::vector<ModuleKind> bypassedCore; // Core containers kept in rack but bypassed (dry pass-through)

        bool hasInserts() const noexcept
        {
            return ! pre.empty() || ! mid.empty() || ! post.empty();
        }

        bool isCoreRemoved (ModuleKind kind) const noexcept
        {
            return std::find (removedCore.begin(), removedCore.end(), kind) != removedCore.end();
        }

        bool isCoreBypassed (ModuleKind kind) const noexcept
        {
            return std::find (bypassedCore.begin(), bypassedCore.end(), kind) != bypassedCore.end();
        }

        bool hasRemovedCore() const noexcept { return ! removedCore.empty(); }
    };

    constexpr bool isCoreKind (ModuleKind kind) noexcept
    {
        const auto v = static_cast<int> (kind);
        return v >= 0 && v < static_cast<int> (coreKindCount);
    }

    constexpr bool isInsertKind (ModuleKind kind) noexcept
    {
        const auto v = static_cast<int> (kind);
        return v >= static_cast<int> (ModuleKind::insertEq)
               && v <= static_cast<int> (ModuleKind::insertSpace);
    }

    constexpr const char* moduleKindName (ModuleKind kind) noexcept
    {
        switch (kind)
        {
            case ModuleKind::input:        return "input";
            case ModuleKind::tape:         return "tape";
            case ModuleKind::saturation:   return "saturation";
            case ModuleKind::delay:        return "delay";
            case ModuleKind::space:        return "space";
            case ModuleKind::vinyl:        return "vinyl";
            case ModuleKind::dynamics:     return "dynamics";
            case ModuleKind::rack:         return "rack";
            case ModuleKind::autotune:     return "autotune";
            case ModuleKind::output:       return "output";
            case ModuleKind::insertEq:     return "ins_eq";
            case ModuleKind::insertComp:   return "ins_comp";
            case ModuleKind::insertDrive:  return "ins_drive";
            case ModuleKind::insertFilter: return "ins_filter";
            case ModuleKind::insertDelay:  return "ins_delay";
            case ModuleKind::insertSpace:  return "ins_space";
        }
        return "tape";
    }

    inline bool parseModuleKind (const char* name, ModuleKind& out) noexcept
    {
        if (name == nullptr)
            return false;

        constexpr std::array<ModuleKind, 16> all {
            ModuleKind::input,        ModuleKind::tape,         ModuleKind::saturation,
            ModuleKind::delay,        ModuleKind::space,        ModuleKind::vinyl,
            ModuleKind::dynamics,     ModuleKind::rack,         ModuleKind::autotune,
            ModuleKind::output,       ModuleKind::insertEq,     ModuleKind::insertComp,
            ModuleKind::insertDrive,  ModuleKind::insertFilter, ModuleKind::insertDelay,
            ModuleKind::insertSpace
        };

        for (const auto kind : all)
        {
            if (std::strcmp (moduleKindName (kind), name) == 0)
            {
                out = kind;
                return true;
            }
        }
        return false;
    }

    inline bool isValidCoreOrder (const std::vector<ChainEntry>& order) noexcept
    {
        std::array<int, coreKindCount> seen {};
        for (const auto& entry : order)
        {
            if (isCoreKind (entry.kind))
                ++seen[static_cast<std::size_t> (entry.kind)];
        }
        return std::all_of (seen.begin(), seen.end(), [] (int n) { return n == 1; });
    }
}
