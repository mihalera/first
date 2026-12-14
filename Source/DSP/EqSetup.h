// =============================================================================
//  The two equalisers' per-block setup.
//
//  This is a stage taken out of processTapeEngine() (see step F in
//  SPLITTING-BIG-FILES.md). It was a lambda capturing the engine's block and
//  taking the parameters as raw JUCE atomics, which made it impossible to call
//  from a harness; as a function of the four numbers and two switch states a block
//  already holds, a harness can prepare an EQ and read the coefficient it returns.
//
//  The conventions of the directory apply, and they are stated in J37Math.h: one
//  concern per header, the header includes what it needs, and it does not pull JUCE
//  in. It names `juce::jlimit`, which its includer has already declared.
// =============================================================================
#pragma once

#include <atomic>

#include "ThreeBandEq.h"

namespace j37eq
{

/** One EQ's controls for this block, as values rather than as parameters. */
struct Params
{
    float hpFrequencyHz = 20.0f;
    float lpFrequencyHz = 20000.0f;
    int orderIndex = 0;

    float q = 0.7f;

    /** The switch state, and whether the caller had a switch at all. A missing
        parameter leaves the stage's own active flags alone, which is what the
        original `params.hpEnabled != nullptr &&` test did. */
    bool hpEnabled = true;
    bool hpEnabledKnown = true;
    bool lpEnabled = true;
    bool lpEnabledKnown = true;
};

/** Prepares one three-band EQ for the block and returns its mid-band coefficient.

    The split coefficients are rebuilt once per block, because the engine rate can
    change with oversampling without prepareToPlay running again. 0 dB converts to
    exactly 1.0 in the band gains beside this, which is what keeps a neutral EQ
    bit-for-bit transparent. */
inline float applyEqSetup (ThreeBandEq& eq, float rate, const Params& params) noexcept
{
    eq.prepare (rate);

    static constexpr float slopes[6] { 6.0f, 12.0f, 18.0f, 24.0f, 36.0f, 48.0f };
    const auto orderIndex = juce::jlimit (0, 5, params.orderIndex);

    eq.prepareFilters (rate, params.hpFrequencyHz, params.lpFrequencyHz,
                       slopes[orderIndex], params.q);

    if (params.hpEnabledKnown && ! params.hpEnabled)
        eq.hpActive = false;

    if (params.lpEnabledKnown && ! params.lpEnabled)
        eq.lpActive = false;

    return eq.midBandCoefficient (rate);
}

/** One EQ's controls, read from this build's six parameter handles.

    This was the lambda inside processTapeEngine() that turned the handles into the
    Params above; it took raw JUCE atomics, which is why it could only be called from
    inside the engine. A null handle means a session that predates the control, and
    the boolean pairs carry whether the switch existed at all - a missing switch
    leaves the stage's own flags alone rather than switching them off. */
inline Params paramsFrom (std::atomic<float>* hp, std::atomic<float>* lp,
                          std::atomic<float>* order, std::atomic<float>* q,
                          std::atomic<float>* hpOn, std::atomic<float>* lpOn) noexcept
{
    return Params {
        hp != nullptr ? hp->load() : 20.0f,
        lp != nullptr ? lp->load() : 20000.0f,
        order != nullptr ? static_cast<int> (order->load()) : 0,
        q != nullptr ? q->load() : 0.7f,
        hpOn != nullptr && hpOn->load() >= 0.5f,
        hpOn != nullptr,
        lpOn != nullptr && lpOn->load() >= 0.5f,
        lpOn != nullptr };
}

} // namespace j37eq
