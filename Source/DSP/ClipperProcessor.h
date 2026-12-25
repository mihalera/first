// =============================================================================
//  CLIPPER — mastering hard/soft waveshaper with 4 C1-continuous Soft Mode
//  curves, local 1x/2x/4x/8x/16x linear-phase FIR oversampling, optional
//  double-precision ADAA1, asymmetric +/- clipping, bass-protect LR4 split,
//  1:1 gain-match, CLIP DELTA audition, per-block dB meters, and scope ring.
//
//  Real-time safe: zero heap allocations, zero locks, zero libm calls on the
//  default non-ADAA hot path (shapeSample uses j37math::fastTanh / fastAtan).
//  shapeSample() is shared directly with ModuleVisualStage.h so the transfer
//  curve plot always matches the exact DSP law.
// =============================================================================
#pragma once

#include "J37Math.h"
#include "LinearPhaseOversampler.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>

namespace j37dsp
{

class ClipperProcessor
{
public:
    using OversampleFactor = LinearPhaseOversampler::Factor;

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
        OversampleFactor oversample = OversampleFactor::x1;
        bool adaaEnabled = false;
        float asymmetry = 0.0f;
        float bassProtectHz = 0.0f;
        bool gainMatch = false;
        bool clipDelta = false;
    };

    struct BlockCoeffs
    {
        float targetDriveLin = 1.0f;
        float targetCeilingLin = 1.0f;
        float targetOutputLin = 1.0f;
        float paramSmoothAlpha = 0.005f;
        float meterReleaseAlpha = 0.0005f;
        double bassG = 0.0;
        bool bassProtectActive = false;
    };

    static constexpr std::size_t scopeCapacity = 128;
    static constexpr std::size_t delayRingSize = 64;

    static constexpr int getLatencySamples (OversampleFactor os) noexcept
    {
        return LinearPhaseOversampler::latencySamples (os);
    }

    static constexpr double getAdaaGroupDelaySamples (bool adaaEnabled) noexcept
    {
        return adaaEnabled ? 0.5 : 0.0;
    }

    ClipperProcessor() noexcept
    {
        reset();
    }

    ClipperProcessor (const ClipperProcessor& other) noexcept
        : sampleRate (other.sampleRate),
          osL (other.osL),
          osR (other.osR),
          adaaL (other.adaaL),
          adaaR (other.adaaR),
          bassL (other.bassL),
          bassR (other.bassR),
          dryDelayL (other.dryDelayL),
          dryDelayR (other.dryDelayR),
          drivenDelayL (other.drivenDelayL),
          drivenDelayR (other.drivenDelayR),
          lowDelayL (other.lowDelayL),
          lowDelayR (other.lowDelayR),
          delayWriteIdx (other.delayWriteIdx),
          curDriveLin (other.curDriveLin),
          curCeilingLin (other.curCeilingLin),
          curOutputLin (other.curOutputLin),
          curMatchLin (other.curMatchLin),
          primed (other.primed),
          lastClipRatioLin (other.lastClipRatioLin),
          lastInPeakLin (other.lastInPeakLin),
          blockMaxInPeakLin (other.blockMaxInPeakLin),
          blockMaxOutPeakLin (other.blockMaxOutPeakLin),
          scopeInRing (other.scopeInRing),
          scopeOutRing (other.scopeOutRing),
          scopeWriteIdx (other.scopeWriteIdx.load (std::memory_order_relaxed))
    {
    }

    ClipperProcessor& operator= (const ClipperProcessor& other) noexcept
    {
        if (this == &other)
            return *this;
        sampleRate = other.sampleRate;
        osL = other.osL;
        osR = other.osR;
        adaaL = other.adaaL;
        adaaR = other.adaaR;
        bassL = other.bassL;
        bassR = other.bassR;
        dryDelayL = other.dryDelayL;
        dryDelayR = other.dryDelayR;
        drivenDelayL = other.drivenDelayL;
        drivenDelayR = other.drivenDelayR;
        lowDelayL = other.lowDelayL;
        lowDelayR = other.lowDelayR;
        delayWriteIdx = other.delayWriteIdx;
        curDriveLin = other.curDriveLin;
        curCeilingLin = other.curCeilingLin;
        curOutputLin = other.curOutputLin;
        curMatchLin = other.curMatchLin;
        primed = other.primed;
        lastClipRatioLin = other.lastClipRatioLin;
        lastInPeakLin = other.lastInPeakLin;
        blockMaxInPeakLin = other.blockMaxInPeakLin;
        blockMaxOutPeakLin = other.blockMaxOutPeakLin;
        scopeInRing = other.scopeInRing;
        scopeOutRing = other.scopeOutRing;
        scopeWriteIdx.store (other.scopeWriteIdx.load (std::memory_order_relaxed),
                             std::memory_order_relaxed);
        return *this;
    }

