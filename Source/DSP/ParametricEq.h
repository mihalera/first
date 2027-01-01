// =============================================================================
//  ParametricEq: 5-to-12-band double-precision TPT/ZDF SVF parametric &
//  dynamic equaliser for Mix Box EQ insert slots.
//
//  Stage 2B upgrades:
//    * Modulation-stable double-precision Cytomic TPT/ZDF State Variable
//      Filters (replacing DF2T RBJ biquads). Smoothing (g, k, m0, m1, m2)
//      keeps every intermediate sample strictly passive and stable even under
//      rapid dynamic/LFO sweeps and high Q near Nyquist.
//    * Cascaded 6-96 dB/oct HP/LP slopes (Butterworth sections + optional
//      1-pole for 6 / 18 dB/oct).
//    * Per-band placement: Stereo, Left, Right, Mid, Side.
//    * Per-band tunable dynamic attack/release (zero libm calls in dynamic
//      hop updates: uses cached tan(pi*fc/sr) and j37math fast dB helpers).
//    * Per-band Solo/Audition (isolated filter band preview).
//    * Phase modes: Minimum Phase (0 latency), Natural Phase (2x FIR OS,
//      15-sample latency), and Linear Phase (symmetric 65-tap FIR, 32-sample
//      latency).
//
//  Real-time safe: zero heap allocations, zero locks, zero per-sample trig,
//  pow, or log10 calls in processBlock().
// =============================================================================
#pragma once

