// =============================================================================
//  The Mix Box container table: the single source of truth for the 39
//  core containers, their sub-views, stage badges, and exact partition
//  (with globalControlIndices) of all 130 rotary controls
//  in PanelText.h::controlSpecs.
// =============================================================================
#pragma once

#include <array>
#include <cstddef>
#include <cstring>

namespace j37panel
{
    inline constexpr std::size_t numContainers = 45;
    inline constexpr std::size_t maxContainerControls = 32;
    inline constexpr std::size_t maxContainerSubViews = 4;
    inline constexpr std::size_t globalControlCount = 4;

    // Controls owned permanently by the bottom Master Strip (input, mix, output,
    // stereo_width).
    inline constexpr std::array<std::size_t, globalControlCount> globalControlIndices {
        0, 7, 8, 9
    };

    enum class ContainerAccent : int
    {
        brass = 0,       // TAPE
        teal = 1,        // DELAY / MOD
        blue = 2,        // SPACE / FILTER
        rose = 3,        // VINYL / LO-FI
        olive = 4,       // DYNAMICS
        burntOrange = 5, // RING MOD
        violet = 6,      // AUTOTUNE / PITCH / VOCODER / GRANULAR
        amber = 7,       // PREAMP / DI BOX
        orange = 8       // VALVE .. AMP / NEURAL
    };

    struct SubViewSpec
    {
        const char* id;
        const char* label;
        std::size_t count;
        std::size_t controls[16];
    };

    struct ContainerSpec
    {
        const char* id;
        const char* name;
        const char* stageBadge;
        const char* hint;
        ContainerAccent accent;
        int primaryControlIndex;
        int p11Block;
        std::size_t subViewCount;
        SubViewSpec subViews[maxContainerSubViews];
        std::size_t count;
        std::size_t controls[maxContainerControls];
    };

