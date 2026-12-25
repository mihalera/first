// =============================================================================
//  The scalar math the DSP blocks call.
//
//  Routed through chowdsp's polynomial approximations when the library is in the
//  build, and through std:: when it is not. This is the first piece of the engine
//  to move out of PluginProcessor.h, so the convention the rest of Source/DSP/
//  follows is stated once here:
//
//    - One concern per header, and the header includes what it needs. The stages
//      are measured by the harnesses under tests/, which compile the shipping text
//      against a small stand-in for JUCE - so a header must not, itself, pull in
//      JUCE. What it may rely on is the handful of juce:: helpers its includer has
//      already declared: inside the plugin that is PluginProcessor.h (its module headers),
//      and under tests/*/run.sh it is the harness's shim.h.
//    - The chowdsp availability macro is decided by PluginProcessor.h, which owns
//      the conditional include of the library itself. Undefined means 0, which is
//      what makes the harnesses measure the std:: branch below - the same numbers
//      the shipping build produced before the bridge existed.
// =============================================================================
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#if ! defined (J37_HAS_CHOWDSP_MATH)
    #define J37_HAS_CHOWDSP_MATH 0
#endif

//==============================================================================
/**
    The scalar math the DSP blocks call, routed through chowdsp's polynomial
    approximations when they are available.

    These exist as named functions rather than direct std::exp / std::sqrt calls
    for one reason: the hot paths below are PER SAMPLE, and the two glue
    detectors plus the two loudness meters call them millions of times a second
    at 8x oversampling. Putting the swap in one place per operation keeps the
    decision greppable and keeps the fallback honest - every function here is
    the exact std:: implementation when chowdsp is not in the build, so the DSP
    regression harness (which never sees chowdsp) measures the same numbers the
    shipping build produced before this change.

    What the approximations cost: chowdsp's polynomial exp and log are accurate to
    roughly 1e-4 over the ranges a one-pole coefficient and a dB readout need, which
    is far below the threshold where a 20 ms ramp's shape or a meter digit is
    audible. Neither is a change to the sound; both are a change to how much of the
    CPU the meters and detectors consume.

    On sqrt: chowdsp has no scalar sqrt approximation - only Math::rsqrt, which is
    a reciprocal and would need a division to undo. There is no version of that
    trade worth making here, so sqrt stays std::sqrt. It is listed in the bridge
    anyway so every scalar op the hot paths use has one place to look.
*/
#if J37_HAS_CHOWDSP_MATH
namespace j37math
{
    inline float exp (float x) noexcept   { return chowdsp::PowApprox::exp (x); }
    inline float sqrt (float x) noexcept  { return std::sqrt (x); }
    inline float log10 (float x) noexcept { return chowdsp::LogApprox::log10 (x); }
}
#else
namespace j37math
{
    inline float exp (float x) noexcept   { return std::exp (x); }
    inline float sqrt (float x) noexcept  { return std::sqrt (x); }
    inline float log10 (float x) noexcept { return std::log10 (x); }
}
#endif

namespace j37math
{
    /** Branchless IEEE-754 log2(x) polynomial (< 1e-6 error for x >= 1e-30). */
    inline float fastLog2 (float x) noexcept
    {
        const float clamped = std::max (x, 1.0e-30f);
        std::uint32_t bits = 0u;
        std::memcpy (&bits, &clamped, sizeof (bits));
        int e = static_cast<int> ((bits >> 23) & 0xffu) - 127;
        std::uint32_t mBits = (bits & 0x007fffffu) | 0x3f800000u;
        if (mBits >= 0x3fb504f3u) // >= sqrt(2)
        {
            mBits -= 0x00800000u;
            ++e;
        }
        float m = 1.0f;
        std::memcpy (&m, &mBits, sizeof (m));
        const float u = (m - 1.0f) / (m + 1.0f);
        const float u2 = u * u;
        return static_cast<float> (e)
             + 2.8853900817779268f * u
                   * (1.0f + u2 * (0.33333333f + u2 * (0.2f + u2 * 0.14285714f)));
    }

    /** Branchless IEEE-754 2^x polynomial (< 2e-5 relative error). */
    inline float fastExp2 (float x) noexcept
    {
        const float clamped = std::clamp (x, -126.0f, 126.0f);
        const float shifted = clamped + 128.0f;
        const int ni = static_cast<int> (shifted);
        const int n = ni - 128;
        const float f = shifted - static_cast<float> (ni);
        const float p = 1.0f
                      + f * (0.69314718f
                             + f * (0.24022651f
                                    + f * (0.05550411f
                                           + f * (0.00961813f + f * 0.00150407f))));
        const std::uint32_t bits = static_cast<std::uint32_t> (n + 127) << 23;
        float scale = 1.0f;
        std::memcpy (&scale, &bits, sizeof (scale));
        return p * scale;
    }

    /** Linear amplitude to decibels (20 * log10), zero libm calls. */
    inline float fastGainToDb (float lin, float floorDb = -100.0f) noexcept
    {
        if (lin <= 1.0e-10f)
            return floorDb;
        return std::max (floorDb, 6.020599913279624f * fastLog2 (lin));
    }

    /** Mean-square / power to decibels (10 * log10), zero libm calls. */
    inline float fastPowerToDb (float power, float floorDb = -100.0f) noexcept
    {
        if (power <= 1.0e-20f)
            return floorDb;
        return std::max (floorDb, 3.010299956639812f * fastLog2 (power));
    }

    /** Decibels to linear amplitude (10^(dB/20)), zero libm calls. */
    inline float fastDbToGain (float db) noexcept
    {
        return fastExp2 (db * 0.16609640474436812f);
    }

    /** Monotonic Padé [7/6] tanh approximation (< 1e-6 error on |x| <= 3). */
    inline float fastTanh (float x) noexcept
    {
        if (x >= 4.5f)
            return 1.0f;
        if (x <= -4.5f)
            return -1.0f;
        const float x2 = x * x;
        const float x4 = x2 * x2;
        const float num = x * (135135.0f + x2 * (17325.0f + x2 * 378.0f) + x4 * x2);
        const float den = 135135.0f + x2 * (62370.0f + x2 * 3150.0f) + x4 * x2 * 28.0f;
        return std::clamp (num / den, -1.0f, 1.0f);
    }

    /** Fast atan(x) polynomial with reciprocal identity for |x| > 1. */
    inline float fastAtan (float x) noexcept
    {
        const float a = std::abs (x);
        const float r = (a <= 1.0f) ? a : (1.0f / a);
        const float r2 = r * r;
        const float p = r
                      * (0.99997726f
                         + r2 * (-0.33262347f
                                 + r2 * (0.19354346f
                                         + r2 * (-0.11643287f
                                                 + r2 * (0.05265332f - r2 * 0.01172120f)))));
        const float mag = (a <= 1.0f) ? p : (1.5707963267948966f - p);
        return x < 0.0f ? -mag : mag;
    }
} // namespace j37math
