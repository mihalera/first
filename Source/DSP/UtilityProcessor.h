// =============================================================================
//  UTILITY — clean trim, constant-power pan, balance, polarity, mono fold,
//  L/R swap, M/S encode/decode, and optional 5 Hz TPT 1-pole DC blocker.
//
//  Real-time safe: zero allocations, zero locks, zero per-sample transcendentals.
//  Bit-exact passthrough (0.0 sample diff) when all controls are neutral and
//  smoothers have converged.
// =============================================================================
#pragma once

#include "J37Math.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace j37dsp
{

class UtilityProcessor
{
public:
    enum class MsMode : int
    {
        normal = 0,
        encodeLrToMs = 1,
        decodeMsToLr = 2
    };

    struct Settings
    {
        float trimDb = 0.0f;
        float pan = 0.0f;      // -1 = L, 0 = C, +1 = R (constant power)
        float balance = 0.0f;  // -1 = L, 0 = C, +1 = R
        bool invertL = false;
        bool invertR = false;
        bool monoFold = false;
        bool swapLR = false;
        MsMode msMode = MsMode::normal;
        bool dcBlock = false;
    };

    struct BlockCoeffs
    {
        float targetGainL = 1.0f;
        float targetGainR = 1.0f;
        float dcG = 0.0f;
        float smoothAlpha = 0.002f;
        bool isNeutral = true;
    };

    void prepare (double sr) noexcept
    {
        sampleRate = std::max (8000.0, sr);
        reset();
    }

    void reset() noexcept
    {
        curGainL = 1.0f;
        curGainR = 1.0f;
        primed = false;
        dcState = { 0.0f, 0.0f };
    }

    static BlockCoeffs computeBlockCoeffs (double sr, const Settings& s) noexcept
    {
        constexpr double pi = 3.14159265358979323846;
        constexpr double halfPi = 1.57079632679489661923;
        constexpr double invSqrt2 = 0.70710678118654752440;
        const double rate = std::max (8000.0, sr);
        const float rateF = static_cast<float> (rate);

        BlockCoeffs c;
        const float trimDb = std::clamp (s.trimDb, -48.0f, 48.0f);
        const float trimLin = std::abs (trimDb) < 1.0e-5f
                                  ? 1.0f
                                  : std::pow (10.0f, trimDb * 0.05f);

        const float pan = std::clamp (s.pan, -1.0f, 1.0f);
        float panL = 1.0f;
        float panR = 1.0f;
        if (std::abs (pan) >= 1.0e-5f)
        {
            const double angle = static_cast<double> (pan + 1.0f) * 0.5 * halfPi;
            // Normalized so center (pan = 0) gives exact 1.0 / 1.0 while keeping
            // constant-power -3 dB pan law across positions.
            panL = static_cast<float> (std::cos (angle) / invSqrt2);
            panR = static_cast<float> (std::sin (angle) / invSqrt2);
        }

        const float bal = std::clamp (s.balance, -1.0f, 1.0f);
        const float balL = (bal > 0.0f) ? (1.0f - bal) : 1.0f;
        const float balR = (bal < 0.0f) ? (1.0f + bal) : 1.0f;

        c.targetGainL = trimLin * panL * balL * (s.invertL ? -1.0f : 1.0f);
        c.targetGainR = trimLin * panR * balR * (s.invertR ? -1.0f : 1.0f);
        c.smoothAlpha = std::clamp (1.0f - std::exp (-1.0f / (rateF * 0.010f)), 0.0f, 1.0f);
        c.dcG = s.dcBlock ? static_cast<float> (std::tan (pi * 5.0 / rate)) : 0.0f;
        c.isNeutral = (std::abs (trimDb) < 1.0e-5f)
                      && (std::abs (pan) < 1.0e-5f)
                      && (std::abs (bal) < 1.0e-5f)
                      && ! s.invertL && ! s.invertR
                      && ! s.monoFold && ! s.swapLR
                      && (s.msMode == MsMode::normal)
                      && ! s.dcBlock;
        return c;
    }

    void processFrame (float& left, float& right, int numChannels,
                       const Settings& s, const BlockCoeffs& c) noexcept
    {
        if (c.isNeutral
            && (! primed
                || (std::abs (curGainL - 1.0f) < 1.0e-6f
                    && std::abs (curGainR - 1.0f) < 1.0e-6f)))
        {
            curGainL = 1.0f;
            curGainR = 1.0f;
            primed = true;
            return;
        }

        if (! primed)
        {
            curGainL = c.targetGainL;
            curGainR = c.targetGainR;
            primed = true;
        }
        else
        {
            curGainL += c.smoothAlpha * (c.targetGainL - curGainL);
            curGainR += c.smoothAlpha * (c.targetGainR - curGainR);
            if (std::abs (c.targetGainL - curGainL) < 1.0e-6f) curGainL = c.targetGainL;
            if (std::abs (c.targetGainR - curGainR) < 1.0e-6f) curGainR = c.targetGainR;
        }

        float l = std::isfinite (left) ? left : 0.0f;
        float r = (numChannels >= 2) ? (std::isfinite (right) ? right : 0.0f) : l;

        if (s.dcBlock)
        {
            l = processDcBlock (l, c.dcG, dcState[0]);
            r = (numChannels >= 2) ? processDcBlock (r, c.dcG, dcState[1]) : l;
        }

        if (numChannels >= 2 && s.swapLR)
            std::swap (l, r);

        if (numChannels >= 2)
        {
            if (s.msMode == MsMode::encodeLrToMs)
            {
                const float m = 0.5f * (l + r);
                const float sd = 0.5f * (l - r);
                l = m;
                r = sd;
            }
            else if (s.msMode == MsMode::decodeMsToLr)
            {
                const float outL = l + r;
                const float outR = l - r;
                l = outL;
                r = outR;
            }

            if (s.monoFold)
            {
                const float m = 0.5f * (l + r);
                l = m;
                r = m;
            }
        }

        left = l * curGainL;
        if (numChannels >= 2)
            right = r * curGainR;
    }

private:
    static float processDcBlock (float x, float g, float& state) noexcept
    {
        const float v = (x - state) * (g / (1.0f + g));
        const float lp = v + state;
        state = lp + v;
        if (! std::isfinite (state) || std::abs (state) < 1.0e-18f)
            state = 0.0f;
        return x - lp;
    }

    double sampleRate = 48000.0;
    float curGainL = 1.0f;
    float curGainR = 1.0f;
    bool primed = false;
    std::array<float, 2> dcState { 0.0f, 0.0f };
};

} // namespace j37dsp
