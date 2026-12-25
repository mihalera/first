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
        // Six default-on base core containers (freely reorderable & removable;
        // global INPUT/MIX/OUTPUT/WIDTH live permanently on the bottom Master Strip)
        tape = 0,
        delay = 1,
        space = 2,
        vinyl = 3,
        dynamics = 4,
        autotune = 5,

        // Eleven dedicated optional front-end / saturation / amp+neural containers
        preamp = 6,
        diBox = 7,
        satValve = 8,
        satPentode = 9,
        satTriode = 10,
        satTransistor = 11,
        satTransformer = 12,
        satFold = 13,
        satGlass = 14,
        satDigital = 15,
        ampCab = 16,

        // Fifteen dedicated optional creative FX modules (split from retired RACK)
        fxChorus = 17,
        fxFlanger = 18,
        fxPhaser = 19,
        fxTremolo = 20,
        fxVibrato = 21,
        fxRotary = 22,
        fxWah = 23,
        fxComb = 24,
        fxFormant = 25,
        fxSpectral = 26,
        fxCrusher = 27,
        fxRingMod = 28,
        fxPitch = 29,
        fxVocoder = 30,
        fxGranular = 31,

        // Dedicated optional volume + Wavebalance-style auto-loudness rider
        rider = 32,

        // Dedicated optional audio restoration / cleanup module
        cleanup = 33,

        // Dedicated optional mastering limiter and hard/soft clipper modules
        limiter = 34,
        clipper = 35,

        // Dedicated optional subharmonic undertone generator (split from TAPE)
        subfund = 36,

        // Dedicated optional dynamic spectral resonance suppressor (Soothe-style)
        antiResonant = 37,

        // Dedicated optional noise gate / expander / ducker (split from CLEANUP)
        gate = 38,

        // Dedicated optional clean utility (trim, pan, balance, polarity, mono, swap, M/S, DC)
        utility = 39,

        // Dedicated optional multiband stereo imager, bass-mono & correlation guard
        stereoControl = 40,

        // Dedicated optional 16/24-bit TPDF dither & psychoacoustic noise shaping
        dither = 41,

        // Dedicated optional mains hum notch bank (50/60 Hz + harmonics, adaptive track)
        dehum = 42,

        // Dedicated optional adaptive STFT spectral denoiser (1024-sample PDC when active)
        denoise = 43,

        // Dedicated optional band-limited harmonic exciter (1x/2x/4x linear-phase OS)
        exciter = 44,

        // Dedicated optional 8-band external/self-sidechain spectral unmasker
        unmask = 45,

        // Dedicated optional vocal doubler, 4-voice harmony & stereo dimension engine
        vocalVoices = 46,

        // Dedicated optional tempo-synced vocal delay + reverb with dry-vocal ducking
        vocalSpace = 47,

        // Three modular insert types (2 instances at launch, 4 designed)
        insertEq = 48,
        insertComp = 49,
        insertFilter = 50
    };

    inline constexpr std::size_t baseCoreKindCount = 6;
    inline constexpr std::size_t coreKindCount = 48;
    inline constexpr std::size_t fxModuleCount = 15;
    inline constexpr std::size_t insertTypeCount = 3;
    inline constexpr int maxLaunchInsertInstances = 2;
    inline constexpr int maxDesignedInsertInstances = 4;

    constexpr bool isFxModuleKind (ModuleKind kind) noexcept
    {
        const auto v = static_cast<int> (kind);
        return v >= static_cast<int> (ModuleKind::fxChorus)
               && v <= static_cast<int> (ModuleKind::fxGranular);
    }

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

    inline ChainState makeEmptyChainState()
    {
        ChainState st {};
        for (std::size_t c = 0; c < coreKindCount; ++c)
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
               && v <= static_cast<int> (ModuleKind::insertFilter);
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
            case ModuleKind::fxChorus:       return "fx_chorus";
            case ModuleKind::fxFlanger:      return "fx_flanger";
            case ModuleKind::fxPhaser:       return "fx_phaser";
            case ModuleKind::fxTremolo:      return "fx_tremolo";
            case ModuleKind::fxVibrato:      return "fx_vibrato";
            case ModuleKind::fxRotary:       return "fx_rotary";
            case ModuleKind::fxWah:          return "fx_wah";
            case ModuleKind::fxComb:         return "fx_comb";
            case ModuleKind::fxFormant:      return "fx_formant";
            case ModuleKind::fxSpectral:     return "fx_spectral";
            case ModuleKind::fxCrusher:      return "fx_crusher";
            case ModuleKind::fxRingMod:      return "fx_ring_mod";
            case ModuleKind::fxPitch:        return "fx_pitch";
            case ModuleKind::fxVocoder:      return "fx_vocoder";
            case ModuleKind::fxGranular:     return "fx_granular";
            case ModuleKind::rider:          return "rider";
            case ModuleKind::cleanup:        return "cleanup";
            case ModuleKind::limiter:        return "limiter";
            case ModuleKind::clipper:        return "clipper";
            case ModuleKind::subfund:        return "subfund";
            case ModuleKind::antiResonant:   return "anti_resonant";
            case ModuleKind::gate:           return "gate";
            case ModuleKind::utility:        return "utility";
            case ModuleKind::stereoControl:  return "stereo_control";
            case ModuleKind::dither:         return "dither";
            case ModuleKind::dehum:          return "dehum";
            case ModuleKind::denoise:        return "denoise";
            case ModuleKind::exciter:        return "exciter";
            case ModuleKind::unmask:         return "unmask";
            case ModuleKind::vocalVoices:    return "vocal_voices";
            case ModuleKind::vocalSpace:     return "vocal_space";
            case ModuleKind::insertEq:       return "ins_eq";
            case ModuleKind::insertComp:     return "ins_comp";
            case ModuleKind::insertFilter:   return "ins_filter";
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

        constexpr std::array<ModuleKind, 51> all {
            ModuleKind::tape,           ModuleKind::delay,          ModuleKind::space,
            ModuleKind::vinyl,          ModuleKind::dynamics,       ModuleKind::autotune,
            ModuleKind::preamp,         ModuleKind::diBox,          ModuleKind::satValve,
            ModuleKind::satPentode,     ModuleKind::satTriode,      ModuleKind::satTransistor,
            ModuleKind::satTransformer, ModuleKind::satFold,        ModuleKind::satGlass,
            ModuleKind::satDigital,     ModuleKind::ampCab,         ModuleKind::fxChorus,
            ModuleKind::fxFlanger,      ModuleKind::fxPhaser,       ModuleKind::fxTremolo,
            ModuleKind::fxVibrato,      ModuleKind::fxRotary,       ModuleKind::fxWah,
            ModuleKind::fxComb,         ModuleKind::fxFormant,      ModuleKind::fxSpectral,
            ModuleKind::fxCrusher,      ModuleKind::fxRingMod,      ModuleKind::fxPitch,
            ModuleKind::fxVocoder,      ModuleKind::fxGranular,     ModuleKind::rider,
            ModuleKind::cleanup,        ModuleKind::limiter,        ModuleKind::clipper,
            ModuleKind::subfund,        ModuleKind::antiResonant,   ModuleKind::gate,
            ModuleKind::utility,        ModuleKind::stereoControl,  ModuleKind::dither,
            ModuleKind::dehum,          ModuleKind::denoise,        ModuleKind::exciter,
            ModuleKind::unmask,         ModuleKind::vocalVoices,    ModuleKind::vocalSpace,
            ModuleKind::insertEq,       ModuleKind::insertComp,     ModuleKind::insertFilter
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

    inline constexpr std::array<int, coreKindCount> canonicalAudioOrder {
        39, 6, 7, 0, 8, 9, 10, 11, 12, 13, 14, 15, 44, 16, 36, 1, 4, 38, 42, 43, 33, 37, 45,
        17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32,
        5, 46, 2, 47, 3, 40, 35, 34, 41
    };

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
