// =============================================================================
//  ParametricEq: 5-to-12-band double-precision RBJ biquad parametric equaliser
//  for Mix Box EQ insert slots (P6b).
//
//  Design contracts:
//    * Standalone C++20 header (zero JUCE GUI dependency, directly testable).
//    * 12 pre-allocated stereo bands, 5 permanent default bands, zero allocation
//      in process().
//    * Coefficient smoothing across blocks prevents clicks during high-Q drags.
//    * magnitudeDb(hz) evaluates the exact same RBJ coefficients used for audio,
//      so the plotted curve can never drift from the sound.
//    * Neutral bands + 0 dB outGain is a bit-exact pass-through.
// =============================================================================
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace mibox
{
    inline constexpr std::size_t maxEqBands = 12;
    inline constexpr std::size_t minEqBands = 5;

    enum class EqBandType : int
    {
        bell = 0,
        lowShelf = 1,
        highShelf = 2,
        highPass = 3,
        lowPass = 4,
        notch = 5
    };

    struct EqBandParams
    {
        float freqHz = 1000.0f;
        float gainDb = 0.0f;
        float q = 0.707f;
        EqBandType type = EqBandType::bell;
        bool enabled = true;
        float dynRangeDb = 0.0f;       // -18..+18 dB dynamic excursion (FabFilter Pro-Q style)
        float dynThresholdDb = -18.0f; // -60..0 dB sidechain trigger threshold
    };

    struct ParametricEqParams
    {
        std::array<EqBandParams, maxEqBands> bands {};
        int activeBands = static_cast<int> (minEqBands);
        float outGainDb = 0.0f;

        static ParametricEqParams makeDefault() noexcept
        {
            ParametricEqParams p {};
            p.activeBands = static_cast<int> (minEqBands);
            p.outGainDb = 0.0f;

            // Five permanent bands (neutral by default so flat = bit-exact bypass):
            p.bands[0] = { 30.0f,    0.0f, 0.707f, EqBandType::highPass,  false };
            p.bands[1] = { 80.0f,    0.0f, 0.707f, EqBandType::lowShelf,  true  };
            p.bands[2] = { 1200.0f,  0.0f, 1.400f, EqBandType::bell,      true  };
            p.bands[3] = { 8000.0f,  0.0f, 0.707f, EqBandType::highShelf, true  };
            p.bands[4] = { 18000.0f, 0.0f, 0.707f, EqBandType::lowPass,   false };

            for (std::size_t i = minEqBands; i < maxEqBands; ++i)
                p.bands[i] = { 1000.0f, 0.0f, 1.0f, EqBandType::bell, false };

            return p;
        }
    };

    struct EqBiquadCoeffs
    {
        double b0 = 1.0;
        double b1 = 0.0;
        double b2 = 0.0;
        double a1 = 0.0;
        double a2 = 0.0;

        static EqBiquadCoeffs identity() noexcept { return {}; }

        static EqBiquadCoeffs compute (EqBandType type, double sampleRate, double freqHz,
                                       double q, double gainDb) noexcept
        {
            if (sampleRate <= 0.0)
                return identity();

            constexpr double twoPi = 6.283185307179586476925286766559;
            const double maxFreq = std::min (20000.0, sampleRate * 0.45);
            const double clampedFreq = std::clamp (freqHz, 20.0, std::max (20.0, maxFreq));
            const double clampedQ = std::clamp (q, 0.1, 18.0);
            const double clampedGain = std::clamp (gainDb, -18.0, 18.0);

            const double w0 = twoPi * clampedFreq / sampleRate;
            const double cosW0 = std::cos (w0);
            const double sinW0 = std::sin (w0);
            const double alpha = sinW0 / (2.0 * clampedQ);
            const double A = std::pow (10.0, clampedGain / 40.0);

            double b0 = 1.0, b1 = 0.0, b2 = 0.0;
            double a0 = 1.0, a1 = 0.0, a2 = 0.0;

            switch (type)
            {
                case EqBandType::bell:
                    b0 = 1.0 + alpha * A;
                    b1 = -2.0 * cosW0;
                    b2 = 1.0 - alpha * A;
                    a0 = 1.0 + alpha / A;
                    a1 = -2.0 * cosW0;
                    a2 = 1.0 - alpha / A;
                    break;

                case EqBandType::lowShelf:
                {
                    const double sqrtA = std::sqrt (A);
                    const double twoSqrtAAlpha = 2.0 * sqrtA * alpha;
                    b0 = A * ((A + 1.0) - (A - 1.0) * cosW0 + twoSqrtAAlpha);
                    b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * cosW0);
                    b2 = A * ((A + 1.0) - (A - 1.0) * cosW0 - twoSqrtAAlpha);
                    a0 = (A + 1.0) + (A - 1.0) * cosW0 + twoSqrtAAlpha;
                    a1 = -2.0 * ((A - 1.0) + (A + 1.0) * cosW0);
                    a2 = (A + 1.0) + (A - 1.0) * cosW0 - twoSqrtAAlpha;
                    break;
                }

                case EqBandType::highShelf:
                {
                    const double sqrtA = std::sqrt (A);
                    const double twoSqrtAAlpha = 2.0 * sqrtA * alpha;
                    b0 = A * ((A + 1.0) + (A - 1.0) * cosW0 + twoSqrtAAlpha);
                    b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cosW0);
                    b2 = A * ((A + 1.0) + (A - 1.0) * cosW0 - twoSqrtAAlpha);
                    a0 = (A + 1.0) - (A - 1.0) * cosW0 + twoSqrtAAlpha;
                    a1 = 2.0 * ((A - 1.0) - (A + 1.0) * cosW0);
                    a2 = (A + 1.0) - (A - 1.0) * cosW0 - twoSqrtAAlpha;
                    break;
                }

                case EqBandType::highPass:
                    b0 = (1.0 + cosW0) * 0.5;
                    b1 = -(1.0 + cosW0);
                    b2 = (1.0 + cosW0) * 0.5;
                    a0 = 1.0 + alpha;
                    a1 = -2.0 * cosW0;
                    a2 = 1.0 - alpha;
                    break;

                case EqBandType::lowPass:
                    b0 = (1.0 - cosW0) * 0.5;
                    b1 = 1.0 - cosW0;
                    b2 = (1.0 - cosW0) * 0.5;
                    a0 = 1.0 + alpha;
                    a1 = -2.0 * cosW0;
                    a2 = 1.0 - alpha;
                    break;

                case EqBandType::notch:
                    b0 = 1.0;
                    b1 = -2.0 * cosW0;
                    b2 = 1.0;
                    a0 = 1.0 + alpha;
                    a1 = -2.0 * cosW0;
                    a2 = 1.0 - alpha;
                    break;
            }

            if (std::abs (a0) < 1.0e-18 || ! std::isfinite (a0))
                return identity();

            const double invA0 = 1.0 / a0;
            return { b0 * invA0, b1 * invA0, b2 * invA0, a1 * invA0, a2 * invA0 };
        }

        static EqBiquadCoeffs computeSidechain (EqBandType type, double sampleRate,
                                                double freqHz, double q) noexcept
        {
            if (sampleRate <= 0.0)
                return identity();

            constexpr double twoPi = 6.283185307179586476925286766559;
            const double maxFreq = std::min (20000.0, sampleRate * 0.45);
            const double clampedFreq = std::clamp (freqHz, 20.0, std::max (20.0, maxFreq));
            const double w0 = twoPi * clampedFreq / sampleRate;
            const double cosW0 = std::cos (w0);
            const double sinW0 = std::sin (w0);

            double b0 = 1.0, b1 = 0.0, b2 = 0.0;
            double a0 = 1.0, a1 = 0.0, a2 = 0.0;

            if (type == EqBandType::lowShelf)
            {
                const double alpha = sinW0 / (2.0 * 0.707);
                b0 = (1.0 - cosW0) * 0.5;
                b1 = 1.0 - cosW0;
                b2 = (1.0 - cosW0) * 0.5;
                a0 = 1.0 + alpha;
                a1 = -2.0 * cosW0;
                a2 = 1.0 - alpha;
            }
            else if (type == EqBandType::highShelf)
            {
                const double alpha = sinW0 / (2.0 * 0.707);
                b0 = (1.0 + cosW0) * 0.5;
                b1 = -(1.0 + cosW0);
                b2 = (1.0 + cosW0) * 0.5;
                a0 = 1.0 + alpha;
                a1 = -2.0 * cosW0;
                a2 = 1.0 - alpha;
            }
            else
            {
                // Constant 0 dB peak bandpass centered on the bell frequency.
                const double scQ = std::clamp (q, 0.5, 8.0);
                const double alpha = sinW0 / (2.0 * scQ);
                b0 = alpha;
                b1 = 0.0;
                b2 = -alpha;
                a0 = 1.0 + alpha;
                a1 = -2.0 * cosW0;
                a2 = 1.0 - alpha;
            }

            if (std::abs (a0) < 1.0e-18 || ! std::isfinite (a0))
                return identity();

            const double invA0 = 1.0 / a0;
            return { b0 * invA0, b1 * invA0, b2 * invA0, a1 * invA0, a2 * invA0 };
        }

        double magnitudeSquared (double hz, double sampleRate) const noexcept
        {
            if (sampleRate <= 0.0)
                return 1.0;
            constexpr double twoPi = 6.283185307179586476925286766559;
            const double w = twoPi * hz / sampleRate;
            const double cos1 = std::cos (w);
            const double sin1 = std::sin (w);
            const double cos2 = std::cos (2.0 * w);
            const double sin2 = std::sin (2.0 * w);

            const double numRe = b0 + b1 * cos1 + b2 * cos2;
            const double numIm = -(b1 * sin1 + b2 * sin2);
            const double denRe = 1.0 + a1 * cos1 + a2 * cos2;
            const double denIm = -(a1 * sin1 + a2 * sin2);

            const double num2 = numRe * numRe + numIm * numIm;
            const double den2 = denRe * denRe + denIm * denIm;
            return den2 > 1.0e-24 ? (num2 / den2) : 1.0;
        }
    };

    class ParametricEq
    {
    public:
        void prepare (double sampleRateIn) noexcept
        {
            sampleRate = sampleRateIn > 0.0 ? sampleRateIn : 48000.0;
            updateSmoothAlpha();
            reset();
            updateTargets (params, true);
        }

        /** Allocation-free sample-rate change (e.g. oversampling switch).
            Recomputes target coefficients without resetting filter states. */
        void setSampleRate (double sampleRateIn) noexcept
        {
            const double clamped = sampleRateIn > 0.0 ? sampleRateIn : 48000.0;
            if (std::abs (clamped - sampleRate) < 1.0)
                return;
            sampleRate = clamped;
            updateSmoothAlpha();
            updateTargets (params, false);
        }

        void reset() noexcept
        {
            for (auto& chStates : states)
                for (auto& s : chStates)
                    s = {};
            for (auto& ds : dynStates)
            {
                ds.scState[0] = {};
                ds.scState[1] = {};
                ds.env = 0.0;
                ds.dynSmoothDb = 0.0;
                ds.hopCounter = 0;
            }
            liveDynGainDb.fill (0.0f);
        }

        void setParams (const ParametricEqParams& next, bool snapImmediate = false) noexcept
        {
            params = next;
            params.activeBands = std::clamp (params.activeBands,
                                             static_cast<int> (minEqBands),
                                             static_cast<int> (maxEqBands));
            updateTargets (params, snapImmediate);
        }

        bool isFlat() const noexcept { return flatBypass; }

        void processBlock (float* const* channelData, int numChannels, int numSamples) noexcept
        {
            if (flatBypass || numChannels <= 0 || numSamples <= 0)
                return;

            const int chCount = std::min (numChannels, 2);
            const double alpha = smoothAlpha;
            bool anyBandStillActive = false;

            for (int b = 0; b < params.activeBands; ++b)
            {
                const auto bi = static_cast<std::size_t> (b);
                if (! bandActive[bi])
                    continue;

                auto cur = currentCoeffs[bi];
                auto tgt = targetCoeffs[bi];
                const bool targetIsIdentity = ! bandTargetEngaged[bi];
                auto& ds = dynStates[bi];

                if (ds.active)
                {
                    const auto& bp = params.bands[bi];
                    for (int i = 0; i < numSamples; ++i)
                    {
                        double scPeak = 0.0;
                        for (int ch = 0; ch < chCount; ++ch)
                        {
                            const double raw = static_cast<double> (channelData[ch][i]);
                            const double x = std::isfinite (raw) ? raw : 0.0;
                            auto& sst = ds.scState[static_cast<std::size_t> (ch)];
                            double sy = ds.scCoeffs.b0 * x + sst.z1;
                            if (! std::isfinite (sy))
                            {
                                sst = {};
                                sy = 0.0;
                            }
                            else
                            {
                                sst.z1 = flushDenorm (ds.scCoeffs.b1 * x - ds.scCoeffs.a1 * sy + sst.z2);
                                sst.z2 = flushDenorm (ds.scCoeffs.b2 * x - ds.scCoeffs.a2 * sy);
                            }
                            scPeak = std::max (scPeak, std::abs (sy));
                        }

                        const double eAlpha = scPeak > ds.env ? dynAttackAlpha : dynReleaseAlpha;
                        ds.env = flushDenorm (ds.env + (scPeak - ds.env) * eAlpha);
                        ++ds.hopCounter;
                        if (ds.hopCounter >= 16 || i == numSamples - 1)
                        {
                            ds.hopCounter = 0;
                            const double envDb = 20.0 * std::log10 (std::max (ds.env, 1.0e-6));
                            const double thresh = static_cast<double> (std::clamp (bp.dynThresholdDb, -60.0f, 0.0f));
                            constexpr double knee = 6.0;
                            constexpr double span = 18.0;
                            double over = 0.0;
                            const double d = envDb - thresh;
                            if (d <= -knee * 0.5)
                                over = 0.0;
                            else if (d < knee * 0.5)
                            {
                                const double t = (d + knee * 0.5) / knee;
                                over = 0.5 * knee * t * t;
                            }
                            else
                                over = d;

                            const double ratio01 = std::clamp (over / span, 0.0, 1.0);
                            const double appliedDyn = static_cast<double> (
                                std::clamp (bp.dynRangeDb, -18.0f, 18.0f)) * ratio01;
                            ds.dynSmoothDb = flushDenorm (ds.dynSmoothDb
                                                          + (appliedDyn - ds.dynSmoothDb) * dynHopAlpha);
                            liveDynGainDb[bi] = static_cast<float> (ds.dynSmoothDb);
                            const double effGain = std::clamp (static_cast<double> (bp.gainDb) + ds.dynSmoothDb,
                                                               -24.0, 24.0);
                            tgt = EqBiquadCoeffs::compute (bp.type, sampleRate, bp.freqHz, bp.q, effGain);
                            targetCoeffs[bi] = tgt;
                        }

                        cur.b0 += (tgt.b0 - cur.b0) * alpha;
                        cur.b1 += (tgt.b1 - cur.b1) * alpha;
                        cur.b2 += (tgt.b2 - cur.b2) * alpha;
                        cur.a1 += (tgt.a1 - cur.a1) * alpha;
                        cur.a2 += (tgt.a2 - cur.a2) * alpha;

                        for (int ch = 0; ch < chCount; ++ch)
                        {
                            auto& st = states[static_cast<std::size_t> (ch)][bi];
                            const double raw = static_cast<double> (channelData[ch][i]);
                            const double x = std::isfinite (raw) ? raw : 0.0;
                            double y = cur.b0 * x + st.z1;
                            if (! std::isfinite (y))
                            {
                                st = {};
                                y = 0.0;
                            }
                            else
                            {
                                st.z1 = flushDenorm (cur.b1 * x - cur.a1 * y + st.z2);
                                st.z2 = flushDenorm (cur.b2 * x - cur.a2 * y);
                            }
                            channelData[ch][i] = static_cast<float> (y);
                        }
                    }
                    currentCoeffs[bi] = cur;
                    anyBandStillActive = true;
                    continue;
                }

                for (int i = 0; i < numSamples; ++i)
                {
                    cur.b0 += (tgt.b0 - cur.b0) * alpha;
                    cur.b1 += (tgt.b1 - cur.b1) * alpha;
                    cur.b2 += (tgt.b2 - cur.b2) * alpha;
                    cur.a1 += (tgt.a1 - cur.a1) * alpha;
                    cur.a2 += (tgt.a2 - cur.a2) * alpha;

                    for (int ch = 0; ch < chCount; ++ch)
                    {
                        auto& st = states[static_cast<std::size_t> (ch)][bi];
                        const double raw = static_cast<double> (channelData[ch][i]);
                        const double x = std::isfinite (raw) ? raw : 0.0;
                        double y = cur.b0 * x + st.z1;
                        if (! std::isfinite (y))
                        {
                            st = {};
                            y = 0.0;
                        }
                        else
                        {
                            st.z1 = flushDenorm (cur.b1 * x - cur.a1 * y + st.z2);
                            st.z2 = flushDenorm (cur.b2 * x - cur.a2 * y);
                        }
                        channelData[ch][i] = static_cast<float> (y);
                    }
                }

                const bool converged = coeffsClose (cur, tgt);
                if (converged)
                {
                    currentCoeffs[bi] = tgt;
                    if (targetIsIdentity)
                    {
                        bandActive[bi] = false;
                        for (auto& chStates : states)
                            chStates[bi] = {};
                    }
                    else
                    {
                        anyBandStillActive = true;
                    }
                }
                else
                {
                    currentCoeffs[bi] = cur;
                    anyBandStillActive = true;
                }
            }

            if (std::abs (currentOutGain - targetOutGain) > 1.0e-7
                || std::abs (targetOutGain - 1.0) > 1.0e-7)
            {
                double g = currentOutGain;
                for (int i = 0; i < numSamples; ++i)
                {
                    g += (targetOutGain - g) * alpha;
                    const float gf = static_cast<float> (g);
                    for (int ch = 0; ch < chCount; ++ch)
                        channelData[ch][i] *= gf;
                }
                if (std::abs (targetOutGain - g) <= 1.0e-7)
                    g = targetOutGain;
                currentOutGain = g;
            }

            if (! anyBandStillActive
                && std::abs (targetOutGain - 1.0) < 1.0e-7
                && std::abs (currentOutGain - 1.0) < 1.0e-7)
            {
                flatBypass = true;
            }
        }

        double magnitudeDb (double hz) const noexcept
        {
            double mag2 = targetOutGain * targetOutGain;
            for (int b = 0; b < params.activeBands; ++b)
            {
                const auto bi = static_cast<std::size_t> (b);
                if (bandTargetEngaged[bi])
                    mag2 *= targetCoeffs[bi].magnitudeSquared (hz, sampleRate);
            }
            return 10.0 * std::log10 (std::max (mag2, 1.0e-12));
        }

        double magnitudeDbWithDyn (double hz, const std::array<float, maxEqBands>& dynOffsetsDb) const noexcept
        {
            double mag2 = targetOutGain * targetOutGain;
            for (int b = 0; b < params.activeBands; ++b)
            {
                const auto bi = static_cast<std::size_t> (b);
                const auto& bp = params.bands[bi];
                if (! bp.enabled)
                    continue;
                const bool hasGain = (bp.type == EqBandType::bell
                                      || bp.type == EqBandType::lowShelf
                                      || bp.type == EqBandType::highShelf);
                if (! hasGain)
                {
                    mag2 *= EqBiquadCoeffs::compute (bp.type, sampleRate, bp.freqHz, bp.q, 0.0)
                                .magnitudeSquared (hz, sampleRate);
                    continue;
                }
                const double effGain = std::clamp (static_cast<double> (bp.gainDb)
                                                   + static_cast<double> (dynOffsetsDb[bi]),
                                                   -24.0, 24.0);
                if (std::abs (effGain) < 1.0e-4)
                    continue;
                mag2 *= EqBiquadCoeffs::compute (bp.type, sampleRate, bp.freqHz, bp.q, effGain)
                            .magnitudeSquared (hz, sampleRate);
            }
            return 10.0 * std::log10 (std::max (mag2, 1.0e-12));
        }

        float getLiveDynGainDb (std::size_t band) const noexcept
        {
            return band < maxEqBands ? liveDynGainDb[band] : 0.0f;
        }

        const std::array<float, maxEqBands>& getLiveDynGainDb() const noexcept
        {
            return liveDynGainDb;
        }

        double getSampleRate() const noexcept { return sampleRate; }

    private:
        struct BiquadState
        {
            double z1 = 0.0;
            double z2 = 0.0;
        };

        struct DynBandState
        {
            EqBiquadCoeffs scCoeffs {};
            std::array<BiquadState, 2> scState {};
            double env = 0.0;
            double dynSmoothDb = 0.0;
            int hopCounter = 0;
            bool active = false;
        };

        static double flushDenorm (double v) noexcept
        {
            return (std::abs (v) < 1.0e-20) ? 0.0 : v;
        }

        static bool coeffsClose (const EqBiquadCoeffs& a, const EqBiquadCoeffs& b) noexcept
        {
            constexpr double eps = 1.0e-6;
            return std::abs (a.b0 - b.b0) < eps
                   && std::abs (a.b1 - b.b1) < eps
                   && std::abs (a.b2 - b.b2) < eps
                   && std::abs (a.a1 - b.a1) < eps
                   && std::abs (a.a2 - b.a2) < eps;
        }

        void updateSmoothAlpha() noexcept
        {
            // 2 ms time constant keeps biquad coefficient ramps smooth and click-free
            // while avoiding the long flat dead zone caused by linear interpolation of
            // resonant RBJ coefficients.
            smoothAlpha = 1.0 - std::exp (-1.0 / (0.002 * sampleRate));
            dynAttackAlpha = 1.0 - std::exp (-1.0 / (0.010 * sampleRate));
            dynReleaseAlpha = 1.0 - std::exp (-1.0 / (0.100 * sampleRate));
            dynHopAlpha = 1.0 - std::exp (-16.0 / (0.015 * sampleRate));
        }

        static bool isBandNeutral (const EqBandParams& b) noexcept
        {
            if (! b.enabled)
                return true;
            if (b.type == EqBandType::bell
                || b.type == EqBandType::lowShelf
                || b.type == EqBandType::highShelf)
                return std::abs (b.gainDb) < 1.0e-4f && std::abs (b.dynRangeDb) < 1.0e-4f;
            return false;
        }

        void updateTargets (const ParametricEqParams& next, bool snapImmediate) noexcept
        {
            bool anyBand = false;
            for (std::size_t i = 0; i < maxEqBands; ++i)
            {
                const bool inRange = static_cast<int> (i) < next.activeBands;
                const bool engaged = inRange && ! isBandNeutral (next.bands[i]);
                bandTargetEngaged[i] = engaged;
                const bool hasGain = (next.bands[i].type == EqBandType::bell
                                      || next.bands[i].type == EqBandType::lowShelf
                                      || next.bands[i].type == EqBandType::highShelf);
                const bool dynOn = engaged && hasGain && std::abs (next.bands[i].dynRangeDb) >= 0.01f;
                auto& ds = dynStates[i];
                ds.active = dynOn;
                if (dynOn)
                {
                    ds.scCoeffs = EqBiquadCoeffs::computeSidechain (
                        next.bands[i].type, sampleRate, next.bands[i].freqHz, next.bands[i].q);
                }
                else
                {
                    ds.dynSmoothDb = 0.0;
                    ds.env = 0.0;
                    ds.hopCounter = 0;
                    ds.scState[0] = {};
                    ds.scState[1] = {};
                    liveDynGainDb[i] = 0.0f;
                }

                const double baseGain = hasGain
                    ? std::clamp (static_cast<double> (next.bands[i].gainDb) + ds.dynSmoothDb, -24.0, 24.0)
                    : 0.0;
                targetCoeffs[i] = engaged
                    ? EqBiquadCoeffs::compute (next.bands[i].type, sampleRate,
                                               next.bands[i].freqHz, next.bands[i].q,
                                               baseGain)
                    : EqBiquadCoeffs::identity();
                if (snapImmediate)
                {
                    currentCoeffs[i] = targetCoeffs[i];
                    bandActive[i] = engaged;
                    if (! engaged)
                        for (auto& chStates : states)
                            chStates[i] = {};
                }
                else if (engaged || ! coeffsClose (currentCoeffs[i], targetCoeffs[i]))
                {
                    bandActive[i] = true;
                }
                else
                {
                    bandActive[i] = false;
                    for (auto& chStates : states)
                        chStates[i] = {};
                }
                anyBand = anyBand || bandActive[i];
            }

            const double clampedOutDb = std::clamp (static_cast<double> (next.outGainDb), -12.0, 12.0);
            targetOutGain = std::abs (clampedOutDb) < 1.0e-4
                                ? 1.0
                                : std::pow (10.0, clampedOutDb / 20.0);
            if (snapImmediate)
                currentOutGain = targetOutGain;

            flatBypass = ! anyBand && std::abs (clampedOutDb) < 1.0e-4
                         && std::abs (currentOutGain - 1.0) < 1.0e-7;
        }

        double sampleRate = 48000.0;
        double smoothAlpha = 0.0017;
        double dynAttackAlpha = 0.002;
        double dynReleaseAlpha = 0.0002;
        double dynHopAlpha = 0.022;
        ParametricEqParams params = ParametricEqParams::makeDefault();
        std::array<bool, maxEqBands> bandActive {};
        std::array<bool, maxEqBands> bandTargetEngaged {};
        std::array<EqBiquadCoeffs, maxEqBands> currentCoeffs {};
        std::array<EqBiquadCoeffs, maxEqBands> targetCoeffs {};
        std::array<std::array<BiquadState, maxEqBands>, 2> states {};
        std::array<DynBandState, maxEqBands> dynStates {};
        std::array<float, maxEqBands> liveDynGainDb {};
        double currentOutGain = 1.0;
        double targetOutGain = 1.0;
        bool flatBypass = true;
    };
}
