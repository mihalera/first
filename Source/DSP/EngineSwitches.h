// =============================================================================
//  The machine's switches and type caches, read once per block.
//
//  This is a stage taken out of processTapeEngine() (see step F in
//  SPLITTING-BIG-FILES.md). It was three runs in the middle of that function's
//  setup: the two mode switches, the delay character cache, and the seven type
//  caches - ten `param != nullptr ? param->load() : default` reads, each clamped
//  to its own list where the value indexes a static table.
//
//  The two mode switches are mutually exclusive BY DESIGN - a machine cannot be
//  both a modern deck and a deliberately degraded one - so MODERN wins when both
//  are set, which is the safer of the two to be wrong about. The raw value of a
//  bool parameter is a float, so it is tested against 0.5 - exactly how
//  `bypassParam` and `polarityParam` are read. Using it as a bool directly would
//  compile only because of an implicit conversion and would read as "not zero",
//  which happens to work here but hides the type.
//
//  The delay character is cached as an int so the per-sample loop branches on a
//  register rather than reading an atomic. It is NOT clamped, exactly as it was
//  inline: the loop branches on 0, 1 or anything else, and anything else is the
//  modern head - so an out-of-range value has a defined meaning there and a
//  clamp here would change what a stray restored state sounds like.
//
//  The seven type switches are cached for the same reason. Each is clamped to
//  its own list before it reaches the engine: a choice parameter should never
//  exceed its list, but a restored state that predates the parameter could hand
//  back anything, and every one of these indexes a static table. Six of the
//  counts live in Source/DSP/SaturationCore.h with the voices they select; the
//  vinyl count lives in Source/DSP/VinylTypes.h for the same reason, so this
//  header includes both rather than restating a number.
//
//  The spindown brake is here for the same reason the snapshot is: it is one
//  block-boundary read of a cached raw parameter, and the engine sampled it
//  inline at the top of processTapeEngine(). With no parameter (a session
//  written before the switch existed) the held state is left exactly as the
//  editor last set it - the read is a host automation sample, not an override.
//
//  `std::atomic<float>*` is the type a JUCE AudioProcessorValueTreeState hands
//  out (`getRawParameterValue`), and it is standard C++, so this header stays
//  JUCE-free apart from the `juce::jlimit` and `juce::StringArray` its two
//  included lists name - both declared by whoever includes it, as the directory
//  convention in J37Math.h states. A harness can hand it a set of atomics and
//  check exactly what it produced (section 23 of tests/dsp/subfund_test.cpp).
// =============================================================================
#pragma once

#include <atomic>

#include "SaturationCore.h"
#include "VinylTypes.h"

namespace j37switches
{

/** The switches' raw parameter handles. A null pointer means "this session
    predates the parameter", which is why every value below has a default. */
struct Handles
{
    std::atomic<float>* modernMode = nullptr;
    std::atomic<float>* lofiMode = nullptr;
    std::atomic<float>* delayType = nullptr;
    std::atomic<float>* valveType = nullptr;
    std::atomic<float>* pentodeType = nullptr;
    std::atomic<float>* triodeType = nullptr;
    std::atomic<float>* transistorType = nullptr;
    std::atomic<float>* transformerType = nullptr;
    std::atomic<float>* digitalType = nullptr;
    std::atomic<float>* vinylType = nullptr;
};

/** One block's switches and caches: the two machine-voicing flags, the delay
    character, and the seven type indices the per-sample loop branches on. */
struct Values
{
    bool modernMode = false;
    bool lofiMode = false;
    int delayType = 0;
    int valveType = 0;
    int pentodeType = 0;
    int triodeType = 0;
    int transistorType = 0;
    int transformerType = 0;
    int digitalType = 0;
    int vinylType = 0;
};

/** Reads one block's switches and type caches. */
inline Values read (const Handles& handles) noexcept
{
    Values values;

    const auto switched = [] (std::atomic<float>* handle)
    {
        return handle != nullptr && handle->load() >= 0.5f;
    };

    const auto clampedIndex = [] (std::atomic<float>* handle, int highest)
    {
        return handle != nullptr ? juce::jlimit (0, highest, static_cast<int> (handle->load()))
                                 : 0;
    };

    // MODERN wins over LOFI when both are set - see the banner.
    const bool modernRequested = switched (handles.modernMode);
    const bool lofiRequested = switched (handles.lofiMode);
    values.modernMode = modernRequested;
    values.lofiMode = ! modernRequested && lofiRequested;

    // The delay character, unclamped - see the banner.
    values.delayType = handles.delayType != nullptr
                           ? static_cast<int> (handles.delayType->load()) : 0;

    values.valveType = clampedIndex (handles.valveType, valveTypeCount - 1);
    values.pentodeType = clampedIndex (handles.pentodeType, pentodeTypeCount - 1);
    values.triodeType = clampedIndex (handles.triodeType, triodeTypeCount - 1);
    values.transistorType = clampedIndex (handles.transistorType, transistorTypeCount - 1);
    values.transformerType = clampedIndex (handles.transformerType, transformerTypeCount - 1);
    values.digitalType = clampedIndex (handles.digitalType, digitalTypeCount - 1);
    values.vinylType = clampedIndex (handles.vinylType, vinylTypeCount - 1);

    return values;
}

/** Samples the spindown brake's cached raw parameter into the held flag, at the
    block boundary. A missing parameter leaves the flag as the editor set it. */
inline void storeSpindownHeld (std::atomic<float>* handle, std::atomic<bool>& held) noexcept
{
    if (handle != nullptr)
        held.store (handle->load (std::memory_order_relaxed) >= 0.5f,
                    std::memory_order_relaxed);
}

} // namespace j37switches
