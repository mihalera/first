// =============================================================================
//  The Mix Box container table: the single source of truth for the ten core
//  containers, their sub-views, true DSP stage badges, P11 atomic-block links,
//  and exact partition of all 102 rotary controls in PanelText.h::controlSpecs.
//
//  Compile-time proof (`containersCoverAllControls<controlCount>`) guarantees
//  every control index `0..101` belongs to exactly one container with zero gaps
//  and zero duplicates.
// =============================================================================
#pragma once

#include <array>
#include <cstddef>
#include <cstring>

namespace j37panel
{
    inline constexpr std::size_t numContainers = 10;
    inline constexpr std::size_t maxContainerControls = 32;
    inline constexpr std::size_t maxContainerSubViews = 4;

    enum class ContainerAccent : int
    {
        amber = 0,       // INPUT
        brass = 1,       // TAPE
        orange = 2,      // SATURATION
        teal = 3,        // DELAY
        blue = 4,        // SPACE
        rose = 5,        // VINYL
        olive = 6,       // DYNAMICS
        burntOrange = 7, // RACK
        violet = 8,      // AUTOTUNE
        neutral = 9      // OUTPUT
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
        int p11Block;            // -1 when grouped inside TapeNode (until P12)
        std::size_t subViewCount;
        SubViewSpec subViews[maxContainerSubViews];
        std::size_t count;
        std::size_t controls[maxContainerControls];
    };

    inline constexpr std::array<ContainerSpec, numContainers> containerSpecs { {
        {
            "input",
            "INPUT",
            "1-5",
            "Input trim, input glue, preamp, distortion, DI loading, and input 3-band EQ.",
            ContainerAccent::amber,
            0,
            0,
            2,
            {
                { "gain",  "GAIN",  6, { 0, 28, 29, 51, 52, 53 } },
                { "in_eq", "IN EQ", 6, { 45, 46, 47, 54, 55, 56 } },
                {},
                {}
            },
            12,
            { 0, 28, 29, 51, 52, 53, 45, 46, 47, 54, 55, 56 }
        },
        {
            "tape",
            "TAPE",
            "6-21",
            "Tape stock, transport speed, metallic 3D deck, wow, flutter, flux, wear, mechanics, and tone.",
            ContainerAccent::brass,
            4,
            1,
            0,
            {},
            7,
            { 3, 4, 5, 6, 30, 31, 32 }
        },
        {
            "saturation",
            "SATURATION",
            "7-9, 23, 36",
            "Drive, bias, nine saturation principles, sub-fundamental, amp voicing, neural models, and IR cabinet.",
            ContainerAccent::orange,
            1,
            -1,
            3,
            {
                { "core",   "CORE",   12, { 1, 2, 10, 11, 12, 13, 14, 15, 16, 17, 18, 27 } },
                { "amp",    "AMP",     4, { 19, 20, 21, 22 } },
                { "models", "MODELS",  2, { 64, 65 } },
                {}
            },
            18,
            { 1, 2, 10, 11, 12, 13, 14, 15, 16, 17, 18, 27, 19, 20, 21, 22, 64, 65 }
        },
        {
            "delay",
            "DELAY",
            "14-15",
            "Playback head delay, stereo offset, ping-pong routing, and feedback voicing.",
            ContainerAccent::teal,
            24,
            -1,
            0,
            {},
            7,
            { 23, 24, 25, 60, 69, 70, 71 }
        },
        {
            "space",
            "SPACE",
            "37",
            "Dattorro plate room reverb: level, size, pre-delay, damping, width, and low cut.",
            ContainerAccent::blue,
            33,
            9,
            0,
            {},
            6,
            { 33, 34, 66, 67, 68, 72 }
        },
        {
            "vinyl",
            "VINYL",
            "38",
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
            10,
            { 26, 38, 35, 36, 37, 40, 41, 42, 43, 44 }
        },
        {
            "dynamics",
            "DYNAMICS",
            "24, 26",
            "Transient shaper and three-band compressor with upward lift.",
            ContainerAccent::olive,
            63,
            4,
            2,
            {
                { "transient", "TRANSIENT", 5, { 61, 62, 63, 100, 101 } },
                { "comp",      "COMP",      1, { 98 } },
                {},
                {}
            },
            6,
            { 61, 62, 63, 100, 101, 98 }
        },
        {
            "rack",
            "RACK",
            "24.5",
            "Twenty-six creative effects stages grouped into Drive, Shape, Motion, and Pitch.",
            ContainerAccent::burntOrange,
            -1,
            5,
            4,
            {
                { "drive",  "DRIVE",  7, { 74, 75, 76, 77, 78, 79, 80 } },
                { "shape",  "SHAPE",  7, { 73, 81, 84, 85, 86, 87, 96 } },
                { "motion", "MOTION", 7, { 88, 89, 90, 91, 92, 93, 94 } },
                { "pitch",  "PITCH",  5, { 82, 83, 95, 97, 99 } }
            },
            26,
            {
                74, 75, 76, 77, 78, 79, 80,
                73, 81, 84, 85, 86, 87, 96,
                88, 89, 90, 91, 92, 93, 94,
                82, 83, 95, 97, 99
            }
        },
        {
            "autotune",
            "AUTOTUNE",
            "25",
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
            "output",
            "OUTPUT",
            "22, 27-35",
            "Master mix, output trim, stereo width, stereo link, output 3-band EQ, and protection.",
            ContainerAccent::neutral,
            8,
            7,
            2,
            {
                { "master", "MASTER", 4, { 7, 8, 9, 39 } },
                { "out_eq", "OUT EQ", 6, { 48, 49, 50, 57, 58, 59 } },
                {},
                {}
            },
            10,
            { 7, 8, 9, 39, 48, 49, 50, 57, 58, 59 }
        }
    } };

    template <std::size_t total>
    constexpr bool containersCoverAllControls (
        const std::array<ContainerSpec, numContainers>& containers) noexcept
    {
        std::array<int, total> seen {};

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
