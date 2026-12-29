// =============================================================================
//  Per-module stereo channel link (ST LINK).
//
//  Provides smooth dual-mono L/R wet-transfer decoupling when a module's
//  ST LINK control is reduced below 100%, while guaranteeing bit-exact
//  zero-CPU passthrough at 100% link or whenever the module is idle/bypassed.
//
//  Contracts:
//    * JUCE-free, zero heap allocations, zero locks, safe on audio threads.
//    * Bit-exact passthrough when channels < 2, stLink01 >= 0.999f, or wet
//      delta is effectively zero (never colors idle/bypassed modules).
//    * Non-finite guards and subnormal flushing on all filter states.
// =============================================================================
#pragma once

#include <algorithm>
#include <cmath>

namespace j37dsp
{

class ModuleStereoLink
{
public:
    static constexpr float tiltCornerHz = 7500.0f;
    static constexpr float tiltDepth = 0.18f;
    static constexpr float gainOffsetDepth = 0.12f;

    void prepare (double sampleRateIn) noexcept
    {
        sampleRate = std::max (8000.0, sampleRateIn);
        updateCoefficient();
        reset();
    }

    void setSampleRate (double sampleRateIn) noexcept
    {
        const double next = std::max (8000.0, sampleRateIn);
        if (std::abs (next - sampleRate) <= 1.0)
            return;
        sampleRate = next;
        updateCoefficient();
    }

    void reset() noexcept
    {
        lpL = 0.0f;
        lpR = 0.0f;
    }

    void processSample (float preL, float preR,
                        float& outL, float& outR,
                        int channels, float stLink01) noexcept
    {
        if (channels < 2 || stLink01 >= 0.999f)
            return;

        if (! std::isfinite (preL) || ! std::isfinite (preR)
            || ! std::isfinite (outL) || ! std::isfinite (outR))
        {
            if (! std::isfinite (outL)) outL = 0.0f;
            if (! std::isfinite (outR)) outR = 0.0f;
            lpL = 0.0f;
            lpR = 0.0f;
            return;
        }

        const float dL = outL - preL;
        const float dR = outR - preR;
        if (std::abs (dL) <= 1.0e-9f && std::abs (dR) <= 1.0e-9f)
            return;

        const float unlink = std::clamp (1.0f - stLink01, 0.0f, 1.0f);
        lpL += lpAlpha * (dL - lpL);
        lpR += lpAlpha * (dR - lpR);
        if (! std::isfinite (lpL) || std::abs (lpL) < 1.0e-18f)
            lpL = 0.0f;
        if (! std::isfinite (lpR) || std::abs (lpR) < 1.0e-18f)
            lpR = 0.0f;

        const float modL = (dL + (lpL - dL) * (tiltDepth * unlink))
                           * (1.0f + gainOffsetDepth * unlink);
        const float modR = (dR + (dR - lpR) * (tiltDepth * unlink))
                           * (1.0f - gainOffsetDepth * unlink);
        outL = preL + modL;
        outR = preR + modR;
    }

    void processBlock (const float* preL, const float* preR,
                       float* outL, float* outR,
                       int numSamples, int channels, float stLink01) noexcept
    {
        if (numSamples <= 0 || channels < 2 || stLink01 >= 0.999f
            || preL == nullptr || preR == nullptr || outL == nullptr || outR == nullptr)
            return;

        for (int i = 0; i < numSamples; ++i)
            processSample (preL[i], preR[i], outL[i], outR[i], 2, stLink01);
    }

private:
    void updateCoefficient() noexcept
    {
        constexpr double twoPi = 6.28318530717958647692;
        lpAlpha = static_cast<float> (
            std::clamp (1.0 - std::exp (-twoPi * static_cast<double> (tiltCornerHz) / sampleRate),
                        0.001, 0.99));
    }

    double sampleRate = 48000.0;
    float lpAlpha = 0.625f;
    float lpL = 0.0f;
    float lpR = 0.0f;
};

} // namespace j37dsp
