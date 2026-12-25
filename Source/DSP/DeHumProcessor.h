// =============================================================================
//  DeHumProcessor: mains hum notch bank (50/60 Hz + harmonics 1..8) with
//  depth cap, adaptive fine pitch tracking (+/- 2.0 Hz via Goertzel probes),
//  and DELTA removed-signal audition (Stage 5a).
//
//  Header-only, zero JUCE dependency, zero heap allocation, zero hot-loop libm.
// =============================================================================
#pragma once

#include "J37Math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace j37dsp
{
    class DeHumProcessor
    {
    public:
        static constexpr std::size_t maxHarmonics = 8;

        struct Settings
        {
            float baseFreqHz = 50.0f;
            int harmonics = 6;
            float amount01 = 0.0f;
            float maxDepthDb = 24.0f;
            float q = 28.0f;
            bool adaptiveTracking = true;
            bool deltaListen = false;
        };

        void prepare (double sampleRateIn) noexcept
        {
            sampleRate = sampleRateIn > 1.0 ? sampleRateIn : 48000.0;
            cachedBaseFreq = -1.0f;
            cachedHarmonics = -1;
            cachedDepthDb = -1.0f;
            cachedQ = -1.0f;
            trackedFreqHz = 50.0f;
            reset();
        }

        void reset() noexcept
        {
            for (std::size_t h = 0; h < maxHarmonics; ++h)
            {
                states[0][h].reset();
                states[1][h].reset();
            }
            for (std::size_t p = 0; p < 3; ++p)
            {
                probeS1[p] = 0.0;
                probeS2[p] = 0.0;
            }
            probeCount = 0;
            trackedFreqHz = std::clamp (cachedBaseFreq > 0.0f ? cachedBaseFreq : 50.0f, 45.0f, 65.0f);
            updateProbes (trackedFreqHz);
            if (cachedDepthDb >= 0.0f)
                updateNotches (trackedFreqHz, cachedHarmonics, cachedDepthDb, cachedQ);
        }

        float getTrackedFreqHz() const noexcept { return trackedFreqHz; }

        void processBlock (float* left, float* right, int numSamples, const Settings& s) noexcept
        {
            if (left == nullptr || numSamples <= 0)
                return;

            const float baseHz = std::clamp (s.baseFreqHz, 45.0f, 65.0f);
            const int numHarm = std::clamp (s.harmonics, 1, static_cast<int> (maxHarmonics));
            const float amount = std::clamp (s.amount01, 0.0f, 1.0f);
            const float depthDb = std::clamp (s.maxDepthDb * amount, 0.0f, 30.0f);
            const float qVal = std::clamp (s.q, 6.0f, 60.0f);

            if (amount <= 1.0e-5f || depthDb <= 1.0e-3f)
            {
                if (s.deltaListen)
                {
                    for (int i = 0; i < numSamples; ++i)
                    {
                        left[i] = 0.0f;
                        if (right != nullptr)
                            right[i] = 0.0f;
                    }
                }
                return;
            }

            if (std::abs (baseHz - cachedBaseFreq) > 0.25f)
            {
                cachedBaseFreq = baseHz;
                trackedFreqHz = baseHz;
                updateProbes (trackedFreqHz);
                updateNotches (trackedFreqHz, numHarm, depthDb, qVal);
            }
            else if (numHarm != cachedHarmonics
                     || std::abs (depthDb - cachedDepthDb) > 0.05f
                     || std::abs (qVal - cachedQ) > 0.1f)
            {
                updateNotches (trackedFreqHz, numHarm, depthDb, qVal);
            }

            const bool stereo = (right != nullptr);
            for (int i = 0; i < numSamples; ++i)
            {
                const double dryL = std::isfinite (left[i]) ? static_cast<double> (left[i]) : 0.0;
                const double dryR = stereo ? (std::isfinite (right[i]) ? static_cast<double> (right[i]) : 0.0) : dryL;

                // Adaptive fine tracking using 3 lightweight Goertzel resonators.
                if (s.adaptiveTracking)
                {
                    const double mono = stereo ? 0.5 * (dryL + dryR) : dryL;
                    for (std::size_t p = 0; p < 3; ++p)
                    {
                        const double sp = mono + probeCoeff[p] * probeS1[p] - probeS2[p];
                        probeS2[p] = probeS1[p];
                        probeS1[p] = sp;
                    }
                    if (++probeCount >= probeWindowSamples)
                    {
                        double e[3] {};
                        for (std::size_t p = 0; p < 3; ++p)
                            e[p] = probeS1[p] * probeS1[p] + probeS2[p] * probeS2[p]
                                 - probeCoeff[p] * probeS1[p] * probeS2[p];
                        probeS1.fill (0.0);
                        probeS2.fill (0.0);
                        probeCount = 0;

                        const double normScale = 1.0 / (static_cast<double> (probeWindowSamples)
                                                        * static_cast<double> (probeWindowSamples));
                        const double eLo = e[0] * normScale;
                        const double eMid = e[1] * normScale;
                        const double eHi = e[2] * normScale;
                        const double peakE = std::max (eMid, std::max (eLo, eHi));
                        if (peakE > 1.0e-7)
                        {
                            // Parabolic peak interpolation across {-1.5, 0, +1.5} Hz Goertzel probes.
                            const double denom = eLo - 2.0 * eMid + eHi;
                            float stepHz = 0.0f;
                            if (denom < -1.0e-12)
                            {
                                const double frac = 0.5 * (eLo - eHi) / denom;
                                stepHz = std::clamp (static_cast<float> (frac * 1.5), -0.5f, 0.5f);
                            }
                            else if (eHi > eMid * 1.005 && eHi > eLo)
                            {
                                stepHz = 0.35f;
                            }
                            else if (eLo > eMid * 1.005 && eLo > eHi)
                            {
                                stepHz = -0.35f;
                            }
                            if (std::abs (stepHz) > 0.04f)
                            {
                                trackedFreqHz = std::clamp (trackedFreqHz + stepHz, baseHz - 2.0f, baseHz + 2.0f);
                                updateProbes (trackedFreqHz);
                                updateNotches (trackedFreqHz, cachedHarmonics, cachedDepthDb, cachedQ);
                            }
                        }
                    }
                }

                double wetL = dryL;
                double wetR = dryR;
                for (int h = 0; h < cachedHarmonics; ++h)
                {
                    const auto hi = static_cast<std::size_t> (h);
                    wetL = states[0][hi].process (wetL, coeffs[hi]);
                    if (stereo)
                        wetR = states[1][hi].process (wetR, coeffs[hi]);
                }

                const double outL = s.deltaListen ? (dryL - wetL) : wetL;
                left[i] = static_cast<float> (std::isfinite (outL) ? outL : dryL);
                if (stereo)
                {
                    const double outR = s.deltaListen ? (dryR - wetR) : wetR;
                    right[i] = static_cast<float> (std::isfinite (outR) ? outR : dryR);
                }
            }
        }

    private:
        struct BellCoeffs
        {
            double k = 1.0;
            double a1 = 1.0;
            double a2 = 0.0;
            double a3 = 0.0;
            double m0 = 1.0;
            double m1 = 0.0;
            double m2 = 0.0;

            void setBell (double hz, double sr, double q, double gainDb) noexcept
            {
                constexpr double pi = 3.14159265358979323846;
                const double fc = std::clamp (hz, 15.0, sr * 0.45);
                const double g = std::tan (pi * fc / sr);
                const double A = std::max (0.05, static_cast<double> (j37math::fastDbToGain (static_cast<float> (0.5 * gainDb))));
                k = 1.0 / (std::max (1.0, q) * A);
                a1 = 1.0 / (1.0 + g * (g + k));
                a2 = g * a1;
                a3 = g * a2;
                m0 = 1.0;
                m1 = k * (A * A - 1.0);
                m2 = 0.0;
            }
        };

        struct SvfState
        {
            double s1 = 0.0;
            double s2 = 0.0;

            void reset() noexcept { s1 = 0.0; s2 = 0.0; }

            double process (double x, const BellCoeffs& c) noexcept
            {
                const double v3 = x - s2;
                const double v1 = c.a1 * s1 + c.a2 * v3;
                const double v2 = s2 + c.a2 * s1 + c.a3 * v3;
                s1 = 2.0 * v1 - s1;
                s2 = 2.0 * v2 - s2;
                if (! std::isfinite (s1) || std::abs (s1) < 1.0e-24) s1 = 0.0;
                if (! std::isfinite (s2) || std::abs (s2) < 1.0e-24) s2 = 0.0;
                return c.m0 * x + c.m1 * v1 + c.m2 * v2;
            }
        };

        void updateProbes (float centerHz) noexcept
        {
            constexpr double twoPi = 6.28318530717958647692;
            const double offsets[3] { -1.5, 0.0, 1.5 };
            for (std::size_t p = 0; p < 3; ++p)
            {
                const double f = static_cast<double> (centerHz) + offsets[p];
                probeCoeff[p] = 2.0 * std::cos (twoPi * f / sampleRate);
            }
        }

        void updateNotches (float fundamentalHz, int numHarm, float depthDb, float qVal) noexcept
        {
            cachedHarmonics = numHarm;
            cachedDepthDb = depthDb;
            cachedQ = qVal;
            for (int h = 0; h < numHarm; ++h)
            {
                const double hz = static_cast<double> (fundamentalHz) * static_cast<double> (h + 1);
                coeffs[static_cast<std::size_t> (h)].setBell (hz, sampleRate, static_cast<double> (qVal),
                                                              -static_cast<double> (depthDb));
            }
        }

        static constexpr int probeWindowSamples = 8192;

        double sampleRate = 48000.0;
        float cachedBaseFreq = -1.0f;
        int cachedHarmonics = -1;
        float cachedDepthDb = -1.0f;
        float cachedQ = -1.0f;
        float trackedFreqHz = 50.0f;

        std::array<double, 3> probeCoeff { 2.0, 2.0, 2.0 };
        std::array<double, 3> probeS1 {};
        std::array<double, 3> probeS2 {};
        int probeCount = 0;

        std::array<BellCoeffs, maxHarmonics> coeffs {};
        std::array<std::array<SvfState, maxHarmonics>, 2> states {};
    };
} // namespace j37dsp
