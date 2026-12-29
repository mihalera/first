// =============================================================================
//  Per-module bidirectional RMS loudness matcher (AUTO GAIN).
//
//  Measures pre-module and post-module stereo RMS power with a slow one-pole
//  detector (200 ms) so phase shifts and STFT/lookahead group delay are absorbed
//  smoothly without chasing transients. Computes a bounded makeup/attenuation
//  gain (±18 dB) and ramps it over 80 ms to avoid clicks on engage, level swings,
//  or disengage.
//
//  Contracts:
//    * JUCE-free, zero heap allocations, zero locks, safe on audio threads.
//    * Bit-exact zero-CPU passthrough once OFF and faded back to exact 1.0f.
//    * Silence (< -60 dBFS RMS) and non-finite powers hold the current target.
//    * Disabling ramps smoothly back to exact unity before resetting state.
// =============================================================================
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace j37dsp
{

class ModuleAutoGain
{
public:
    static constexpr float maxCorrectionDb = 18.0f;
    static constexpr float maxGainLin = 7.9432823f;      // 10^(+18/20)
    static constexpr float minGainLin = 0.12589254f;     // 10^(-18/20)
    static constexpr float minSignalPower = 1.0e-6f;     // -60 dBFS RMS power floor
    static constexpr float rmsWindowSeconds = 0.200f;
    static constexpr float gainSmoothSeconds = 0.080f;

    void prepare (double sampleRateIn) noexcept
    {
        sampleRate = std::max (8000.0, sampleRateIn);
        updateCoefficients();
        reset();
    }

    void setSampleRate (double sampleRateIn) noexcept
    {
        const double next = std::max (8000.0, sampleRateIn);
        if (std::abs (next - sampleRate) <= 1.0)
            return;
        sampleRate = next;
        updateCoefficients();
    }

    void reset() noexcept
    {
        inPower = 0.0f;
        outPower = 0.0f;
        targetGainLin = 1.0;
        currentGainLin = 1.0;
        inPowerCh.fill (0.0f);
        outPowerCh.fill (0.0f);
        targetGainCh.fill (1.0);
        currentGainCh.fill (1.0);
        updateCounter = 0;
    }

    bool isActive() const noexcept
    {
        return std::abs (currentGainLin - 1.0) > 1.0e-5
               || std::abs (currentGainCh[0] - 1.0) > 1.0e-5
               || std::abs (currentGainCh[1] - 1.0) > 1.0e-5;
    }

    float getGain() const noexcept { return static_cast<float> (currentGainLin); }

    float getGainDb() const noexcept
    {
        return static_cast<float> (20.0 * std::log10 (std::max (1.0e-6, currentGainLin)));
    }

    void processSample (float preL, float preR,
                        float& outL, float& outR,
                        int channels, bool enabled,
                        float stLink01 = 1.0f) noexcept
    {
        if (! enabled && ! isActive())
        {
            reset();
            return;
        }

        const bool trackUnlinked = (channels >= 2 && stLink01 < 0.999f);
        const float link = std::clamp (stLink01, 0.0f, 1.0f);

        if (enabled)
        {
            const float prePow = (channels >= 2)
                ? 0.5f * (preL * preL + preR * preR)
                : (preL * preL);
            const float postPow = (channels >= 2)
                ? 0.5f * (outL * outL + outR * outR)
                : (outL * outL);

            const bool finiteL = std::isfinite (preL) && std::isfinite (outL);
            const bool finiteR = (channels < 2) || (std::isfinite (preR) && std::isfinite (outR));

            if (std::isfinite (prePow) && std::isfinite (postPow))
            {
                inPower += rmsAlpha * (prePow - inPower);
                outPower += rmsAlpha * (postPow - outPower);

                if (inPower < 1.0e-20f)
                    inPower = 0.0f;
                if (outPower < 1.0e-20f)
                    outPower = 0.0f;

                if (trackUnlinked && finiteL && finiteR)
                {
                    const float pIn[2] { preL * preL, preR * preR };
                    const float pOut[2] { outL * outL, outR * outR };
                    for (std::size_t ch = 0; ch < 2; ++ch)
                    {
                        inPowerCh[ch] += rmsAlpha * (pIn[ch] - inPowerCh[ch]);
                        outPowerCh[ch] += rmsAlpha * (pOut[ch] - outPowerCh[ch]);
                        if (inPowerCh[ch] < 1.0e-20f)
                            inPowerCh[ch] = 0.0f;
                        if (outPowerCh[ch] < 1.0e-20f)
                            outPowerCh[ch] = 0.0f;
                    }
                }

                if ((++updateCounter & 15u) == 0u)
                {
                    if (inPower >= minSignalPower && outPower >= minSignalPower)
                    {
                        const float ratio = std::sqrt (inPower / outPower);
                        if (std::isfinite (ratio))
                            targetGainLin = static_cast<double> (std::clamp (ratio, minGainLin, maxGainLin));
                    }
                    if (trackUnlinked)
                    {
                        for (std::size_t ch = 0; ch < 2; ++ch)
                        {
                            if (inPowerCh[ch] >= minSignalPower && outPowerCh[ch] >= minSignalPower)
                            {
                                const float ratio = std::sqrt (inPowerCh[ch] / outPowerCh[ch]);
                                if (std::isfinite (ratio))
                                    targetGainCh[ch] = static_cast<double> (std::clamp (ratio, minGainLin, maxGainLin));
                            }
                        }
                    }
                }
            }
        }
        else
        {
            targetGainLin = 1.0;
            targetGainCh[0] = 1.0;
            targetGainCh[1] = 1.0;
        }

        currentGainLin += gainAlpha * (targetGainLin - currentGainLin);
        if (! std::isfinite (currentGainLin))
        {
            currentGainLin = 1.0;
            targetGainLin = 1.0;
        }

        const bool unlinkedActive = trackUnlinked
                                    || std::abs (currentGainCh[0] - 1.0) > 1.0e-5
                                    || std::abs (currentGainCh[1] - 1.0) > 1.0e-5;
        if (unlinkedActive)
        {
            const double tgt0 = (enabled && trackUnlinked) ? targetGainCh[0] : 1.0;
            const double tgt1 = (enabled && trackUnlinked) ? targetGainCh[1] : 1.0;
            currentGainCh[0] += gainAlpha * (tgt0 - currentGainCh[0]);
            currentGainCh[1] += gainAlpha * (tgt1 - currentGainCh[1]);
            for (std::size_t ch = 0; ch < 2; ++ch)
                if (! std::isfinite (currentGainCh[ch]))
                    currentGainCh[ch] = 1.0;
        }

        if (! enabled && ! isActive())
        {
            reset();
            return;
        }

        if (channels >= 2 && unlinkedActive)
        {
            const double gL = currentGainCh[0] + static_cast<double> (link) * (currentGainLin - currentGainCh[0]);
            const double gR = currentGainCh[1] + static_cast<double> (link) * (currentGainLin - currentGainCh[1]);
            outL *= static_cast<float> (gL);
            outR *= static_cast<float> (gR);
        }
        else
        {
            const float g = static_cast<float> (currentGainLin);
            outL *= g;
            if (channels >= 2)
                outR *= g;
        }
    }

    void processBlock (const float* preL, const float* preR,
                       float* outL, float* outR,
                       int numSamples, int channels, bool enabled,
                       float stLink01 = 1.0f) noexcept
    {
        if (numSamples <= 0 || preL == nullptr || outL == nullptr || channels <= 0)
            return;

        if (! enabled && ! isActive())
        {
            reset();
            return;
        }

        const bool stereo = (channels >= 2 && preR != nullptr && outR != nullptr);
        if (stereo)
        {
            for (int i = 0; i < numSamples; ++i)
                processSample (preL[i], preR[i], outL[i], outR[i], 2, enabled, stLink01);
        }
        else
        {
            float dummyR = 0.0f;
            for (int i = 0; i < numSamples; ++i)
                processSample (preL[i], 0.0f, outL[i], dummyR, 1, enabled, 1.0f);
        }
    }

private:
    void updateCoefficients() noexcept
    {
        rmsAlpha = static_cast<float> (1.0 - std::exp (-1.0 / (rmsWindowSeconds * sampleRate)));
        gainAlpha = 1.0 - std::exp (-1.0 / (gainSmoothSeconds * sampleRate));
    }

    double sampleRate = 48000.0;
    float rmsAlpha = 1.0f - std::exp (-1.0f / (rmsWindowSeconds * 48000.0f));
    double gainAlpha = 1.0 - std::exp (-1.0 / (gainSmoothSeconds * 48000.0));
    float inPower = 0.0f;
    float outPower = 0.0f;
    double targetGainLin = 1.0;
    double currentGainLin = 1.0;
    std::array<float, 2> inPowerCh { 0.0f, 0.0f };
    std::array<float, 2> outPowerCh { 0.0f, 0.0f };
    std::array<double, 2> targetGainCh { 1.0, 1.0 };
    std::array<double, 2> currentGainCh { 1.0, 1.0 };
    std::uint32_t updateCounter = 0;
};

} // namespace j37dsp