    void prepare (double sr) noexcept
    {
        sampleRate = std::max (8000.0, sr);
        reset();
    }

    void reset() noexcept
    {
        osL.reset();
        osR.reset();
        adaaL.reset();
        adaaR.reset();
        bassL.reset();
        bassR.reset();
        dryDelayL.fill (0.0f);
        dryDelayR.fill (0.0f);
        drivenDelayL.fill (0.0f);
        drivenDelayR.fill (0.0f);
        lowDelayL.fill (0.0f);
        lowDelayR.fill (0.0f);
        delayWriteIdx = 0;
        curDriveLin = 1.0f;
        curCeilingLin = 1.0f;
        curOutputLin = 1.0f;
        curMatchLin = 1.0f;
        primed = false;
        lastClipRatioLin = 1.0f;
        lastInPeakLin = 0.0f;
        blockMaxInPeakLin = 0.0f;
        blockMaxOutPeakLin = 0.0f;
        scopeInRing.fill (0.0f);
        scopeOutRing.fill (0.0f);
        scopeWriteIdx.store (0u, std::memory_order_relaxed);
    }

    static BlockCoeffs computeBlockCoeffs (double sr, const Settings& s) noexcept
    {
        constexpr double pi = 3.14159265358979323846;
        const double rate = std::max (8000.0, sr);
        const float rateF = static_cast<float> (rate);

        BlockCoeffs c;
        c.targetDriveLin = std::pow (10.0f, clampVal (s.driveDb, 0.0f, 24.0f) * 0.05f);
        c.targetCeilingLin = std::pow (10.0f, clampVal (s.ceilingDb, -18.0f, 0.0f) * 0.05f);
        c.targetOutputLin = std::pow (10.0f, clampVal (s.outputDb, -18.0f, 18.0f) * 0.05f);
        c.paramSmoothAlpha = clampVal (1.0f - std::exp (-1.0f / (rateF * 0.010f)), 0.0f, 1.0f);
        c.meterReleaseAlpha = clampVal (1.0f - std::exp (-1.0f / (rateF * 0.080f)), 0.0f, 1.0f);

        if (s.bassProtectHz >= 20.0f)
        {
            const double fc = std::min (static_cast<double> (clampVal (s.bassProtectHz, 20.0f, 300.0f)),
                                        rate * 0.40);
            c.bassG = std::tan (pi * fc / rate);
            c.bassProtectActive = true;
        }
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
                y = t + h * j37math::fastTanh (d);
                break;
            case SoftCurve::cubic:
                y = t + h * (d < 1.5f ? (d - (4.0f / 27.0f) * d * d * d) : 1.0f);
                break;
            case SoftCurve::arctan:
                y = t + h * (0.63661977236758134f * j37math::fastAtan (1.5707963267948966f * d));
                break;
            case SoftCurve::quintic:
                y = t + h * (d < 1.25f ? (d - (256.0f / 3125.0f) * d * d * d * d * d) : 1.0f);
                break;
        }

