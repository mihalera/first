// =============================================================================
//  BREATH CONTROL (Stage 3 research prototype) — energy & zero-crossing-rate
//  breath detector protecting voiced vowels and short unvoiced consonants.
//
//  Real-time safe: zero allocations, zero locks, zero per-sample exp/pow/log10.
// =============================================================================
#pragma once

#include "J37Math.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace j37dsp
{

class BreathControl
{
public:
    struct Settings
    {
        float sensitivity01 = 0.5f;
        float maxAttenuationDb = 12.0f;
        float minBreathMs = 60.0f;
        bool deltaAudition = false;
        bool enabled = true;
    };

    struct BlockCoeffs
    {
        float gLow = 0.02f;       // 400 Hz
        float gBreathLo = 0.08f;  // 1200 Hz
        float gBreathHi = 0.36f;  // 5500 Hz
        float gConsonant = 0.42f; // 6000 Hz
        float envAlpha = 0.002f;
        float attAlpha = 0.0014f;
        float relAlpha = 0.00026f;
        int minBreathSamples = 2880;
    };

    void prepare (double sr) noexcept
    {
        sampleRate = std::max (8000.0, sr);
        reset();
    }

    void reset() noexcept
    {
        lpLow = 0.0f;
        lpBreathLo = 0.0f;
        lpBreathHi = 0.0f;
        lpCons = 0.0f;
        eLow = 0.0f;
        eBreath = 0.0f;
        eCons = 0.0f;
        zcrEnv = 0.0f;
        prevSample = 0.0f;
        breathRunSamples = 0;
        appliedGain = 1.0f;
    }

    static BlockCoeffs computeBlockCoeffs (double sr, const Settings& s) noexcept
    {
        constexpr double pi = 3.14159265358979323846;
        const double rate = std::max (8000.0, sr);
        const float rateF = static_cast<float> (rate);

        BlockCoeffs c;
        c.gLow = static_cast<float> (std::tan (pi * std::min (400.0, rate * 0.40) / rate));
        c.gBreathLo = static_cast<float> (std::tan (pi * std::min (1200.0, rate * 0.40) / rate));
        c.gBreathHi = static_cast<float> (std::tan (pi * std::min (5500.0, rate * 0.42) / rate));
        c.gConsonant = static_cast<float> (std::tan (pi * std::min (6000.0, rate * 0.43) / rate));
        c.envAlpha = onePoleAlpha (rateF, 0.010f);
        c.attAlpha = onePoleAlpha (rateF, 0.015f);
        c.relAlpha = onePoleAlpha (rateF, 0.080f);
        c.minBreathSamples = std::max (1, static_cast<int> (std::lround (
            std::clamp (s.minBreathMs, 10.0f, 300.0f) * 0.001f * rateF)));
        return c;
    }

    void processFrame (float& left, float& right, int numChannels,
                       const Settings& s, const BlockCoeffs& c) noexcept
    {
        if (! s.enabled)
            return;

        const float dryL = std::isfinite (left) ? left : 0.0f;
        const float dryR = (numChannels >= 2) ? (std::isfinite (right) ? right : 0.0f) : dryL;
        const float mono = 0.5f * (dryL + dryR);

        // 3 lightweight TPT 1-pole band splitters.
        const float lowSig = processLp (mono, c.gLow, lpLow);
        const float breathLoLp = processLp (mono, c.gBreathLo, lpBreathLo);
        const float breathHiLp = processLp (mono, c.gBreathHi, lpBreathHi);
        // Compensate 1-pole LP-LP subtraction passband loss (~0.68 -> ~1.0).
        const float breathSig = (breathHiLp - breathLoLp) * 1.45f;
        const float consSig = mono - processLp (mono, c.gConsonant, lpCons);

        eLow += c.envAlpha * (lowSig * lowSig - eLow);
        eBreath += c.envAlpha * (breathSig * breathSig - eBreath);
        eCons += c.envAlpha * (consSig * consSig - eCons);
        if (eLow < 1.0e-20f) eLow = 0.0f;
        if (eBreath < 1.0e-20f) eBreath = 0.0f;
        if (eCons < 1.0e-20f) eCons = 0.0f;

        const float crossed = ((prevSample < 0.0f && mono >= 0.0f)
                               || (prevSample >= 0.0f && mono < 0.0f))
                                  ? 1.0f
                                  : 0.0f;
        prevSample = mono;
        zcrEnv += c.envAlpha * (crossed - zcrEnv);

        const float sens = std::clamp (s.sensitivity01, 0.0f, 1.0f);
        // Sensitivity loosens voiced/consonant ratios slightly while keeping
        // sustained duration gate intact to protect short plosives & /t/.
        const float voicedRatio = 1.6f - 0.8f * sens;
        const float consRatio = 1.15f - 0.35f * sens;
        const bool isActive = (eBreath > 1.0e-7f);
        const bool breathCandidate = isActive
                                     && (eBreath > eLow * voicedRatio)
                                     && (eBreath >= eCons * consRatio)
                                     && (zcrEnv >= 0.08f && zcrEnv <= 0.48f);

        if (breathCandidate)
            breathRunSamples = std::min (breathRunSamples + 1, c.minBreathSamples + 10000);
        else
            breathRunSamples = std::max (0, breathRunSamples - 4);

        const bool isBreath = (breathRunSamples >= c.minBreathSamples);
        const float targetGain = isBreath
                                     ? j37math::fastDbToGain (-std::clamp (s.maxAttenuationDb, 0.0f, 36.0f))
                                     : 1.0f;
        const float gCoeff = (targetGain < appliedGain) ? c.attAlpha : c.relAlpha;
        appliedGain += (targetGain - appliedGain) * gCoeff;
        if (! std::isfinite (appliedGain))
            appliedGain = 1.0f;

        const float wetL = dryL * appliedGain;
        const float wetR = dryR * appliedGain;
        if (s.deltaAudition)
        {
            left = dryL - wetL;
            if (numChannels >= 2)
                right = dryR - wetR;
        }
        else
        {
            left = wetL;
            if (numChannels >= 2)
                right = wetR;
        }
    }

    float getLastGainLin() const noexcept { return appliedGain; }

private:
    static float onePoleAlpha (float sr, float seconds) noexcept
    {
        return std::clamp (1.0f - std::exp (-1.0f / (sr * std::max (1.0e-5f, seconds))), 0.0f, 1.0f);
    }

    static float processLp (float x, float g, float& state) noexcept
    {
        const float v = (x - state) * (g / (1.0f + g));
        const float lp = v + state;
        state = lp + v;
        if (! std::isfinite (state) || std::abs (state) < 1.0e-18f)
            state = 0.0f;
        return lp;
    }

    double sampleRate = 48000.0;
    float lpLow = 0.0f;
    float lpBreathLo = 0.0f;
    float lpBreathHi = 0.0f;
    float lpCons = 0.0f;
    float eLow = 0.0f;
    float eBreath = 0.0f;
    float eCons = 0.0f;
    float zcrEnv = 0.0f;
    float prevSample = 0.0f;
    int breathRunSamples = 0;
    float appliedGain = 1.0f;
};

} // namespace j37dsp
