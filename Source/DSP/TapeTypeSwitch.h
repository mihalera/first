// =============================================================================
//  The tape-type change detector: one block of the machine's switch ramp.
//
//  This is the last stage taken out of processTapeEngine() (see step F in
//  SPLITTING-BIG-FILES.md). It is not a signal transform, which is why it is a
//  small function of a small state rather than a struct like the stages before it:
//  what it does is decide, once per block, whether the FORMULA changed, and if it
//  did, let the shaper's memory unwind into the new curve instead of jumping.
//
//  Detected once per switch so the shaper's memory can be released at exactly that
//  moment, and so the head-damping pole can be moved on the slow ramp instead of
//  the 20 ms control ramp. Ramping the coefficients alone cannot make this
//  continuous: the hysteresis term feeds the previous output back through a
//  non-linear function, so stale memory inside a new curve is a step no amount of
//  coefficient smoothing can remove.
//
//  The memory is faded rather than zeroed. Writing zeros would itself be a step -
//  the curve would be evaluated against silence for one frame. Halving the three
//  history slots lets the state unwind into the new curve over a few samples
//  instead of jumping, which is inaudible at any level.
//
//  The switch ramp is only consulted while its countdown is running. Outside that
//  window the ordinary control ramp owns the pole, so moving a knob keeps its 20 ms
//  response and only a formula change pays for the slower one.
//
//  The conventions of the directory are stated in J37Math.h: it does not pull JUCE
//  in, and it names `juce::roundToInt`, which its includer has declared.
// =============================================================================
#pragma once

#include <array>

namespace j37tapetype
{

/** The detector's memory, as the engine holds it: the formula the shaper's history
    belongs to, the switch ramp's countdown in samples, whether that ramp owns the
    head-damping pole this block, and the two channels' history slots.

    Every member is a reference, which is what lets a call site hand the processor's
    own members over as one argument - `{ activeTapeType, countdown, switching, hystL,
    hystR }` - instead of passing four out-parameters. It also means the struct can be
    handed to `update` as a const reference and still write through: what `update`
    changes is the objects the members REFER to, never the bundle. */
struct State
{
    int& activeType;
    int& countdown;
    bool& switching;
    std::array<float, 3>& hysteresisLeft;
    std::array<float, 3>& hysteresisRight;
};

/** One block's worth of the detector's inputs. */
struct Input
{
    int tapeType = 0;
    float engineSampleRate = 48000.0f;
    int numSamples = 0;
};

/** Runs one block of the detector and the ramp it starts.

    A formula change halves both channels' history, which is the fade described
    above, and holds the slow ramp open long enough to cover the whole travel. The
    countdown is in samples, so it scales with the rate like every other time
    constant in the engine. */
inline void update (const State& state, const Input& input) noexcept
{
    if (state.activeType != input.tapeType)
    {
        state.activeType = input.tapeType;

        for (auto& memory : state.hysteresisLeft)
            memory *= 0.5f;

        for (auto& memory : state.hysteresisRight)
            memory *= 0.5f;

        state.countdown = juce::roundToInt (input.engineSampleRate * 0.15f);
    }

    state.switching = state.countdown > 0;

    if (state.switching)
        state.countdown -= input.numSamples;
}

} // namespace j37tapetype
