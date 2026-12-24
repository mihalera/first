// =============================================================================
//  The Mix Box container table: the single source of truth for the eighteen
//  core containers (7 base + 11 optional), their sub-views, stage badges, and
//  exact partition (with globalControlIndices) of all 106 rotary controls
//  in PanelText.h::controlSpecs.
// =============================================================================
#pragma once

#include <array>
#include <cstddef>
#include <cstring>

namespace j37panel
{
    inline constexpr std::size_t numContainers = 18;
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
        teal = 1,        // DELAY
        blue = 2,        // SPACE
        rose = 3,        // VINYL
        olive = 4,       // DYNAMICS
        burntOrange = 5, // RACK
        violet = 6,      // AUTOTUNE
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
        int primaryControlIndex; // -1 when none or external (AUTOTUNE / RACK)
        int p11Block;            // -1 when grouped inside TapeNode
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
                { "noise",  "NOISE",  2, { 26, 38 } },
                { "vinyl",  "VINYL",  3, { 35, 36, 37 } },
                { "faults", "FAULTS", 5, { 40, 41, 42, 43, 44 } },
                {}
            },
            10, { 26, 38, 35, 36, 37, 40, 41, 42, 43, 44 }
        },
        {
            "dynamics",
            "DYNAMICS",
            "DYN",
            "Transient shaper and three-band compressor with upward lift.",
            ContainerAccent::olive,
            51,
            4,
            2,
            {
                { "transient", "TRANSIENT", 5, { 49, 50, 51, 88, 89 } },
                { "comp",      "COMP",      1, { 86 } },
                {},
                {}
            },
            6, { 49, 50, 51, 88, 89, 86 }
        },
        {
            "rack",
            "RACK",
            "FX",
            "Creative effects stages grouped into Drive, Shape, Motion, and Pitch, plus sub-fundamental.",
            ContainerAccent::burntOrange,
            -1,
            5,
            4,
            {
                { "drive",  "DRIVE",  7, { 62, 63, 64, 65, 66, 67, 68 } },
                { "shape",  "SHAPE",  7, { 61, 69, 72, 73, 74, 75, 84 } },
                { "motion", "MOTION", 7, { 76, 77, 78, 79, 80, 81, 82 } },
                { "pitch",  "PITCH",  6, { 70, 71, 83, 87, 85, 27 } }
            },
            27, { 62, 63, 64, 65, 66, 67, 68, 61, 69, 72, 73, 74, 75, 84, 76, 77, 78, 79, 80, 81, 82, 70, 71, 83, 87, 85, 27 }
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
            0,
            {}
        },
        {
            "preamp",
            "PREAMP",
            "PRE",
            "Analog preamp gain stage and diode clipper ahead of the tape deck.",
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
            "Direct injection box: input engagement, load impedance, transformer colour, and pad.",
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
            "Dedicated thermionic valve stage: drive, bias, and tone.",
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
            "Dedicated sharp-cutoff pentode: drive, bias, and tone.",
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
            "Dedicated low-mu triode: drive, bias, and tone.",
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
            "Dedicated germanium transistor: drive, bias, and tone.",
            ContainerAccent::orange,
            90,
            -1,
            0,
            {},
            3, { 90, 91, 92 }
        },
        {
            "sat_transformer",
            "TRANSFORMER",
            "SAT",
            "Dedicated passive transformer: drive, bias, and tone.",
            ContainerAccent::orange,
            93,
            -1,
            0,
            {},
            3, { 93, 94, 95 }
        },
        {
            "sat_fold",
            "FOLD",
            "SAT",
            "Dedicated wavefolder: drive, bias, and tone.",
            ContainerAccent::orange,
            96,
            -1,
            0,
            {},
            3, { 96, 97, 98 }
        },
        {
            "sat_glass",
            "GLASS",
            "SAT",
            "Dedicated pure second-order glass: drive, bias, and tone.",
            ContainerAccent::orange,
            99,
            -1,
            0,
            {},
            3, { 99, 100, 101 }
        },
        {
            "sat_digital",
            "DIGITAL",
            "SAT",
            "Dedicated converter ceiling: drive, bias, and tone.",
            ContainerAccent::orange,
            102,
            -1,
            0,
            {},
            3, { 102, 103, 104 }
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
                { "amp",    "AMP & CAB", 5, { 19, 20, 21, 22, 53 } },
                { "neural", "NEURAL",    2, { 105, 52 } },
                {},
                {}
            },
            7, { 19, 20, 21, 22, 53, 105, 52 }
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
