// =============================================================================
//  STEREO CONTROL — multiband stereo width, double LR4 bass-mono crossover,
//  safe stereo imager (minimum correlation guard), and correlation meter.
//
//  Real-time safe: zero allocations, zero locks, zero per-sample transcendentals.
//  Bit-exact passthrough (0.0 sample diff) when neutral.
// =============================================================================
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace j37dsp
{

class StereoControl
{
public:
    struct Settings
    {
        float lowWidth = 1.0f;        // 0..2 (multiband)
        float midWidth = 1.0f;        // 0..2 (single-band width or multiband mid)
        float highWidth = 1.0f;       // 0..2 (multiband)
        float lowSplitHz = 250.0f;
        float highSplitHz = 3500.0f;
        float bassMonoHz = 0.0f;      // 0 = off, else 20..400 Hz
        bool multiband = false;
        float minCorrelation = -1.0f; // -1 = guard off, else [-0.99..+1]
    };

    struct BlockCoeffs
    {
        double lowSplitG = 0.0;
        double highSplitG = 0.0;
        double bassMonoG = 0.0;
        float smoothAlpha = 0.002f;
        float corrAlpha = 0.0002f;
        bool bassMonoActive = false;
        bool safeGuardActive = false;
        bool isNeutral = true;
    };

    void prepare (double sr) noexcept
    {
        sampleRate = std::max (8000.0, sr);
        reset();
    }

    void reset() noexcept
    {
        for (auto& c : crossovers)
            c.reset();
        bassCrossovers[0].reset();
        bassCrossovers[1].reset();
        curLowW = 1.0f;
        curMidW = 1.0f;
        curHighW = 1.0f;
        safeSideScale = 1.0f;
        primed = false;
        corrLR = 0.0;
        corrLL = 0.0;
        corrRR = 0.0;
        lastCorrelation = 1.0f;
    }

    static BlockCoeffs computeBlockCoeffs (double sr, const Settings& s) noexcept
    {
        constexpr double pi = 3.14159265358979323846;
        const double rate = std::max (8000.0, sr);
        const float rateF = static_cast<float> (rate);

        BlockCoeffs c;
        const double lowFc = std::min (static_cast<double> (std::clamp (s.lowSplitHz, 40.0f, 2000.0f)),
                                       rate * 0.40);
        const double highFc = std::min (
            std::max (lowFc * 1.5, static_cast<double> (std::clamp (s.highSplitHz, 500.0f, 16000.0f))),
            rate * 0.42);
        c.lowSplitG = std::tan (pi * lowFc / rate);
        c.highSplitG = std::tan (pi * highFc / rate);

        if (s.bassMonoHz >= 20.0f)
        {
            const double bmFc = std::min (static_cast<double> (std::clamp (s.bassMonoHz, 20.0f, 400.0f)),
                                          rate * 0.40);
            c.bassMonoG = std::tan (pi * bmFc / rate);
            c.bassMonoActive = true;
        }

        c.smoothAlpha = std::clamp (1.0f - std::exp (-1.0f / (rateF * 0.015f)), 0.0f, 1.0f);
        c.corrAlpha = std::clamp (1.0f - std::exp (-1.0f / (rateF * 0.100f)), 0.0f, 1.0f);
        c.safeGuardActive = s.minCorrelation > -0.99f;

        const bool widthNeutral = ! s.multiband
                                      ? (std::abs (s.midWidth - 1.0f) < 1.0e-5f)
                                      : (std::abs (s.lowWidth - 1.0f) < 1.0e-5f
                                         && std::abs (s.midWidth - 1.0f) < 1.0e-5f
                                         && std::abs (s.highWidth - 1.0f) < 1.0e-5f);
        c.isNeutral = widthNeutral && ! c.bassMonoActive && ! c.safeGuardActive && ! s.multiband;
        return c;
    }

    void processFrame (float& left, float& right, int numChannels,
                       const Settings& s, const BlockCoeffs& c) noexcept
    {
        const float inL = std::isfinite (left) ? left : 0.0f;
        const float inR = (numChannels >= 2) ? (std::isfinite (right) ? right : 0.0f) : inL;

        // Always update phase correlation meter cleanly.
        const double dl = static_cast<double> (inL);
        const double dr = static_cast<double> (inR);
        const double ca = static_cast<double> (c.corrAlpha);
        corrLR += ca * (dl * dr - corrLR);
        corrLL += ca * (dl * dl - corrLL);
        corrRR += ca * (dr * dr - corrRR);
        if (std::abs (corrLR) < 1.0e-22) corrLR = 0.0;
        if (corrLL < 1.0e-22) corrLL = 0.0;
        if (corrRR < 1.0e-22) corrRR = 0.0;

        const double denom = std::sqrt (corrLL * corrRR);
        if (denom > 1.0e-12)
            lastCorrelation = static_cast<float> (std::clamp (corrLR / denom, -1.0, 1.0));
        else
            lastCorrelation = 1.0f;

        if (numChannels < 2)
            return;

        if (c.isNeutral
            && (! primed
                || (std::abs (curMidW - 1.0f) < 1.0e-5f
                    && std::abs (safeSideScale - 1.0f) < 1.0e-5f)))
        {
            curLowW = curMidW = curHighW = 1.0f;
            safeSideScale = 1.0f;
            primed = true;
            return;
        }

        const float tgtLowW = std::clamp (s.lowWidth, 0.0f, 2.0f);
        const float tgtMidW = std::clamp (s.midWidth, 0.0f, 2.0f);
        const float tgtHighW = std::clamp (s.highWidth, 0.0f, 2.0f);

        if (! primed)
        {
            curLowW = tgtLowW;
            curMidW = tgtMidW;
            curHighW = tgtHighW;
            primed = true;
        }
        else
        {
            curLowW += c.smoothAlpha * (tgtLowW - curLowW);
            curMidW += c.smoothAlpha * (tgtMidW - curMidW);
            curHighW += c.smoothAlpha * (tgtHighW - curHighW);
        }

        // Safe stereo imager: smoothly rein in Side when correlation drops below target.
        float targetSafeScale = 1.0f;
        if (c.safeGuardActive && lastCorrelation < s.minCorrelation)
        {
            const float deficit = std::clamp (s.minCorrelation - lastCorrelation, 0.0f, 2.0f);
            targetSafeScale = std::clamp (1.0f - deficit * 0.75f, 0.0f, 1.0f);
        }
        safeSideScale += c.smoothAlpha * (targetSafeScale - safeSideScale);

        double outL = dl;
        double outR = dr;

        if (s.multiband)
        {
            double loL = 0.0, hiL = 0.0, loR = 0.0, hiR = 0.0;
            crossovers[0].splitLr4 (dl, c.lowSplitG, loL, hiL);
            crossovers[1].splitLr4 (dr, c.lowSplitG, loR, hiR);

            double midL = 0.0, highL = 0.0, midR = 0.0, highR = 0.0;
            crossovers[0].splitLr4High (hiL, c.highSplitG, midL, highL);
            crossovers[1].splitLr4High (hiR, c.highSplitG, midR, highR);

            const double loApL = crossovers[0].allpass (loL, c.highSplitG);
            const double loApR = crossovers[1].allpass (loR, c.highSplitG);

            auto widen = [&] (double& bL, double& bR, float w) noexcept
            {
                const double m = 0.5 * (bL + bR);
                const double sd = 0.5 * (bL - bR) * static_cast<double> (w * safeSideScale);
                bL = m + sd;
                bR = m - sd;
            };

            double b0L = loApL, b0R = loApR;
            widen (b0L, b0R, curLowW);
            widen (midL, midR, curMidW);
            widen (highL, highR, curHighW);
            outL = b0L + midL + highL;
            outR = b0R + midR + highR;
        }
        else
        {
            const double m = 0.5 * (dl + dr);
            const double sd = 0.5 * (dl - dr) * static_cast<double> (curMidW * safeSideScale);
            outL = m + sd;
            outR = m - sd;
        }

        if (c.bassMonoActive)
        {
            // Keep M phase-matched via allpass (LP4 + HP4 = AP2) while zeroing S below bassMonoHz.
            const double m = 0.5 * (outL + outR);
            const double sd = 0.5 * (outL - outR);
            double sLo = 0.0, sHi = 0.0;
            bassCrossovers[0].splitLr4 (sd, c.bassMonoG, sLo, sHi);
            const double mAp = bassCrossovers[1].allpass (m, c.bassMonoG);
            (void) sLo;
            outL = mAp + sHi;
            outR = mAp - sHi;
        }

        left = static_cast<float> (outL);
        right = static_cast<float> (outR);
    }

    float getCorrelation() const noexcept { return lastCorrelation; }

private:
    struct Bw2Svf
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

        double processAllpass (double x, double g) noexcept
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
            return x - 2.0 * k * v1;
        }
    };

    struct ChannelCrossover
    {
        Bw2Svf lp1a, lp1b, hp1a, hp1b;
        Bw2Svf lp2a, lp2b, hp2a, hp2b;
        Bw2Svf ap;

        void reset() noexcept
        {
            lp1a.reset(); lp1b.reset(); hp1a.reset(); hp1b.reset();
            lp2a.reset(); lp2b.reset(); hp2a.reset(); hp2b.reset();
            ap.reset();
        }

        void splitLr4 (double x, double g, double& lo, double& hi) noexcept
        {
            double l1 = 0.0, dummy = 0.0, h1 = 0.0;
            lp1a.process (x, g, l1, dummy);
            lp1b.process (l1, g, lo, dummy);
            hp1a.process (x, g, dummy, h1);
            hp1b.process (h1, g, dummy, hi);
        }

        void splitLr4High (double x, double g, double& lo, double& hi) noexcept
        {
            double l1 = 0.0, dummy = 0.0, h1 = 0.0;
            lp2a.process (x, g, l1, dummy);
            lp2b.process (l1, g, lo, dummy);
            hp2a.process (x, g, dummy, h1);
            hp2b.process (h1, g, dummy, hi);
        }

        double allpass (double x, double g) noexcept
        {
            return ap.processAllpass (x, g);
        }
    };

    double sampleRate = 48000.0;
    std::array<ChannelCrossover, 2> crossovers {};
    std::array<ChannelCrossover, 2> bassCrossovers {};
    float curLowW = 1.0f;
    float curMidW = 1.0f;
    float curHighW = 1.0f;
    float safeSideScale = 1.0f;
    bool primed = false;
    double corrLR = 0.0;
    double corrLL = 0.0;
    double corrRR = 0.0;
    float lastCorrelation = 1.0f;
};

} // namespace j37dsp
