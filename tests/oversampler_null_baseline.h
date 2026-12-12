// =============================================================================
//  The null test's recorded envelope - what "no change of sound" looks like
//
//  tests/oversampler_null.cpp prints per-band level and residual figures, and
//  until this file existed it gated only the SETUP: a backend that did not
//  apply, a chain that went silent, a subtraction that does not null. The
//  numbers themselves lived in docs/oversampler-null-test.md, which no build
//  reads - so a re-pin of HIIR, a JUCE update that changes what `isMaxQuality`
//  designs, or an edit to the seam's coefficients could move the sound of both
//  chains and leave every job green.
//
//  This is the envelope of the run that recorded them: per rate, the cleanest
//  and the worst OVERALL null across all three programmes, all three factors
//  and every window, and the largest broadband level difference. Two numbers
//  per direction rather than one row per case, because the figures are a range
//  by nature (a band differs in phase here and in level there) and a hundred
//  pinned rows would fail on a reordering rather than on a change of sound.
//
//  HOW TO RE-RECORD
//
//  Run the harness, then take the three numbers from each rate's
//  "baseline ..." line - or from the table in docs/oversampler-null-test.md,
//  which the run reproduces. Change a number only together with a reason in
//  that document: the tolerance is 2 dB of null and 0.25 dB of level, so a
//  baseline edit IS the acceptance of a change of sound.
// =============================================================================
#pragma once

#include <array>

struct RateBaseline
{
    const char* rate;
    double bestNullDb;      // the cleanest overall null this rate produced
    double worstNullDb;     // the worst one
    double maxAbsLevelDb;   // the largest broadband level difference
};

//  Windows, clang, Release, HIIR's SSE classes - the same build the figures in
//  docs/oversampler-null-test.md come from.
constexpr std::array<RateBaseline, 5> rateBaselines {{
    { "44.1 kHz", -23.8, -12.9, 0.05 },
    { "48 kHz",   -23.0, -13.0, 0.05 },
    { "88.2 kHz", -20.8, -12.9, 0.05 },
    { "96 kHz",   -21.2, -12.6, 0.05 },
    { "192 kHz",  -23.8, -14.9, 0.03 },
}};

/** A null that moves by more than this is a change of sound, not rounding: the
    analysis's own floor is -40 dB and the figures repeat to a tenth of a dB on
    the same build. */
constexpr double nullToleranceDb = 2.0;

/** The broadband level agrees to 0.05 dB between the two chains today, so a
    quarter of a dB is far outside what the filters can do and far inside what a
    listener would call the same. */
constexpr double levelToleranceDb = 0.25;