    inline constexpr std::array<ContainerSpec, numContainers> containerSpecs { {
        {
            "tape",
            "TAPE",
            "TAPE",
            "Magnetic tape: drive, bias, brightness, tone, wow, flutter, flux, wear, and mechanics.",
            ContainerAccent::brass,
            1,
            1,
            0,
            {},
            9, { 1, 2, 3, 4, 5, 6, 30, 31, 32 }
        },
        {
            "delay",
            "DELAY",
            "DLY",
            "Playback head delay, stereo offset, ping-pong routing, and feedback voicing.",
            ContainerAccent::teal,
            24,
            -1,
            0,
            {},
            7, { 23, 24, 25, 47, 56, 57, 58 }
        },
        {
            "space",
            "REVERB",
            "RVB",
            "Dattorro plate room reverb with pre-delay, damping, width, low cut, and dry-signal wet-tail ducking.",
            ContainerAccent::blue,
            33,
            9,
            0,
            {},
            8, { 33, 34, 53, 54, 55, 59, 166, 167 }
        },
        {
            "vinyl",
            "VINYL",
            "VNL",
            "Surface noise, custom noise print, crackle, rumble, dust, scratches, warp, electrical hum, and clicks.",
            ContainerAccent::rose,
            35,
            10,
            3,
            {
                { "noise", "NOISE", 2, { 26, 38 } },
                { "vinyl", "VINYL", 3, { 35, 36, 37 } },
                { "faults", "FAULTS", 5, { 39, 40, 41, 42, 43 } },
                {}
            },
            10, { 26, 38, 35, 36, 37, 39, 40, 41, 42, 43 }
        },
        {
            "dynamics",
            "DYNAMICS",
            "DYN",
            "Transient shaper: attack, sustain, mix, and detector time constants.",
            ContainerAccent::olive,
            50,
            4,
            0,
            {},
            5, { 48, 49, 50, 82, 83 }
        },
        {
            "autotune",
            "AUTOTUNE",
            "TUNE",
            "Real-time scale pitch detector and phase-locked shifter.",
            ContainerAccent::violet,
            -1,
            6,
            0,
            {},
            0, {}
        },
        {
            "preamp",
            "PREAMP",
            "PRE",
            "Dedicated analog microphone preamp and diode clipper stage.",
            ContainerAccent::amber,
            28,
            -1,
            0,
            {},
            2, { 28, 29 }
        },
        {
            "di_box",
            "DI BOX",
            "DI",
            "Direct-injection instrument box: engagement, input load, output transformer, and pad.",
            ContainerAccent::amber,
            44,
            -1,
            0,
            {},
            3, { 44, 45, 46 }
        },
        {
            "sat_valve",
            "VALVE",
            "SAT",
            "Dedicated valve saturation stage: drive, bias, tone, and model selector.",
            ContainerAccent::orange,
            10,
            -1,
            0,
            {},
            3, { 10, 11, 12 }
        },
        {
            "sat_pentode",
            "PENTODE",
            "SAT",
            "Dedicated pentode saturation stage: drive, bias, tone, and model selector.",
            ContainerAccent::orange,
            13,
            -1,
            0,
            {},
            3, { 13, 14, 15 }
        },
        {
            "sat_triode",
            "TRIODE",
            "SAT",
            "Dedicated triode saturation stage: drive, bias, tone, and model selector.",
            ContainerAccent::orange,
            16,
            -1,
            0,
            {},
            3, { 16, 17, 18 }
        },
        {
            "sat_transistor",
            "TRANSISTOR",
            "SAT",
            "Dedicated solid-state transistor saturation: drive, bias, tone, and model selector.",
            ContainerAccent::orange,
            84,
            -1,
            0,
            {},
            3, { 84, 85, 86 }
        },
        {
            "sat_transformer",
            "TRANSFORMER",
            "SAT",
            "Dedicated magnetic transformer core saturation: drive, bias, tone, and model selector.",
            ContainerAccent::orange,
            87,
            -1,
            0,
            {},
            3, { 87, 88, 89 }
        },
        {
            "sat_fold",
            "FOLD",
            "SAT",
            "Dedicated wavefolder: drive, bias, and tone.",
            ContainerAccent::orange,
            90,
            -1,
            0,
            {},
            3, { 90, 91, 92 }
        },
        {
            "sat_glass",
            "GLASS",
            "SAT",
            "Dedicated pure second-order glass: drive, bias, and tone.",
            ContainerAccent::orange,
            93,
            -1,
            0,
            {},
            3, { 93, 94, 95 }
        },
        {
            "sat_digital",
            "DIGITAL",
            "SAT",
            "Dedicated converter ceiling: drive, bias, and tone.",
            ContainerAccent::orange,
            96,
            -1,
            0,
            {},
            3, { 96, 97, 98 }
        },
        {
            "amp_cab",
            "AMP / NEURAL",
            "AMP",
            "Power-amp voicing, IR cabinet convolution, and neural model waveshaper.",
            ContainerAccent::orange,
            19,
            -1,
            2,
            {
                { "amp", "AMP & CAB", 4, { 19, 20, 21, 22 } },
                { "neural", "NEURAL", 2, { 51, 52 } },
                {},
                {}
            },
            6, { 19, 20, 21, 22, 51, 52 }
        },
        {
            "fx_chorus",
            "CHORUS",
            "MOD",
            "Stereo dual-tap quadrature chorus with cubic delay interpolation.",
            ContainerAccent::teal,
            71,
            -1,
            0,
            {},
            1, { 71 }
        },
        {
            "fx_flanger",
            "FLANGER",
            "MOD",
            "Short-delay jet flanger with feedback.",
            ContainerAccent::teal,
            72,
            -1,
            0,
            {},
            1, { 72 }
        },
        {
            "fx_phaser",
            "PHASER",
            "MOD",
            "Six-stage swept allpass phaser.",
            ContainerAccent::teal,
            73,
            -1,
            0,
            {},
            1, { 73 }
        },
        {
            "fx_tremolo",
            "TREMOLO",
            "MOD",
            "Classic amplitude modulation tremolo.",
            ContainerAccent::teal,
            74,
            -1,
            0,
            {},
            1, { 74 }
        },
        {
            "fx_vibrato",
            "VIBRATO",
            "MOD",
            "Pure pitch-modulated vibrato without dry/wet comb filtering.",
            ContainerAccent::teal,
            75,
            -1,
            0,
            {},
            1, { 75 }
        },
        {
            "fx_rotary",
            "ROTARY",
            "MOD",
            "Rotating horn speaker with Doppler and directional brightness.",
            ContainerAccent::teal,
            76,
            -1,
            0,
            {},
            1, { 76 }
        },
        {
            "fx_wah",
            "WAH",
            "FLT",
            "Envelope-following resonant band-pass wah filter.",
            ContainerAccent::blue,
            60,
            -1,
            0,
            {},
            1, { 60 }
        },
        {
            "fx_comb",
            "COMB",
            "FLT",
            "Normalized resonant comb filter with soft-clipped feedback.",
            ContainerAccent::blue,
            67,
            -1,
            0,
            {},
            1, { 67 }
        },
        {
            "fx_formant",
            "FORMANT",
            "FLT",
            "Three-band vowel formant morph filter.",
            ContainerAccent::blue,
            68,
            -1,
            0,
            {},
            1, { 68 }
        },
        {
            "fx_spectral",
            "SPECTRAL BLUR",
            "BLUR",
            "STFT spectral blur and infinite freeze cloud with tilt, stereo bloom, and band shaping.",
            ContainerAccent::blue,
            79,
            -1,
            0,
            {},
            5, { 79, 168, 169, 170, 171 }
        },
        {
            "fx_crusher",
            "CRUSHER",
            "LOFI",
            "Envelope-normalized bitcrusher and rate-independent sample-and-hold.",
            ContainerAccent::rose,
            62,
            -1,
            0,
            {},
            2, { 62, 63 }
        },
        {
            "fx_ring_mod",
            "RING MOD",
            "FX",
            "Sine carrier ring modulator.",
            ContainerAccent::burntOrange,
            64,
            -1,
            0,
            {},
            1, { 64 }
        },
        {
            "fx_pitch",
            "PITCH",
            "FX",
            "Windowed pitch shifter, sub-octaver, and dual-tap tape speed.",
            ContainerAccent::violet,
            66,
            -1,
            0,
            {},
            3, { 65, 66, 80 }
        },
        {
            "fx_vocoder",
            "VOCODER",
            "FX",
            "Sixteen-band PolyBLEP vocoder with pitch-tracked carrier and silence gate.",
            ContainerAccent::violet,
            77,
            -1,
            0,
            {},
            1, { 77 }
        },
        {
            "fx_granular",
            "GRANULAR",
            "FX",
            "Constant-delay four-voice granular cloud and windowed tape stutter.",
            ContainerAccent::violet,
            78,
            -1,
            0,
            {},
            2, { 78, 81 }
        },
        {
            "rider",
            "RIDER",
            "LVL",
            "Manual volume fader and Wavebalance-style auto-loudness leveller (RMS, LUFS, Peak, VU).",
            ContainerAccent::olive,
            99,
            -1,
            0,
            {},
            4, { 99, 100, 101, 102 }
        },
        {
            "cleanup",
            "CLEANUP",
            "CLN",
            "Audio restoration toolkit: De-Esser, De-Harsh, De-Box, Mouth De-Click, Anti-Spike, mains De-Hum, and adaptive STFT De-Noise.",
            ContainerAccent::olive,
            70,
            -1,
            3,
            {
                { "restore", "RESTORE", 5, { 70, 69, 103, 104, 105 } },
                { "dehum", "DE-HUM", 5, { 139, 140, 141, 142, 143 } },
                { "denoise", "DE-NOISE", 3, { 144, 145, 146 } },
                {}
            },
            13, { 70, 69, 103, 104, 105, 139, 140, 141, 142, 143, 144, 145, 146 }
        },
        {
            "limiter",
            "LIMITER",
            "LIM",
            "Lookahead brickwall peak and True-Peak mastering limiter with program-dependent release.",
            ContainerAccent::rose,
            106,
            -1,
            0,
            {},
            4, { 106, 107, 108, 109 }
        },
        {
            "clipper",
            "CLIPPER",
            "CLIP",
            "Hard brickwall and C1-smooth Soft Mode waveshaper clipper with Tanh, Cubic, Arctan, and Quintic curves.",
            ContainerAccent::amber,
            110,
            -1,
            0,
            {},
            4, { 110, 111, 112, 113 }
        },
        {
            "subfund",
            "SUBFUND",
            "SUB",
            "Phase-locked subharmonic undertone cascade (/2 through /10) with live fundamental pitch tracking.",
            ContainerAccent::violet,
            27,
            -1,
            0,
            {},
            1, { 27 }
        },
        {
            "anti_resonant",
            "ANTI-RESONANT",
            "ARES",
            "Dynamic spectral resonance suppressor (Soothe-style) with focus band, sharpness, selectivity, Soft/Hard modes, and DELTA.",
            ContainerAccent::orange,
            114,
            -1,
            0,
            {},
            7, { 114, 115, 116, 117, 118, 119, 120 }
        },
        {
            "gate",
            "GATE",
            "GATE",
            "Precision noise gate, expander, and ducker with hysteresis, hold, sidechain HPF/LPF key filter, lookahead, and FLIP audition.",
            ContainerAccent::olive,
            61,
            -1,
            0,
            {},
            9, { 61, 121, 122, 123, 124, 125, 126, 127, 128 }
        },
        {
            "utility",
            "UTILITY",
            "UTIL",
            "Clean channel utility: trim, constant-power pan, balance, polarity invert, mono fold, L/R swap, M/S encode/decode, and DC blocker.",
            ContainerAccent::teal,
            129,
            -1,
            0,
            {},
            3, { 129, 130, 131 }
        },
        {
            "stereo_control",
            "STEREO",
            "IMG",
            "Multiband stereo width, LR4 bass-mono crossover, minimum correlation safety guard, and live phase correlation meter.",
            ContainerAccent::teal,
            133,
            -1,
            0,
            {},
            7, { 132, 133, 134, 135, 136, 137, 138 }
        },
        {
            "exciter",
            "EXCITER",
            "EXC",
            "Band-limited even/odd harmonic exciter with LR4 crossover and 1x/2x/4x linear-phase oversampling.",
            ContainerAccent::orange,
            148,
            -1,
            0,
            {},
            4, { 147, 148, 149, 150 }
        },
        {
            "unmask",
            "UNMASK",
            "UMK",
            "8-band external/self-sidechain dynamic spectral unmasker with focus range and DELTA audition.",
            ContainerAccent::teal,
            151,
            -1,
            0,
            {},
            7, { 151, 152, 153, 154, 155, 156, 157 }
        },
        {
            "vocal_voices",
            "VOICES",
            "VOX",
            "ADT micro-pitch vocal doubler, 4-voice Diatonic/Manual/MIDI harmony, and mono-safe stereo dimension shimmer.",
            ContainerAccent::violet,
            158,
            -1,
            0,
            {},
            8, { 158, 159, 160, 161, 162, 163, 164, 165 }
        },
        {
            "master_autoeq",
            "MASTER AUTOEQ",
            "AUTOEQ",
            "Linear-phase mastering auto-EQ matching audio to a Reference track/sidechain or Pink, Brown, White, Blue, Orange, Green, or Gray noise curves.",
            ContainerAccent::amber,
            172,
            -1,
            0,
            {},
            5, { 172, 173, 174, 175, 176 }
        }
    } };

