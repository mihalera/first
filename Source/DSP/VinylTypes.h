// =============================================================================
//  The vinyl type list: the record conditions the VINYL TYPE switch offers.
//
//  Moved out of PluginProcessor.h, prose and all, so the engine's switch caches
//  (Source/DSP/EngineSwitches.h) can clamp to this list's count without pulling
//  the processor's own header in - a header under Source/DSP/ cannot include
//  PluginProcessor.h, and a clamp written against a count restated here would be
//  a second copy of the number, which is exactly the drift the directory exists
//  to prevent. The list itself is unchanged: one count, one name array, one
//  completeness check and one StringArray conversion, on the pattern
//  Source/DSP/ModelTypeList.h states.
//
//  Vinyl is the odd family: its "type" is not a voice on one curve but a record
//  condition, and it does not bias a curve inside SaturationCore at all. The
//  VinylStage the engine already runs carries the mechanism - crackle, rumble and
//  the RIAA playback character - and the VINYL TYPE switch re-voices that stage:
//  how a record is pressed, how worn it is and how the cutting lathe was set up
//  are genuinely different sounds, which is exactly what a type selector means.
// =============================================================================
#pragma once

#include <array>

#include "ModelTypeList.h"

// -- VINYL ---------------------------------------------------------------------
inline constexpr int vinylTypeCount = 7;

inline constexpr std::array<const char*, vinylTypeCount> vinylTypeNames
{
    "Standard LP", "Single", "Shellac 78", "Worn Classic", "Dubplate", "Half-Speed Master",
    "Off"   // see the note on tapeStockNames: OFF is appended, never inserted
};

static_assert (j37model::namesAreComplete (vinylTypeNames),
               "vinylTypeCount and vinylTypeNames must describe the same number of vinyl types");

inline juce::StringArray vinylTypeNameList() { return j37model::toStringArray (vinylTypeNames); }
