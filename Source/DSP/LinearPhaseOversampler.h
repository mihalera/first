// =============================================================================
//  Linear-phase FIR half-band oversampler (1x / 2x / 4x / 8x / 16x).
//
//  Designed for local oversampling inside nonlinear modules (Clipper,
//  Saturation) where exact integer latency at the base sample rate is needed
//  for phase-aligned MIX, DELTA, and multiband splits.
//
//  Real-time safe: fixed-size std::array delay lines, zero heap allocations,
//  zero locks, zero libm calls in processSample(). Coefficients are computed
//  once per stage using a Kaiser-windowed sinc (beta = 9.5).
// =============================================================================
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace j37dsp
{

namespace linearPhaseDetail
{
inline double besselI0 (double x) noexcept
{
    const double ax = std::abs (x);
    double sum = 1.0;
    double term = 1.0;
    const double halfX = 0.5 * ax;
    const double halfXSq = halfX * halfX;
    for (int k = 1; k <= 25; ++k)
    {
        term *= halfXSq / static_cast<double> (k * k);
        sum += term;
        if (term < 1.0e-15 * sum)
            break;
    }
    return sum;
}
} // namespace linearPhaseDetail

template <std::size_t HalfTaps>
class HalfBandFirStage
{
public:
    static_assert (HalfTaps >= 2, "HalfBandFirStage requires at least 2 half-taps");

    static constexpr std::size_t delaySamples = 2 * HalfTaps - 1;

    explicit HalfBandFirStage (double beta = 9.5) noexcept
    {
        constexpr double pi = 3.14159265358979323846;
        const double maxOffset = static_cast<double> (2 * HalfTaps - 1);
        const double i0Beta = linearPhaseDetail::besselI0 (beta);

        std::array<double, HalfTaps> raw {};
        double sum = 0.0;
        for (std::size_t j = 0; j < HalfTaps; ++j)
        {
            const double k = static_cast<double> (2 * j + 1);
            const double sinc = std::sin (pi * 0.5 * k) / (pi * k);
            const double r = k / maxOffset;
            const double arg = std::max (0.0, 1.0 - r * r);
            const double win = linearPhaseDetail::besselI0 (beta * std::sqrt (arg)) / i0Beta;
            raw[j] = sinc * win;
            sum += raw[j];
        }

        // Exact unity DC gain: 0.5 center tap + 2 * sum(c) == 1.0.
        const double scale = (std::abs (sum) > 1.0e-15) ? (0.25 / sum) : 0.0;
        for (std::size_t j = 0; j < HalfTaps; ++j)
        {
            downCoeffs[j] = static_cast<float> (raw[j] * scale);
            upCoeffs[j] = static_cast<float> (2.0 * raw[j] * scale);
        }

        reset();
    }

    void reset() noexcept
    {
        upHist.fill (0.0f);
        downEvenHist.fill (0.0f);
        downOddHist.fill (0.0f);
    }

    void upsample (float x, float& yEven, float& yOdd) noexcept
    {
        for (std::size_t i = 2 * HalfTaps - 1; i > 0; --i)
            upHist[i] = upHist[i - 1];
        upHist[0] = x;

        float sum = 0.0f;
        for (std::size_t j = 0; j < HalfTaps; ++j)
            sum += upCoeffs[j] * (upHist[HalfTaps - 1 - j] + upHist[HalfTaps + j]);

        yEven = sum;
        yOdd = upHist[HalfTaps - 1];
    }

    float downsample (float yEven, float yOdd) noexcept
    {
        for (std::size_t i = 2 * HalfTaps - 1; i > 0; --i)
            downEvenHist[i] = downEvenHist[i - 1];
        downEvenHist[0] = yEven;

        for (std::size_t i = HalfTaps; i > 0; --i)
            downOddHist[i] = downOddHist[i - 1];
        downOddHist[0] = yOdd;

        float evenSum = 0.0f;
        for (std::size_t j = 0; j < HalfTaps; ++j)
            evenSum += downCoeffs[j] * (downEvenHist[HalfTaps - 1 - j] + downEvenHist[HalfTaps + j]);

        return 0.5f * downOddHist[HalfTaps] + evenSum;
    }

private:
    std::array<float, HalfTaps> upCoeffs {};
    std::array<float, HalfTaps> downCoeffs {};
    std::array<float, 2 * HalfTaps> upHist {};
    std::array<float, 2 * HalfTaps> downEvenHist {};
    std::array<float, HalfTaps + 1> downOddHist {};
};

class LinearPhaseOversampler
{
public:
    enum class Factor : int
    {
        x1 = 0,
        x2 = 1,
        x4 = 2,
        x8 = 3,
        x16 = 4
    };

    static constexpr int maxLatencySamples = 42;

    static constexpr int latencySamples (Factor factor) noexcept
    {
        switch (factor)
        {
            case Factor::x1:  return 0;
            case Factor::x2:  return 31;
            case Factor::x4:  return 39;
            case Factor::x8:  return 41;
            case Factor::x16: return 42;
        }
        return 0;
    }

    static constexpr int factorMultiplier (Factor factor) noexcept
    {
        switch (factor)
        {
            case Factor::x1:  return 1;
            case Factor::x2:  return 2;
            case Factor::x4:  return 4;
            case Factor::x8:  return 8;
            case Factor::x16: return 16;
        }
        return 1;
    }

    LinearPhaseOversampler() noexcept
        : stage1 (9.5),
          stage2 (9.5),
          stage3 (9.5),
          stage4 (9.5)
    {
    }

    void reset() noexcept
    {
        stage1.reset();
        stage2.reset();
        stage3.reset();
        stage4.reset();
        pad2 = 0.0f;
        pad3 = 0.0f;
        pad4 = 0.0f;
    }

    template <typename Fn>
    float processSample (float x, Factor factor, Fn&& fn) noexcept
    {
        if (factor == Factor::x1)
            return fn (x);

        float e1 = 0.0f, o1 = 0.0f;
        stage1.upsample (x, e1, o1);

        if (factor == Factor::x2)
        {
            return stage1.downsample (fn (e1), fn (o1));
        }

        float p1 = processStage2 (e1, factor, fn);
        float p2 = processStage2 (o1, factor, fn);
        // 1 sub-sample pad aligns odd inner round-trip delay to an even 2x lag.
        const float outE = pad2;
        const float outO = p1;
        pad2 = p2;
        return stage1.downsample (outE, outO);
    }

private:
    template <typename Fn>
    float processStage2 (float x, Factor factor, Fn&& fn) noexcept
    {
        float e2 = 0.0f, o2 = 0.0f;
        stage2.upsample (x, e2, o2);

        if (factor == Factor::x4)
            return stage2.downsample (fn (e2), fn (o2));

        float p1 = processStage3 (e2, factor, fn);
        float p2 = processStage3 (o2, factor, fn);
        const float outE = pad3;
        const float outO = p1;
        pad3 = p2;
        return stage2.downsample (outE, outO);
    }

    template <typename Fn>
    float processStage3 (float x, Factor factor, Fn&& fn) noexcept
    {
        float e3 = 0.0f, o3 = 0.0f;
        stage3.upsample (x, e3, o3);

        if (factor == Factor::x8)
            return stage3.downsample (fn (e3), fn (o3));

        float p1 = processStage4 (e3, fn);
        float p2 = processStage4 (o3, fn);
        const float outE = pad4;
        const float outO = p1;
        pad4 = p2;
        return stage3.downsample (outE, outO);
    }

    template <typename Fn>
    float processStage4 (float x, Fn&& fn) noexcept
    {
        float e4 = 0.0f, o4 = 0.0f;
        stage4.upsample (x, e4, o4);
        return stage4.downsample (fn (e4), fn (o4));
    }

    HalfBandFirStage<16> stage1;
    HalfBandFirStage<8> stage2;
    HalfBandFirStage<4> stage3;
    HalfBandFirStage<4> stage4;
    float pad2 = 0.0f;
    float pad3 = 0.0f;
    float pad4 = 0.0f;
};

} // namespace j37dsp