        return sgn * std::min (1.0f, y) * c;
    }

    static float shapeSampleAsym (float x, float ceilingLin, bool softMode,
                                  float knee01, SoftCurve curve, float asymmetry) noexcept
    {
        if (std::abs (asymmetry) < 1.0e-5f)
            return shapeSample (x, ceilingLin, softMode, knee01, curve);

        const float a = clampVal (asymmetry, -1.0f, 1.0f);
        const float cEff = (x >= 0.0f)
                               ? (ceilingLin * (1.0f + 0.35f * a))
                               : (ceilingLin * (1.0f - 0.35f * a));
        return shapeSample (x, cEff, softMode, knee01, curve);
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
            curMatchLin = s.gainMatch ? (1.0f / std::max (1.0f, curDriveLin)) : 1.0f;
            primed = true;
        }
        else
        {
            curDriveLin += c.paramSmoothAlpha * (c.targetDriveLin - curDriveLin);
            curCeilingLin += c.paramSmoothAlpha * (c.targetCeilingLin - curCeilingLin);
            curOutputLin += c.paramSmoothAlpha * (c.targetOutputLin - curOutputLin);
            const float targetMatch = s.gainMatch ? (1.0f / std::max (1.0f, curDriveLin)) : 1.0f;
            curMatchLin += c.paramSmoothAlpha * (targetMatch - curMatchLin);
        }

        const float inL = dryL * curDriveLin;
        const float inR = dryR * curDriveLin;

        // Delay dry and driven inputs by exact linear-phase OS latency so MIX
        // and CLIP DELTA stay phase-aligned.
        const std::size_t lat = static_cast<std::size_t> (getLatencySamples (s.oversample));
        const std::size_t readIdx = (delayWriteIdx + delayRingSize - lat) % delayRingSize;
        dryDelayL[delayWriteIdx] = dryL;
        dryDelayR[delayWriteIdx] = dryR;
        drivenDelayL[delayWriteIdx] = inL;
        drivenDelayR[delayWriteIdx] = inR;
        const float alignedDryL = dryDelayL[readIdx];
        const float alignedDryR = dryDelayR[readIdx];
        const float alignedInL = drivenDelayL[readIdx];
        const float alignedInR = drivenDelayR[readIdx];

        float toClipL = inL;
        float toClipR = inR;
        float delayedLowL = 0.0f;
        float delayedLowR = 0.0f;

        if (c.bassProtectActive)
        {
            float lowL = 0.0f, highL = 0.0f;
            bassL.processSplit (inL, c.bassG, lowL, highL);
            lowDelayL[delayWriteIdx] = lowL;
            delayedLowL = lowDelayL[readIdx];
            toClipL = highL;

            if (numChannels >= 2)
            {
                float lowR = 0.0f, highR = 0.0f;
                bassR.processSplit (inR, c.bassG, lowR, highR);
                lowDelayR[delayWriteIdx] = lowR;
                delayedLowR = lowDelayR[readIdx];
                toClipR = highR;
            }
        }
        else
        {
            lowDelayL[delayWriteIdx] = 0.0f;
            lowDelayR[delayWriteIdx] = 0.0f;
        }
        delayWriteIdx = (delayWriteIdx + 1u) % delayRingSize;

        const float ceilNow = curCeilingLin;
        const bool softNow = s.softMode;
        const float kneeNow = s.knee01;
        const SoftCurve curveNow = s.curve;
        const float asymNow = s.asymmetry;
        const bool adaaNow = s.adaaEnabled;

        auto shapeFnL = [&] (float v) noexcept
        {
            if (adaaNow)
                return static_cast<float> (
                    shapeAdaa1 (static_cast<double> (v), static_cast<double> (ceilNow),
                                softNow, static_cast<double> (kneeNow), curveNow,
                                static_cast<double> (asymNow), adaaL));
            return shapeSampleAsym (v, ceilNow, softNow, kneeNow, curveNow, asymNow);
        };

        auto shapeFnR = [&] (float v) noexcept
        {
            if (adaaNow)
                return static_cast<float> (
                    shapeAdaa1 (static_cast<double> (v), static_cast<double> (ceilNow),
                                softNow, static_cast<double> (kneeNow), curveNow,
                                static_cast<double> (asymNow), adaaR));
            return shapeSampleAsym (v, ceilNow, softNow, kneeNow, curveNow, asymNow);
        };

        float clipL = osL.processSample (toClipL, s.oversample, shapeFnL);
        float clipR = (numChannels >= 2)
                          ? osR.processSample (toClipR, s.oversample, shapeFnR)
                          : clipL;

        if (c.bassProtectActive)
        {
            clipL += delayedLowL;
            clipR += delayedLowR;
        }

        // Linear-domain metering (zero log10 in per-sample loop).
        const float inPeak = std::max (std::abs (alignedInL), std::abs (alignedInR));
        const float clipPeak = std::max (std::abs (clipL), std::abs (clipR));
        const float instRatio = (inPeak > clipPeak && clipPeak > 1.0e-6f)
                                    ? (inPeak / clipPeak)
                                    : 1.0f;
        lastClipRatioLin = (instRatio > lastClipRatioLin)
                               ? instRatio
                               : (lastClipRatioLin + c.meterReleaseAlpha * (instRatio - lastClipRatioLin));
        if (! std::isfinite (lastClipRatioLin) || lastClipRatioLin < 1.00001f)
            lastClipRatioLin = 1.0f;

        lastInPeakLin = (inPeak > lastInPeakLin)
                            ? inPeak
                            : (lastInPeakLin + c.meterReleaseAlpha * (inPeak - lastInPeakLin));
        if (! std::isfinite (lastInPeakLin))
            lastInPeakLin = 0.0f;

        blockMaxInPeakLin = std::max (blockMaxInPeakLin, inPeak);
        blockMaxOutPeakLin = std::max (blockMaxOutPeakLin, clipPeak);

        const float outGain = curOutputLin * curMatchLin;
        if (s.clipDelta)
        {
            const float deltaL = (clipL - alignedInL) * outGain;
            const float deltaR = (clipR - alignedInR) * outGain;
            left = deltaL;
            if (numChannels >= 2)
                right = deltaR;
        }
        else
        {
            const float wetL = clipL * outGain;
            const float wetR = clipR * outGain;
            left = alignedDryL + (wetL - alignedDryL) * clampedMix;
            if (numChannels >= 2)
                right = alignedDryR + (wetR - alignedDryR) * clampedMix;
        }
    }

    /** Records block input/output peak envelope points into the scope ring. */
    void finishBlockMeters() noexcept
    {
        const std::size_t idx = scopeWriteIdx.load (std::memory_order_relaxed);
        scopeInRing[idx % scopeCapacity] = blockMaxInPeakLin;
        scopeOutRing[idx % scopeCapacity] = blockMaxOutPeakLin;
        scopeWriteIdx.store ((idx + 1u) % scopeCapacity, std::memory_order_release);
        blockMaxInPeakLin = 0.0f;
        blockMaxOutPeakLin = 0.0f;
    }

    std::size_t copyScopeFrames (float* dstIn, float* dstOut, std::size_t maxCount) const noexcept
    {
        if (maxCount == 0u)
            return 0u;
        const std::size_t count = std::min (maxCount, scopeCapacity);
        const std::size_t head = scopeWriteIdx.load (std::memory_order_acquire) % scopeCapacity;
        const std::size_t start = (head + scopeCapacity - count) % scopeCapacity;
        for (std::size_t i = 0; i < count; ++i)
        {
            const std::size_t slot = (start + i) % scopeCapacity;
            if (dstIn != nullptr)
                dstIn[i] = scopeInRing[slot];
            if (dstOut != nullptr)
                dstOut[i] = scopeOutRing[slot];
        }
        return count;
    }

    float getLastClipDb() const noexcept
    {
        return (lastClipRatioLin > 1.00001f) ? j37math::fastGainToDb (lastClipRatioLin, 0.0f) : 0.0f;
    }

    float getLastInputPeakDb() const noexcept
    {
        return j37math::fastGainToDb (std::max (1.0e-6f, lastInPeakLin), -70.0f);
    }

