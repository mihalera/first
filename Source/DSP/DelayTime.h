// =============================================================================
//  The delay head's time, free-running or tempo-locked to musical note values.
//
//  Pure header with zero JUCE dependency (only <algorithm>, <cmath>, <cstddef>).
//  When DELAY SYNC is off, the DELAY knob operates smoothly in milliseconds
//  (0..1000 ms). When DELAY SYNC is on, the same DELAY knob maps cleanly onto
//  14 fixed musical note divisions (1/32 through 1/1) locked to the host BPM.
// =============================================================================
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace j37delay
{
inline constexpr int numSyncDivisions = 14;
inline constexpr float maxFreeDelayMs = 1000.0f;

// Ordered shortest -> longest so turning the DELAY knob clockwise increases
// delay time naturally in both free (ms) and tempo-synced (note) modes.
inline constexpr const char* syncDivisionLabels[numSyncDivisions] {
    "1/32",  "1/16T", "1/16",  "1/16D",
    "1/8T",  "1/8",   "1/8D",
    "1/4T",  "1/4",   "1/4D",
    "1/2T",  "1/2",   "1/2D",
    "1/1"
};

// Whole-note ratios (1/4 = 0.25, triplet = * 2/3, dotted = * 1.5).
inline constexpr float syncDivisionRatios[numSyncDivisions] {
    0.03125f,
    0.0625f * 2.0f / 3.0f,
    0.0625f,
    0.0625f * 1.5f,
    0.125f * 2.0f / 3.0f,
    0.125f,
    0.125f * 1.5f,
    0.25f * 2.0f / 3.0f,
    0.25f,
    0.25f * 1.5f,
    0.5f * 2.0f / 3.0f,
    0.5f,
    0.5f * 1.5f,
    1.0f
};

/** Maps the DELAY knob's 0..1000 ms value onto one of the 14 note divisions. */
inline int syncDivisionIndexFromDelayMs (float delayMs) noexcept
{
    const float norm = std::clamp (delayMs / maxFreeDelayMs, 0.0f, 1.0f);
    return std::clamp (static_cast<int> (std::lround (norm * static_cast<float> (numSyncDivisions - 1))),
                       0, numSyncDivisions - 1);
}

/** Inverse mapping: returns the canonical 0..1000 ms knob position for division index. */
inline float syncDivisionSnappedDelayMs (int divisionIndex) noexcept
{
    const int idx = std::clamp (divisionIndex, 0, numSyncDivisions - 1);
    return (static_cast<float> (idx) / static_cast<float> (numSyncDivisions - 1)) * maxFreeDelayMs;
}

/** Musical note label for a division index ("1/32" .. "1/1"). */
inline const char* syncDivisionLabel (int divisionIndex) noexcept
{
    return syncDivisionLabels[std::clamp (divisionIndex, 0, numSyncDivisions - 1)];
}

/** Delay time in milliseconds for a specific musical note division at hostTempoBpm. */
inline float syncDivisionMs (int divisionIndex, double hostTempoBpm) noexcept
{
    const int idx = std::clamp (divisionIndex, 0, numSyncDivisions - 1);
    const double wholeNoteMs = 4.0 * 60000.0 / std::max (1.0, hostTempoBpm);
    return static_cast<float> (wholeNoteMs * static_cast<double> (syncDivisionRatios[idx]));
}

/** The delay head's time in milliseconds: freeMs when sync is off, or the
    tempo-synced musical note division mapped from freeMs when sync is on. */
inline float effectiveDelayMs (float freeMs, bool syncOn, double hostTempoBpm) noexcept
{
    if (! syncOn)
        return freeMs;
    return syncDivisionMs (syncDivisionIndexFromDelayMs (freeMs), hostTempoBpm);
}

/** Overload accepting the legacy 8-entry note index used by VocalSpace
    (0=1/1, 1=1/2, 2=1/4, 3=1/8, 4=1/16, 5=1/4T, 6=1/8T, 7=1/4D). */
inline float effectiveDelayMs (float freeMs, bool syncOn, int divisionIndex,
                               double hostTempoBpm) noexcept
{
    if (! syncOn)
        return freeMs;
    static constexpr float legacyRatios[8] {
        1.0f, 0.5f, 0.25f, 0.125f, 0.0625f, 0.25f * 2.0f / 3.0f, 0.125f * 2.0f / 3.0f, 0.25f * 1.5f
    };
    const int idx = std::clamp (divisionIndex, 0, 7);
    const double safeBpm = std::max (1.0, hostTempoBpm);
    const double wholeNoteMs = 4.0 * 60000.0 / safeBpm;
    return static_cast<float> (wholeNoteMs * static_cast<double> (legacyRatios[idx]));
}

} // namespace j37delay
