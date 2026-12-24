// =============================================================================
//  The Mix Box container table: the single source of truth for the 33
//  core containers (6 base + 27 optional), their sub-views, stage badges, and
//  exact partition (with globalControlIndices) of all 105 rotary controls
//  in PanelText.h::controlSpecs.
// =============================================================================
#pragma once

#include <array>
#include <cstddef>
#include <cstring>

namespace j37panel
{
    inline constexpr std::size_t numContainers = 36;
    inline constexpr std::size_t maxContainerControls = 32;
    inline constexpr std::size_t maxContainerSubViews = 4;
    inline constexpr std::size_t globalControlCount = 5;

    // Controls owned permanently by the bottom Master Strip (input, mix, output,
    // stereo_width) and the ENGINE drawer (st_link).
    inline constexpr std::array<std::size_t, globalControlCount> globalControlIndices {
        0, 7, 8, 9, 39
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
            "Magnetic tape: drive, bias, brightness, tone, wow, flutter, flux, wear, mechanics, and sub-fundamental.",
            ContainerAccent::brass,
            1,
            1,
            0,
            {},
            10, { 1, 2, 3, 4, 5, 6, 30, 31, 32, 27 }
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
            7, { 23, 24, 25, 48, 57, 58, 59 }
        },
        {
            "space",
            "SPACE",
            "RVB",
            "Dattorro plate room reverb: level, size, pre-delay, damping, width, and low cut.",
            ContainerAccent::blue,
            33,
            9,
            0,
            {},
            6, { 33, 34, 54, 55, 56, 60 }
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
                { "faults", "FAULTS", 5, { 40, 41, 42, 43, 44 } },
                {}
            },
            10, { 26, 38, 35, 36, 37, 40, 41, 42, 43, 44 }
        },
        {
            "dynamics",
            "DYNAMICS",
            "DYN",
            "Transient shaper: attack, sustain, mix, and detector time constants.",
            ContainerAccent::olive,
            51,
            4,
            0,
            {},
            5, { 49, 50, 51, 83, 84 }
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
            45,
            -1,
            0,
            {},
            3, { 45, 46, 47 }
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
            85,
            -1,
            0,
            {},
            3, { 85, 86, 87 }
        },
        {
            "sat_transformer",
            "TRANSFORMER",
            "SAT",
            "Dedicated magnetic transformer core saturation: drive, bias, tone, and model selector.",
            ContainerAccent::orange,
            88,
            -1,
            0,
            {},
            3, { 88, 89, 90 }
        },
        {
            "sat_fold",
            "FOLD",
            "SAT",
            "Dedicated wavefolder: drive, bias, and tone.",
            ContainerAccent::orange,
            91,
            -1,
            0,
            {},
            3, { 91, 92, 93 }
        },
        {
            "sat_glass",
            "GLASS",
            "SAT",
            "Dedicated pure second-order glass: drive, bias, and tone.",
            ContainerAccent::orange,
            94,
            -1,
            0,
            {},
            3, { 94, 95, 96 }
        },
        {
            "sat_digital",
            "DIGITAL",
            "SAT",
            "Dedicated converter ceiling: drive, bias, and tone.",
            ContainerAccent::orange,
            97,
            -1,
            0,
            {},
            3, { 97, 98, 99 }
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
                { "neural", "NEURAL", 2, { 52, 53 } },
                {},
                {}
            },
            6, { 19, 20, 21, 22, 52, 53 }
        },
        {
            "fx_chorus",
            "CHORUS",
            "MOD",
            "Stereo dual-tap quadrature chorus with cubic delay interpolation.",
            ContainerAccent::teal,
            72,
            -1,
            0,
            {},
            1, { 72 }
        },
        {
            "fx_flanger",
            "FLANGER",
            "MOD",
            "Short-delay jet flanger with feedback.",
            ContainerAccent::teal,
            73,
            -1,
            0,
            {},
            1, { 73 }
        },
        {
            "fx_phaser",
            "PHASER",
            "MOD",
            "Six-stage swept allpass phaser.",
            ContainerAccent::teal,
            74,
            -1,
            0,
            {},
            1, { 74 }
        },
        {
            "fx_tremolo",
            "TREMOLO",
            "MOD",
            "Classic amplitude modulation tremolo.",
            ContainerAccent::teal,
            75,
            -1,
            0,
            {},
            1, { 75 }
        },
        {
            "fx_vibrato",
            "VIBRATO",
            "MOD",
            "Pure pitch-modulated vibrato without dry/wet comb filtering.",
            ContainerAccent::teal,
            76,
            -1,
            0,
            {},
            1, { 76 }
        },
        {
            "fx_rotary",
            "ROTARY",
            "MOD",
            "Rotating horn speaker with Doppler and directional brightness.",
            ContainerAccent::teal,
            77,
            -1,
            0,
            {},
            1, { 77 }
        },
        {
            "fx_wah",
            "WAH",
            "FLT",
            "Envelope-following resonant band-pass wah filter.",
            ContainerAccent::blue,
            61,
            -1,
            0,
            {},
            1, { 61 }
        },
        {
            "fx_comb",
            "COMB",
            "FLT",
            "Normalized resonant comb filter with soft-clipped feedback.",
            ContainerAccent::blue,
            68,
            -1,
            0,
            {},
            1, { 68 }
        },
        {
            "fx_formant",
            "FORMANT",
            "FLT",
            "Three-band vowel formant morph filter.",
            ContainerAccent::blue,
            69,
            -1,
            0,
            {},
            1, { 69 }
        },
        {
            "fx_spectral",
            "SPECTRAL",
            "FLT",
            "Seven-band soft-knee spectral gate with smooth blur release.",
            ContainerAccent::blue,
            80,
            -1,
            0,
            {},
            1, { 80 }
        },
        {
            "fx_crusher",
            "CRUSHER",
            "LOFI",
            "Envelope-normalized bitcrusher and rate-independent sample-and-hold.",
            ContainerAccent::rose,
            63,
            -1,
            0,
            {},
            2, { 63, 64 }
        },
        {
            "fx_ring_mod",
            "RING MOD",
            "FX",
            "Sine carrier ring modulator.",
            ContainerAccent::burntOrange,
            65,
            -1,
            0,
            {},
            1, { 65 }
        },
        {
            "fx_pitch",
            "PITCH",
            "FX",
            "Windowed pitch shifter, sub-octaver, and dual-tap tape speed.",
            ContainerAccent::violet,
            67,
            -1,
            0,
            {},
            3, { 66, 67, 81 }
        },
        {
            "fx_vocoder",
            "VOCODER",
            "FX",
            "Sixteen-band PolyBLEP vocoder with pitch-tracked carrier and silence gate.",
            ContainerAccent::violet,
            78,
            -1,
            0,
            {},
            1, { 78 }
        },
        {
            "fx_granular",
            "GRANULAR",
            "FX",
            "Constant-delay four-voice granular cloud and windowed tape stutter.",
            ContainerAccent::violet,
            79,
            -1,
            0,
            {},
            2, { 79, 82 }
        },
        {
            "rider",
            "RIDER",
            "LVL",
            "Manual volume fader and Wavebalance-style auto-loudness leveller (RMS, LUFS, Peak, VU).",
            ContainerAccent::olive,
            100,
            -1,
            0,
            {},
            4, { 100, 101, 102, 103 }
        },
        {
            "cleanup",
            "CLEANUP",
            "CLN",
            "Audio restoration toolkit: Gate, De-Esser, De-Harsh, De-Box, Mouth De-Click, and Anti-Spike.",
            ContainerAccent::olive,
            62,
            -1,
            0,
            {},
            6, { 62, 71, 70, 104, 105, 106 }
        },
        {
            "limiter",
            "LIMITER",
            "LIM",
            "Lookahead brickwall peak and True-Peak mastering limiter with program-dependent release.",
            ContainerAccent::rose,
            107,
            -1,
            0,
            {},
            4, { 107, 108, 109, 110 }
        },
        {
            "clipper",
            "CLIPPER",
            "CLIP",
            "Hard brickwall and C1-smooth Soft Mode waveshaper clipper with Tanh, Cubic, Arctan, and Quintic curves.",
            ContainerAccent::amber,
            111,
            -1,
            0,
            {},
            4, { 111, 112, 113, 114 }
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
