// =============================================================================
//  CLIPPER — mastering hard/soft waveshaper with 4 C1-continuous Soft Mode curves.
//
//  Hard Mode (softMode = false): bit-exact linear below ceiling, crisp brickwall
//  clip at ceiling.
//  Soft Mode (softMode = true):  linear below knee threshold t = 1 - 0.85 * knee,
//  smooth C1 transition into ceiling using Tanh, Cubic, Arctan, or Quintic.
//
//  Real-time safe: zero allocations, zero locks, zero per-sample exp/pow calls.
//  shapeSample() is shared directly with ModuleVisualStage.h so the transfer
//  curve plot always matches the exact DSP law.
// =============================================================================
#pragma once

#include <algorithm>
#include <cmath>

namespace j37dsp
{

class ClipperProcessor
{
public:
    enum class SoftCurve : int
    {
        tanhCurve = 0,
        cubic = 1,
        arctan = 2,
        quintic = 3
    };

    struct Settings
    {
        float driveDb = 0.0f;
        float ceilingDb = 0.0f;
        float knee01 = 0.5f;
        float outputDb = 0.0f;
        bool softMode = false;
        SoftCurve curve = SoftCurve::tanhCurve;
    };

    struct BlockCoeffs
    {
        float targetDriveLin = 1.0f;
        float targetCeilingLin = 1.0f;
        float targetOutputLin = 1.0f;
        float paramSmoothAlpha = 0.005f;
        float meterReleaseAlpha = 0.0005f;
    };

    void prepare (double sr) noexcept
    {
        sampleRate = std::max (8000.0, sr);
        reset();
    }

    void reset() noexcept
    {
        curDriveLin = 1.0f;
        curCeilingLin = 1.0f;
        curOutputLin = 1.0f;
        primed = false;
        lastClipDb = 0.0f;
        lastInPeakDb = -70.0f;
    }

    static BlockCoeffs computeBlockCoeffs (double sr, const Settings& s) noexcept
    {
        const float rateF = static_cast<float> (std::max (8000.0, sr));
        BlockCoeffs c;
        c.targetDriveLin = std::pow (10.0f, clampVal (s.driveDb, 0.0f, 24.0f) * 0.05f);
        c.targetCeilingLin = std::pow (10.0f, clampVal (s.ceilingDb, -18.0f, 0.0f) * 0.05f);
        c.targetOutputLin = std::pow (10.0f, clampVal (s.outputDb, -18.0f, 18.0f) * 0.05f);
        c.paramSmoothAlpha = clampVal (1.0f - std::exp (-1.0f / (rateF * 0.010f)), 0.0f, 1.0f);
        c.meterReleaseAlpha = clampVal (1.0f - std::exp (-1.0f / (rateF * 0.080f)), 0.0f, 1.0f);
        return c;
    }

    static float shapeSample (float x, float ceilingLin, bool softMode,
                              float knee01, SoftCurve curve) noexcept
    {
        if (! std::isfinite (x))
            return 0.0f;

        const float c = std::max (1.0e-5f, ceilingLin);
        const float u = x / c;
        const float a = std::abs (u);
        const float sgn = u < 0.0f ? -1.0f : 1.0f;

        if (! softMode)
            return (a <= 1.0f) ? x : (sgn * c);

        const float k = clampVal (knee01, 0.0f, 1.0f);
        const float t = 1.0f - 0.85f * k;
        if (a <= t)
            return x;

        const float h = std::max (1.0e-4f, 1.0f - t);
        const float d = (a - t) / h;
        float y = 1.0f;

        switch (curve)
        {
            case SoftCurve::tanhCurve:
                y = t + h * std::tanh (d);
                break;
            case SoftCurve::cubic:
                y = t + h * (d < 1.5f ? (d - (4.0f / 27.0f) * d * d * d) : 1.0f);
                break;
            case SoftCurve::arctan:
                y = t + h * (0.63661977236758134f * std::atan (1.5707963267948966f * d));
                break;
            case SoftCurve::quintic:
                y = t + h * (d < 1.25f ? (d - (256.0f / 3125.0f) * d * d * d * d * d) : 1.0f);
                break;
        }

        return sgn * std::min (1.0f, y) * c;
    }

    void processFrame (float& left, float& right, int numChannels,
                       const Settings& s, float mix01, const BlockCoeffs& c) noexcept
    {
        const float dryL = std::isfinite (left) ? left : 0.0f;
        const float dryR = (numChannels >= 2) ? (std::isfinite (right) ? right : 0.0f) : dryL;

        const float clampedMix = clampVal (mix01, 0.0f, 1.0f);
        if (clampedMix <= 1.0e-5f)
            return;

        if (! primed)
        {
            curDriveLin = c.targetDriveLin;
            curCeilingLin = c.targetCeilingLin;
            curOutputLin = c.targetOutputLin;
            primed = true;
        }
        else
        {
            curDriveLin += c.paramSmoothAlpha * (c.targetDriveLin - curDriveLin);
            curCeilingLin += c.paramSmoothAlpha * (c.targetCeilingLin - curCeilingLin);
            curOutputLin += c.paramSmoothAlpha * (c.targetOutputLin - curOutputLin);
        }

        const float inL = dryL * curDriveLin;
        const float inR = dryR * curDriveLin;

        const float clipL = shapeSample (inL, curCeilingLin, s.softMode, s.knee01, s.curve);
        const float clipR = (numChannels >= 2)
                                ? shapeSample (inR, curCeilingLin, s.softMode, s.knee01, s.curve)
                                : clipL;

        const float inPeak = std::max (std::abs (inL), std::abs (inR));
        const float clipPeak = std::max (std::abs (clipL), std::abs (clipR));
        const float instClipDb = (inPeak > clipPeak && clipPeak > 1.0e-6f)
                                     ? (20.0f * std::log10 (inPeak / clipPeak))
                                     : 0.0f;
        lastClipDb = (instClipDb > lastClipDb)
                         ? instClipDb
                         : (lastClipDb + c.meterReleaseAlpha * (instClipDb - lastClipDb));
        if (! std::isfinite (lastClipDb) || lastClipDb < 1.0e-4f)
            lastClipDb = 0.0f;

        const float instInDb = std::max (-70.0f, 20.0f * std::log10 (std::max (1.0e-6f, inPeak)));
        lastInPeakDb = (instInDb > lastInPeakDb)
                           ? instInDb
                           : (lastInPeakDb + c.meterReleaseAlpha * (instInDb - lastInPeakDb));

        const float wetL = clipL * curOutputLin;
        const float wetR = clipR * curOutputLin;

        left = dryL + (wetL - dryL) * clampedMix;
        if (numChannels >= 2)
            right = dryR + (wetR - dryR) * clampedMix;
    }

    float getLastClipDb() const noexcept { return lastClipDb; }
    float getLastInputPeakDb() const noexcept { return lastInPeakDb; }

private:
    static float clampVal (float v, float lo, float hi) noexcept
    {
        return std::max (lo, std::min (hi, v));
    }

    double sampleRate = 48000.0;
    float curDriveLin = 1.0f;
    float curCeilingLin = 1.0f;
    float curOutputLin = 1.0f;
    bool primed = false;
    float lastClipDb = 0.0f;
    float lastInPeakDb = -70.0f;
};

} // namespace j37dsp
