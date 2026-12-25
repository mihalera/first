// =============================================================================
//  Zero-allocation planar ChainNode callback adapter (Stage 1B).
//
//  Wraps existing processor execution stages behind the uniform ChainNode
//  contract using raw function pointers + opaque context (zero std::function,
//  zero heap allocation, zero locks on the audio thread).
// =============================================================================
#pragma once

#include "ChainNode.h"

namespace mibox
{
    class CallbackChainNode final : public ChainNode
    {
    public:
        using ProcessFn = void (*) (void*, ProcessContext&) noexcept;
        using ResetFn = void (*) (void*) noexcept;

        CallbackChainNode() = default;

        void bind (void* userDataIn, ProcessFn processFnIn,
                   ResetFn resetFnIn = nullptr, int fixedLatencySamples = 0) noexcept
        {
            userData = userDataIn;
            processFn = processFnIn;
            resetFn = resetFnIn;
            latency = fixedLatencySamples > 0 ? fixedLatencySamples : 0;
        }

        void prepare (double, int, int) override {}

        void reset() noexcept override
        {
            if (resetFn != nullptr)
                resetFn (userData);
        }

        void process (ProcessContext& ctx) noexcept override
        {
            if (processFn != nullptr)
                processFn (userData, ctx);
        }

        int latencySamples() const noexcept override { return latency; }

    private:
        void* userData = nullptr;
        ProcessFn processFn = nullptr;
        ResetFn resetFn = nullptr;
        int latency = 0;
    };
}