private:
    struct Adaa1State
    {
        double prevX = 0.0;
        double prevF1 = 0.0;
        bool primed = false;

        void reset() noexcept
        {
            prevX = 0.0;
            prevF1 = 0.0;
            primed = false;
        }
    };

    // 4th-order Linkwitz-Riley (two cascaded 2nd-order Butterworth TPT/ZDF SVFs)
    // for phase-coherent bass-protect splitting.
    struct Lr4Split
    {
        struct Bw2
        {
            double s1 = 0.0;
            double s2 = 0.0;

            void reset() noexcept { s1 = 0.0; s2 = 0.0; }

            void process (double x, double g, double& lp, double& hp) noexcept
            {
                constexpr double k = 1.4142135623730950488;
                const double a1 = 1.0 / (1.0 + g * (g + k));
                const double a2 = g * a1;
                const double a3 = g * a2;
                const double v3 = x - s2;
                const double v1 = a1 * s1 + a2 * v3;
                const double v2 = s2 + a2 * s1 + a3 * v3;
                s1 = 2.0 * v1 - s1;
                s2 = 2.0 * v2 - s2;
                if (! std::isfinite (s1) || std::abs (s1) < 1.0e-20) s1 = 0.0;
                if (! std::isfinite (s2) || std::abs (s2) < 1.0e-20) s2 = 0.0;
                lp = v2;
                hp = x - k * v1 - v2;
            }
        };

        Bw2 lp1, lp2, hp1, hp2;

        void reset() noexcept
        {
            lp1.reset();
            lp2.reset();
            hp1.reset();
            hp2.reset();
        }

        void processSplit (float x, double g, float& lowOut, float& highOut) noexcept
        {
            const double xd = std::isfinite (x) ? static_cast<double> (x) : 0.0;
            double l1 = 0.0, dummy = 0.0, l2 = 0.0;
            lp1.process (xd, g, l1, dummy);
            lp2.process (l1, g, l2, dummy);
            double h1 = 0.0, h2 = 0.0;
            hp1.process (xd, g, dummy, h1);
            hp2.process (h1, g, dummy, h2);
            lowOut = static_cast<float> (l2);
            highOut = static_cast<float> (h2);
        }
    };

    static float clampVal (float v, float lo, float hi) noexcept
    {
        return std::max (lo, std::min (hi, v));
    }

    static double clampDouble (double v, double lo, double hi) noexcept
    {
        return std::max (lo, std::min (hi, v));
    }

    static double unitShapeDouble (double u, bool softMode, double knee01, SoftCurve curve) noexcept
    {
        const double a = std::abs (u);
        const double sgn = u < 0.0 ? -1.0 : 1.0;
        if (! softMode)
            return (a <= 1.0) ? u : sgn;

        const double k = clampDouble (knee01, 0.0, 1.0);
        const double t = 1.0 - 0.85 * k;
        if (a <= t)
            return u;

        const double h = std::max (1.0e-6, 1.0 - t);
        const double d = (a - t) / h;
        double y = 1.0;
        switch (curve)
        {
            case SoftCurve::tanhCurve:
                y = t + h * std::tanh (d);
                break;
            case SoftCurve::cubic:
                y = t + h * (d < 1.5 ? (d - (4.0 / 27.0) * d * d * d) : 1.0);
                break;
            case SoftCurve::arctan:
                y = t + h * (0.63661977236758134 * std::atan (1.5707963267948966 * d));
                break;
            case SoftCurve::quintic:
                y = t + h * (d < 1.25 ? (d - (256.0 / 3125.0) * d * d * d * d * d) : 1.0);
                break;
        }
        return sgn * std::min (1.0, y);
    }

    static double unitAntiderivDouble (double u, bool softMode, double knee01, SoftCurve curve) noexcept
    {
        const double a = std::abs (u);
        if (! softMode)
            return (a <= 1.0) ? (0.5 * u * u) : (a - 0.5);

        const double k = clampDouble (knee01, 0.0, 1.0);
        const double t = 1.0 - 0.85 * k;
        if (a <= t)
            return 0.5 * u * u;

        const double h = std::max (1.0e-6, 1.0 - t);
        const double d = (a - t) / h;
        const double base = 0.5 * t * t;
        double tail = 0.0;

        switch (curve)
        {
            case SoftCurve::tanhCurve:
            {
                // Overflow-free log(cosh(d)) = d + log(0.5 * (1 + exp(-2*d))).
                const double logCosh = d + std::log (0.5 * (1.0 + std::exp (-2.0 * d)));
                tail = h * (t * d + h * logCosh);
                break;
            }
            case SoftCurve::cubic:
            {
                if (d < 1.5)
                    tail = h * (t * d + h * (0.5 * d * d - (1.0 / 27.0) * d * d * d * d));
                else
                    tail = h * (t * 1.5 + h * (0.5 * 2.25 - (1.0 / 27.0) * 5.0625) + (d - 1.5));
                break;
            }
            case SoftCurve::arctan:
            {
                constexpr double halfPi = 1.57079632679489661923;
                constexpr double twoOverPi = 0.63661977236758134308;
                constexpr double invPi = 0.31830988618379067154;
                const double z = halfPi * d;
                const double integral = twoOverPi * (d * std::atan (z) - invPi * std::log (1.0 + z * z));
                tail = h * (t * d + h * integral);
                break;
            }
            case SoftCurve::quintic:
            {
                if (d < 1.25)
                    tail = h * (t * d + h * (0.5 * d * d - (256.0 / 18750.0) * d * d * d * d * d * d));
                else
                {
                    const double d6 = 1.25 * 1.25 * 1.25 * 1.25 * 1.25 * 1.25;
                    tail = h * (t * 1.25 + h * (0.5 * 1.5625 - (256.0 / 18750.0) * d6) + (d - 1.25));
                }
                break;
            }
        }
        return base + tail;
    }

    static double shapeAsymDouble (double x, double ceilingLin, bool softMode,
                                   double knee01, SoftCurve curve, double asymmetry) noexcept
    {
        const double a = clampDouble (asymmetry, -1.0, 1.0);
        const double cBase = std::max (1.0e-6, ceilingLin);
        const double cEff = (x >= 0.0) ? (cBase * (1.0 + 0.35 * a)) : (cBase * (1.0 - 0.35 * a));
        return cEff * unitShapeDouble (x / cEff, softMode, knee01, curve);
    }

    static double antiderivAsymDouble (double x, double ceilingLin, bool softMode,
                                       double knee01, SoftCurve curve, double asymmetry) noexcept
    {
        const double a = clampDouble (asymmetry, -1.0, 1.0);
        const double cBase = std::max (1.0e-6, ceilingLin);
        const double cEff = (x >= 0.0) ? (cBase * (1.0 + 0.35 * a)) : (cBase * (1.0 - 0.35 * a));
        return cEff * cEff * unitAntiderivDouble (x / cEff, softMode, knee01, curve);
    }

    static double shapeAdaa1 (double x, double ceilingLin, bool softMode, double knee01,
                              SoftCurve curve, double asymmetry, Adaa1State& state) noexcept
    {
        if (! std::isfinite (x))
            return 0.0;

        const double cBase = std::max (1.0e-6, ceilingLin);
        const double f1 = antiderivAsymDouble (x, cBase, softMode, knee01, curve, asymmetry);

        if (! state.primed)
        {
            state.prevX = x;
            state.prevF1 = f1;
            state.primed = true;
            return shapeAsymDouble (x, cBase, softMode, knee01, curve, asymmetry);
        }

        const double dx = x - state.prevX;
        double y = 0.0;
        const double eps = 1.0e-4 * std::max (1.0, cBase);
        if (std::abs (dx) < eps)
            y = shapeAsymDouble (0.5 * (x + state.prevX), cBase, softMode, knee01, curve, asymmetry);
        else
            y = (f1 - state.prevF1) / dx;

        state.prevX = x;
        state.prevF1 = f1;
        return std::isfinite (y) ? y : 0.0;
    }

    double sampleRate = 48000.0;
    LinearPhaseOversampler osL;
    LinearPhaseOversampler osR;
    Adaa1State adaaL;
    Adaa1State adaaR;
    Lr4Split bassL;
    Lr4Split bassR;
    std::array<float, delayRingSize> dryDelayL {};
    std::array<float, delayRingSize> dryDelayR {};
    std::array<float, delayRingSize> drivenDelayL {};
    std::array<float, delayRingSize> drivenDelayR {};
    std::array<float, delayRingSize> lowDelayL {};
    std::array<float, delayRingSize> lowDelayR {};
    std::size_t delayWriteIdx = 0;

    float curDriveLin = 1.0f;
    float curCeilingLin = 1.0f;
    float curOutputLin = 1.0f;
    float curMatchLin = 1.0f;
    bool primed = false;

    float lastClipRatioLin = 1.0f;
    float lastInPeakLin = 0.0f;
    float blockMaxInPeakLin = 0.0f;
    float blockMaxOutPeakLin = 0.0f;

    std::array<float, scopeCapacity> scopeInRing {};
    std::array<float, scopeCapacity> scopeOutRing {};
    std::atomic<std::size_t> scopeWriteIdx { 0u };
};

} // namespace j37dsp