#include "J37Math.h"
#include "LinearPhaseOversampler.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace mibox
{
    inline constexpr std::size_t maxEqBands = 12;
    inline constexpr std::size_t minEqBands = 5;
    inline constexpr std::size_t maxEqSlopeSections = 8; // 8 * 12 = 96 dB/oct
    inline constexpr std::size_t eqLinearPhaseTaps = 513; // symmetric odd-tap FIR (lat = 256)

    enum class EqBandType : int
    {
        bell = 0,
        lowShelf = 1,
        highShelf = 2,
        highPass = 3,
        lowPass = 4,
        notch = 5
    };

    enum class EqPlacement : int
    {
        stereo = 0,
        left = 1,
        right = 2,
        mid = 3,
        side = 4
    };

    enum class EqPhaseMode : int
    {
        minimumPhase = 0,
        naturalPhase = 1,
        linearPhase = 2
    };

    struct EqBandParams
    {
        float freqHz = 1000.0f;
        float gainDb = 0.0f;
        float q = 0.707f;
        EqBandType type = EqBandType::bell;
        bool enabled = true;
        float dynRangeDb = 0.0f;       // -18..+18 dB dynamic excursion
        float dynThresholdDb = -18.0f; // -60..0 dB sidechain trigger threshold
        float dynAttackMs = 10.0f;     // 0.5..250 ms
        float dynReleaseMs = 100.0f;   // 5..1000 ms
        int slopeDbPerOct = 12;        // 6, 12, 18, 24, 36, 48, 72, 96 for HP/LP
        EqPlacement placement = EqPlacement::stereo;
        bool solo = false;
        bool dynExternalSc = false;
        float spatialDepth01 = 0.0f;
    };

    struct ParametricEqParams
    {
        std::array<EqBandParams, maxEqBands> bands {};
        int activeBands = static_cast<int> (minEqBands);
        float outGainDb = 0.0f;
        EqPhaseMode phaseMode = EqPhaseMode::minimumPhase;

        static ParametricEqParams makeDefault() noexcept
        {
            ParametricEqParams p {};
            p.activeBands = static_cast<int> (minEqBands);
            p.outGainDb = 0.0f;
            p.phaseMode = EqPhaseMode::minimumPhase;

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

    struct EqSvfCoeffs
    {
        double g = 0.0;
        double k = 1.4142135623730951;
        double a1 = 1.0;
        double a2 = 0.0;
        double a3 = 0.0;
        double m0 = 1.0;
        double m1 = 0.0;
        double m2 = 0.0;

        static EqSvfCoeffs identity() noexcept { return {}; }

        void refreshA() noexcept
        {
            a1 = 1.0 / (1.0 + g * (g + k));
            a2 = g * a1;
            a3 = g * a2;
        }

        static EqSvfCoeffs fromBaseG (EqBandType type, double baseG, double q, double gainLinA) noexcept
        {
            EqSvfCoeffs c {};
            const double clampedQ = std::clamp (q, 0.1, 18.0);
            const double A = std::clamp (gainLinA, 0.0625, 16.0);

            switch (type)
            {
                case EqBandType::bell:
                    c.g = baseG;
                    c.k = 1.0 / (clampedQ * A);
                    c.m0 = 1.0;
                    c.m1 = c.k * (A * A - 1.0);
                    c.m2 = 0.0;
                    break;

                case EqBandType::lowShelf:
                    c.g = baseG / std::sqrt (A);
                    c.k = 1.0 / clampedQ;
                    c.m0 = 1.0;
                    c.m1 = c.k * (A - 1.0);
                    c.m2 = A * A - 1.0;
                    break;

                case EqBandType::highShelf:
                    c.g = baseG * std::sqrt (A);
                    c.k = 1.0 / clampedQ;
                    c.m0 = A * A;
                    c.m1 = c.k * (1.0 - A) * A;
                    c.m2 = 1.0 - A * A;
                    break;

                case EqBandType::highPass:
                    c.g = baseG;
                    c.k = 1.0 / clampedQ;
                    c.m0 = 1.0;
                    c.m1 = -c.k;
                    c.m2 = -1.0;
                    break;

                case EqBandType::lowPass:
                    c.g = baseG;
                    c.k = 1.0 / clampedQ;
                    c.m0 = 0.0;
                    c.m1 = 0.0;
                    c.m2 = 1.0;
                    break;

                case EqBandType::notch:
                    c.g = baseG;
                    c.k = 1.0 / clampedQ;
                    c.m0 = 1.0;
                    c.m1 = -c.k;
                    c.m2 = 0.0;
                    break;
            }
            c.refreshA();
            return c;
        }

        static double computeBaseG (double sampleRate, double freqHz) noexcept
        {
            if (sampleRate <= 0.0)
                return 0.0;
            constexpr double pi = 3.14159265358979323846;
            const double maxFreq = std::min (20000.0, sampleRate * 0.45);
            const double clampedFreq = std::clamp (freqHz, 20.0, std::max (20.0, maxFreq));
            return std::tan (pi * clampedFreq / sampleRate);
        }

        static EqSvfCoeffs compute (EqBandType type, double sampleRate, double freqHz,
                                    double q, double gainDb) noexcept
        {
            if (sampleRate <= 0.0)
                return identity();
            const double clampedGain = std::clamp (gainDb, -24.0, 24.0);
            const double A = std::pow (10.0, clampedGain / 40.0);
            return fromBaseG (type, computeBaseG (sampleRate, freqHz), q, A);
        }

        static EqSvfCoeffs computeSidechain (EqBandType type, double sampleRate,
                                             double freqHz, double q) noexcept
        {
            EqSvfCoeffs c {};
            if (sampleRate <= 0.0)
                return identity();
            c.g = computeBaseG (sampleRate, freqHz);
            if (type == EqBandType::lowShelf)
            {
                c.k = 1.0 / 0.7071067811865476;
                c.m0 = 0.0;
                c.m1 = 0.0;
                c.m2 = 1.0;
            }
            else if (type == EqBandType::highShelf)
            {
                c.k = 1.0 / 0.7071067811865476;
                c.m0 = 1.0;
                c.m1 = -c.k;
                c.m2 = -1.0;
            }
            else
            {
                const double scQ = std::clamp (q, 0.5, 8.0);
                c.k = 1.0 / scQ;
                c.m0 = 0.0;
                c.m1 = c.k; // Constant 0 dB peak bandpass
                c.m2 = 0.0;
            }
            c.refreshA();
            return c;
        }

        // Exact magnitude-squared response of the digital bilinear TPT SVF at hz.
        double magnitudeSquared (double hz, double sampleRate) const noexcept
        {
            if (sampleRate <= 0.0)
                return 1.0;
            constexpr double pi = 3.14159265358979323846;
            const double w = pi * hz / sampleRate;
            const double t = std::tan (std::clamp (w, 0.0, 0.4999 * pi));
            // Map s = j * t / g into normalized analog prototype (s_n = j * u):
            if (g <= 1.0e-18)
                return m0 * m0;
            const double u = t / g;
            const double u2 = u * u;
            // H(s_n) = (m0*(s_n^2 + k*s_n + 1) + m1*s_n + m2) / (s_n^2 + k*s_n + 1)
            const double denRe = 1.0 - u2;
            const double denIm = k * u;
            const double numRe = m0 * denRe + m2;
            const double numIm = (m0 * k + m1) * u;
            const double num2 = numRe * numRe + numIm * numIm;
            const double den2 = denRe * denRe + denIm * denIm;
            return den2 > 1.0e-24 ? (num2 / den2) : 1.0;
        }
    };

    struct EqSvfState
    {
        double ic1eq = 0.0;
        double ic2eq = 0.0;

        void reset() noexcept
        {
            ic1eq = 0.0;
            ic2eq = 0.0;
        }

        double process (double x, const EqSvfCoeffs& c) noexcept
        {
            const double v3 = x - ic2eq;
            const double v1 = c.a1 * ic1eq + c.a2 * v3;
            const double v2 = ic2eq + c.a2 * ic1eq + c.a3 * v3;
            double s1 = 2.0 * v1 - ic1eq;
            double s2 = 2.0 * v2 - ic2eq;
            if (! std::isfinite (s1) || ! std::isfinite (s2))
            {
                ic1eq = 0.0;
                ic2eq = 0.0;
                return 0.0;
            }
            if (std::abs (s1) < 1.0e-20) s1 = 0.0;
            if (std::abs (s2) < 1.0e-20) s2 = 0.0;
            ic1eq = s1;
            ic2eq = s2;
            const double y = c.m0 * x + c.m1 * v1 + c.m2 * v2;
            return std::isfinite (y) ? y : 0.0;
        }
    };

    class ParametricEq
    {
    public:
        ParametricEq() noexcept
            : natOsL (7.5),
              natOsR (7.5)
        {
            reset();
        }

        void prepare (double sampleRateIn) noexcept
        {
            sampleRate = sampleRateIn > 0.0 ? sampleRateIn : 48000.0;
            updateSmoothAlpha();
            reset();
            updateTargets (params, true);
        }

        /** Allocation-free sample-rate change (e.g. oversampling switch). */
        void setSampleRate (double sampleRateIn) noexcept
        {
            const double clamped = sampleRateIn > 0.0 ? sampleRateIn : 48000.0;
            if (std::abs (clamped - sampleRate) < 1.0)
                return;
            sampleRate = clamped;
            updateSpatialTaps();
            updateSmoothAlpha();
            updateTargets (params, false);
        }

        void reset() noexcept
        {
            for (auto& ch : svfStates)
                for (auto& band : ch)
                    for (auto& sec : band)
                        sec.reset();
            for (auto& ch : onePoleStates)
                ch.fill (0.0);
            for (auto& ds : dynStates)
            {
                ds.scState[0].reset();
                ds.scState[1].reset();
                ds.env = 0.0;
                ds.dynSmoothDb = 0.0;
                ds.hopCounter = 0;
            }
            for (auto& ch : soloStates)
                for (auto& s : ch)
                    s.reset();
            bandSettled.fill (false);
            natOsL.reset();
            natOsR.reset();
            linHist[0].fill (0.0f);
            linHist[1].fill (0.0f);
            linWriteIdx = 0;
            spatialRing[0].fill (0.0f);
            spatialRing[1].fill (0.0f);
            spatialWritePos = 0;
            lastStereoCorrelation = 1.0f;
            updateSpatialTaps();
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

        int getLatencySamples() const noexcept
        {
            if (flatBypass)
                return 0;
            switch (params.phaseMode)
            {
                case EqPhaseMode::minimumPhase: return 0;
                case EqPhaseMode::naturalPhase: return static_cast<int> (j37dsp::HalfBandFirStage<8>::delaySamples); // 15
                case EqPhaseMode::linearPhase:  return static_cast<int> (eqLinearPhaseTaps / 2); // 32
            }
            return 0;
        }

        bool isFlat() const noexcept { return flatBypass; }

        void processBlock (float* const* channelData, int numChannels, int numSamples,
                           const float* const* scData = nullptr, int scChannels = 0,
                           int scNumSamples = 0, int scOffset = 0) noexcept
        {
            if (flatBypass || numChannels <= 0 || numSamples <= 0)
                return;

            const int chCount = std::min (numChannels, 2);
            const bool hasExtSc = (scData != nullptr && scChannels > 0 && scData[0] != nullptr);
            const int scTotal = (scNumSamples > 0) ? scNumSamples : numSamples;
            const int scRem = hasExtSc ? std::max (0, scTotal - scOffset) : 0;
            auto readScPair = [&] (int i, double& scL, double& scR) noexcept
            {
                if (! hasExtSc || scRem <= 0)
                    return;
                const int rel = (scRem != numSamples) ? (i * scRem) / std::max (1, numSamples) : i;
                const int scIdx = std::clamp (scOffset + rel, 0, scTotal - 1);
                const float rawL = scData[0][scIdx];
                scL = std::isfinite (rawL) ? static_cast<double> (rawL) : 0.0;
                if (scChannels > 1 && scData[1] != nullptr)
                {
                    const float rawR = scData[1][scIdx];
                    scR = std::isfinite (rawR) ? static_cast<double> (rawR) : scL;
                }
                else
                {
                    scR = scL;
                }
            };

            double sumLL = 0.0;
            double sumRR = 0.0;
            double sumLR = 0.0;

            // Band solo audition path: isolated bandpass preview of soloed band(s).
            if (anyBandSoloed)
            {
                for (int i = 0; i < numSamples; ++i)
                {
                    const double inL = std::isfinite (channelData[0][i]) ? static_cast<double> (channelData[0][i]) : 0.0;
                    const double inR = (chCount > 1 && std::isfinite (channelData[1][i]))
                                           ? static_cast<double> (channelData[1][i])
                                           : inL;
                    double sumL = 0.0;
                    double sumR = 0.0;
                    for (int b = 0; b < params.activeBands; ++b)
                    {
                        const auto bi = static_cast<std::size_t> (b);
                        if (! params.bands[bi].enabled || ! params.bands[bi].solo)
                            continue;
                        sumL += soloStates[0][bi].process (inL, soloCoeffs[bi]);
                        if (chCount > 1)
                            sumR += soloStates[1][bi].process (inR, soloCoeffs[bi]);
                    }
                    channelData[0][i] = static_cast<float> (sumL);
                    if (chCount > 1)
                    {
                        channelData[1][i] = static_cast<float> (sumR);
                        sumLL += sumL * sumL;
                        sumRR += sumR * sumR;
                        sumLR += sumL * sumR;
                    }
                }
                updateCorrelation (chCount, sumLL, sumRR, sumLR);
                return;
            }

            // Linear-phase FIR mode (symmetric 513-tap kernel, zero phase distortion).
            if (params.phaseMode == EqPhaseMode::linearPhase)
            {
                processLinearPhase (channelData, chCount, numSamples);
                if (chCount > 1)
                {
                    for (int i = 0; i < numSamples; ++i)
                    {
                        const double l = static_cast<double> (channelData[0][i]);
                        const double r = static_cast<double> (channelData[1][i]);
                        sumLL += l * l;
                        sumRR += r * r;
                        sumLR += l * r;
                    }
                }
                updateCorrelation (chCount, sumLL, sumRR, sumLR);
                return;
            }

            // Natural-phase mode runs the exact double TPT SVFs inside 2x FIR OS
            // to decramp Nyquist magnitude and phase.
            if (params.phaseMode == EqPhaseMode::naturalPhase)
            {
                for (int i = 0; i < numSamples; ++i)
                {
                    double scL = 0.0, scR = 0.0;
                    readScPair (i, scL, scR);
                    float eL = 0.0f, oL = 0.0f;
                    natOsL.upsample (std::isfinite (channelData[0][i]) ? channelData[0][i] : 0.0f, eL, oL);
                    float yEL = eL, yOL = oL;

                    if (chCount > 1)
                    {
                        float eR = 0.0f, oR = 0.0f;
                        natOsR.upsample (std::isfinite (channelData[1][i]) ? channelData[1][i] : 0.0f, eR, oR);
                        float yER = eR, yOR = oR;
                        processSvfSample (yEL, yER, 2, hasExtSc, scL, scR);
                        processSvfSample (yOL, yOR, 2, hasExtSc, scL, scR);
                        const float outL = natOsL.downsample (yEL, yOL);
                        const float outR = natOsR.downsample (yER, yOR);
                        channelData[0][i] = outL;
                        channelData[1][i] = outR;
                        sumLL += static_cast<double> (outL) * static_cast<double> (outL);
                        sumRR += static_cast<double> (outR) * static_cast<double> (outR);
                        sumLR += static_cast<double> (outL) * static_cast<double> (outR);
                    }
                    else
                    {
                        float dummyR = 0.0f;
                        processSvfSample (yEL, dummyR, 1, hasExtSc, scL, scR);
                        processSvfSample (yOL, dummyR, 1, hasExtSc, scL, scR);
                        channelData[0][i] = natOsL.downsample (yEL, yOL);
                    }
                }
                updateCorrelation (chCount, sumLL, sumRR, sumLR);
                finalizeFlatCheck();
                return;
            }

            // Minimum-phase mode (0 latency, double TPT/ZDF SVF).
            if (! anySpatialActive)
            {
                processMinimumPhaseBlock (channelData, chCount, numSamples,
                                          hasExtSc, scData, scChannels, scTotal, scOffset);
                return;
            }

            for (int i = 0; i < numSamples; ++i)
            {
                double scL = 0.0, scR = 0.0;
                readScPair (i, scL, scR);
                float l = std::isfinite (channelData[0][i]) ? channelData[0][i] : 0.0f;
                float r = (chCount > 1 && std::isfinite (channelData[1][i])) ? channelData[1][i] : l;
                processSvfSample (l, r, chCount, hasExtSc, scL, scR);
                channelData[0][i] = l;
                if (chCount > 1)
                {
                    channelData[1][i] = r;
                    sumLL += static_cast<double> (l) * static_cast<double> (l);
                    sumRR += static_cast<double> (r) * static_cast<double> (r);
                    sumLR += static_cast<double> (l) * static_cast<double> (r);
                }
            }
            updateCorrelation (chCount, sumLL, sumRR, sumLR);
            finalizeFlatCheck();
        }

        float getStereoCorrelation() const noexcept { return lastStereoCorrelation; }

        double magnitudeDb (double hz) const noexcept
        {
            double mag2 = targetOutGain * targetOutGain;
            const double sr = effectiveFilterRate();
            for (int b = 0; b < params.activeBands; ++b)
            {
                const auto bi = static_cast<std::size_t> (b);
                if (! bandTargetEngaged[bi])
                    continue;
                mag2 *= bandTargetMag2 (bi, hz, sr);
            }
            return 10.0 * std::log10 (std::max (mag2, 1.0e-12));
        }

        double magnitudeDbWithDyn (double hz, const std::array<float, maxEqBands>& dynOffsetsDb) const noexcept
        {
            double mag2 = targetOutGain * targetOutGain;
            const double sr = effectiveFilterRate();
            for (int b = 0; b < params.activeBands; ++b)
            {
                const auto bi = static_cast<std::size_t> (b);
                const auto& bp = params.bands[bi];
                if (! bp.enabled)
                    continue;
                const bool hasGain = isGainBand (bp.type);
                if (! hasGain)
                {
                    mag2 *= bandTargetMag2 (bi, hz, sr);
                    continue;
                }
                const double effGain = std::clamp (static_cast<double> (bp.gainDb)
                                                   + static_cast<double> (dynOffsetsDb[bi]),
                                                   -24.0, 24.0);
                if (std::abs (effGain) < 1.0e-4)
                    continue;
                mag2 *= EqSvfCoeffs::compute (bp.type, sr, bp.freqHz, bp.q, effGain)
                            .magnitudeSquared (hz, sr);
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

        /** Returns linear-phase FIR impulse tap for testing/inspection. */
        float getLinearPhaseTap (std::size_t idx) const noexcept
        {
            return idx < eqLinearPhaseTaps ? linKernel[idx] : 0.0f;
        }

    private:
        struct DynBandState
        {
            EqSvfCoeffs scCoeffs {};
            std::array<EqSvfState, 2> scState {};
            double env = 0.0;
            double dynSmoothDb = 0.0;
            double attackAlpha = 0.002;
            double releaseAlpha = 0.0002;
            int hopCounter = 0;
            bool active = false;
        };

        static bool isGainBand (EqBandType type) noexcept
        {
            return type == EqBandType::bell
                   || type == EqBandType::lowShelf
                   || type == EqBandType::highShelf;
        }

        static bool isSlopeBand (EqBandType type) noexcept
        {
            return type == EqBandType::highPass || type == EqBandType::lowPass;
        }

        static int normalizeSlope (int slope) noexcept
        {
            if (slope <= 9)  return 6;
            if (slope <= 15) return 12;
            if (slope <= 21) return 18;
            if (slope <= 30) return 24;
            if (slope <= 42) return 36;
            if (slope <= 60) return 48;
            if (slope <= 84) return 72;
            return 96;
        }

        static double flushDenorm (double v) noexcept
        {
            return (std::abs (v) < 1.0e-20) ? 0.0 : v;
        }

        static bool coeffsClose (const EqSvfCoeffs& a, const EqSvfCoeffs& b) noexcept
        {
            constexpr double eps = 1.0e-6;
            return std::abs (a.g - b.g) < eps
                   && std::abs (a.k - b.k) < eps
                   && std::abs (a.m0 - b.m0) < eps
                   && std::abs (a.m1 - b.m1) < eps
                   && std::abs (a.m2 - b.m2) < eps;
        }

        double effectiveFilterRate() const noexcept
        {
            return (params.phaseMode == EqPhaseMode::naturalPhase)
                       ? (sampleRate * 2.0)
                       : sampleRate;
        }

        void updateSmoothAlpha() noexcept
        {
            const double sr = effectiveFilterRate();
            smoothAlpha = 1.0 - std::exp (-1.0 / (0.002 * sr));
            dynHopAlpha = 1.0 - std::exp (-16.0 / (0.015 * sr));
        }

        static bool isBandNeutral (const EqBandParams& b) noexcept
        {
            if (! b.enabled)
                return true;
            if (isGainBand (b.type))
                return std::abs (b.gainDb) < 1.0e-4f && std::abs (b.dynRangeDb) < 1.0e-4f;
            return false;
        }

        double bandTargetMag2 (std::size_t bi, double hz, double sr) const noexcept
        {
            double mag2 = 1.0;
            const std::size_t numSec = bandSectionCount[bi];
            for (std::size_t s = 0; s < numSec; ++s)
                mag2 *= targetCoeffs[bi][s].magnitudeSquared (hz, sr);
            if (bandHasOnePole[bi])
            {
                constexpr double pi = 3.14159265358979323846;
                const double t = std::tan (std::clamp (pi * hz / sr, 0.0, 0.4999 * pi));
                const double g1 = targetOnePoleG[bi];
                if (g1 > 1.0e-18)
                {
                    const double u = t / g1;
                    const double den = 1.0 + u * u;
                    mag2 *= (params.bands[bi].type == EqBandType::lowPass) ? (1.0 / den) : ((u * u) / den);
                }
            }
            return mag2;
        }

        void rebuildLinearPhaseKernel() noexcept
        {
            constexpr std::size_t N = eqLinearPhaseTaps;
            constexpr std::size_t M = (N - 1) / 2;
            constexpr double pi = 3.14159265358979323846;
            constexpr std::size_t specSize = 512;

            std::array<double, specSize + 1> mag {};
            const double sr = sampleRate;
            for (std::size_t k = 0; k <= specSize; ++k)
            {
                const double hz = (static_cast<double> (k) / static_cast<double> (specSize)) * (0.5 * sr);
                double mag2 = targetOutGain * targetOutGain;
                for (int b = 0; b < params.activeBands; ++b)
                {
                    const auto bi = static_cast<std::size_t> (b);
                    if (bandTargetEngaged[bi])
                        mag2 *= bandTargetMag2 (bi, std::max (20.0, hz), sr);
                }
                mag[k] = std::sqrt (std::max (0.0, mag2));
            }

            // Type-I zero-phase cosine transform with Hann window for crisp bell resolution.
            for (std::size_t n = 0; n < N; ++n)
            {
                const double d = static_cast<double> (n) - static_cast<double> (M);
                double h = mag[0];
                for (std::size_t k = 1; k < specSize; ++k)
                    h += 2.0 * mag[k] * std::cos (pi * static_cast<double> (k) * d / static_cast<double> (specSize));
                h += mag[specSize] * ((static_cast<int> (n - M) & 1) == 0 ? 1.0 : -1.0);
                h /= static_cast<double> (2 * specSize);

                const double wPos = static_cast<double> (n) / static_cast<double> (N - 1);
                const double win = 0.5 * (1.0 - std::cos (2.0 * pi * wPos));
                linKernel[n] = static_cast<float> (h * win);
            }
        }

        void processLinearPhase (float* const* channelData, int chCount, int numSamples) noexcept
        {
            constexpr std::size_t N = eqLinearPhaseTaps;
            for (int i = 0; i < numSamples; ++i)
            {
                for (int ch = 0; ch < chCount; ++ch)
                {
                    const float x = std::isfinite (channelData[ch][i]) ? channelData[ch][i] : 0.0f;
                    auto& hist = linHist[static_cast<std::size_t> (ch)];
                    hist[linWriteIdx] = x;
                    float acc = 0.0f;
                    std::size_t rIdx = linWriteIdx;
                    for (std::size_t k = 0; k < N; ++k)
                    {
                        acc += linKernel[k] * hist[rIdx];
                        rIdx = (rIdx == 0u) ? (N - 1u) : (rIdx - 1u);
                    }
                    channelData[ch][i] = acc;
                }
                linWriteIdx = (linWriteIdx + 1u) % N;
            }
        }

        void processMinimumPhaseBlock (float* const* channelData, int chCount, int numSamples,
                                       bool hasExtSc, const float* const* scData, int scChannels,
                                       int scAvail, int scOffset) noexcept
        {
            // Sanitize inputs once per block rather than per band per sample.
            for (int ch = 0; ch < chCount; ++ch)
            {
                float* ptr = channelData[ch];
                for (int i = 0; i < numSamples; ++i)
                    if (! std::isfinite (ptr[i]))
                        ptr[i] = 0.0f;
            }

            const double alpha = smoothAlpha;
            const auto runSectionStatic = [] (double& s1, double& s2,
                                              double a1, double a2, double a3,
                                              double m0, double m1, double m2,
                                              double x) noexcept -> double
            {
                const double v3 = x - s2;
                const double v1 = a1 * s1 + a2 * v3;
                const double v2 = s2 + a2 * s1 + a3 * v3;
                s1 = 2.0 * v1 - s1;
                s2 = 2.0 * v2 - s2;
                return m0 * x + m1 * v1 + m2 * v2;
            };

            const auto sanitizeStates = [&] (std::size_t bi) noexcept
            {
                const std::size_t numSec = bandSectionCount[bi];
                for (std::size_t ch = 0; ch < 2u; ++ch)
                {
                    for (std::size_t s = 0; s < numSec; ++s)
                    {
                        auto& st = svfStates[ch][bi][s];
                        if (! std::isfinite (st.ic1eq) || ! std::isfinite (st.ic2eq))
                            st.reset();
                        else
                        {
                            st.ic1eq = flushDenorm (st.ic1eq);
                            st.ic2eq = flushDenorm (st.ic2eq);
                        }
                    }
                    if (! std::isfinite (onePoleStates[ch][bi]))
                        onePoleStates[ch][bi] = 0.0;
                    else
                        onePoleStates[ch][bi] = flushDenorm (onePoleStates[ch][bi]);
                }
            };

            const auto runStaticChunk = [&] (std::size_t bi, EqBandType type, EqPlacement placement,
                                             int start, int end) noexcept
            {
                const std::size_t numSec = bandSectionCount[bi];
                const bool hasOnePole = bandHasOnePole[bi];
                const double onePoleCoeff = hasOnePole
                                                ? (currentOnePoleG[bi] / (1.0 + currentOnePoleG[bi]))
                                                : 0.0;

                float* outL = channelData[0];
                float* outR = (chCount > 1) ? channelData[1] : nullptr;

                if (chCount == 1)
                {
                    if (placement != EqPlacement::stereo
                        && placement != EqPlacement::left
                        && placement != EqPlacement::mid)
                        return;

                    for (std::size_t s = 0; s < numSec; ++s)
                    {
                        const auto& c = currentCoeffs[bi][s];
                        double s1 = svfStates[0][bi][s].ic1eq;
                        double s2 = svfStates[0][bi][s].ic2eq;
                        const double a1 = c.a1, a2 = c.a2, a3 = c.a3;
                        const double m0 = c.m0, m1 = c.m1, m2 = c.m2;
                        for (int i = start; i < end; ++i)
                            outL[i] = static_cast<float> (
                                runSectionStatic (s1, s2, a1, a2, a3, m0, m1, m2,
                                                  static_cast<double> (outL[i])));
                        svfStates[0][bi][s].ic1eq = s1;
                        svfStates[0][bi][s].ic2eq = s2;
                    }
                    if (hasOnePole)
                    {
                        double st = onePoleStates[0][bi];
                        const bool isLp = (type == EqBandType::lowPass);
                        for (int i = start; i < end; ++i)
                        {
                            const double x = static_cast<double> (outL[i]);
                            const double v = (x - st) * onePoleCoeff;
                            const double lp = v + st;
                            st = lp + v;
                            outL[i] = static_cast<float> (isLp ? lp : (x - lp));
                        }
                        onePoleStates[0][bi] = st;
                    }
                    return;
                }

                // Stereo paths: hoist section coefficients once per band/section across the chunk.
                switch (placement)
                {
                    case EqPlacement::stereo:
                        for (std::size_t s = 0; s < numSec; ++s)
                        {
                            const auto& c = currentCoeffs[bi][s];
                            double s1L = svfStates[0][bi][s].ic1eq;
                            double s2L = svfStates[0][bi][s].ic2eq;
                            double s1R = svfStates[1][bi][s].ic1eq;
                            double s2R = svfStates[1][bi][s].ic2eq;
                            const double a1 = c.a1, a2 = c.a2, a3 = c.a3;
                            const double m0 = c.m0, m1 = c.m1, m2 = c.m2;
                            for (int i = start; i < end; ++i)
                            {
                                outL[i] = static_cast<float> (
                                    runSectionStatic (s1L, s2L, a1, a2, a3, m0, m1, m2,
                                                      static_cast<double> (outL[i])));
                                outR[i] = static_cast<float> (
                                    runSectionStatic (s1R, s2R, a1, a2, a3, m0, m1, m2,
                                                      static_cast<double> (outR[i])));
                            }
                            svfStates[0][bi][s].ic1eq = s1L;
                            svfStates[0][bi][s].ic2eq = s2L;
                            svfStates[1][bi][s].ic1eq = s1R;
                            svfStates[1][bi][s].ic2eq = s2R;
                        }
                        if (hasOnePole)
                        {
                            double stL = onePoleStates[0][bi];
                            double stR = onePoleStates[1][bi];
                            const bool isLp = (type == EqBandType::lowPass);
                            for (int i = start; i < end; ++i)
                            {
                                const double xL = static_cast<double> (outL[i]);
                                const double vL = (xL - stL) * onePoleCoeff;
                                const double lpL = vL + stL;
                                stL = lpL + vL;
                                outL[i] = static_cast<float> (isLp ? lpL : (xL - lpL));

                                const double xR = static_cast<double> (outR[i]);
                                const double vR = (xR - stR) * onePoleCoeff;
                                const double lpR = vR + stR;
                                stR = lpR + vR;
                                outR[i] = static_cast<float> (isLp ? lpR : (xR - lpR));
                            }
                            onePoleStates[0][bi] = stL;
                            onePoleStates[1][bi] = stR;
                        }
                        break;

                    case EqPlacement::left:
                        for (std::size_t s = 0; s < numSec; ++s)
                        {
                            const auto& c = currentCoeffs[bi][s];
                            double s1 = svfStates[0][bi][s].ic1eq;
                            double s2 = svfStates[0][bi][s].ic2eq;
                            const double a1 = c.a1, a2 = c.a2, a3 = c.a3;
                            const double m0 = c.m0, m1 = c.m1, m2 = c.m2;
                            for (int i = start; i < end; ++i)
                                outL[i] = static_cast<float> (
                                    runSectionStatic (s1, s2, a1, a2, a3, m0, m1, m2,
                                                      static_cast<double> (outL[i])));
                            svfStates[0][bi][s].ic1eq = s1;
                            svfStates[0][bi][s].ic2eq = s2;
                        }
                        if (hasOnePole)
                        {
                            double st = onePoleStates[0][bi];
                            const bool isLp = (type == EqBandType::lowPass);
                            for (int i = start; i < end; ++i)
                            {
                                const double x = static_cast<double> (outL[i]);
                                const double v = (x - st) * onePoleCoeff;
                                const double lp = v + st;
                                st = lp + v;
                                outL[i] = static_cast<float> (isLp ? lp : (x - lp));
                            }
                            onePoleStates[0][bi] = st;
                        }
                        break;

                    case EqPlacement::right:
                        for (std::size_t s = 0; s < numSec; ++s)
                        {
                            const auto& c = currentCoeffs[bi][s];
                            double s1 = svfStates[1][bi][s].ic1eq;
                            double s2 = svfStates[1][bi][s].ic2eq;
                            const double a1 = c.a1, a2 = c.a2, a3 = c.a3;
                            const double m0 = c.m0, m1 = c.m1, m2 = c.m2;
                            for (int i = start; i < end; ++i)
                                outR[i] = static_cast<float> (
                                    runSectionStatic (s1, s2, a1, a2, a3, m0, m1, m2,
                                                      static_cast<double> (outR[i])));
                            svfStates[1][bi][s].ic1eq = s1;
                            svfStates[1][bi][s].ic2eq = s2;
                        }
                        if (hasOnePole)
                        {
                            double st = onePoleStates[1][bi];
                            const bool isLp = (type == EqBandType::lowPass);
                            for (int i = start; i < end; ++i)
                            {
                                const double x = static_cast<double> (outR[i]);
                                const double v = (x - st) * onePoleCoeff;
                                const double lp = v + st;
                                st = lp + v;
                                outR[i] = static_cast<float> (isLp ? lp : (x - lp));
                            }
                            onePoleStates[1][bi] = st;
                        }
                        break;

                    case EqPlacement::mid:
                    {
                        const bool isLp = (type == EqBandType::lowPass);
                        for (int i = start; i < end; ++i)
                        {
                            const double l = static_cast<double> (outL[i]);
                            const double r = static_cast<double> (outR[i]);
                            double m = 0.5 * (l + r);
                            const double side = 0.5 * (l - r);
                            for (std::size_t s = 0; s < numSec; ++s)
                            {
                                const auto& c = currentCoeffs[bi][s];
                                m = runSectionStatic (svfStates[0][bi][s].ic1eq, svfStates[0][bi][s].ic2eq,
                                                      c.a1, c.a2, c.a3, c.m0, c.m1, c.m2, m);
                            }
                            if (hasOnePole)
                            {
                                double& st = onePoleStates[0][bi];
                                const double v = (m - st) * onePoleCoeff;
                                const double lp = v + st;
                                st = lp + v;
                                m = isLp ? lp : (m - lp);
                            }
                            outL[i] = static_cast<float> (m + side);
                            outR[i] = static_cast<float> (m - side);
                        }
                        break;
                    }

                    case EqPlacement::side:
                    {
                        const bool isLp = (type == EqBandType::lowPass);
                        for (int i = start; i < end; ++i)
                        {
                            const double l = static_cast<double> (outL[i]);
                            const double r = static_cast<double> (outR[i]);
                            const double mid = 0.5 * (l + r);
                            double side = 0.5 * (l - r);
                            for (std::size_t s = 0; s < numSec; ++s)
                            {
                                const auto& c = currentCoeffs[bi][s];
                                side = runSectionStatic (svfStates[1][bi][s].ic1eq, svfStates[1][bi][s].ic2eq,
                                                         c.a1, c.a2, c.a3, c.m0, c.m1, c.m2, side);
                            }
                            if (hasOnePole)
                            {
                                double& st = onePoleStates[1][bi];
                                const double v = (side - st) * onePoleCoeff;
                                const double lp = v + st;
                                st = lp + v;
                                side = isLp ? lp : (side - lp);
                            }
                            outL[i] = static_cast<float> (mid + side);
                            outR[i] = static_cast<float> (mid - side);
                        }
                        break;
                    }
                }
            };

            const auto runSmoothedChunk = [&] (std::size_t bi, EqBandType type, EqPlacement placement,
                                               int start, int end) noexcept
            {
                const std::size_t numSec = bandSectionCount[bi];
                const bool hasOnePole = bandHasOnePole[bi];
                const bool isLp = (type == EqBandType::lowPass);
                float* outL = channelData[0];
                float* outR = (chCount > 1) ? channelData[1] : nullptr;

                for (int i = start; i < end; ++i)
                {
                    for (std::size_t s = 0; s < numSec; ++s)
                    {
                        auto& cur = currentCoeffs[bi][s];
                        const auto& tgt = targetCoeffs[bi][s];
                        cur.g += (tgt.g - cur.g) * alpha;
                        cur.k += (tgt.k - cur.k) * alpha;
                        cur.m0 += (tgt.m0 - cur.m0) * alpha;
                        cur.m1 += (tgt.m1 - cur.m1) * alpha;
                        cur.m2 += (tgt.m2 - cur.m2) * alpha;
                        cur.refreshA();
                    }
                    if (hasOnePole)
                        currentOnePoleG[bi] += (targetOnePoleG[bi] - currentOnePoleG[bi]) * alpha;

                    auto applyCh = [&] (std::size_t ch, double x) noexcept -> double
                    {
                        double y = x;
                        for (std::size_t s = 0; s < numSec; ++s)
                            y = svfStates[ch][bi][s].process (y, currentCoeffs[bi][s]);
                        if (hasOnePole)
                        {
                            const double g1 = currentOnePoleG[bi];
                            const double coeff = g1 / (1.0 + g1);
                            double& st = onePoleStates[ch][bi];
                            const double v = (y - st) * coeff;
                            const double lp = v + st;
                            st = flushDenorm (lp + v);
                            y = isLp ? lp : (y - lp);
                        }
                        return y;
                    };

                    if (chCount == 1)
                    {
                        if (placement == EqPlacement::stereo
                            || placement == EqPlacement::left
                            || placement == EqPlacement::mid)
                            outL[i] = static_cast<float> (applyCh (0, static_cast<double> (outL[i])));
                    }
                    else
                    {
                        double l = static_cast<double> (outL[i]);
                        double r = static_cast<double> (outR[i]);
                        switch (placement)
                        {
                            case EqPlacement::stereo:
                                l = applyCh (0, l);
                                r = applyCh (1, r);
                                break;
                            case EqPlacement::left:
                                l = applyCh (0, l);
                                break;
                            case EqPlacement::right:
                                r = applyCh (1, r);
                                break;
                            case EqPlacement::mid:
                            {
                                double m = 0.5 * (l + r);
                                const double s = 0.5 * (l - r);
                                m = applyCh (0, m);
                                l = m + s;
                                r = m - s;
                                break;
                            }
                            case EqPlacement::side:
                            {
                                const double m = 0.5 * (l + r);
                                double s = 0.5 * (l - r);
                                s = applyCh (1, s);
                                l = m + s;
                                r = m - s;
                                break;
                            }
                        }
                        outL[i] = static_cast<float> (l);
                        outR[i] = static_cast<float> (r);
                    }
                }
            };

            auto readExtSc = [&] (int i, double& scL, double& scR) noexcept
            {
                const int scIdx = (scAvail != numSamples)
                                      ? std::min (scOffset + (i * scAvail) / numSamples, scOffset + scAvail - 1)
                                      : (scOffset + i);
                const float rawL = scData[0][scIdx];
                scL = std::isfinite (rawL) ? static_cast<double> (rawL) : 0.0;
                if (scChannels > 1 && scData[1] != nullptr)
                {
                    const float rawR = scData[1][scIdx];
                    scR = std::isfinite (rawR) ? static_cast<double> (rawR) : scL;
                }
                else
                {
                    scR = scL;
                }
            };

            for (int b = 0; b < params.activeBands; ++b)
            {
                const auto bi = static_cast<std::size_t> (b);
                if (! bandActive[bi])
                    continue;

                const auto& bp = params.bands[bi];
                auto& ds = dynStates[bi];

                if (bandSettled[bi] && ! ds.active)
                {
                    for (int pos = 0; pos < numSamples; pos += 128)
                    {
                        runStaticChunk (bi, bp.type, bp.placement, pos, std::min (numSamples, pos + 128));
                        sanitizeStates (bi);
                    }
                    continue;
                }

                // Dynamic or ramping band: process in <= 16-sample sub-chunks matching hopCounter cadence.
                int pos = 0;
                while (pos < numSamples)
                {
                    const int step = ds.active ? std::max (1, 16 - ds.hopCounter) : std::min (128, numSamples - pos);
                    const int end = std::min (numSamples, pos + step);

                    // Save chunk's sidechain trigger update for the end of the chunk (matching processSvfSample).
                    bool needsSmooth = false;
                    const std::size_t numSec = bandSectionCount[bi];
                    for (std::size_t s = 0; s < numSec; ++s)
                    {
                        if (! coeffsClose (currentCoeffs[bi][s], targetCoeffs[bi][s]))
                        {
                            needsSmooth = true;
                            break;
                        }
                    }
                    if (! needsSmooth && bandHasOnePole[bi]
                        && std::abs (currentOnePoleG[bi] - targetOnePoleG[bi]) >= 1.0e-6)
                        needsSmooth = true;

                    // Run sidechain detector on chunk's input BEFORE modifying channelData in place.
                    if (ds.active)
                    {
                        const bool useExt = bp.dynExternalSc && hasExtSc;
                        const auto& sc = ds.scCoeffs;
                        double s1L = ds.scState[0].ic1eq;
                        double s2L = ds.scState[0].ic2eq;
                        double s1R = ds.scState[1].ic1eq;
                        double s2R = ds.scState[1].ic2eq;
                        double env = ds.env;
                        const double attA = ds.attackAlpha;
                        const double relA = ds.releaseAlpha;
                        const float* inL = channelData[0];
                        const float* inR = (chCount > 1) ? channelData[1] : nullptr;

                        for (int i = pos; i < end; ++i)
                        {
                            double detInL = 0.0;
                            double detInR = 0.0;
                            if (useExt)
                                readExtSc (i, detInL, detInR);
                            else
                            {
                                detInL = static_cast<double> (inL[i]);
                                detInR = (chCount > 1) ? static_cast<double> (inR[i]) : detInL;
                            }
                            const double scL = runSectionStatic (s1L, s2L, sc.a1, sc.a2, sc.a3,
                                                                 sc.m0, sc.m1, sc.m2, detInL);
                            const double scR = (chCount > 1 || useExt)
                                                   ? runSectionStatic (s1R, s2R, sc.a1, sc.a2, sc.a3,
                                                                       sc.m0, sc.m1, sc.m2, detInR)
                                                   : scL;
                            const double scPeak = std::max (std::abs (scL), std::abs (scR));
                            const double eAlpha = (scPeak > env) ? attA : relA;
                            env += (scPeak - env) * eAlpha;
                        }
                        if (! std::isfinite (s1L) || ! std::isfinite (s2L)) { s1L = 0.0; s2L = 0.0; }
                        if (! std::isfinite (s1R) || ! std::isfinite (s2R)) { s1R = 0.0; s2R = 0.0; }
                        ds.scState[0].ic1eq = flushDenorm (s1L);
                        ds.scState[0].ic2eq = flushDenorm (s2L);
                        ds.scState[1].ic1eq = flushDenorm (s1R);
                        ds.scState[1].ic2eq = flushDenorm (s2R);
                        ds.env = std::isfinite (env) ? flushDenorm (env) : 0.0;
                    }

                    if (needsSmooth)
                        runSmoothedChunk (bi, bp.type, bp.placement, pos, end);
                    else
                        runStaticChunk (bi, bp.type, bp.placement, pos, end);

                    if (ds.active)
                    {
                        ds.hopCounter += (end - pos);
                        if (ds.hopCounter >= 16)
                        {
                            ds.hopCounter = 0;
                            const double envDb = static_cast<double> (
                                j37math::fastGainToDb (static_cast<float> (std::max (ds.env, 1.0e-6)), -120.0f));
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
                            const double A = static_cast<double> (
                                j37math::fastDbToGain (static_cast<float> (effGain * 0.5)));
                            targetCoeffs[bi][0] = EqSvfCoeffs::fromBaseG (bp.type, cachedBaseG[bi], bp.q, A);
                        }
                    }

                    pos = end;
                }
                sanitizeStates (bi);
            }

            if (std::abs (currentOutGain - targetOutGain) > 1.0e-7
                || std::abs (targetOutGain - 1.0) > 1.0e-7)
            {
                float* outL = channelData[0];
                float* outR = (chCount > 1) ? channelData[1] : nullptr;
                for (int i = 0; i < numSamples; ++i)
                {
                    currentOutGain += (targetOutGain - currentOutGain) * alpha;
                    if (std::abs (targetOutGain - currentOutGain) <= 1.0e-7)
                        currentOutGain = targetOutGain;
                    outL[i] = static_cast<float> (static_cast<double> (outL[i]) * currentOutGain);
                    if (chCount > 1)
                        outR[i] = static_cast<float> (static_cast<double> (outR[i]) * currentOutGain);
                }
            }

            double sumLL = 0.0;
            double sumRR = 0.0;
            double sumLR = 0.0;
            if (chCount > 1)
            {
                const float* outL = channelData[0];
                const float* outR = channelData[1];
                for (int i = 0; i < numSamples; ++i)
                {
                    const double l = static_cast<double> (outL[i]);
                    const double r = static_cast<double> (outR[i]);
                    sumLL += l * l;
                    sumRR += r * r;
                    sumLR += l * r;
                }
            }
            updateCorrelation (chCount, sumLL, sumRR, sumLR);
            finalizeFlatCheck();
        }

        void processSvfSample (float& sampleL, float& sampleR, int chCount,
                               bool hasExtSc, double extScL, double extScR) noexcept
        {
            double l = static_cast<double> (sampleL);
            double r = static_cast<double> (sampleR);
            const double alpha = smoothAlpha;
            const double sr = effectiveFilterRate();
            double spatialBoostL = 0.0;
            double spatialBoostR = 0.0;
            double spatialDepthSum = 0.0;

            for (int b = 0; b < params.activeBands; ++b)
            {
                const auto bi = static_cast<std::size_t> (b);
                if (! bandActive[bi])
                    continue;

                const auto& bp = params.bands[bi];
                auto& ds = dynStates[bi];

                if (ds.active)
                {
                    const bool useExt = bp.dynExternalSc && hasExtSc;
                    const double detInL = useExt ? extScL : l;
                    const double detInR = useExt ? extScR : r;
                    const double scL = ds.scState[0].process (detInL, ds.scCoeffs);
                    const double scR = (chCount > 1 || useExt) ? ds.scState[1].process (detInR, ds.scCoeffs) : scL;
                    const double scPeak = std::max (std::abs (scL), std::abs (scR));
                    const double eAlpha = (scPeak > ds.env) ? ds.attackAlpha : ds.releaseAlpha;
                    ds.env = flushDenorm (ds.env + (scPeak - ds.env) * eAlpha);
                    ++ds.hopCounter;
                    if (ds.hopCounter >= 16)
                    {
                        ds.hopCounter = 0;
                        const double envDb = static_cast<double> (
                            j37math::fastGainToDb (static_cast<float> (std::max (ds.env, 1.0e-6)), -120.0f));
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
                        // Zero-trig, zero-pow update using cached tan(pi*fc/sr) and fastDbToGain.
                        const double A = static_cast<double> (
                            j37math::fastDbToGain (static_cast<float> (effGain * 0.5)));
                        targetCoeffs[bi][0] = EqSvfCoeffs::fromBaseG (bp.type, cachedBaseG[bi], bp.q, A);
                    }
                }

                // Smooth SVF parameters (strictly passive & stable on every sample).
                const std::size_t numSec = bandSectionCount[bi];
                if (! bandSettled[bi])
                {
                    for (std::size_t s = 0; s < numSec; ++s)
                    {
                        auto& cur = currentCoeffs[bi][s];
                        const auto& tgt = targetCoeffs[bi][s];
                        cur.g += (tgt.g - cur.g) * alpha;
                        cur.k += (tgt.k - cur.k) * alpha;
                        cur.m0 += (tgt.m0 - cur.m0) * alpha;
                        cur.m1 += (tgt.m1 - cur.m1) * alpha;
                        cur.m2 += (tgt.m2 - cur.m2) * alpha;
                        cur.refreshA();
                    }
                    if (bandHasOnePole[bi])
                        currentOnePoleG[bi] += (targetOnePoleG[bi] - currentOnePoleG[bi]) * alpha;
                }

                const EqPlacement placement = bp.placement;
                auto applyBandToChannel = [&] (std::size_t ch, double x) noexcept -> double
                {
                    double y = x;
                    for (std::size_t s = 0; s < numSec; ++s)
                        y = svfStates[ch][bi][s].process (y, currentCoeffs[bi][s]);
                    if (bandHasOnePole[bi])
                    {
                        const double g1 = currentOnePoleG[bi];
                        const double coeff = g1 / (1.0 + g1);
                        double& st = onePoleStates[ch][bi];
                        const double v = (y - st) * coeff;
                        const double lp = v + st;
                        st = flushDenorm (lp + v);
                        y = (bp.type == EqBandType::lowPass) ? lp : (y - lp);
                    }
                    return y;
                };

                const double lBefore = l;
                const double rBefore = r;

                if (chCount == 1)
                {
                    if (placement == EqPlacement::stereo
                        || placement == EqPlacement::left
                        || placement == EqPlacement::mid)
                    {
                        l = applyBandToChannel (0, l);
                    }
                }
                else
                {
                    switch (placement)
                    {
                        case EqPlacement::stereo:
                            l = applyBandToChannel (0, l);
                            r = applyBandToChannel (1, r);
                            break;
                        case EqPlacement::left:
                            l = applyBandToChannel (0, l);
                            break;
                        case EqPlacement::right:
                            r = applyBandToChannel (1, r);
                            break;
                        case EqPlacement::mid:
                        {
                            double m = 0.5 * (l + r);
                            const double s = 0.5 * (l - r);
                            m = applyBandToChannel (0, m);
                            l = m + s;
                            r = m - s;
                            break;
                        }
                        case EqPlacement::side:
                        {
                            const double m = 0.5 * (l + r);
                            double s = 0.5 * (l - r);
                            s = applyBandToChannel (1, s);
                            l = m + s;
                            r = m - s;
                            break;
                        }
                    }
                }

                // Spatial EQ: bounded early reflections on boosts; Side-weighted cuts on cuts.
                const float spDepth = std::clamp (bp.spatialDepth01, 0.0f, 1.0f);
                if (chCount > 1 && spDepth > 1.0e-4f && isGainBand (bp.type))
                {
                    const double effBandGainDb = static_cast<double> (bp.gainDb)
                                               + static_cast<double> (liveDynGainDb[bi]);
                    const double dL = l - lBefore;
                    const double dR = r - rBefore;
                    if (effBandGainDb > 0.05)
                    {
                        spatialBoostL += dL * static_cast<double> (spDepth);
                        spatialBoostR += dR * static_cast<double> (spDepth);
                        spatialDepthSum = std::max (spatialDepthSum, static_cast<double> (spDepth));
                    }
                    else if (effBandGainDb < -0.05)
                    {
                        const double sDelta = 0.5 * (dL - dR);
                        const double extra = 0.5 * static_cast<double> (spDepth) * sDelta;
                        l += extra;
                        r -= extra;
                    }
                }
            }

            if (chCount > 1 && spatialDepthSum > 1.0e-4)
            {
                spatialRing[0][spatialWritePos] = static_cast<float> (spatialBoostL);
                spatialRing[1][spatialWritePos] = static_cast<float> (spatialBoostR);
                double erL = 0.0;
                double erR = 0.0;
                static constexpr double tapSignsL[4] { 1.0, -1.0, 1.0, -1.0 };
                static constexpr double tapSignsR[4] { -1.0, 1.0, -1.0, 1.0 };
                static constexpr double tapWeights[4] { 0.34, 0.27, 0.22, 0.17 };
                for (std::size_t t = 0; t < 4; ++t)
                {
                    const std::size_t rL = (spatialWritePos + spatialRingSize - spatialTapsL[t]) % spatialRingSize;
                    const std::size_t rR = (spatialWritePos + spatialRingSize - spatialTapsR[t]) % spatialRingSize;
                    erL += tapSignsL[t] * tapWeights[t] * static_cast<double> (spatialRing[0][rL]);
                    erR += tapSignsR[t] * tapWeights[t] * static_cast<double> (spatialRing[1][rR]);
                }
                // Decorrelate cross-channel early reflection energy cleanly and soft-bound output.
                const double wetL = 0.22 * static_cast<double> (j37math::fastTanh (static_cast<float> (erL - 0.5 * erR)));
                const double wetR = 0.22 * static_cast<double> (j37math::fastTanh (static_cast<float> (erR - 0.5 * erL)));
                l += wetL;
                r += wetR;
                spatialWritePos = (spatialWritePos + 1u) % spatialRingSize;
            }

            if (std::abs (currentOutGain - targetOutGain) > 1.0e-7
                || std::abs (targetOutGain - 1.0) > 1.0e-7)
            {
                currentOutGain += (targetOutGain - currentOutGain) * alpha;
                if (std::abs (targetOutGain - currentOutGain) <= 1.0e-7)
                    currentOutGain = targetOutGain;
                l *= currentOutGain;
                r *= currentOutGain;
            }

            (void) sr;
            sampleL = static_cast<float> (l);
            if (chCount > 1)
                sampleR = static_cast<float> (r);
        }

        void finalizeFlatCheck() noexcept
        {
            bool anyBandStillActive = false;
            for (int b = 0; b < params.activeBands; ++b)
            {
                const auto bi = static_cast<std::size_t> (b);
                if (! bandActive[bi])
                    continue;
                if (dynStates[bi].active)
                {
                    anyBandStillActive = true;
                    continue;
                }
                bool allClose = true;
                for (std::size_t s = 0; s < bandSectionCount[bi]; ++s)
                    if (! coeffsClose (currentCoeffs[bi][s], targetCoeffs[bi][s]))
                        allClose = false;
                if (bandHasOnePole[bi] && std::abs (currentOnePoleG[bi] - targetOnePoleG[bi]) >= 1.0e-6)
                    allClose = false;

                if (allClose)
                {
                    for (std::size_t s = 0; s < bandSectionCount[bi]; ++s)
                        currentCoeffs[bi][s] = targetCoeffs[bi][s];
                    currentOnePoleG[bi] = targetOnePoleG[bi];
                    bandSettled[bi] = true;
                    if (! bandTargetEngaged[bi])
                    {
                        bandActive[bi] = false;
                        for (auto& ch : svfStates)
                            for (auto& sec : ch[bi])
                                sec.reset();
                        onePoleStates[0][bi] = 0.0;
                        onePoleStates[1][bi] = 0.0;
                    }
                    else
                    {
                        anyBandStillActive = true;
                    }
                }
                else
                {
                    anyBandStillActive = true;
                }
            }

            if (! anyBandStillActive
                && std::abs (targetOutGain - 1.0) < 1.0e-7
                && std::abs (currentOutGain - 1.0) < 1.0e-7)
            {
                flatBypass = true;
            }
        }

        void updateTargets (const ParametricEqParams& next, bool snapImmediate) noexcept
        {
            const double sr = effectiveFilterRate();
            updateSmoothAlpha();
            constexpr double pi = 3.14159265358979323846;

            bool anyBand = false;
            bool anySolo = false;
            bool anySpatial = false;

            for (std::size_t i = 0; i < maxEqBands; ++i)
            {
                const auto& bp = next.bands[i];
                const bool inRange = static_cast<int> (i) < next.activeBands;
                const bool engaged = inRange && ! isBandNeutral (bp);
                bandTargetEngaged[i] = engaged;
                cachedBaseG[i] = EqSvfCoeffs::computeBaseG (sr, bp.freqHz);

                if (inRange && bp.enabled && bp.solo)
                {
                    anySolo = true;
                    soloCoeffs[i] = EqSvfCoeffs::computeSidechain (bp.type, sampleRate, bp.freqHz, bp.q);
                }

                const bool hasGain = isGainBand (bp.type);
                if (engaged && hasGain && std::clamp (bp.spatialDepth01, 0.0f, 1.0f) > 1.0e-4f)
                    anySpatial = true;
                const bool dynOn = engaged && hasGain && std::abs (bp.dynRangeDb) >= 0.01f;
                auto& ds = dynStates[i];
                ds.active = dynOn;
                if (dynOn)
                {
                    ds.scCoeffs = EqSvfCoeffs::computeSidechain (bp.type, sr, bp.freqHz, bp.q);
                    const double attSec = std::max (0.0005, static_cast<double> (std::clamp (bp.dynAttackMs, 0.5f, 250.0f)) * 0.001);
                    const double relSec = std::max (0.005, static_cast<double> (std::clamp (bp.dynReleaseMs, 5.0f, 1000.0f)) * 0.001);
                    ds.attackAlpha = 1.0 - std::exp (-1.0 / (attSec * sr));
                    ds.releaseAlpha = 1.0 - std::exp (-1.0 / (relSec * sr));
                }
                else
                {
                    ds.dynSmoothDb = 0.0;
                    ds.env = 0.0;
                    ds.hopCounter = 0;
                    ds.scState[0].reset();
                    ds.scState[1].reset();
                    liveDynGainDb[i] = 0.0f;
                }

                // Configure cascaded sections for HP/LP slopes (6..96 dB/oct).
                std::size_t numSec = 1u;
                bool hasOnePole = false;
                if (engaged && isSlopeBand (bp.type))
                {
                    const int slope = normalizeSlope (bp.slopeDbPerOct);
                    if (slope == 6)
                    {
                        numSec = 0u;
                        hasOnePole = true;
                    }
                    else if (slope == 12)
                    {
                        numSec = 1u;
                        hasOnePole = false;
                        targetCoeffs[i][0] = EqSvfCoeffs::compute (bp.type, sr, bp.freqHz, bp.q, 0.0);
                    }
                    else
                    {
                        hasOnePole = (slope % 12) != 0;
                        numSec = std::min (maxEqSlopeSections, static_cast<std::size_t> (slope / 12));
                        const int totalOrder = slope / 6;
                        for (std::size_t s = 0; s < numSec; ++s)
                        {
                            const double angle = pi * (2.0 * static_cast<double> (s) + 1.0)
                                               / (2.0 * static_cast<double> (totalOrder));
                            const double qButter = 1.0 / (2.0 * std::cos (angle));
                            targetCoeffs[i][s] = EqSvfCoeffs::compute (bp.type, sr, bp.freqHz, qButter, 0.0);
                        }
                    }
                    targetOnePoleG[i] = hasOnePole ? cachedBaseG[i] : 0.0;
                }
                else if (engaged)
                {
                    const double baseGain = hasGain
                        ? std::clamp (static_cast<double> (bp.gainDb) + ds.dynSmoothDb, -24.0, 24.0)
                        : 0.0;
                    targetCoeffs[i][0] = EqSvfCoeffs::compute (bp.type, sr, bp.freqHz, bp.q, baseGain);
                    targetOnePoleG[i] = 0.0;
                }
                else
                {
                    targetCoeffs[i][0] = EqSvfCoeffs::identity();
                    targetOnePoleG[i] = 0.0;
                }

                // Clear unused cascade slots to identity.
                for (std::size_t s = numSec; s < maxEqSlopeSections; ++s)
                    targetCoeffs[i][s] = EqSvfCoeffs::identity();

                bandSectionCount[i] = numSec;
                bandHasOnePole[i] = hasOnePole;

                if (snapImmediate)
                {
                    for (std::size_t s = 0; s < maxEqSlopeSections; ++s)
                        currentCoeffs[i][s] = targetCoeffs[i][s];
                    currentOnePoleG[i] = targetOnePoleG[i];
                    bandActive[i] = engaged;
                    bandSettled[i] = ! dynOn;
                    if (! engaged)
                    {
                        for (auto& ch : svfStates)
                            for (auto& sec : ch[i])
                                sec.reset();
                        onePoleStates[0][i] = 0.0;
                        onePoleStates[1][i] = 0.0;
                    }
                }
                else if (engaged)
                {
                    bool close = ! hasOnePole || std::abs (currentOnePoleG[i] - targetOnePoleG[i]) < 1.0e-6;
                    for (std::size_t s = 0; s < maxEqSlopeSections; ++s)
                        if (! coeffsClose (currentCoeffs[i][s], targetCoeffs[i][s]))
                            close = false;
                    bandActive[i] = true;
                    bandSettled[i] = (! dynOn && close);
                }
                else
                {
                    bool close = ! hasOnePole || std::abs (currentOnePoleG[i] - targetOnePoleG[i]) < 1.0e-6;
                    for (std::size_t s = 0; s < maxEqSlopeSections; ++s)
                        if (! coeffsClose (currentCoeffs[i][s], targetCoeffs[i][s]))
                            close = false;
                    bandActive[i] = ! close;
                    bandSettled[i] = close;
                    if (close)
                    {
                        for (auto& ch : svfStates)
                            for (auto& sec : ch[i])
                                sec.reset();
                        onePoleStates[0][i] = 0.0;
                        onePoleStates[1][i] = 0.0;
                    }
                }
                anyBand = anyBand || bandActive[i];
            }

            anyBandSoloed = anySolo;
            anySpatialActive = anySpatial;

            const double clampedOutDb = std::clamp (static_cast<double> (next.outGainDb), -12.0, 12.0);
            targetOutGain = std::abs (clampedOutDb) < 1.0e-4
                                ? 1.0
                                : std::pow (10.0, clampedOutDb / 20.0);
            if (snapImmediate)
                currentOutGain = targetOutGain;

            flatBypass = ! anyBand && ! anySolo
                         && std::abs (clampedOutDb) < 1.0e-4
                         && std::abs (currentOutGain - 1.0) < 1.0e-7;

            if (! flatBypass && next.phaseMode == EqPhaseMode::linearPhase)
                rebuildLinearPhaseKernel();
        }

        double sampleRate = 48000.0;
        double smoothAlpha = 0.0017;
        double dynHopAlpha = 0.022;
        ParametricEqParams params = ParametricEqParams::makeDefault();

        std::array<bool, maxEqBands> bandActive {};
        std::array<bool, maxEqBands> bandSettled {};
        std::array<bool, maxEqBands> bandTargetEngaged {};
        std::array<std::size_t, maxEqBands> bandSectionCount {};
        std::array<bool, maxEqBands> bandHasOnePole {};
        std::array<double, maxEqBands> cachedBaseG {};

        std::array<std::array<EqSvfCoeffs, maxEqSlopeSections>, maxEqBands> currentCoeffs {};
        std::array<std::array<EqSvfCoeffs, maxEqSlopeSections>, maxEqBands> targetCoeffs {};
        std::array<double, maxEqBands> currentOnePoleG {};
        std::array<double, maxEqBands> targetOnePoleG {};

        std::array<std::array<std::array<EqSvfState, maxEqSlopeSections>, maxEqBands>, 2> svfStates {};
        std::array<std::array<double, maxEqBands>, 2> onePoleStates {};

        std::array<DynBandState, maxEqBands> dynStates {};
        std::array<float, maxEqBands> liveDynGainDb {};

        std::array<EqSvfCoeffs, maxEqBands> soloCoeffs {};
        std::array<std::array<EqSvfState, maxEqBands>, 2> soloStates {};
        bool anyBandSoloed = false;
        bool anySpatialActive = false;

        j37dsp::HalfBandFirStage<8> natOsL;
        j37dsp::HalfBandFirStage<8> natOsR;

        std::array<float, eqLinearPhaseTaps> linKernel {};
        std::array<std::array<float, eqLinearPhaseTaps>, 2> linHist {};
        std::size_t linWriteIdx = 0;

        void updateSpatialTaps() noexcept
        {
            static constexpr double msL[4] { 3.1, 5.3, 8.7, 13.1 };
            static constexpr double msR[4] { 3.7, 6.1, 9.7, 14.3 };
            const double sr = effectiveFilterRate();
            for (std::size_t t = 0; t < 4; ++t)
            {
                spatialTapsL[t] = std::clamp (static_cast<std::size_t> (std::lround (msL[t] * 0.001 * sr)),
                                              std::size_t { 1 }, spatialRingSize - 2u);
                spatialTapsR[t] = std::clamp (static_cast<std::size_t> (std::lround (msR[t] * 0.001 * sr)),
                                              std::size_t { 1 }, spatialRingSize - 2u);
            }
        }

        void updateCorrelation (int chCount, double sumLL, double sumRR, double sumLR) noexcept
        {
            if (chCount <= 1 || (sumLL + sumRR) <= 1.0e-18)
            {
                lastStereoCorrelation = 1.0f;
                return;
            }
            const double denom = std::sqrt (sumLL * sumRR + 1.0e-24);
            lastStereoCorrelation = std::clamp (static_cast<float> (sumLR / denom), -1.0f, 1.0f);
        }

        static constexpr std::size_t spatialRingSize = 3072u;
        std::array<std::array<float, spatialRingSize>, 2> spatialRing {};
        std::array<std::size_t, 4> spatialTapsL { 149u, 254u, 418u, 629u };
        std::array<std::size_t, 4> spatialTapsR { 178u, 293u, 466u, 686u };
        std::size_t spatialWritePos = 0;
        float lastStereoCorrelation = 1.0f;

        double currentOutGain = 1.0;
        double targetOutGain = 1.0;
        bool flatBypass = true;
    };
}