    template <std::size_t total>
    constexpr bool containersCoverAllControls (
        const std::array<ContainerSpec, numContainers>& containers) noexcept
    {
        std::array<int, total> seen {};

        for (const auto idx : globalControlIndices)
        {
            if (idx >= seen.size())
                return false;
            ++seen[idx];
        }

        for (const auto& c : containers)
        {
            if (c.count > maxContainerControls || c.subViewCount > maxContainerSubViews)
                return false;

            for (std::size_t i = 0; i < c.count; ++i)
            {
                if (c.controls[i] >= seen.size())
                    return false;
                ++seen[c.controls[i]];
            }

            if (c.subViewCount > 0)
            {
                std::array<int, total> subSeen {};
                std::size_t subTotal = 0;

                for (std::size_t sv = 0; sv < c.subViewCount; ++sv)
                {
                    for (std::size_t i = 0; i < c.subViews[sv].count; ++i)
                    {
                        const auto idx = c.subViews[sv].controls[i];
                        if (idx >= seen.size() || subSeen[idx] != 0)
                            return false;
                        ++subSeen[idx];
                        ++subTotal;
                    }
                }

                if (subTotal != c.count)
                    return false;

                for (std::size_t i = 0; i < c.count; ++i)
                    if (subSeen[c.controls[i]] != 1)
                        return false;
            }
        }

        for (const int count : seen)
            if (count != 1)
                return false;

        return true;
    }

    constexpr int containerIndexOfControl (std::size_t controlIndex) noexcept
    {
        for (std::size_t c = 0; c < numContainers; ++c)
            for (std::size_t i = 0; i < containerSpecs[c].count; ++i)
                if (containerSpecs[c].controls[i] == controlIndex)
                    return static_cast<int> (c);

        return -1;
    }

    inline int indexOfContainerNamed (const char* idOrName) noexcept
    {
        if (idOrName == nullptr)
            return -1;

        for (std::size_t c = 0; c < numContainers; ++c)
            if (std::strcmp (containerSpecs[c].id, idOrName) == 0
                || std::strcmp (containerSpecs[c].name, idOrName) == 0)
                return static_cast<int> (c);

        return -1;
    }
}
