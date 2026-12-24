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
        // Seven default-on base core containers (freely reorderable & removable;
        // global INPUT/MIX/OUTPUT/WIDTH live permanently on the bottom Master Strip)
        tape = 0,
        delay = 1,
        space = 2,
        vinyl = 3,
        dynamics = 4,
        rack = 5,
        autotune = 6,

        // Eleven dedicated optional core containers (added via '+')
        preamp = 7,
        diBox = 8,
        satValve = 9,
        satPentode = 10,
        satTriode = 11,
        satTransistor = 12,
        satTransformer = 13,
        satFold = 14,
        satGlass = 15,
        satDigital = 16,
        ampCab = 17, // Merged AMP / NEURAL module (Amp & Cab + Neural sub-views)

        // Six modular insert types (2 instances at launch, 4 designed)
        insertEq = 18,
        insertComp = 19,
        insertDrive = 20,
        insertFilter = 21,
        insertDelay = 22,
        insertSpace = 23
    };

    inline constexpr std::size_t baseCoreKindCount = 7;
    inline constexpr std::size_t coreKindCount = 18;
    inline constexpr std::size_t insertTypeCount = 6;
    inline constexpr int maxLaunchInsertInstances = 2;
    inline constexpr int maxDesignedInsertInstances = 4;

    constexpr bool isBaseCoreKind (ModuleKind kind) noexcept
    {
        const auto v = static_cast<int> (kind);
        return v >= 0 && v < static_cast<int> (baseCoreKindCount);
    }

    constexpr bool isOptionalCoreKind (ModuleKind kind) noexcept
    {
        const auto v = static_cast<int> (kind);
        return v >= static_cast<int> (baseCoreKindCount)
               && v < static_cast<int> (coreKindCount);
    }

    constexpr bool isSaturationFlavorKind (ModuleKind kind) noexcept
    {
        const auto v = static_cast<int> (kind);
        return v >= static_cast<int> (ModuleKind::satValve)
               && v <= static_cast<int> (ModuleKind::satDigital);
    }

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

        bool hasRemovedCore() const noexcept
        {
            for (std::size_t c = 0; c < baseCoreKindCount; ++c)
                if (isCoreRemoved (static_cast<ModuleKind> (c)))
                    return true;
            return false;
        }

        bool hasActiveOptionalCore() const noexcept
        {
            for (std::size_t c = baseCoreKindCount; c < coreKindCount; ++c)
                if (! isCoreRemoved (static_cast<ModuleKind> (c)))
                    return true;
            return false;
        }
    };

    inline ChainState makeDefaultChainState()
    {
        ChainState st {};
        for (std::size_t c = baseCoreKindCount; c < coreKindCount; ++c)
            st.removedCore.push_back (static_cast<ModuleKind> (c));
        return st;
    }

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
            case ModuleKind::tape:           return "tape";
            case ModuleKind::delay:          return "delay";
            case ModuleKind::space:          return "space";
            case ModuleKind::vinyl:          return "vinyl";
            case ModuleKind::dynamics:       return "dynamics";
            case ModuleKind::rack:           return "rack";
            case ModuleKind::autotune:       return "autotune";
            case ModuleKind::preamp:         return "preamp";
            case ModuleKind::diBox:          return "di_box";
            case ModuleKind::satValve:       return "sat_valve";
            case ModuleKind::satPentode:     return "sat_pentode";
            case ModuleKind::satTriode:      return "sat_triode";
            case ModuleKind::satTransistor:  return "sat_transistor";
            case ModuleKind::satTransformer: return "sat_transformer";
            case ModuleKind::satFold:        return "sat_fold";
            case ModuleKind::satGlass:       return "sat_glass";
            case ModuleKind::satDigital:     return "sat_digital";
            case ModuleKind::ampCab:         return "amp_cab";
            case ModuleKind::insertEq:       return "ins_eq";
            case ModuleKind::insertComp:     return "ins_comp";
            case ModuleKind::insertDrive:    return "ins_drive";
            case ModuleKind::insertFilter:   return "ins_filter";
            case ModuleKind::insertDelay:    return "ins_delay";
            case ModuleKind::insertSpace:    return "ins_space";
        }
        return "tape";
    }

    inline bool parseModuleKind (const char* name, ModuleKind& out) noexcept
    {
        if (name == nullptr)
            return false;

        // Legacy saved-state aliases
        if (std::strcmp (name, "saturation") == 0)
        {
            out = ModuleKind::satValve;
            return true;
        }
        if (std::strcmp (name, "neural") == 0)
        {
            out = ModuleKind::ampCab;
            return true;
        }
        if (std::strcmp (name, "input") == 0)
        {
            out = ModuleKind::preamp;
            return true;
        }

        constexpr std::array<ModuleKind, 24> all {
            ModuleKind::tape,           ModuleKind::delay,          ModuleKind::space,
            ModuleKind::vinyl,          ModuleKind::dynamics,       ModuleKind::rack,
            ModuleKind::autotune,       ModuleKind::preamp,         ModuleKind::diBox,
            ModuleKind::satValve,       ModuleKind::satPentode,     ModuleKind::satTriode,
            ModuleKind::satTransistor,  ModuleKind::satTransformer, ModuleKind::satFold,
            ModuleKind::satGlass,       ModuleKind::satDigital,     ModuleKind::ampCab,
            ModuleKind::insertEq,       ModuleKind::insertComp,     ModuleKind::insertDrive,
            ModuleKind::insertFilter,   ModuleKind::insertDelay,    ModuleKind::insertSpace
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
