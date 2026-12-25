// =============================================================================
//  VOCAL SPACE — stereo tempo-synced vocal delay (reusing DelayTime.h) +
//  diffused reverb tail with internal dry-vocal ducking sidechain so wet
//  tails duck cleanly under active singing and bloom in gaps.
//
//  Real-time safe: zero heap allocations on audio thread, zero locks, zero
//  per-sample exp/pow/log10 calls.
// =============================================================================
#pragma once

#include "DelayTime.h"
#include "J37Math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace j37dsp
{

class VocalSpace
{
public:
    struct Settings
    {
        float delayMs = 250.0f;
        bool syncOn = false;
        int delayRateIndex = 2; // 1/4 note
        double hostTempoBpm = 120.0;
        float feedback = 0.35f;
        float pingPong01 = 0.5f;
        float delayMix01 = 0.0f;
        float reverbMix01 = 0.0f;
        float dampingHz = 5000.0f;
        float lowCutHz = 120.0f;
        float duckAmount01 = 0.0f; // 0..1 (up to -18 dB wet-tail ducking)
        float duckThresholdDb = -24.0f;
        float duckAttackMs = 8.0f;
        float duckReleaseMs = 180.0f;
    };

    struct BlockCoeffs
    {
        float delaySamples = 12000.0f;
        float lpAlpha = 0.3f;
        float hpAlpha = 0.01f;
        float duckAttackAlpha = 0.002f;
        float duckReleaseAlpha = 0.0001f;
    };

    VocalSpace()
    {
        prepare (48000.0);
    }

    void prepare (double sr)
    {
        sampleRate = std::max (8000.0, sr);
        const std::size_t delayCap = std::max<std::size_t> (
            256u, static_cast<std::size_t> (std::ceil (sampleRate * 2.05)) + 16u);
        delayL.assign (delayCap, 0.0f);
        delayR.assign (delayCap, 0.0f);

        // Simple 4-comb stereo Schroeder tail for standalone Vocal Space without
        // requiring verb.c linkage in unit harnesses.
        constexpr std::array<int, 4> baseLengths { 1559, 1747, 1913, 2111 };
        const double rateScale = sampleRate / 48000.0;
        for (std::size_t i = 0; i < 4u; ++i)
        {
            const std::size_t len = std::max<std::size_t> (
                16u, static_cast<std::size_t> (std::llround (static_cast<double> (baseLengths[i]) * rateScale)));
            combL[i].assign (len, 0.0f);
            combR[i].assign (len + 23u, 0.0f);
        }
        reset();
    }

    void reset() noexcept
    {
        std::fill (delayL.begin(), delayL.end(), 0.0f);
        std::fill (delayR.begin(), delayR.end(), 0.0f);
        writeIdx = 0u;
        for (std::size_t i = 0; i < 4u; ++i)
        {
            std::fill (combL[i].begin(), combL[i].end(), 0.0f);
            std::fill (combR[i].begin(), combR[i].end(), 0.0f);
            combIdxL[i] = 0u;
            combIdxR[i] = 0u;
            combLpL[i] = 0.0f;
            combLpR[i] = 0.0f;
        }
        fbLpState = { 0.0f, 0.0f };
        fbHpState = { 0.0f, 0.0f };
        duckEnv = 0.0f;
        duckGain = 1.0f;
    }

    static BlockCoeffs computeBlockCoeffs (double sr, const Settings& s) noexcept
    {
        const double rate = std::max (8000.0, sr);
        const float rateF = static_cast<float> (rate);
        const float effMs = j37delay::effectiveDelayMs (
            std::clamp (s.delayMs, 1.0f, 2000.0f), s.syncOn, s.delayRateIndex, s.hostTempoBpm);

        BlockCoeffs c;
        c.delaySamples = std::clamp (effMs * 0.001f * rateF, 1.0f, rateF * 2.0f);
        c.lpAlpha = onePoleAlpha (rateF, 1.0f / (6.2831853f * std::clamp (s.dampingHz, 400.0f, 18000.0f)));
        c.hpAlpha = onePoleAlpha (rateF, 1.0f / (6.2831853f * std::clamp (s.lowCutHz, 20.0f, 1000.0f)));
        c.duckAttackAlpha = onePoleAlpha (rateF, std::max (0.0005f, s.duckAttackMs * 0.001f));
        c.duckReleaseAlpha = onePoleAlpha (rateF, std::max (0.005f, s.duckReleaseMs * 0.001f));
        return c;
    }

    void processFrame (float& left, float& right, int numChannels,
                       const Settings& s, const BlockCoeffs& c) noexcept
    {
        const float dryL = std::isfinite (left) ? left : 0.0f;
        const float dryR = (numChannels >= 2) ? (std::isfinite (right) ? right : 0.0f) : dryL;
        const float dMix = std::clamp (s.delayMix01, 0.0f, 1.0f);
        const float rMix = std::clamp (s.reverbMix01, 0.0f, 1.0f);
        if (dMix <= 1.0e-5f && rMix <= 1.0e-5f)
            return;

        if (delayL.empty())
            return;

        // Dry vocal ducking detector (never modifies dry signal).
        const float dryPeak = std::max (std::abs (dryL), std::abs (dryR));
        const float dCoeff = (dryPeak > duckEnv) ? c.duckAttackAlpha : c.duckReleaseAlpha;
        duckEnv += (dryPeak - duckEnv) * dCoeff;
        if (! std::isfinite (duckEnv) || duckEnv < 1.0e-18f)
            duckEnv = 0.0f;

        float targetDuck = 1.0f;
        const float duckAmt = std::clamp (s.duckAmount01, 0.0f, 1.0f);
        if (duckAmt > 1.0e-5f)
        {
            const float envDb = j37math::fastGainToDb (duckEnv, -100.0f);
            const float over = std::max (0.0f, envDb - s.duckThresholdDb);
            const float redDb = std::min (18.0f * duckAmt, over * duckAmt);
            targetDuck = j37math::fastDbToGain (-redDb);
        }
        const float gCoeff = (targetDuck < duckGain) ? c.duckAttackAlpha : c.duckReleaseAlpha;
        duckGain += (targetDuck - duckGain) * gCoeff;

        // Stereo tempo-synced delay with feedback filtering & ping-pong.
        const std::size_t cap = delayL.size();
        const float lag = std::clamp (c.delaySamples, 1.0f, static_cast<float> (cap - 2u));
        const float rPos = static_cast<float> (writeIdx) - lag;
        const float wPos = (rPos < 0.0f) ? (rPos + static_cast<float> (cap)) : rPos;
        const auto i0 = static_cast<std::size_t> (wPos) % cap;
        const auto i1 = (i0 + 1u) % cap;
        const float frac = wPos - std::floor (wPos);

        const float tapL = delayL[i0] + frac * (delayL[i1] - delayL[i0]);
        const float tapR = delayR[i0] + frac * (delayR[i1] - delayR[i0]);

        fbLpState[0] += c.lpAlpha * (tapL - fbLpState[0]);
        fbLpState[1] += c.lpAlpha * (tapR - fbLpState[1]);
        fbHpState[0] += c.hpAlpha * (fbLpState[0] - fbHpState[0]);
        fbHpState[1] += c.hpAlpha * (fbLpState[1] - fbHpState[1]);
        for (std::size_t ch = 0; ch < 2u; ++ch)
        {
            if (std::abs (fbLpState[ch]) < 1.0e-18f) fbLpState[ch] = 0.0f;
            if (std::abs (fbHpState[ch]) < 1.0e-18f) fbHpState[ch] = 0.0f;
        }
        const float filtL = fbLpState[0] - fbHpState[0];
        const float filtR = fbLpState[1] - fbHpState[1];
        const float fb = std::clamp (s.feedback, 0.0f, 0.90f);
        const float pp = std::clamp (s.pingPong01, 0.0f, 1.0f);
        const float fbToL = filtL * (1.0f - pp) + filtR * pp;
        const float fbToR = filtR * (1.0f - pp) + filtL * pp;

        delayL[writeIdx] = dryL + fbToL * fb;
        delayR[writeIdx] = dryR + fbToR * fb;
        writeIdx = (writeIdx + 1u) % cap;

        // Lightweight stereo comb reverb tail.
        float revL = 0.0f;
        float revR = 0.0f;
        if (rMix > 1.0e-5f)
        {
            const float rIn = 0.5f * (dryL + dryR);
            for (std::size_t i = 0; i < 4u; ++i)
            {
                const float yL = combL[i][combIdxL[i]];
                combLpL[i] += 0.30f * (yL - combLpL[i]);
                if (std::abs (combLpL[i]) < 1.0e-18f) combLpL[i] = 0.0f;
                combL[i][combIdxL[i]] = rIn + combLpL[i] * 0.78f;
                combIdxL[i] = (combIdxL[i] + 1u) % combL[i].size();
                revL += yL;

                const float yR = combR[i][combIdxR[i]];
                combLpR[i] += 0.30f * (yR - combLpR[i]);
                if (std::abs (combLpR[i]) < 1.0e-18f) combLpR[i] = 0.0f;
                combR[i][combIdxR[i]] = rIn + combLpR[i] * 0.78f;
                combIdxR[i] = (combIdxR[i] + 1u) % combR[i].size();
                revR += yR;
            }
            revL *= 0.25f;
            revR *= 0.25f;
        }

        const float wetL = (tapL * dMix + revL * rMix) * duckGain;
        const float wetR = (tapR * dMix + revR * rMix) * duckGain;

        left = dryL + wetL;
        if (numChannels >= 2)
            right = dryR + wetR;
    }

    float getDuckGain() const noexcept { return duckGain; }

private:
    static float onePoleAlpha (float sr, float seconds) noexcept
    {
        return std::clamp (1.0f - std::exp (-1.0f / (sr * std::max (1.0e-5f, seconds))), 0.0f, 1.0f);
    }

    double sampleRate = 48000.0;
    std::vector<float> delayL;
    std::vector<float> delayR;
    std::size_t writeIdx = 0u;
    std::array<std::vector<float>, 4> combL {};
    std::array<std::vector<float>, 4> combR {};
    std::array<std::size_t, 4> combIdxL {};
    std::array<std::size_t, 4> combIdxR {};
    std::array<float, 4> combLpL {};
    std::array<float, 4> combLpR {};
    std::array<float, 2> fbLpState { 0.0f, 0.0f };
    std::array<float, 2> fbHpState { 0.0f, 0.0f };
    float duckEnv = 0.0f;
    float duckGain = 1.0f;
};

} // namespace j37dsp
